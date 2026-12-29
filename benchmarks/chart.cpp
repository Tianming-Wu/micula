#include <chrono>
#include <micula/chart.h>
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace micula;

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)


int main() {
    using Microsoft::WRL::ComPtr;
    ComPtr<ID2D1DeviceContext> dc;
    CHECK(Device().d2dDevice);
    CHECK(SUCCEEDED(Device().d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc)));
    ComPtr<ID2D1SolidColorBrush> brush;
    CHECK(SUCCEEDED(dc->CreateSolidColorBrush(Rgb(0), &brush)));
    const auto palette = MakePalette(false);
    Painter painter{dc.Get(), brush.Get(), &CurrentFonts(), &palette};
    const auto size = D2D1::SizeU(960, 320);
    auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ComPtr<ID2D1Bitmap1> target, read;
    CHECK(SUCCEEDED(dc->CreateBitmap(size, nullptr, 0, props, &target)));
    props.bitmapOptions = D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    CHECK(SUCCEEDED(dc->CreateBitmap(size, nullptr, 0, props, &read)));

    Chart chart;
    chart.rect = Rect(0, 0, 960, 320);
    chart.xAxis.range = {0, 99999};
    chart.yAxis.range = {-2, 2};
    auto &s = chart.AddLine();
    s.thickness = 1;
    for (int i = 0; i < 100000; ++i) s.Push(i, std::sin(.003*i) + .1*std::cos(.95*i));
    D2D1_MAPPED_RECT map{};
    auto render = [&] {
        dc->SetTarget(target.Get());
        dc->BeginDraw();
        dc->Clear(Rgb(0, 0));
        chart.Paint(painter);
        CHECK(SUCCEEDED(dc->EndDraw()));
        dc->SetTarget(nullptr);
        CHECK(SUCCEEDED(read->CopyFromBitmap(nullptr, target.Get(), nullptr)));
        CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &map)));
    };

    using Clock = std::chrono::steady_clock;
    auto run = [&](const char *name, bool reduce, bool cache, int batch, int frames) {
        s.downsample = reduce;
        s.cacheGeometry = cache;
        s.SetCapacity(100000);
        std::vector<double> ms;
        const auto builds = s.GeometryBuilds();
        for (int i = -5; i < frames; ++i) {
            const auto start = Clock::now();
            for (int j = 0; j < batch; ++j) {
                const double x = s.Data().back().x + 1;
                CHECK(s.Push(x, std::sin(.003*x) + .1*std::cos(.95*x)));
            }
            if (batch) CHECK(chart.ScrollTo(s.Data().back().x));
            render();
            read->Unmap();
            if (i >= 0) ms.push_back(std::chrono::duration<double, std::milli>(Clock::now()-start).count());
        }
        std::sort(ms.begin(), ms.end());
        std::printf("%s frames=%d batch=%d p50=%.3fms p95=%.3fms builds(+5 warmup)=%zu\n",
                    name, frames, batch, ms[frames/2], ms[(frames*95-1)/100], s.GeometryBuilds()-builds);
    };
    run("full", false, false, 0, 40);
    run("full-cached", false, true, 0, 40);
    run("reduced", true, false, 0, 120);
    run("reduced-cached", true, true, 0, 120);
    run("stream", true, true, 1000, 120);
}
