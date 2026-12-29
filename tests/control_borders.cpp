#include <micula/micula.h>
#include <cstdio>
#include <cstdlib>

using namespace micula;
using Microsoft::WRL::ComPtr;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr); std::exit(1); } } while (0)

static void CheckControlBorders(Painter p, ID2D1Bitmap1 *target) {
    const auto mode = AnimationsSetting();
    Animations(true);
    Palette colors = *p.pal;
    colors.controlBg = Rgb(0xffffff);
    colors.controlBgInput = colors.controlBg;
    colors.controlStroke = Rgb(0, .2f);
    colors.controlStrokeBottom = Rgb(0, .5f);
    colors.accent = Rgb(0xff0000);
    p.pal = &colors;
    Button button(L"", ButtonStyle::Standard, {});
    TextBox field;
    button.rect = Rect(0, 0, 80, 32);
    field.rect = Rect(0, 32, 80, 32);
    p.rt->BeginDraw();
    p.rt->Clear(Rgb(0xffffff));
    button.Paint(p);
    field.Paint(p);
    // Reference straight sections from 0.16.0, before rounding the ends.
    auto reference = [&](float x, float y, float inset) {
        p.FillRound(Rect(x, y, 80, 32), 4, p.pal->controlBg);
        p.StrokeRound(Rect(x, y, 80, 32), 4, p.pal->controlStroke);
        p.Line(x + 4, y + 32 - inset, x + 76, y + 32 - inset, p.pal->controlStrokeBottom);
    };
    reference(96, 0, .5f);
    reference(96, 32, 1.f);
    field.focus = true;
    field.Tick(motion::kFaster / 2);
    field.rect = Rect(96, 64, 80, 32);
    field.Paint(p);
    field.Tick(motion::kFaster);
    field.rect = Rect(0, 64, 80, 32);
    field.Paint(p);
    field.focus = false;
    field.Tick(motion::kFaster / 2);
    field.rect = Rect(192, 64, 80, 32);
    field.Paint(p);
    Animations(false);
    field.Tick(0);
    CHECK(field.focusT == 0);
    field.focus = true;
    field.Tick(0);
    CHECK(field.focusT == 1);
    Animations(true);
    field.rect = Rect(0, 97, 80, 31);
    field.showAccentUnderline = false;
    field.Paint(p);
    field.rect = Rect(0, 128, 80, 32);
    field.validate = [](const std::wstring &) { return Validation::Invalid; };
    field.SetText(L"x");
    colors.bad = Rgb(0x00ff00);
    field.Paint(p);

    // Dispatch through Surface so a lost hover or press fails independently of the palette.
    Surface page;
    page.content = std::make_unique<View>();
    page.content->host = &page;
    page.content->rect = Rect(0, 0, 400, 320);
    for (bool dark : {false, true}) {
        const float y = dark ? 224.f : 176.f;
        auto palette = MakePalette(dark);
        p.pal = &palette;
        p.Fill(Rect(0, y, 320, 32), dark ? palette.windowBg : Rgb(0xf9f9f9));
        auto *b = page.content->Add(new Button(L"", ButtonStyle::Standard, [] {}));
        b->rect = Rect(0, y, 80, 32);
        b->Paint(p);
        reference(240, y, .5f);
        page.HoverTo(b);
        page.Tick(.1f);
        CHECK(b->hoverT == 1 && b->pressT == 0);
        p.rt->SetTransform(D2D1::Matrix3x2F::Translation(80, 0));
        b->Paint(p);
        page.PressAt(40, y + 16, Surface::Hand::Mouse);
        page.Tick(.1f);
        CHECK(b->pressT == 1);
        p.rt->SetTransform(D2D1::Matrix3x2F::Translation(160, 0));
        b->Paint(p);
        page.ReleaseAt(Surface::Hand::Mouse);
        page.Tick(.1f);
        CHECK(b->pressT == 0);
        p.rt->SetTransform(D2D1::Matrix3x2F::Identity());
    }
    Animations(mode);
    CHECK(SUCCEEDED(p.rt->EndDraw()));

    auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                                         target->GetPixelFormat());
    ComPtr<ID2D1Bitmap1> read;
    CHECK(SUCCEEDED(p.rt->CreateBitmap(target->GetPixelSize(), nullptr, 0, props, &read)));
    CHECK(SUCCEEDED(read->CopyFromBitmap(nullptr, target, nullptr)));
    D2D1_MAPPED_RECT map{};
    CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &map)));
    auto blue = [&](int x, int y) { return map.bits[y * map.pitch + 4 * x]; };
    for (int y : {192, 240}) {
        CHECK(blue(40, y + 15) == blue(280, y + 15));
        CHECK(blue(40, y) != blue(120, y));
        CHECK(blue(120, y) - blue(200, y) >= 8);
    }
    for (int y : {31, 63, 127}) {
        const int ref = y == 31 ? 31 : 63;
        for (int row : {0, 1})
            CHECK(blue(40, y - row) == blue(136, ref - row));
        CHECK(blue(3, y) < 190 && blue(76, y) < 190);
        CHECK(blue(0, y) == 255);
    }
    CHECK(blue(40, 93) == 255 && blue(40, 94) == 0 && blue(40, 95) == 0);
    CHECK(blue(3, 94) < 32 && blue(76, 94) < 32);
    for (int x : {136, 232}) {
        CHECK(blue(x, 94) > 0 && blue(x, 94) < 255);
        CHECK(blue(x, 95) > 0 && blue(x, 95) < blue(40, 63));
    }
    // The accent stays in the last two rows, including at the corners.
    for (int offset : {0, 96, 192}) {
        for (int x = offset; x < offset + 80; ++x) {
            auto pixel = map.bits + 93 * map.pitch + x * 4;
            CHECK(pixel[0] == pixel[2]);
            CHECK(blue(x, 96) == 255);
        }
        CHECK(blue(offset + 80, 94) == 255 && blue(offset + 80, 95) == 255);
    }
    // A focused field still reports validation errors with emphasis switched off.
    for (int y : {158, 159}) {
        auto pixel = map.bits + y * map.pitch + 4 * 40;
        CHECK(pixel[0] == 0 && pixel[1] == 255 && pixel[2] == 0);
    }
    CHECK(SUCCEEDED(read->Unmap()));
}

int main() {
    CHECK(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    auto &fonts = CurrentFonts();
    Surface host;
    ComPtr<ID2D1DeviceContext> dc;
    CHECK(SUCCEEDED(Device().d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc)));
    auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ComPtr<ID2D1Bitmap1> target;
    CHECK(SUCCEEDED(dc->CreateBitmap(D2D1::SizeU(420, 320), nullptr, 0, props, &target)));
    dc->SetTarget(target.Get());
    ComPtr<ID2D1SolidColorBrush> brush;
    CHECK(SUCCEEDED(dc->CreateSolidColorBrush(Rgb(0), &brush)));
    Painter painter{dc.Get(), brush.Get(), &fonts, &host.pal};
    CheckControlBorders(painter, target.Get());
}
