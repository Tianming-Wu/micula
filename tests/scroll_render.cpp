#include <micula/micula.h>
#include <cstdio>
#include <cstdlib>

using namespace micula;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr); std::exit(1); } } while (0)

struct Probe : Label {
    using Label::Label;
    mutable int measures = 0;
    int changes = 0;
    micula::Want Measure(const Room &room) const override {
        ++measures;
        return Label::Measure(room);
    }
    void OnGeometryChanged() override { ++changes; }
};

struct Host : Window {
    const wchar_t *ClassName() const override { return L"Micula.ScrollRenderTest"; }
    const wchar_t *Title() const override { return L"Scroll"; }
    bool animatePage = false;
    bool AnimationWanted() const override { return animatePage; }
    HRESULT error = S_OK;
    void OnRenderFailure(const char *, HRESULT result) override { error = result; }
    RectF last{};
    std::function<void(const Painter &)> inspect;
    void PaintFurniture(const Painter &p) override {
        last = p.clipBounds;
        if (inspect) inspect(p);
    }
    bool Partial() const { return last.left != D2D1::InfiniteRect().left; }
};

static void Scroll(Host &window) {
    auto *header = window.Add(new Probe(L"Search"));
    auto *view = window.Add(new ScrollView);
    auto *row = view->Add(new Probe(L"First"));
    for (int i = 0; i < 1000; ++i)
        view->Add(new Label(L"Item " + std::to_wstring(i)));
    auto *image = view->Add(new ImageView(L"", 48, 48));
    auto pixels = std::make_shared<ImagePixels>();
    pixels->width = pixels->height = 1;
    pixels->bytes = {0, 0, 255, 255};
    image->SetPixels(pixels);
    window.ArrangeTree();
    CHECK(header->measures == 1 && row->measures == 2);
    auto original = row->rect;
    const auto moves = row->changes;
    window.Paint();
    CHECK(window.images.empty());
    view->ScrollTo(50, false);
    CHECK(!window.layoutDirty && window.scrollPending && view->content->drawn.top == -50);
    CHECK(view->bar->drawn == 50 && SameRect(row->rect, original));
    view->ScrollTo(180, true);
    CHECK(view->content->drawn.top == -50 && view->content->rect.top == -180);
    view->Tick(.016f);
    CHECK(view->bar->drawn > 50 && view->bar->drawn < 180);
    CHECK(view->bar->drawn == -view->content->drawn.top);
    view->PanMove(0, -20);
    CHECK(view->content->drawn.top == -200);
    view->PanRelease(0, -900);
    view->Tick(.016f);
    CHECK(view->scroll > 200 && !window.layoutDirty);
    CHECK(header->measures == 1 && row->measures == 2 && moves == row->changes);
    view->flingFor = 0;
    view->ScrollTo(view->ScrollMax(), false);
    window.Paint();
    CHECK(window.images.size() == 1);
    row->SetText(L"Changed");
    CHECK(window.layoutDirty);
    window.ArrangeTree();
    CHECK(header->measures == 2 && row->measures == 4);
    view->ScrollTo(0, false);
    view->PanMove(0, 120);
    CHECK(view->scroll < 0 && view->scroll >= -kPanOver);
    view->PanRelease(0, 0);
    for (int i = 0; i < 120; ++i) view->Tick(.016f);
    CHECK(view->scroll == 0 && !window.layoutDirty);
    window.content->Remove(view);
    window.content->Remove(header);
}

static void SegmentedGlide(Host &window) {
    using namespace micula::literals;
    static constexpr TranslationEntry zh[] = {{"theme", L"\u8ddf\u968f\u7cfb\u7edf\0\u6d45\u8272\0\u6df1\u8272"}};
    static constexpr TranslationEntry en[] = {{"theme", L"Follow system\0Light\0Dark"}};
    static constexpr TranslationEntry wide[] = {{"theme", L"MMMMMMMMMM\0MMMMMMMMMM\0MMMMMMMMMM"}};
    Card card(L"Theme");
    card.rect = Rect(0, 0, 500, 80);
    auto *seg = card.Set(new Segmented(TextOptions("theme"_tr, 3), 0, nullptr));
    card.SetLanguage({zh});
    ArrangeSubtree(&card, window.fonts);
    const float right = seg->rect.right;
    const float initial = Width(seg->rect);

    // Paint the control through the normal glide transform. The pixels on either
    // side of the trailing edge must stay put even as the first cell widens.
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> read;
    auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    CHECK(SUCCEEDED(window.dc->CreateBitmap(window.target->GetPixelSize(), nullptr, 0, &props, &read)));
    window.inspect = [&](Painter p) {
        auto palette = *p.pal;
        palette.controlBg = palette.accent = palette.controlBgHover = Rgb(0x00ff00);
        palette.textPrimary = palette.accentText = palette.textDisabled = Rgb(0xff0000);
        p.pal = &palette;
        p.rt->Clear(Rgb(0));
        PaintTree(p, seg, 0, 0);
        CHECK(SUCCEEDED(p.rt->Flush()));
        CHECK(SUCCEEDED(read->CopyFromBitmap(nullptr, window.target, nullptr)));
        D2D1_MAPPED_RECT data{};
        CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &data)));
        auto *row = data.bits + UINT(40 * window.scale()) * data.pitch;
        CHECK(row[4 * UINT((right + 5) * window.scale()) + 1] == 0);
        CHECK(row[4 * UINT((right - 3) * window.scale()) + 1] == 255);
        // The two inner seams must stay free of red glyph pixels, even for
        // adjacent labels that are temporarily wider than their cells.
        for (int i : {1, 2}) {
            const float seam = seg->drawn.left + i * seg->CellW();
            for (UINT y = UINT(32 * window.scale()); y < UINT(48 * window.scale()); ++y)
                for (UINT x = UINT((seam - 3) * window.scale()); x < UINT((seam + 3) * window.scale()); ++x)
                    CHECK(data.bits[y * data.pitch + x * 4 + 2] == 0);
        }
        read->Unmap();
    };
    auto switchTo = [&](TranslationCatalog catalog, int frames) {
        card.SetLanguage({catalog});
        ArrangeSubtree(&card, window.fonts);
        CHECK(Width(seg->drawn) != Width(seg->rect));
        for (int i = 0; i < frames; ++i) {
            if (i == 0 || i == 3) { window.Invalidate(); window.Paint(); }
            const auto box = seg->VisualBounds();
            CHECK(std::fabs(box.right - right) < .01f);
            CHECK(seg->IndexAtX(right - 1) == 2 && seg->IndexAtX(box.left + 1) == 0);
            CHECK(seg->ClampedIndexX(box.left + Width(box) * .5f) == 1);
            CHECK(seg->Covers(seg->rect.left + Width(box) - 1, 40));
            CHECK(!seg->Covers(seg->rect.left + Width(box) + 1, 40));
            Widget::Item item{};
            CHECK(seg->AccessibleItem(2, item) && std::fabs(item.box.right - right) < .01f);
            card.Tick(.016f);
        }
    };
    switchTo(en, 40);
    switchTo(zh, 40);
    switchTo(wide, 4);
    switchTo(zh, 40);
    seg->enabled = false;
    switchTo(wide, 4);
    switchTo(zh, 40);
    CHECK(Width(seg->drawn) == initial);
    window.inspect = {};
}

static void TextMetrics(Host &window) {
    Room room{};
    room.fonts = &window.fonts;
    room.spec = &PlatformSpec();
    Label label(L"x");
    const auto narrow = label.Measure(room);
    label.SetText(L"A much longer piece of text repeated over several lines.");
    CHECK(label.Measure(room).w.size > narrow.w.size);
    label.wrap = true;
    room.width = 60;
    auto tall = label.Measure(room);
    room.width = 500;
    CHECK(tall.h.size > label.Measure(room).h.size);
    label.wrap = false;
    label.role = TextRole::Subtitle;
    CHECK(label.Measure(room).w.size == window.fonts.Measure(window.fonts.subtitle, label.GetText()));
    label.SetText(L"spring");
    const auto subtitle = label.Measure(room);
    const auto line = window.fonts.WrappedHeight(window.fonts.subtitle, L"spring", room.width);
    CHECK(subtitle.h.size >= line);
    room.width = 12;
    CHECK(label.Measure(room).h.size == subtitle.h.size);
    label.role = TextRole::Body;
    CHECK(label.Measure(room).h.size == room.spec->labelH);
}

static void Cache(Host &window) {
    window.ReleaseImages();
    std::vector<std::shared_ptr<ImagePixels>> icons;
    for (int i = 0; i < 140; ++i) {
        auto px = std::make_shared<ImagePixels>();
        px->width = px->height = 1;
        px->bytes = {BYTE(i), 0, 0, 255};
        icons.push_back(px);
    }
    for (int pass = 0; pass < 3; ++pass) {
        window.imageFrameStart = window.imageCacheClock;
        int hits = 0;
        for (const auto &px : icons) {
            hits += int(window.images.count({{}, 0, 0, px}));
            CHECK(window.Image(px));
        }
        CHECK(window.images.size() == 128 && hits == (pass ? 127 : 0));
    }
    window.imageFrameStart = UINT64_MAX;
    window.ReleaseImages();
}

// Compare the public primitives with the original Direct2D calls on the same device.
// Fractional centres, noncircular thumbs and full rings exercise distinct rasterization paths.
static void EllipseParity() {
    using Microsoft::WRL::ComPtr;
    ComPtr<ID2D1DeviceContext> dc;
    CHECK(SUCCEEDED(Device().d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc)));
    ComPtr<ID2D1SolidColorBrush> brush;
    CHECK(SUCCEEDED(dc->CreateSolidColorBrush(Rgb(0), &brush)));
    Painter painter{dc.Get(), brush.Get()};
    ComPtr<ID2D1StrokeStyle> round;
    ComPtr<ID2D1Factory> factory;
    dc->GetFactory(&factory);
    const auto caps = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
        D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
    CHECK(SUCCEEDED(factory->CreateStrokeStyle(caps, nullptr, 0, &round)));
    const auto size = D2D1::SizeU(256, 112);
    auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ComPtr<ID2D1Bitmap1> target, read;
    CHECK(SUCCEEDED(dc->CreateBitmap(size, nullptr, 0, props, &target)));
    props.bitmapOptions = D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    CHECK(SUCCEEDED(dc->CreateBitmap(size, nullptr, 0, props, &read)));
    auto draw = [&](bool native, float dpi) {
        dc->SetTarget(target.Get());
        dc->SetDpi(dpi, dpi);
        dc->BeginDraw();
        dc->Clear(Rgba(0, 0, 0, 0));
        const auto color = Rgb(0x0078d4, .85f);
        if (native) {
            dc->FillEllipse(D2D1::Ellipse(Point(16.5f, 23), 9, 6), painter.Brush(color));
            dc->DrawEllipse(D2D1::Ellipse(Point(48, 23.5f), 9.5f, 9.5f), painter.Brush(color), 1);
            dc->DrawEllipse(D2D1::Ellipse(Point(90, 26), 20, 20), painter.Brush(color), 4, round.Get());
        } else {
            painter.FillEllipse(16.5f, 23, 9, 6, color);
            painter.StrokeEllipse(48, 23.5f, 9.5f, 9.5f, color);
            painter.Arc(90, 26, 20, 17, 360, color, 4);
        }
        CHECK(SUCCEEDED(dc->EndDraw()));
        dc->SetTarget(nullptr);
        CHECK(SUCCEEDED(read->CopyFromBitmap(nullptr, target.Get(), nullptr)));
        D2D1_MAPPED_RECT map{};
        CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &map)));
        std::vector<BYTE> pixels;
        for (UINT y = 0; y < size.height; ++y) {
            auto *row = map.bits + y * map.pitch;
            pixels.insert(pixels.end(), row, row + size.width * 4);
        }
        read->Unmap();
        return pixels;
    };
    for (float dpi : {96.f, 120.f, 144.f, 192.f}) {
        const auto expected = draw(true, dpi);
        CHECK(std::any_of(expected.begin(), expected.end(), [](BYTE b) { return b != 0; }));
        CHECK(draw(false, dpi) == expected);
    }
}

static void CheckTransparentFrames(Host &window, ProgressRing &ring) {
    using Microsoft::WRL::ComPtr;
    const auto oldMica = window.micaActive;
    window.micaActive = true;
    CHECK(window.Backdrop().a == 0);
    const auto box = window.DrawnBox(&ring);
    const float x = (box.left + box.right) / 2;
    const float y = (box.top + box.bottom) / 2;
    const float scale = window.scale();
    ComPtr<ID2D1Bitmap1> read;
    auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    CHECK(SUCCEEDED(window.dc->CreateBitmap(window.target->GetPixelSize(), nullptr, 0, &props, &read)));

    // The ring's centre stays empty. A fixed patch and a moving patch exercise both
    // alpha accumulation and erasure across the two alternating back buffers.
    int frame = 0;
    window.inspect = [&](const Painter &p) {
        const auto red = D2D1::ColorF(1.f, 0.f, 0.f, .5f);
        p.Fill(Rect(x - 2, y - 2, 4, 4), red);
        if (frame % 3 == 0) p.Fill(Rect(x + 4, y - 2, 4, 4), red);
        p.Fill(Rect(x + 28, y - 2, 4, 4), window.Partial() ? D2D1::ColorF(0.f, 1.f, 0.f, 1.f) : red);
        CHECK(SUCCEEDED(p.rt->Flush()));
        CHECK(SUCCEEDED(read->CopyFromBitmap(nullptr, window.target, nullptr)));
        D2D1_MAPPED_RECT data{};
        CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &data)));
        auto sample = [&](float dx, int alpha) {
            auto *pixel = data.bits + UINT(y * scale) * data.pitch + UINT((x + dx) * scale) * 4;
            CHECK(pixel[0] == 0 && pixel[1] == 0 && pixel[2] == alpha && pixel[3] == alpha);
        };
        sample(0, 128);
        sample(6, frame % 3 == 0 ? 128 : 0);
        sample(-6, 0);
        sample(30, 128);
        read->Unmap();
    };
    for (; frame < 62; ++frame) {
        if (frame < 2) window.Invalidate();
        window.Paint();
        CHECK(window.Partial() == (frame >= 2) && SUCCEEDED(window.error));
    }
    window.inspect = {};
    window.micaActive = oldMica;
    window.Invalidate();
}

static void Continuous(Host &window) {
    auto *bar = window.Add(new ProgressBar);
    auto *ring = window.Add(new ProgressRing);
    bar->indeterminate = ring->indeterminate = true;
    window.ArrangeTree();
    PlaceSubtree(window.content.get());
    window.animOn = true;
    window.Paint();
    CHECK(!window.Partial());
    window.Paint();
    CHECK(window.Partial() && SUCCEEDED(window.error));
    CHECK(window.last.top <= window.DrawnBox(bar).top + 1.5f && window.last.bottom >= window.DrawnBox(ring).bottom);
    window.Invalidate();
    window.Paint();
    CHECK(!window.Partial());
    window.animatePage = true;
    window.Paint();
    CHECK(!window.Partial());
    window.animatePage = false;
    bar->indeterminate = false;
    window.Paint();
    window.Paint();
    CHECK(window.Partial() && Width(window.last) < 50);
    CheckTransparentFrames(window, *ring);
    ring->indeterminate = false;
    window.Paint();
    CHECK(!window.Partial() && SUCCEEDED(window.error));
}

static void CaptionSmoke(Host &window) {
    using Microsoft::WRL::ComPtr;
    ComPtr<ID2D1Bitmap1> read;
    auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    CHECK(SUCCEEDED(window.dc->CreateBitmap(window.target->GetPixelSize(),nullptr,0,&props,&read)));
    window.micaActive = true;
    auto *layer = window.Add(new Layer);
    layer->smoke = true;
    layer->smokeAlpha = 0.4f;
    layer->arrive.Set(0.5f);
    int expected = 51;
    window.inspect = [&](const Painter &p) {
        window.Window::PaintFurniture(p);
        CHECK(SUCCEEDED(p.rt->Flush()));
        CHECK(SUCCEEDED(read->CopyFromBitmap(nullptr,window.target,nullptr)));
        D2D1_MAPPED_RECT data{};
        CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ,&data)));
        for (int y : {12,40,80}) {
            auto *pixel = data.bits + UINT(y*window.scale())*data.pitch + UINT(300*window.scale())*4;
            CHECK(std::abs(int(pixel[3])-expected) <= 1);
        }
        read->Unmap();
    };
    auto frame = [&] {
        window.ArrangeTree();
        PlaceSubtree(window.content.get());
        window.Invalidate();
        window.Paint();
        CHECK(SUCCEEDED(window.error));
    };
    frame();
    window.SetCaptionHeight(48);
    window.SetCaptionContent(new View);
    frame();
    auto *second = window.Add(new Layer);
    second->smoke = true;
    second->smokeAlpha = 0.5f;
    second->arrive.Set(1);
    expected = 153;
    frame();
    second->visible = false;
    layer->smoke = false;
    expected = 0;
    frame();
    window.inspect = {};
}

int main() {
    Host w;
    w.showCommand = SW_HIDE;
    w.SetLayout(new StackLayout);
    CHECK(w.Create(600, 420, true, nullptr));
    Animations(true);
    EllipseParity();
    Scroll(w);
    TextMetrics(w);
    SegmentedGlide(w);
    Cache(w);
    Continuous(w);
    CaptionSmoke(w);
    DestroyWindow(w.hwnd);
}
