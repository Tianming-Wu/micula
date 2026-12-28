#include <micula/micula.h>
#include <micula/viewport3d.h>
#include <micula/lang/zh_CN.h>
#include <commdlg.h>
#include "../viewport3d/offscreen.h"
#include "source.h"
#include "shader.h"

using namespace micula;
using namespace preview;
using Microsoft::WRL::ComPtr;

namespace {
struct Viewer : Viewport3D {
    Model model;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> uniforms;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11RasterizerState> raster;
    int channel=0;
    bool normals=true, material=true, lightBg=false;
    void Init(ID3D11Device *dev) {
        auto compile=[](const char *entry,const char *profile) {
            ComPtr<ID3DBlob> blob,errors;
            auto hr=D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,entry,profile,0,0,&blob,&errors);
            if (errors) std::fprintf(stderr,"%s",(char*)errors->GetBufferPointer());
            HR(hr);
            return blob;
        };
        auto v=compile("vs","vs_4_0"),p=compile("ps","ps_4_0");
        HR(dev->CreateVertexShader(v->GetBufferPointer(),v->GetBufferSize(),nullptr,&vs));
        HR(dev->CreatePixelShader(p->GetBufferPointer(),p->GetBufferSize(),nullptr,&ps));
        D3D11_INPUT_ELEMENT_DESC elements[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,offsetof(Vertex,position)},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,offsetof(Vertex,normal)},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,offsetof(Vertex,uv)},
            {"TANGENT",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,offsetof(Vertex,tangent)}
        };
        HR(dev->CreateInputLayout(elements,4,v->GetBufferPointer(),v->GetBufferSize(),&layout));
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth=160; desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        HR(dev->CreateBuffer(&desc,nullptr,&uniforms));
        D3D11_SAMPLER_DESC filter{};
        filter.Filter=D3D11_FILTER_ANISOTROPIC;
        filter.AddressU=filter.AddressV=filter.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;
        filter.MaxAnisotropy=8; filter.MaxLOD=D3D11_FLOAT32_MAX; filter.ComparisonFunc=D3D11_COMPARISON_NEVER;
        HR(dev->CreateSamplerState(&filter,&sampler));
        D3D11_RASTERIZER_DESC rs{};
        rs.FillMode=D3D11_FILL_SOLID; rs.CullMode=D3D11_CULL_NONE;
        rs.DepthClipEnable=rs.MultisampleEnable=TRUE;
        HR(dev->CreateRasterizerState(&rs,&raster));
    }
    HRESULT Render(ID3D11Device *,ID3D11DeviceContext *ctx,UINT w,UINT h) override {
        auto [r,u,f]=camera.Axes();
        auto t=camera.target;
        auto o=Origin();
        PointF pan{2*(o.x-rect.left)/(rect.right-rect.left)-1,1-2*(o.y-rect.top)/(rect.bottom-rect.top)};
        struct Params {
            DirectX::XMFLOAT4X4 projection;
            float values[24];
        } data{{},{r.x,r.y,r.z,camera.distance,u.x,u.y,u.z,normals?model.normalScale:0,
                   f.x,f.y,f.z,float(channel),t.x,t.y,t.z,camera.projection==Projection3D::Orthographic?1.f:0.f,
                   model.color[0],model.color[1],model.color[2],model.color[3],model.metal,model.rough,material?1.f:0.f,0}};
        static_assert(sizeof(data)==160);
        DirectX::XMStoreFloat4x4(&data.projection,camera.ProjectionMatrix(float(w),float(h),Zoom(),pan));
        ctx->UpdateSubresource(uniforms.Get(),0,nullptr,&data,0,0);
        ctx->VSSetConstantBuffers(0,1,uniforms.GetAddressOf());
        ctx->PSSetConstantBuffers(0,1,uniforms.GetAddressOf());
        ctx->VSSetShader(vs.Get(),nullptr,0);
        ctx->PSSetShader(ps.Get(),nullptr,0);
        ctx->PSSetSamplers(0,1,sampler.GetAddressOf());
        ID3D11ShaderResourceView *textures[]={model.maps[0].Get(),model.maps[1].Get(),model.maps[2].Get()};
        ctx->PSSetShaderResources(0,3,textures);
        ctx->RSSetState(raster.Get());
        UINT stride=sizeof(Vertex), offset=0;
        ctx->IASetVertexBuffers(0,1,model.buffer.GetAddressOf(),&stride,&offset);
        ctx->IASetInputLayout(layout.Get());
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->Draw(model.count,0);
        return S_OK;
    }
    void PaintScene(const Painter &p) override {
        p.Fill(rect,Rgb(lightBg?0xe6eaf1:0x233045));
        Viewport3D::PaintScene(p);
        auto label=std::to_wstring(model.count/3)+L" 三角形    /    "+std::to_wstring(Samples())+L"× MSAA";
        p.Text(label,{rect.left+16,rect.top+12,rect.right,rect.top+36},p.font->caption,Rgb(lightBg?0x233045:0xcbd8eb));
    }
};

std::filesystem::path ChooseFile(HWND owner) {
    wchar_t name[32768]{};
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner=owner;
    dialog.lpstrFilter=L"glTF Binary (*.glb)\0*.glb\0";
    dialog.lpstrFile=name;
    dialog.nMaxFile=DWORD(std::size(name));
    dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;
    return GetOpenFileNameW(&dialog) ? name : L"";
}

struct Preview : Window {
    Viewer *view;
    Label *fileName, *hint;
    CheckBox *upright;
    DropDown *channels;
    CheckBox *normalBox, *materialBox, *orthoBox;
    const wchar_t *ClassName() const override { return L"MiculaGlb"; }
    const wchar_t *Title() const override { return L"Micula   /   GLB"; }
    void Open(const ModelSource &source) {
        Model next;
        next.Upload(Device().d3d,source.Read());
        view->model=std::move(next);
        fileName->SetText(source.Embedded()?L"内嵌模型":source.path.filename().wstring());
        view->ResetCamera();
    }
    void Turntable(bool enabled) {
        view->SetUpright(enabled);
        hint->SetText(enabled ? L"左键环绕    ·    右键平移    ·    滚轮缩放    ·    双击归中"
                              : L"左键旋转    ·    右键滚转    ·    滚轮缩放    ·    Alt + 拖动平移    ·    双击归中");
    }
    explicit Preview(const ModelSource &source) {
        SetLanguage(Language{{},lang::zh_CN,{},"zh-CN"});
        auto *root=EnsureContent();
        auto *stack=new StackLayout();
        stack->padY=12;
        root->SetLayout(stack);
        auto row=[&]{
            auto *v=root->Add(new View());
            v->SetLayout(new RowLayout());
            return v;
        };
        auto *top=row();
        top->Add(new Button(L"打开 GLB",ButtonStyle::Accent,[this]{
            auto file=ChooseFile(hwnd);
            if (!file.empty()) try { Open(ModelSource{file}); }
            catch (const std::exception &e) { MessageBoxA(hwnd,e.what(),"GLB",MB_ICONERROR); }
        }));
        fileName=top->Add(new Label(L""));
        upright=top->Add(new CheckBox(L"保持直立",true,[this](bool b){Turntable(b);}));
        top->Add(new Button(L"重置视图",ButtonStyle::Standard,[this]{ view->CenterCamera(); }));
        view=root->Add(new Viewer());

        view->compass=Compass3D::Cube;
        view->doubleClickReset=true;
        view->minDistance=1.8f;
        for (auto &v:view->cycleRoll) v=true;
        auto *bottom=row();
        channels=bottom->Add(new DropDown({L"材质着色",L"底色",L"视图法线",L"金属度",L"粗糙度"},0,[this](int i){
            view->channel=i; view->Redraw();
        }));
        normalBox=bottom->Add(new CheckBox(L"法线贴图",true,[this](bool b){view->normals=b;view->Redraw();}));
        materialBox=bottom->Add(new CheckBox(L"金属度 / 粗糙度",true,[this](bool b){view->material=b;view->Redraw();}));
        orthoBox=bottom->Add(new CheckBox(L"正交",false,[this](bool b){view->SetProjection(b?Projection3D::Orthographic:Projection3D::Perspective);}));
        bottom->Add(new CheckBox(L"浅色背景",false,[this](bool b){view->lightBg=b;view->Invalidate();}));
        hint=root->Add(new Label(L""));
        hint->secondary=true;
        Turntable(true);
        Open(source);
        view->Init(Device().d3d);
    }
};
}

int wmain(int argc,wchar_t **argv) {
    // The native picker may be the first HWND in the process.
    EnablePerMonitorDpi();
    const bool render=argc>1 && !wcscmp(argv[1],L"--render");
    const bool smoke=argc>1 && !wcscmp(argv[1],L"--smoke");
    const int pathIndex=render?3:smoke?2:1;
    if (argc<pathIndex || argc>pathIndex+1) return 2;
    if (FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) return 3;
    struct Cleanup { ~Cleanup(){ CoUninitialize(); } } cleanup;
    try {
        auto source=argc>pathIndex ? ModelSource{argv[pathIndex]} : ModelSource::BuiltIn();
        if (!source.Embedded() && argc==pathIndex) {
            if (render || smoke) { std::fprintf(stderr,"No built-in model; interactive launch would open the picker.\n"); return 6; }
            source.path=ChooseFile(nullptr);
            if (source.path.empty()) return 0;
        }
        std::printf("source: %s\n",!source.appended.empty()?"appended":source.resource?"RCDATA":"file");
        Preview w(source);
        source={};
        auto *v=w.view;
        if (!render) {
            if (!smoke) {
                DWORD owner;
                if (GetConsoleProcessList(&owner,1)==1) FreeConsole();
            }
            if (!w.Create(900,860,true,nullptr)) return 4;
            if (!smoke) return w.Run();
            w.Paint();
            auto start=v->camera.distance;
            POINT pt{300,300};
            ClientToScreen(w.hwnd,&pt);
            SendMessageW(w.hwnd,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),MAKELPARAM(pt.x,pt.y));
            SendMessageW(w.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(300,300));
            SendMessageW(w.hwnd,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(350,360));
            SendMessageW(w.hwnd,WM_LBUTTONUP,0,MAKELPARAM(350,360));
            w.Paint();
            bool ok=v->camera.distance<start && v->camera.Axes().forward.z<.999f && std::abs(v->camera.Axes().right.y)<.00001f && v->Status()==S_OK && v->cubeStatus==S_OK;
            std::printf("drag dist=%.3f forward.z=%.5f right.y=%.9g status=%lx cube=%lx\n",v->camera.distance,v->camera.Axes().forward.z,v->camera.Axes().right.y,v->Status(),v->cubeStatus);
            auto forward=v->camera.Axes().forward;
            auto distance=v->camera.distance;
            w.upright->OnClick();
            v->RollBy(.4f);
            std::printf("free roll right.y=%.4f\n",v->camera.Axes().right.y);
            ok=ok && std::abs(v->camera.Axes().right.y)>.1f;
            w.upright->OnClick();
            std::printf("relock forward dot=%.7f\n",v->Dot(forward,v->camera.Axes().forward));
            ok=ok && v->Dot(forward,v->camera.Axes().forward)>.9999f && distance==v->camera.distance;
            v->DragScene({},{300,1000});
            ok=ok && v->camera.Axes().up.y>=-.00001f;
            v->AlignTo({1,1,-1});
            for (int i=0;i<20;++i) {
                v->Tick(1.f/60);
                auto axes=v->camera.Axes();
                ok=ok && std::abs(axes.right.y)<.00001f && axes.up.y>=-.00001f;
            }
            std::printf("interaction and upright %d, %u samples, dpi %u\n",ok,v->Samples(),GetDpiForWindow(w.hwnd));
            w.Close(); w.Run();
            return ok ? 0 : 5;
        }
        ComPtr<IDWriteFactory> dw;
        Fonts fonts;
        HR(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
                               reinterpret_cast<IUnknown**>(dw.GetAddressOf())));
        Check(fonts.Create(dw.Get()),"Font initialization failed");
        std::wstring prefix=argv[2];
        auto draw=[&](const wchar_t *name) {
            w.content->rect={0,0,860,940};
            ArrangeSubtree(w.content.get(),fonts);
            PlaceSubtree(w.content.get());
            for (int i=0;i<180 && w.content->Animating();++i) w.content->Tick(1.f/60);
            HR(example::DrawOffscreen(w,fonts,(prefix+name+L".png").c_str(),860,940,96,[](auto&&...){return E_FAIL;}));
            Check(v->Status()==S_OK && v->cubeStatus==S_OK,"Draw failed");
        };
        draw(L"-front");
        w.orthoBox->OnClick();
        v->camera.angle={-.32f,-.04f};
        v->camera.target={0,2.42f,0};
        v->camera.distance=3.2f;
        v->Redraw();
        draw(L"-detail");
        w.normalBox->OnClick(); draw(L"-flat"); w.normalBox->OnClick();
        w.materialBox->OnClick(); draw(L"-nomr"); w.materialBox->OnClick();
        for (int i=1;i<=4;++i) {
            w.channels->Choose(i);
            draw(i==1?L"-base":i==2?L"-normals":i==3?L"-metal":L"-rough");
        }
        fonts.Release();
        return 0;
    } catch (const std::exception &e) {
        std::fprintf(stderr,"%s\n",e.what());
        if (!render && !smoke) MessageBoxA(nullptr,e.what(),"GLB",MB_ICONERROR);
        return 1;
    }
}
