#pragma once
#include "navigation3d.h"
#include "render_surface3d.h"
#include <d3dcompiler.h>
#pragma comment(lib, "d3dcompiler.lib")

namespace micula {
namespace strings {
inline constexpr TranslationMessage CubeFaces[] = {
    {TranslationKey("micula.viewport.left"),0,L"Left"},
    {TranslationKey("micula.viewport.right"),0,L"Right"},
    {TranslationKey("micula.viewport.bottom"),0,L"Bottom"},
    {TranslationKey("micula.viewport.top"),0,L"Top"},
    {TranslationKey("micula.viewport.front"),0,L"Front"},
    {TranslationKey("micula.viewport.back"),0,L"Back"}
};
inline constexpr TranslationMessage CameraPosition{TranslationKey("micula.viewport.camera"),0,L"Camera"};
}

// Align the ink bounds, including asymmetric side bearings and the baseline.
inline void CenterGlyph(ID2D1DeviceContext *dc,const Fonts &fonts,IDWriteTextFormat *format,
                        ID2D1Brush *brush,const std::wstring &text,PointF center,float maxWidth) {
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    if (FAILED(fonts.dw->CreateTextLayout(text.c_str(),UINT(text.size()),format,1024,64,&layout))) return;
    DWRITE_OVERHANG_METRICS m{};
    if (FAILED(layout->GetOverhangMetrics(&m))) return;
    float width=1024+m.right+m.left;
    float s=width>maxWidth ? maxWidth/width : 1.f;
    D2D1::Matrix3x2F saved;
    dc->GetTransform(&saved);
    dc->SetTransform(D2D1::Matrix3x2F::Scale(s,s)*D2D1::Matrix3x2F::Translation(center.x,center.y)*saved);
    dc->DrawTextLayout({(m.left-1024-m.right)/2,(m.top-64-m.bottom)/2},layout.Get(),brush,
                       D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
    dc->SetTransform(saved);
}

struct ViewCube3D {
    using V=Camera3D::Vector;
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    struct Face { V n,right,down; };
    static constexpr Face faces[]={
        {{-1,0,0},{0,0,-1},{0,-1,0}}, {{1,0,0},{0,0,1},{0,-1,0}},
        {{0,-1,0},{1,0,0},{0,0,1}}, {{0,1,0},{1,0,0},{0,0,-1}},
        {{0,0,-1},{1,0,0},{0,-1,0}}, {{0,0,1},{-1,0,0},{0,-1,0}}
    };
    static constexpr float half=64, unit=30;
    static float Perspective(const Camera3D &camera) {
        return camera.projection==Projection3D::Perspective ? 1.f/6 : 0.f;
    }
    static float Dot(V a,V b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
    static float Band(float t) { return t<-.61f ? -1.f : t>.61f ? 1.f : 0.f; }
    static V Hit(const Camera3D &cam,PointF delta) {
        auto [r,u,f]=cam.Axes();
        float p=Perspective(cam), x=delta.x/unit, y=-delta.y/unit;
        // A ray parametrized by view-space z through this independent viewport.
        V a{r.x*x+u.x*y,r.y*x+u.y*y,r.z*x+u.z*y};
        V b{f.x+p*a.x,f.y+p*a.y,f.z+p*a.z};
        for (auto &face:faces) {
            if (Dot(face.n,f)>=-p || Dot(face.n,b)>=0) continue;
            float z=(1-Dot(face.n,a))/Dot(face.n,b);
            V q{a.x+z*b.x,a.y+z*b.y,a.z+z*b.z};
            if (std::max({std::abs(q.x),std::abs(q.y),std::abs(q.z)})<=1.00001f)
                return {Band(q.x),Band(q.y),Band(q.z)};
        }
        return {};
    }

    HRESULT Paint(const Painter &p,PointF center,const Camera3D &cam,const float (&weights)[28],const detail::LanguageRef &lang) {
        auto *dev=Device().d3d;
        HRESULT hr;
        if (!constants && FAILED(hr=Init(dev))) return hr;
        if (!atlas || language!=lang) {
            if (FAILED(hr=MakeAtlas(dev,*p.font,lang))) return hr;
            language=lang;
            surface.dirty=true;
        }
        auto [r,u,f]=cam.Axes();
        float values[]={r.x,r.y,r.z,Perspective(cam),u.x,u.y,u.z,unit/half,
                        f.x,f.y,f.z,0};
        if (std::memcmp(values,previous,sizeof(values)) || std::memcmp(weights,lastWeights,sizeof(weights))) surface.dirty=true;
        float dx,dy;
        p.rt->GetDpi(&dx,&dy);
        UINT side=UINT(std::ceil(2*half*dx/96));
        hr=surface.Prepare(p.rt,side,side,[&](auto *,ID3D11DeviceContext *ctx,UINT,UINT) {
            ctx->VSSetShader(vs.Get(),nullptr,0);
            ctx->PSSetShader(ps.Get(),nullptr,0);
            ctx->PSSetShaderResources(0,1,atlas.GetAddressOf());
            ctx->PSSetSamplers(0,1,sampler.GetAddressOf());
            ctx->VSSetConstantBuffers(0,1,constants.GetAddressOf());
            ctx->PSSetConstantBuffers(0,1,constants.GetAddressOf());
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            ctx->RSSetState(raster.Get());
            for (int i=0;i<6;++i) {
                auto [n,a,b]=faces[i];
                if (Dot(n,f)>=-Perspective(cam)) continue;
                float data[52]{};
                std::memcpy(data,values,sizeof(values));
                float face[]={n.x,n.y,n.z,float(i),a.x,a.y,a.z,0,b.x,b.y,b.z,0};
                std::memcpy(data+12,face,sizeof(face));
                std::memcpy(data+24,weights,sizeof(weights));
                ctx->UpdateSubresource(constants.Get(),0,nullptr,data,0,0);
                ctx->Draw(6,0);
            }
            return S_OK;
        });
        if (FAILED(hr)) return hr;
        std::memcpy(previous,values,sizeof(values));
        std::memcpy(lastWeights,weights,sizeof(weights));
        RectF dest{center.x-half,center.y-half,center.x+half,center.y+half};
        p.rt->DrawBitmap(surface.bitmap.Get(),&dest,1,D2D1_INTERPOLATION_MODE_LINEAR);
        return S_OK;
    }
private:
    RenderSurface3D surface;
    float previous[12]{},lastWeights[28]{};
    detail::LanguageRef language;
    Ptr<ID3D11ShaderResourceView> atlas;
    Ptr<ID3D11VertexShader> vs;
    Ptr<ID3D11PixelShader> ps;
    Ptr<ID3D11Buffer> constants;
    Ptr<ID3D11SamplerState> sampler;
    Ptr<ID3D11RasterizerState> raster;

    HRESULT MakeAtlas(ID3D11Device *dev,const Fonts &fonts,const detail::LanguageRef &lang) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=768; desc.Height=128;
        desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        Ptr<ID3D11Texture2D> tex;
        HRESULT hr=dev->CreateTexture2D(&desc,nullptr,&tex);
        if (FAILED(hr)) return hr;
        Ptr<IDXGISurface> dx;
        if (FAILED(hr=tex.As(&dx))) return hr;
        Ptr<ID2D1DeviceContext> dc;
        if (FAILED(hr=Device().d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,&dc))) return hr;
        auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
            D2D1::PixelFormat(desc.Format,D2D1_ALPHA_MODE_PREMULTIPLIED));
        Ptr<ID2D1Bitmap1> bitmap;
        if (FAILED(hr=dc->CreateBitmapFromDxgiSurface(dx.Get(),&props,&bitmap))) return hr;
        Ptr<ID2D1SolidColorBrush> brush;
        if (FAILED(hr=dc->CreateSolidColorBrush(Rgb(0xffffff),&brush))) return hr;
        dc->SetTarget(bitmap.Get());
        dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        dc->BeginDraw();
        dc->Clear(D2D1::ColorF(0,0,0,0));
        dc->SetTransform(D2D1::Matrix3x2F::Scale(2.75f,2.75f));
        for (int i=0;i<6;++i) {
            auto text=Text(strings::CubeFaces[i]).Resolve(lang ? *lang : Language{});
            CenterGlyph(dc.Get(),fonts,fonts.bodyStrong,brush.Get(),text,{(64+128*i)/2.75f,64/2.75f},37);
        }
        if (FAILED(hr=dc->EndDraw())) return hr;
        dc->SetTarget(nullptr);
        return dev->CreateShaderResourceView(tex.Get(),nullptr,atlas.ReleaseAndGetAddressOf());
    }
    HRESULT Init(ID3D11Device *dev) {
        static constexpr char code[]=R"(
cbuffer Cube {
    float3 R; float perspectiveK; float3 U; float size;
    float3 F; float pad;
    float3 N; float face; float3 A; float spare; float3 B; float reservedB; float4 weights[7];
};
Texture2D labels;
SamplerState linearSampler;
struct Vertex { float4 pos:SV_Position; float2 uv:TEXCOORD; };
Vertex vs(uint i:SV_VertexID) {
    float2 q=float2(i==1 || i==2 || i==4 ? 1:-1,i==2 || i>=4 ? 1:-1);
    float3 v=N+q.x*A+q.y*B;
    float z=dot(F,v);
    Vertex o;
    o.pos=float4(dot(R,v)*size,dot(U,v)*size,.35+.14*z,1+perspectiveK*z);
    o.uv=q;
    return o;
}
float4 ps(Vertex v):SV_Target {
    float2 q=v.uv;
    float3 worldPos=N+A*q.x+B*q.y;
    float3 region=sign(worldPos)*step(.61,abs(worldPos));
    float3 col=lerp(float3(.22,.34,.5),float3(.57,.69,.83),.5+.37*N.y-.2*abs(N.x)-.15*N.z);
    int index=13+int(dot(region,float3(1,3,9)));
    col=lerp(col,float3(.02,.63,.89),weights[index/4][index%4]);
    float2 border=(1-abs(q))/max(fwidth(q),.0001);
    col=lerp(float3(.86,.93,1),col,saturate(min(border.x,border.y)));
    float2 uv=(q*.5+.5)*.99+.005;
    uv.x=(face+uv.x)/6;
    return float4(lerp(col,float3(1,1,1),labels.Sample(linearSampler,uv).a),1);
}
)";
        Ptr<ID3DBlob> v,p;
        HRESULT hr=D3DCompile(code,sizeof(code)-1,nullptr,nullptr,nullptr,"vs","vs_4_0",0,0,&v,nullptr);
        if (FAILED(hr)) return hr;
        if (FAILED(hr=D3DCompile(code,sizeof(code)-1,nullptr,nullptr,nullptr,"ps","ps_4_0",0,0,&p,nullptr))) return hr;
        if (FAILED(hr=dev->CreateVertexShader(v->GetBufferPointer(),v->GetBufferSize(),nullptr,&vs))) return hr;
        if (FAILED(hr=dev->CreatePixelShader(p->GetBufferPointer(),p->GetBufferSize(),nullptr,&ps))) return hr;
        D3D11_SAMPLER_DESC sd{};
        sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.MaxLOD=D3D11_FLOAT32_MAX;
        sd.ComparisonFunc=D3D11_COMPARISON_NEVER;
        if (FAILED(hr=dev->CreateSamplerState(&sd,&sampler))) return hr;
        D3D11_RASTERIZER_DESC rs{};
        rs.CullMode=D3D11_CULL_NONE;
        rs.FillMode=D3D11_FILL_SOLID;
        rs.DepthClipEnable=rs.MultisampleEnable=TRUE;
        if (FAILED(hr=dev->CreateRasterizerState(&rs,&raster))) return hr;
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth=208;
        bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        return dev->CreateBuffer(&bd,nullptr,&constants);
    }
};
} // namespace micula
