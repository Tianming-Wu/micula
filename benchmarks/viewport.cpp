#include "../tests/support/viewport.h"
#include <chrono>

HRESULT Render(Fixture &w, Fonts &fonts, const wchar_t *path, float width, float height, float dpi) {
    auto test = [&](auto &dc, auto &target, const auto &props, auto &painter, auto &palette, UINT pw, UINT ph) -> HRESULT {
        HRESULT hr;
        ComPtr<ID2D1Bitmap1> cpu;
        // A readback only at batch boundaries drains all queued rendering.
        auto read = props;
        read.bitmapOptions = D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
        if (FAILED(hr = dc->CreateBitmap(D2D1::SizeU(1,1),nullptr,0,read,&cpu))) return hr;
        auto batch = [&](int n) -> HRESULT {
            for (int i=0;i<n;++i) {
                w.scene->DragScene({},{1,0});
                dc->BeginDraw();
                dc->Clear(palette.windowBg);
                PaintTree(painter,w.content.get(),0,0);
                if (FAILED(hr=dc->EndDraw())) return hr;
                if (FAILED(w.scene->Status())) return w.scene->Status();
            }
            D2D1_RECT_U area{pw/2,ph/2,pw/2+1,ph/2+1};
            if (FAILED(hr=cpu->CopyFromBitmap(nullptr,target.Get(),&area))) return hr;
            D2D1_MAPPED_RECT bits{};
            if (FAILED(hr=cpu->Map(D2D1_MAP_OPTIONS_READ,&bits))) return hr;
            return cpu->Unmap();
        };
        if (FAILED(hr=batch(40))) return hr;
        for (int pass=0;pass<3;++pass) {
            int first=w.scene->frames;
            using Clock=std::chrono::steady_clock;
            auto begin=Clock::now();
            if (FAILED(hr=batch(600))) return hr;
            double sec=std::chrono::duration<double>(Clock::now()-begin).count();
            if (w.scene->frames-first != 600) return E_FAIL;
            std::printf("offscreen %ux%u MSAA %u: %.1f/s %.3f ms/frame\n",
                pw,ph,w.scene->Samples(),600/sec,1000*sec/600);
        }
        return S_OK;
    };
    return testing::DrawOffscreen(w,fonts,path,width,height,dpi,test);
}
int wmain(int argc, wchar_t **argv) {
    if (argc == 2 && !wcscmp(argv[1],L"--bench")) {
        Fixture w;
        if (!w.Create(840,720,true,nullptr)) return 8;
        auto *k = w.scene;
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
    if (argc != 2 || wcscmp(argv[1],L"--offscreen")) return 2;
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    ComPtr<IDWriteFactory> dw;
    Fonts fonts;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown **>(dw.GetAddressOf()))) || !fonts.Create(dw.Get())) return 3;
    Fixture w;
    auto *k = w.scene;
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
    w.Select(1);
    w.scene->guides.axes = true;
    w.scene->guides.plane = true;
    return draw(840,144,nullptr) ? 0 : 19;
}
