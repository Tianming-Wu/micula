#pragma once
#include "window.h"
#include <wrl/client.h>
namespace micula {
struct RenderSurface3D {
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D11DeviceContext> commands;
    Ptr<ID3D11RenderTargetView> color;
    Ptr<ID3D11Texture2D> pixels, multisample;
    UINT samples = 1;
    Ptr<ID3D11DepthStencilView> depth;
    Ptr<ID2D1Bitmap1> bitmap;
    bool dirty = true;

    HRESULT Resize(ID3D11Device *dev, ID2D1DeviceContext *dc, UINT w, UINT h) {
        bitmap.Reset();
        color.Reset();
        depth.Reset();
        dirty = true;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = w;
        desc.Height = h;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        pixels.Reset();
        multisample.Reset();
        Ptr<ID3D11Texture2D> z;
        HRESULT hr = dev->CreateTexture2D(&desc, nullptr, &pixels);
        if (FAILED(hr)) return hr;
        // D2D reads a single-sample surface. Color and depth must agree on sample count.
        samples = 1;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET;
        for (UINT count : {4u, 2u}) {
            UINT c = 0, d = 0;
            if (FAILED(dev->CheckMultisampleQualityLevels(desc.Format, count, &c)) || !c ||
                FAILED(dev->CheckMultisampleQualityLevels(DXGI_FORMAT_D24_UNORM_S8_UINT, count, &d)) || !d)
                continue;
            desc.SampleDesc.Count = count;
            if (SUCCEEDED(dev->CreateTexture2D(&desc, nullptr, &multisample))) {
                samples = count;
                break;
            }
        }
        desc.SampleDesc.Count = samples;
        auto *target = multisample ? multisample.Get() : pixels.Get();
        if (FAILED(hr = dev->CreateRenderTargetView(target, nullptr, &color))) return hr;
        desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        if (FAILED(hr = dev->CreateTexture2D(&desc, nullptr, &z))) return hr;
        if (FAILED(hr = dev->CreateDepthStencilView(z.Get(), nullptr, &depth))) return hr;
        Ptr<IDXGISurface> surface;
        if (FAILED(hr = pixels.As(&surface))) return hr;
        auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        return dc->CreateBitmapFromDxgiSurface(surface.Get(), &props, &bitmap);
    }

    template<class Draw>
    HRESULT Prepare(ID2D1DeviceContext *dc, UINT w, UINT h, Draw Render) {
        auto *dev = Device().d3d;
        if (!dev) return E_FAIL;
        HRESULT hr;
        if (!commands && FAILED(hr = dev->CreateDeferredContext(0, &commands))) return hr;
        if (!bitmap || bitmap->GetPixelSize().width != w || bitmap->GetPixelSize().height != h) {
            if (FAILED(hr = Resize(dev, dc, w, h))) return hr;
        }
        if (!dirty) return S_OK;
        const float clear[4]{};
        commands->ClearRenderTargetView(color.Get(), clear);
        commands->ClearDepthStencilView(depth.Get(), D3D11_CLEAR_DEPTH, 1, 0);
        commands->OMSetRenderTargets(1, color.GetAddressOf(), depth.Get());
        D3D11_VIEWPORT vp{0, 0, float(w), float(h), 0, 1};
        commands->RSSetViewports(1, &vp);
        hr = Render(dev, commands.Get(), w, h);
        commands->OMSetRenderTargets(0, nullptr, nullptr);
        if (multisample)
            commands->ResolveSubresource(pixels.Get(), 0, multisample.Get(), 0, DXGI_FORMAT_B8G8R8A8_UNORM);
        Ptr<ID3D11CommandList> list;
        HRESULT finish = commands->FinishCommandList(FALSE, &list);
        if (FAILED(finish)) { commands.Reset(); return finish; }
        if (FAILED(hr)) return hr;
        Ptr<ID3D11DeviceContext> immediate;
        dev->GetImmediateContext(&immediate);
        immediate->ExecuteCommandList(list.Get(), TRUE);
        dirty = false;
        return S_OK;
    }
};
} // namespace micula
