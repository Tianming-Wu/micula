#pragma once
#include <micula/micula.h>
#include <wrl/client.h>

namespace micula::testing {
using Microsoft::WRL::ComPtr;
template<class Test>
HRESULT DrawOffscreen(Window &w, Fonts &fonts, const wchar_t *path, float width, float height, float dpi, Test bench) {
    const Graphics &g = Device();
    if (!g.d2dDevice) return E_FAIL;
    ComPtr<ID2D1DeviceContext> dc;
    HRESULT hr = g.d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc);
    if (FAILED(hr)) return hr;
    const UINT pw = (UINT)std::ceil(width * dpi / 96), ph = (UINT)std::ceil(height * dpi / 96);
    const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi, dpi);
    ComPtr<ID2D1Bitmap1> target, cpu;
    if (FAILED(hr = dc->CreateBitmap(D2D1::SizeU(pw, ph), nullptr, 0, props, &target))) return hr;
    dc->SetDpi(dpi, dpi);
    dc->SetTarget(target.Get());
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(hr = dc->CreateSolidColorBrush(Rgb(0), &brush))) return hr;
    Palette palette = MakePalette(DarkTheme());
    Painter painter;
    painter.rt = dc.Get(); painter.br = brush.Get(); painter.font = &fonts; painter.pal = &palette;
    if (!path) return bench(dc,target,props,painter,palette,pw,ph);
    dc->BeginDraw();
    dc->Clear(palette.windowBg);
    PaintTree(painter, w.content.get(), 0, 0);
    if (FAILED(hr = dc->EndDraw())) return hr;
    dc->SetTarget(nullptr);
    auto read = props;
    read.bitmapOptions = D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    if (FAILED(hr = dc->CreateBitmap(D2D1::SizeU(pw, ph), nullptr, 0, read, &cpu))) return hr;
    if (FAILED(hr = cpu->CopyFromBitmap(nullptr, target.Get(), nullptr))) return hr;
    D2D1_MAPPED_RECT mapped = {};
    if (FAILED(hr = cpu->Map(D2D1_MAP_OPTIONS_READ, &mapped))) return hr;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
    if (SUCCEEDED(hr)) hr = wic->CreateStream(&stream);
    if (SUCCEEDED(hr)) hr = stream->InitializeFromFilename(path, GENERIC_WRITE);
    if (SUCCEEDED(hr)) hr = wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
    if (SUCCEEDED(hr)) hr = encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
    if (SUCCEEDED(hr)) hr = encoder->CreateNewFrame(&frame, nullptr);
    if (SUCCEEDED(hr)) hr = frame->Initialize(nullptr);
    if (SUCCEEDED(hr)) hr = frame->SetSize(pw, ph);
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    if (SUCCEEDED(hr)) hr = frame->SetPixelFormat(&format);
    if (SUCCEEDED(hr) && format != GUID_WICPixelFormat32bppBGRA) hr = E_FAIL;
    if (SUCCEEDED(hr)) hr = frame->WritePixels(ph, mapped.pitch, mapped.pitch * ph, mapped.bits);
    if (SUCCEEDED(hr)) hr = frame->Commit();
    if (SUCCEEDED(hr)) hr = encoder->Commit();
    cpu->Unmap();
    return hr;
}

} // namespace micula::testing
