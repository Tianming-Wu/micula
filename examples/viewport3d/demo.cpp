#include <micula/micula.h>
#include <micula/lang/zh_CN.h>
#include <micula/viewport3d.h>
#include <d3dcompiler.h>
#include <cstdio>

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
            wchar_t distance[32],targetText[96];
            swprintf_s(distance,L"%.2f",camera.distance);
            swprintf_s(targetText,L"(%.2f, %.2f, %.2f)",camera.target.x,camera.target.y,camera.target.z);
            label="viewport.info"_tr(std::wstring(distance),std::wstring(targetText)).Resolve(locale);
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
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, wchar_t *, int) {
    micula::App app;
    Demo window;
    app.Add(window);
    if (!window.Create(840, 720, true, nullptr)) return 1;
    return app.Run();
}
