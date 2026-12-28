#include <micula/micula.h>
#include <micula/lang/zh_CN.h>
#include <micula/viewport3d.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <chrono>
#include "offscreen.h"

using namespace micula;
using namespace micula::literals;
using Microsoft::WRL::ComPtr;

namespace {
constexpr TranslationEntry english[] = {
#include "en-US.lang"
};
constexpr TranslationEntry chinese[] = {
#include "zh-CN.lang"
};
static_assert(TranslationCatalog(english).Unique() && TranslationCatalog(chinese).Unique());
// A tube around a trefoil. Six vertices per quad, 256 rings, 32 sides.
constexpr char shader[] = R"(
cbuffer View { float2 viewportSize; float showAxes, gridPlane; float3 pivot; float radius; float3 R; float baseVertex; float3 U; float unused; float3 F; float extent; float axisSize, spacing, steps, infiniteGrid; row_major float4x4 projection; };
struct Vertex { float4 pos : SV_Position; float3 n : NORMAL; float3 tint : COLOR; };
float3 curve(float u) {
    return float3(sin(u)+2*sin(2*u), cos(u)-2*cos(2*u), -sin(3*u));
}
float3 rotate(float3 v) { return float3(dot(v,R),dot(v,U),dot(v,F)); }
float4 projectView(float3 q) {
    return mul(float4(q.xy,q.z+radius,1),projection);
}
Vertex vs(uint id : SV_VertexID) {
    // Three optional depth-tested guides share the model projection.
    if (baseVertex>0) {
        uint j=id;
        float3 pos, color;
        if (baseVertex==1) {
            uint group=2*uint(steps)+1;
            float k=(int((j/2)%group)-steps)*spacing;
            float end=j%2 ? extent : -extent;
            pos=j/2<group ? float3(k,end,0) : float3(end,k,0);
            if (gridPlane==0) pos=pos.xzy;
            if (gridPlane==2) pos=pos.zxy;
            if (k==0 && showAxes) pos=0;
            color=k==0 ? float3(.34,.46,.59) : float3(.17,.25,.34);
        } else if (baseVertex==2 || baseVertex==3) {
            uint axis=baseVertex==2 ? j/2 : (infiniteGrid ? j/3 : j/48);
            float3 dir=float3(axis==0,axis==1,axis==2);
            pos=(j%2 ? axisSize : -axisSize)*dir;
            color=axis==0 ? float3(1,.28,.32) : axis==1 ? float3(.35,.9,.5) : float3(.2,.55,1);
            if (baseVertex==3) {
                if (infiniteGrid) {
                    // Clip the positive ray to the inset viewport before perspective division.
                    float4 start=projectView(rotate(-pivot));
                    float4 delta=projectView(rotate(dir-pivot))-start;
                    float2 limit=1-8/viewportSize;
                    float2 signXY=sign(delta.xy*start.w-start.xy*delta.w);
                    float2 t=(signXY*limit*start.w-start.xy)/(delta.xy-signXY*limit*delta.w);
                    float endT=min(t.x>0 ? t.x:1e7,t.y>0 ? t.y:1e7);
                    float4 tip=start+delta*endT;
                    float2 d=(delta.xy*start.w-start.xy*delta.w)*viewportSize;
                    Vertex arrow;
                    arrow.pos=float4(0,0,-1,1);
                    if (endT<1e6 && tip.w>0 && tip.z>0 && tip.z<tip.w && dot(d,d)>.0001) {
                        d=normalize(d);
                        if (j%3!=0) tip.xy+=(-22*d+(j%3==1?9:-9)*float2(-d.y,d.x))*tip.w/viewportSize;
                        arrow.pos=tip;
                    }
                    arrow.n=0;
                    arrow.tint=color;
                    return arrow;
                }
                float theta=(j%48/3+(j%3==2 ? 1 : 0))*6.2831853/16;
                float3 rim=dir.zxy*cos(theta)+dir.yzx*sin(theta);
                pos=axisSize*(dir+(j%3==0 ? float3(0,0,0) : -.065*dir+.021*rim));
            }
        } else {
            uint corner=j%6;
            float theta=(j/6+(corner==1 || corner==2 || corner==4 ? 1 : 0))*6.2831853/64;
            float2 xy=float2(cos(theta),sin(theta))*(corner==2 || corner>=4 ? .23 : .16);
            pos=pivot+xy.x*R+xy.y*U;
            color=(j/48)%2 ? float3(1,.48,.1) : float3(1,.92,.6);
        }
        float3 q=rotate(pos-pivot);

        Vertex guide;
        guide.pos=projectView(q);
        guide.n=0;
        guide.tint=color;
        return guide;
    }
    uint i = id % 6;
    float u = (id/192 + (i==1 || i==2 || i==4 ? 1 : 0))*6.2831853/256;
    float v = ((id/6)%32 + (i==2 || i>=4 ? 1 : 0))*6.2831853/32;
    float3 t = normalize(curve(u+.001)-curve(u-.001));
    float3 a = normalize(cross(t,float3(0,0,1)));
    float3 n = a*cos(v) + cross(t,a)*sin(v);
    float3 p = rotate(curve(u)+.52*n-pivot);

    Vertex o;
    o.pos = projectView(p);
    o.n = rotate(n);
    o.tint = lerp(float3(.035,.72,.82),float3(.39,.19,.93),.5+.5*sin(u*2+.3));
    return o;
}
float4 ps(Vertex o) : SV_Target {
    if (dot(o.n,o.n)<.01) return float4(o.tint,1);
    float3 n = normalize(o.n);
    float3 l = normalize(float3(-.5,.8,-.65));
    float3 eye = float3(0,0,-1);
    float spec = pow(saturate(dot(n,normalize(l+eye))),48);
    float rim = pow(1-abs(n.z),3);
    return float4(o.tint*(.34+.72*saturate(dot(n,l))) + .58*spec + .28*rim,1);
}
)";

struct Knot : Viewport3D {
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11RasterizerState> raster;
    int frames = 0;

    int marker=1;
    HRESULT Init(ID3D11Device *dev) {
        auto compile = [](const char *entry, const char *profile, ID3DBlob **out) {
            ComPtr<ID3DBlob> errors;
            HRESULT hr = D3DCompile(shader, sizeof(shader)-1, nullptr, nullptr, nullptr,
                                    entry, profile, 0, 0, out, &errors);
            if (errors) std::fprintf(stderr, "%s", (char*)errors->GetBufferPointer());
            return hr;
        };
        ComPtr<ID3DBlob> v, p;
        HRESULT hr = compile("vs", "vs_4_0", &v);
        if (FAILED(hr)) return hr;
        if (FAILED(hr = compile("ps", "ps_4_0", &p))) return hr;
        if (FAILED(hr = dev->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(),
                                                 nullptr, vs.ReleaseAndGetAddressOf()))) return hr;
        if (FAILED(hr = dev->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(),
                                                nullptr, ps.ReleaseAndGetAddressOf()))) return hr;
        D3D11_RASTERIZER_DESC rs{};
        rs.FillMode = D3D11_FILL_SOLID;
        rs.CullMode = D3D11_CULL_NONE;
        rs.DepthClipEnable = TRUE;
        rs.MultisampleEnable = TRUE;
        if (FAILED(hr = dev->CreateRasterizerState(&rs, raster.ReleaseAndGetAddressOf()))) return hr;
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = 160;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        return dev->CreateBuffer(&desc, nullptr, &constants);
    }
    HRESULT Render(ID3D11Device *dev, ID3D11DeviceContext *ctx, UINT w, UINT h) override {
        if (!constants) {
            HRESULT hr = Init(dev);
            if (FAILED(hr)) return hr;
        }
        const auto &[orientation,plane,axes,infinite,gridRadius,gridStep,axisRadius]=guides;
        float scale = camera.focal * Zoom() * std::min(w,h);
        auto o = Origin();
        auto [r,u,f] = camera.Axes();
        auto t = camera.target;
        // Cover the entire visible frustum on the selected plane, bounded by the far clip plane.
        PointF pan{2*(o.x-rect.left)/(rect.right-rect.left)-1,1-2*(o.y-rect.top)/(rect.bottom-rect.top)};
        float extent=std::max(.001f,gridRadius);
        if (infinite) {
            float span=(w*(1+std::abs(pan.x))+h*(1+std::abs(pan.y)))/scale;
            extent=std::max({std::abs(t.x),std::abs(t.y),std::abs(t.z)})+210*(1+span);
        }
        float step=std::max(gridStep,.001f);
        while (extent/step>2048) step*=2;
        UINT steps=UINT(std::floor(extent/step));
        float data[40]{float(w),float(h),axes?1.f:0.f,float(orientation),
            t.x,t.y,t.z,camera.distance,r.x,r.y,r.z,0,u.x,u.y,u.z,0,
            f.x,f.y,f.z,extent,infinite?extent:axisRadius,step,float(steps),infinite?1.f:0.f};
        DirectX::XMFLOAT4X4 matrix;
        DirectX::XMStoreFloat4x4(&matrix,camera.ProjectionMatrix(float(w),float(h),Zoom(),pan));
        std::memcpy(data+24,&matrix,sizeof(matrix));
        ctx->UpdateSubresource(constants.Get(), 0, nullptr, data, 0, 0);
        ctx->VSSetConstantBuffers(0,1,constants.GetAddressOf());
        ctx->VSSetShader(vs.Get(),nullptr,0);
        ctx->PSSetShader(ps.Get(),nullptr,0);
        ctx->RSSetState(raster.Get());
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->Draw(256*32*6,0);
        auto guide = [&](UINT first,UINT count) {
            data[11]=float(first);
            ctx->UpdateSubresource(constants.Get(),0,nullptr,data,0,0);
            ctx->Draw(count,0);
        };
        if (marker==2) guide(4,64*6);
        if (axes) guide(3,infinite?9:48*3);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
        if (axes) guide(2,6);
        auto normalComponent=[&](V v) {
            return orientation==GridPlane::XZ ? v.y : orientation==GridPlane::XY ? v.z : v.x;
        };
        float facing=normalComponent(f);
        bool edgeOn=camera.projection==Projection3D::Orthographic ?
            std::abs(facing)<1e-5f : std::abs(normalComponent(t)-camera.distance*facing)<1e-5f;
        if (plane && !edgeOn) guide(1,(steps*2+1)*4);
        ++frames;
        return S_OK;
    }
    void PaintScene(const Painter &p) override {
        p.Fill(rect, Rgb(0x101926));
        auto o = Origin();
        Viewport3D::PaintScene(p);
        const auto &env=LanguageContext();
        const Language fallback{};
        const auto &locale=env?*env:fallback;
        std::wstring label = FAILED(Status()) ? micula::Text("viewport.failure"_tr).Resolve(locale) :
            std::to_wstring(int(std::round(Zoom()*100))) + L"%";
        if (marker==1) {
            auto ink = Rgb(0xffbe60);
            p.Line(o.x-10,o.y,o.x+10,o.y,ink,1.5f);
            p.Line(o.x,o.y-10,o.x,o.y+10,ink,1.5f);
        }
        if (Mode() != Navigation3D::Drag && SUCCEEDED(Status())) {
            wchar_t distance[32],pos[96];
            swprintf_s(distance,L"%.2f",camera.distance);
            swprintf_s(pos,L"(%.2f, %.2f, %.2f)",camera.target.x,camera.target.y,camera.target.z);
            label="viewport.info"_tr(std::wstring(distance),std::wstring(pos)).Resolve(locale);
        }
        if (Samples() > 1) label += L"    /    " + std::to_wstring(Samples()) + L"× MSAA";
        p.Text(label,{rect.left+16,rect.top+10,rect.right,rect.top+34},p.font->bodyStrong,Rgb(0xc6dcf4));
    }
};

// The same navigation without a D3D scene. One cell is 24 scene units.
struct Pixels : Viewport2D {
    bool cells[16][16]{};
    Pixels() {
        const char *heart[] = {"01110001110","11111011111","11111111111",
            "11111111111","01111111110","00111111100","00011111000","00001110000","00000100000"};
        for (int y=0; y<9; ++y)
            for (int x=0; x<11; ++x) cells[y+3][x+2] = heart[y][x]=='1';
    }
    void OnPress(float x, float y) override {
        Viewport::OnPress(x,y);
        if (GetKeyState(VK_MENU)<0) return;
        auto pt = ToScene({x,y});
        int i = int(std::floor(pt.x/24))+8, j = int(std::floor(pt.y/24))+8;
        if (i>=0 && i<16 && j>=0 && j<16) {
            cells[j][i] = !cells[j][i];
            Invalidate();
        }
    }
    void Draw(const Painter &p, RectF visibleArea) override {
        p.Fill(visibleArea,Rgb(0x101926));
        auto old = p.rt->GetAntialiasMode();
        p.rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
        for (int j=0; j<16; ++j) for (int i=0; i<16; ++i) {
            float x = (i-8)*24.f, y = (j-8)*24.f;
            auto color = cells[j][i] ? 0xff638a : (i+j)%2 ? 0x23344b : 0x2a4059;
            p.Fill({x,y,x+24,y+24},Rgb(color));
        }
        p.rt->SetAntialiasMode(old);
    }
};

struct Demo : Window {
    Pixels *pixels;
    PageTitle *heading;
    Label *hint;
    Button *mode;
    DropDown *navigation, *direction, *cursorStyle;
    View *guides;
    DropDown *planeBox;
    CheckBox *axesBox, *orthoBox, *englishBox, *infiniteBox;
    void UpdateHint() {
        if (pixels->visible)
            hint->SetText("viewport.pixelHint"_tr);
        else if (knot->Mode() == Navigation3D::Orbit)
            hint->SetText("viewport.orbitHint"_tr);
        else if (knot->Mode() == Navigation3D::Hover)
            hint->SetText("viewport.hoverHint"_tr);
        else if (knot->Mode() == Navigation3D::Trackball)
            hint->SetText("viewport.ballHint"_tr);
        else if (knot->Mode() == Navigation3D::Free)
            hint->SetText("viewport.freeHint"_tr);
        else if (knot->Mode() == Navigation3D::Custom)
            hint->SetText("viewport.customHint"_tr);
        else hint->SetText("viewport.dragHint"_tr);
    }
    void Select(int index) {
        navigation->selected = index;
        knot->SetMode(static_cast<Navigation3D>(index));
        knot->input = {};
        if (index == 3) knot->input = [this](const ViewInput3D &e) {
            if (e.kind == ViewInput3D::Drag && e.button == MouseButton::Middle)
                knot->DragScene({},e.delta);
            else if (e.kind == ViewInput3D::Wheel)
                knot->camera.distance = std::clamp(knot->camera.distance-e.notches,5.f,50.f);
            else return false;
            return true;
        };
        UpdateHint();
    }
    void SwitchMode() {
        bool flat = knot->visible;
        pixels->visible = flat;
        knot->visible = !flat;
        heading->SetText(flat ? "viewport.pixels"_tr : "viewport.knot"_tr);
        guides->visible = direction->visible = cursorStyle->visible = navigation->visible = !flat;
        UpdateHint();
        mode->SetLabel(flat ? "viewport.switch3"_tr : "viewport.switch2"_tr);
        content->InvalidateLayout();
    }
    Knot *knot;
    const wchar_t *ClassName() const override { return L"MiculaViewportDemo"; }
    const wchar_t *Title() const override { return L"Micula   /   Viewport3D"; }
    void SwitchLanguage(bool zh) {
        SetLanguage(zh ? Language{chinese,lang::zh_CN,english,"zh-CN"} : Language{english});
    }
    Demo() {
        SwitchLanguage(true);
        auto *root = EnsureContent();
        auto *stack = new StackLayout();
        stack->padY = 16;
        root->SetLayout(stack);
        heading = root->Add(new PageTitle("viewport.knot"_tr));
        hint = root->Add(new Label("viewport.dragHint"_tr));
        hint->secondary = true;
        knot = root->Add(new Knot());
        pixels = root->Add(new Pixels());
        pixels->visible = false;
        knot->compass = Compass3D::Cube;
        knot->coordinates = true;
        for (auto &enabled:knot->cycleRoll) enabled=true;
        knot->doubleClickReset=true;
        guides = root->Add(new View());
        guides->SetLayout(new RowLayout());
        guides->Add(new CheckBox("viewport.coords"_tr,true,[this](bool b){knot->coordinates=b; knot->Invalidate();}));
        planeBox=guides->Add(new DropDown({"viewport.grid"_tr,L"XZ",L"XY",L"YZ"},0,[this](int i) {
            auto g=knot->guides;
            g.plane=i!=0;
            if (g.plane) g.orientation=static_cast<Viewport3D::GridPlane>(i-1);
            else if (g.infinite) { g.infinite=false; infiniteBox->OnClick(); }
            knot->SetGuides(g);
        }));
        axesBox=guides->Add(new CheckBox("viewport.axes"_tr,false,[this](bool b){knot->guides.axes=b; knot->Redraw();}));
        orthoBox=guides->Add(new CheckBox("viewport.ortho"_tr,false,[this](bool b){
            knot->SetProjection(b?Projection3D::Orthographic:Projection3D::Perspective);
        }));
        infiniteBox=guides->Add(new CheckBox("viewport.infinite"_tr,false,[this](bool b){
            knot->guides.infinite=b;
            if (b && !knot->guides.plane) planeBox->Choose(1);
            knot->Redraw();
        }));
        guides->Add(new CheckBox("viewport.dbl"_tr,true,[this](bool b){ knot->doubleClickReset=b; }));
        englishBox=guides->Add(new CheckBox(L"English",false,[this](bool b){ SwitchLanguage(!b); }));
        auto *buttons = root->Add(new View());
        buttons->SetLayout(new RowLayout());
        navigation = buttons->Add(new DropDown({"viewport.drag"_tr,"viewport.orbit"_tr,"viewport.hover"_tr,"viewport.custom"_tr,"viewport.ball"_tr,"viewport.free"_tr},0,
            [this](int i){ Select(i); }));
        direction = buttons->Add(new DropDown({"viewport.none"_tr,"viewport.cross"_tr,"viewport.triad"_tr,"viewport.cube"_tr},3,
            [this](int i){ knot->compass=static_cast<Compass3D>(i); knot->Invalidate(); }));
        cursorStyle = buttons->Add(new DropDown({"viewport.off"_tr,"viewport.screen"_tr,"viewport.billboard"_tr},1,
            [this](int i){ knot->marker=i; knot->Redraw(); }));
        mode = buttons->Add(new Button("viewport.switch2"_tr, ButtonStyle::Accent, [this]{ SwitchMode(); }));
        buttons->Add(new Button("viewport.reset"_tr, ButtonStyle::Standard, [this]{
            if (knot->visible) knot->CenterCamera();
            else pixels->ResetView();
        }));
    }
};
HRESULT Render(Demo &w, Fonts &fonts, const wchar_t *path, float width, float height, float dpi) {
    auto test = [&](auto &dc, auto &target, const auto &props, auto &painter, auto &palette, UINT pw, UINT ph) -> HRESULT {
        HRESULT hr;
        ComPtr<ID2D1Bitmap1> cpu;
        // A readback only at batch boundaries drains all queued rendering.
        auto read = props;
        read.bitmapOptions = D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
        if (FAILED(hr = dc->CreateBitmap(D2D1::SizeU(1,1),nullptr,0,read,&cpu))) return hr;
        auto batch = [&](int n) -> HRESULT {
            for (int i=0;i<n;++i) {
                w.knot->DragScene({},{1,0});
                dc->BeginDraw();
                dc->Clear(palette.windowBg);
                PaintTree(painter,w.content.get(),0,0);
                if (FAILED(hr=dc->EndDraw())) return hr;
                if (FAILED(w.knot->Status())) return w.knot->Status();
            }
            D2D1_RECT_U area{pw/2,ph/2,pw/2+1,ph/2+1};
            if (FAILED(hr=cpu->CopyFromBitmap(nullptr,target.Get(),&area))) return hr;
            D2D1_MAPPED_RECT bits{};
            if (FAILED(hr=cpu->Map(D2D1_MAP_OPTIONS_READ,&bits))) return hr;
            return cpu->Unmap();
        };
        if (FAILED(hr=batch(40))) return hr;
        for (int pass=0;pass<3;++pass) {
            int first=w.knot->frames;
            using Clock=std::chrono::steady_clock;
            auto begin=Clock::now();
            if (FAILED(hr=batch(600))) return hr;
            double sec=std::chrono::duration<double>(Clock::now()-begin).count();
            if (w.knot->frames-first != 600) return E_FAIL;
            std::printf("offscreen %ux%u MSAA %u: %.1f/s %.3f ms/frame\n",
                pw,ph,w.knot->Samples(),600/sec,1000*sec/600);
        }
        return S_OK;
    };
    return example::DrawOffscreen(w,fonts,path,width,height,dpi,test);
}

} // namespace


int wmain(int argc, wchar_t **argv) {
    if (argc == 1) {
        DWORD owners;
        if (GetConsoleProcessList(&owners, 1) == 1) FreeConsole();
        Demo w;
        return w.Create(840,720,true,nullptr) ? w.Run() : 1;
    }
    if (argc == 2 && !wcscmp(argv[1],L"--smoke")) {
        Demo w;
        if (!w.Create(840,720,true,nullptr)) return 8;
        w.Paint();
        auto *k = w.knot;
        int initial = k->frames;
        POINT pt{320,320};
        ClientToScreen(w.hwnd,&pt);
        auto origin = k->Origin();
        SendMessageW(w.hwnd,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),MAKELPARAM(pt.x,pt.y));
        SendMessageW(w.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(320,320));
        SendMessageW(w.hwnd,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(365,340));
        SendMessageW(w.hwnd,WM_LBUTTONUP,0,MAKELPARAM(365,340));
        w.Paint();
        bool ok = initial && k->frames>initial && k->Origin().y>origin.y && k->camera.angle.x!=0 && k->Status()==S_OK;
        std::printf("frames %d -> %d, pan %.2f, rotation %.2f, MSAA %u\n",
                    initial,k->frames,k->Origin().y-origin.y,k->camera.angle.x,k->Samples());
        auto drag = [&](UINT down,UINT up,WPARAM flag) {
            SendMessageW(w.hwnd,down,flag,MAKELPARAM(320,320));
            SendMessageW(w.hwnd,WM_MOUSEMOVE,flag,MAKELPARAM(365,340));
            SendMessageW(w.hwnd,up,0,MAKELPARAM(365,340));
        };
        w.Select(1);
        w.Paint();
        drag(WM_LBUTTONDOWN,WM_LBUTTONUP,MK_LBUTTON);
        bool freeLeft = k->camera.angle.x == 0;
        drag(WM_RBUTTONDOWN,WM_RBUTTONUP,MK_RBUTTON);
        SendMessageW(w.hwnd,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),MAKELPARAM(pt.x,pt.y));
        bool orbit = k->camera.angle.x != 0 && k->camera.distance < 11;
        w.Select(2);
        SendMessageW(w.hwnd,WM_MOUSEMOVE,0,MAKELPARAM(330,320));
        bool hover = k->camera.angle.x != 0;
        w.Select(3);
        drag(WM_MBUTTONDOWN,WM_MBUTTONUP,MK_MBUTTON);
        bool custom = k->camera.angle.x != 0;
        std::printf("left %d orbit %d hover %d custom %d\n",freeLeft,orbit,hover,custom);
        w.Select(4);
        drag(WM_LBUTTONDOWN,WM_LBUTTONUP,MK_LBUTTON);
        bool ball = k->camera.rotation.w < 1;
        k->ResetCamera();
        w.Paint();
        auto offset=w.OriginOf(k);
        auto c=k->Corner();
        LPARAM target=MAKELPARAM(int((offset.x+c.x+26)*w.scale()),int((offset.y+c.y-26)*w.scale()));
        SendMessageW(w.hwnd,WM_MOUSEMOVE,0,target);
        SendMessageW(w.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,target);
        SendMessageW(w.hwnd,WM_LBUTTONUP,0,target);
        for (int i=0;i<18;++i) k->Tick(1.f/60);
        w.Paint();
        bool cube=k->Dot(k->camera.Axes().forward,{-1,-1,1})>1.731f;
        std::printf("trackball %d cube %d\n",ball,cube);
        ok = ok && freeLeft && orbit && hover && custom && ball && cube;
        k->ResetCamera();
        LPARAM middle=MAKELPARAM(int((offset.x+c.x)*w.scale()),int((offset.y+c.y)*w.scale()));
        SendMessageW(w.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,middle);
        SendMessageW(w.hwnd,WM_MOUSEMOVE,MK_LBUTTON,target);
        SendMessageW(w.hwnd,WM_LBUTTONUP,0,target);
        bool cubeDrag=!k->Transitioning() && k->camera.Axes().forward.z<.99f;
        std::printf("cube drag %d\n",cubeDrag);
        ok = ok && cubeDrag;
        w.Select(0);
        k->DragScene({},{60,30});
        auto before=k->camera.Axes();
        drag(WM_RBUTTONDOWN,WM_RBUTTONUP,MK_RBUTTON);
        bool roll=std::abs(k->camera.roll)>.1f && k->Dot(before.forward,k->camera.Axes().forward)>.99999f;
        auto doubleTap=[&](LPARAM at) {
            k->RollBy(.25f);
            for (int i=0;i<2;++i) {
                SendMessageW(w.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,at);
                SendMessageW(w.hwnd,WM_LBUTTONUP,0,at);
                k->Tick(.04f);
            }
            k->Tick(.32f);
            auto basis=k->camera.Axes();
            return basis.forward.z>.99999f && basis.up.y>.99999f;
        };
        bool mainReset=doubleTap(MAKELPARAM(360,350));
        bool cubeReset=doubleTap(middle);
        std::printf("right roll %d, main double-click %d, cube double-click %d\n",roll,mainReset,cubeReset);
        ok = ok && roll && mainReset && cubeReset;
        w.Close();
        w.Run();
        return ok ? 0 : 9;
    }
    if (argc == 2 && !wcscmp(argv[1],L"--bench")) {
        Demo w;
        if (!w.Create(840,720,true,nullptr)) return 8;
        auto *k = w.knot;
        w.Select(1);
        auto paint = [&] { k->DragScene({},{1,0}); w.Paint(); };
        for (int i=0;i<20;++i) paint();
        int start = k->frames;
        using Clock = std::chrono::steady_clock;
        auto begin = Clock::now();
        for (int i=0;i<180;++i) paint();
        double sec = std::chrono::duration<double>(Clock::now()-begin).count();
        auto size = w.target->GetPixelSize();
        int count = k->frames-start;
        std::printf("%ux%u px, MSAA %u, %d renders in %.3fs, %.1f/s, %.2f ms/paint\n",
            size.width,size.height,k->Samples(),count,sec,count/sec,sec*1000/180);
        bool ok = count==180 && k->Status()==S_OK;
        w.Close();
        w.Run();
        return ok ? 0 : 13;
    }
    bool bench = argc==2 && !wcscmp(argv[1],L"--offscreen");
    if (!bench && (argc != 3 || wcscmp(argv[1],L"--render"))) return 2;
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    ComPtr<IDWriteFactory> dw;
    Fonts fonts;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown **>(dw.GetAddressOf()))) || !fonts.Create(dw.Get())) return 3;
    Demo w;
    auto *k = w.knot;
    auto draw = [&](float width, float dpi, const wchar_t *path) {
        w.content->rect = {0,0,width,720};
        ArrangeSubtree(w.content.get(),fonts);
        PlaceSubtree(w.content.get());
        for (int i=0; i<240 && w.content->Animating(); ++i) w.content->Tick(1.f/60);
        HRESULT hr = Render(w,fonts,path,width,720,dpi);
        std::printf("D2D %08lx D3D %08lx frames %d\n",hr,k->Status(),k->frames);
        if (FAILED(k->cubeStatus)) std::printf("cube %08lx\n",k->cubeStatus);
        return SUCCEEDED(hr) && k->Status()==S_OK && SUCCEEDED(k->cubeStatus);
    };
    if (bench) { w.Select(1); return draw(840,144,nullptr) ? 0 : 19; }
    if (!draw(840,96,argv[2]) || k->frames!=1) return 4;
    if (!draw(840,96,argv[2]) || k->frames!=1) return 5;
    // Track the initial front face center in screen space, not just the angle fields.
    bool follows=true;
    auto checkDrag=[&](PointF start,float dx,float dy,MouseButton button) {
        k->ResetCamera();
        k->OnPress(start.x,start.y,button);
        k->OnDrag(start.x+dx,start.y+dy);
        k->OnRelease(button);
        auto [r,u,f]=k->camera.Axes();
        float s=ViewCube3D::unit/(1-ViewCube3D::Perspective(k->camera)*f.z);
        float x=-s*r.z, y=s*u.z;
        std::printf("drag (%g,%g) -> front center (%.2f,%.2f)\n",dx,dy,x,y);
        follows &= x*dx+y*dy>.97f*std::hypot(dx,dy)*std::hypot(x,y);
    };
    checkDrag(k->Corner(),10,0,MouseButton::Left);
    checkDrag(k->Corner(),0,10,MouseButton::Left);
    checkDrag(k->Corner(),10,10,MouseButton::Left);
    checkDrag(k->Origin(),10,10,MouseButton::Left);
    for (int mode : {1,4,5}) {
        w.Select(mode);
        checkDrag(k->Corner(),-10,10,MouseButton::Left);
        checkDrag(k->Origin(),-10,10,mode==1?MouseButton::Right:MouseButton::Left);
    }
    w.Select(0);
    if (!follows) return 43;
    k->ResetCamera();
    PointF anchor{301,280};
    auto scene = k->ToScene(anchor);
    k->ZoomAt(anchor,1.25f);
    auto view = k->ToView(scene);
    if (std::abs(view.x-anchor.x)>.001 || std::abs(view.y-anchor.y)>.001) return 6;
    k->Pan(-30,12);
    k->DragScene({0,0},{80,50});
    auto alt = std::wstring(argv[2])+L".orbit.png";
    if (!draw(760,144,alt.c_str()) || k->frames!=2) return 7;
    w.SwitchMode();
    auto flat = std::wstring(argv[2])+L".2d.png";
    if (!draw(840,96,flat.c_str()) || k->frames!=2) return 10;
    auto *pixels = w.pixels;
    pixels->ZoomAt(pixels->Origin(),2);
    pixels->Pan(25,30);
    auto pt = pixels->ToView({12,12});
    bool before = pixels->cells[8][8];
    pixels->OnPress(pt.x,pt.y);
    if (before == pixels->cells[8][8]) return 11;
    w.SwitchMode();
    if (!draw(760,96,(flat+L".return.png").c_str()) || k->frames!=3) return 12;
    w.Select(1);
    k->OnPress(10,10,MouseButton::Right);
    k->OnDrag(60,45);
    k->OnRelease(MouseButton::Right);
    k->PanTarget({36,18});
    k->OnWheel(0,0,1);
    if (k->camera.target.z==0 || std::abs(k->camera.distance-10)>.001) return 14;
    if (!draw(840,96,(std::wstring(argv[2])+L".pivot.png").c_str())) return 15;
    w.Select(2);
    auto center = k->Origin();
    k->OnPointerMove(center.x+100,center.y);
    if (k->camera.angle.x<=0) return 16;
    k->OnPointerMove(center.x,center.y);
    if (std::abs(k->camera.angle.x)>.001) return 17;
    w.Select(0);
    k->OnPress(0,0,MouseButton::Left);
    k->OnDrag(100,0);
    k->OnDrag(100,120);
    k->OnDrag(0,120);
    k->OnDrag(0,0);
    k->OnRelease(MouseButton::Left);
    if (std::abs(k->camera.angle.x)+std::abs(k->camera.angle.y)>.001) return 18;
    w.Select(4);
    auto o=k->Origin();
    k->OnPress(o.x,o.y,MouseButton::Left);
    k->OnDrag(o.x+110,o.y+35);
    k->OnDrag(o.x+100,o.y+120);
    k->OnRelease(MouseButton::Left);
    if (std::abs(k->camera.rotation.z)<.001f) return 20;
    for (int i : {2,3,1}) {
        if (!w.planeBox->Choose(i) || !k->guides.plane || int(k->guides.orientation)!=i-1) return 41;
    }
    w.axesBox->OnClick();
    k->marker=2;
    w.cursorStyle->selected=2;
    k->Redraw();
    if (!draw(840,96,(std::wstring(argv[2])+L".ball.png").c_str())) return 21;
    k->ResetCamera();
    auto corner=k->Corner();
    for (int x=-1;x<=1;++x) for (int y=-1;y<=1;++y) {
        auto hit=k->HitCube({corner.x+26*x,corner.y-26*y});
        if (!k->Same(hit,{float(x),float(y),-1})) return 22;
    }
    k->OnPress(corner.x+26,corner.y-26,MouseButton::Left);
    k->OnRelease(MouseButton::Left);
    k->Tick(.14f);
    float halfway=k->camera.Axes().forward.z;
    k->Tick(.15f);
    if (halfway>=1 || halfway<=.58f || k->Dot(k->camera.Axes().forward,{-1,-1,1})<1.731f) return 23;
    if (!draw(840,96,(std::wstring(argv[2])+L".cube.png").c_str())) return 24;
    int directions=0;
    for (int x=-1;x<=1;++x) for (int y=-1;y<=1;++y) for (int z=-1;z<=1;++z) {
        if (!x && !y && !z) continue;
        Camera3D::Vector d{float(x),float(y),float(z)};
        k->AlignTo(d);
        k->Tick(.3f);
        if (-k->Dot(k->camera.Axes().forward,d)<.9999f*std::sqrt(k->Dot(d,d))) return 25;
        ++directions;
    }
    std::printf("%d camera directions verified\n",directions);
    k->AlignTo({1,1,-1});
    k->Tick(.3f);
    k->compass=Compass3D::Axes;
    w.direction->selected=2;
    k->marker=2;
    w.cursorStyle->selected=2;
    k->PanTarget({-60,40});
    if (!draw(840,96,(std::wstring(argv[2])+L".axes.png").c_str())) return 26;
    k->compass=Compass3D::Cube;
    w.direction->selected=3;
    w.orthoBox->OnClick();
    w.englishBox->OnClick();
    w.planeBox->Choose(0);
    w.infiniteBox->OnClick();
    if (!k->guides.plane || w.planeBox->selected!=1) return 42;
    if (!draw(840,96,(std::wstring(argv[2])+L".ortho.png").c_str())) return 27;
    if (k->camera.projection!=Projection3D::Orthographic || !k->guides.infinite) return 28;
    w.englishBox->OnClick();
    w.infiniteBox->OnClick();
    k->ResetCamera();
    k->hover=true;
    corner=k->Corner();
    k->OnPointerMove(corner.x-26,corner.y);
    int old=k->HoverIndex();
    k->Tick(.03f);
    if (Animations() && !(k->HoverAmount(old)>0 && k->HoverAmount(old)<1)) return 29;
    k->OnPress(corner.x-26,corner.y,MouseButton::Left);
    if (k->Transitioning()) return 30;
    k->OnRelease(MouseButton::Left);
    k->Tick(.3f);
    k->Tick(.1f);
    if (k->HoverIndex()==old || k->HoverAmount(old)!=0 || k->HoverAmount(k->HoverIndex())!=1) return 31;
    k->OnPress(corner.x,corner.y,MouseButton::Left);
    k->OnDrag(corner.x+24,corner.y+12);
    auto rotated=k->camera.Axes().forward;
    k->OnRelease(MouseButton::Left);
    if (k->Transitioning() || std::abs(rotated.y)<.01f) return 32;
    k->hover=false;
    k->ResetCamera();
    k->SelectDirection({1,0,0});
    k->Tick(.1f);
    k->SelectDirection({0,1,0});
    k->Tick(.2f);
    if (Animations() && (k->Transitioning() || k->camera.Axes().forward.x>-.999f)) return 33;
    k->SelectDirection({0,1,0});
    k->Tick(.3f);
    for (int i=1;i<=4;++i) {
        k->OnPress(corner.x,corner.y,MouseButton::Left);
        k->OnRelease(MouseButton::Left);
        k->Tick(.3f);
        auto basis=k->camera.Axes();
        if (std::abs(basis.right.x-std::cos(i*DirectX::XM_PIDIV2))>.001f ||
            std::abs(basis.up.x-std::sin(i*DirectX::XM_PIDIV2))>.001f) return 34;
        if (i==2 && !draw(840,96,(std::wstring(argv[2])+L".roll.png").c_str())) return 35;
    }
    k->OnPress(10,10,MouseButton::Left);
    k->OnRelease(MouseButton::Left);
    k->doubleClickReset=false;
    k->OnDoubleClick();
    if (k->Transitioning()) return 36;
    k->doubleClickReset=true;
    k->OnDoubleClick();
    if (!k->Transitioning()) return 37;
    k->Tick(.3f);
    if (k->camera.Axes().forward.z<.999f) return 38;
    for (auto face:ViewCube3D::faces) {
        k->AlignTo(face.n);
        k->Tick(.3f);
        for (int i=1;i<=4;++i) {
            k->SelectDirection(face.n);
            k->Tick(.3f);
            auto basis=k->camera.Axes();
            if (std::abs(k->Dot(face.right,basis.right)-std::cos(i*DirectX::XM_PIDIV2))>.001f ||
                std::abs(k->Dot(face.right,basis.up)-std::sin(i*DirectX::XM_PIDIV2))>.001f) return 39;
        }
    }
    for (int mode:{0,5}) {
        w.Select(mode);
        k->ResetCamera();
        for (int i=0;i<360;++i) {
            float a=i*DirectX::XM_2PI/360, b=(i+1)*DirectX::XM_2PI/360;
            k->DragScene({50*std::cos(a),50*std::sin(a)},{50*std::cos(b),50*std::sin(b)});
        }
        auto q=k->camera.Quaternion();
        float angle=2*std::acos(std::min(1.f,std::abs(DirectX::XMVectorGetW(q))))*180/DirectX::XM_PI;
        std::printf("circle mode %d residual %.3f degrees\n",mode,angle);
        if (mode==0 ? angle>.01f : angle<1) return 40;
    }
    std::puts("projection, hover, release, drag, rate limit, roll and reset checks passed");
    fonts.Release();
    return 0;
}
