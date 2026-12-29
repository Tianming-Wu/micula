#include <micula/micula.h>
#include <cstdio>
#include <cstdlib>

using namespace micula;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr); std::exit(1); } } while (0)

static void Interaction() {
    for (auto variant : {ColorPickerVariant::Compact, ColorPickerVariant::WithInputs}) {
        ColorPicker fixed(Rgb(0xff0000), true, variant);
        fixed.rect = Rect(0, 0, 650, 216); // A stretching parent must not widen the plane.
        for (bool alpha : {true, false, true}) {
            fixed.SetAlphaEnabled(alpha);
            fixed.SetColor(Rgb(0xff0000));
            fixed.OnPress(92, 12);
            CHECK(fixed.Color().g == 1 && fixed.Color().r == 0 && fixed.Color().b == 0);
            fixed.OnRelease();
            fixed.OnPress(276, 108);
            CHECK(fixed.Color().g == .5f);
            fixed.OnRelease();
        }
    }
    ColorPicker picker(Rgb(0xff0000, .5f), true);
    picker.rect = {10, 20, 346, 244};
    ColorPreview preview(picker.Color());
    int changes = 0, commits = 0;
    picker.onChange = [&](ColorF c) {
        ++changes;
        picker.SetColor(c);
        preview.SetColor(c);
    };
    picker.onCommit = [&](ColorF) { ++commits; };
    picker.OnPress(266, 50); // gap
    CHECK(!picker.Dragging());
    picker.hover = true;
    picker.OnPointerMove(286, 80);
    picker.Tick(1);
    picker.OnPointerMove(322, 80);
    CHECK(!picker.Animating());
    picker.OnPointerMove(102, 80);
    CHECK(picker.Animating());
    picker.Tick(1);
    picker.OnPointerMove(286, 80);
    CHECK(picker.Animating());
    picker.OnPress(102, 32);
    CHECK(picker.Dragging() && preview.Color().g == 1 && preview.Color().r == 0);
    picker.OnDrag(182, -30);
    CHECK(preview.Color().b == 1 && preview.Color().g == 0 && preview.Color().a == .5f);
    picker.OnDrag(182, -30);
    CHECK(changes == 2 && !commits);
    picker.OnRelease();
    CHECK(commits == 1 && !picker.Dragging());

    picker.OnPress(286, 132);
    picker.OnDrag(20, 400);
    picker.OnRelease();
    CHECK(preview.Color().b == 0 && commits == 2);
    picker.OnPress(102, 32); // move hue while black
    picker.OnRelease();
    CHECK(commits == 2);
    picker.OnActivate();
    CHECK(picker.OnKey(VK_END) && preview.Color().g == 1 && preview.Color().b == 0);
    CHECK(commits == 3);
    picker.OnActivate();
    picker.OnKey(VK_HOME);
    CHECK(preview.Color().a == 0 && commits == 4);
    picker.OnPress(322, 82);
    CHECK(preview.Color().a == .75f);
    picker.OnPressCanceled();
    picker.OnRelease();
    CHECK(commits == 4);
    picker.SetAlphaEnabled(false);
    CHECK(picker.Color().a == 1 && commits == 4);
    picker.SetColor(Rgb(0x0000ff, .1f));
    picker.SetColor(Rgb(0x808080));
    picker.OnKey(VK_END);
    CHECK(preview.Color().b > .49f && preview.Color().r == 0 && preview.Color().a == 1);
    std::wstring text;
    CHECK(preview.AccessibleValue(text) && text == L"#000080FF");
    picker.rect = {0, 0, 0, 0};
    picker.OnPress(0, 0);
    CHECK(!picker.Dragging());
}

static void Layouts() {
    using Kind = ColorPickerLayout;
    for (auto kind : {Kind::SaturationValue, Kind::WheelTriangle, Kind::WheelSquare}) {
        ColorPicker picker(Rgb(0xff0000, .75f), true, ColorPickerVariant::Compact, kind);
        picker.preferredHeight = 224;
        picker.rect = Rect(0, 0, picker.PreferredWidth(), 224);
        const bool wheel = kind != Kind::SaturationValue;
        const float centerX = wheel ? 112.f : 132.f;
        picker.OnPress(centerX, 112);
        CHECK(picker.Dragging());
        picker.OnRelease();
        const float value = kind == Kind::WheelTriangle ? 2.f / 3 : .5f;
        CHECK(std::abs(picker.Color().r - value) < .001f);
        CHECK(std::abs(picker.Color().g - value / 2) < .001f);
        CHECK(picker.OnKey(VK_RIGHT) && picker.Color().g < value / 2);
        picker.OnPress(centerX, 112);
        picker.OnDrag(centerX, -1000);
        picker.OnRelease();
        CHECK(picker.Color().r == 1 && picker.Color().a == .75f);
        picker.SetColor(Rgb(0xff0000, .75f));
        if (wheel) {
            picker.OnPress(112, 36); // gap between the plane and the wheel
            CHECK(!picker.Dragging());
            picker.OnPress(112, 21);
            picker.OnDrag(112, 112); // undefined angle keeps the last hue
            CHECK(picker.Color().r == 1 && picker.Color().b == 0);
            picker.OnDrag(112, 240);
        } else {
            picker.OnPress(276, 112);
        }
        picker.OnRelease();
        CHECK(picker.Color().r == 0 && picker.Color().g == 1 && picker.Color().b == 1);
        picker.OnKey(VK_HOME);
        CHECK(picker.Color().r == 1 && picker.Color().b == 0);
        if (wheel) {
            picker.OnKey(VK_LEFT);
            CHECK(picker.Color().b > 0 && picker.Color().b < .02f);
        }
        picker.OnActivate();
        picker.OnKey(VK_HOME);
        CHECK(picker.Color().a == 0);
        if (kind == Kind::WheelTriangle) {
            picker.OnPress(112, 112);
            picker.OnDrag(-500, 500);
            CHECK(picker.Color().r == 1 && picker.Color().g == 1 && picker.Color().b == 1);
            picker.OnDrag(500, 500);
            CHECK(picker.Color().r == 0 && picker.Color().g == 0 && picker.Color().b == 0);
            picker.OnRelease();
        }
    }
}

struct Host : Window {
    const wchar_t *ClassName() const override { return L"Micula.ColorPickerTest"; }
    const wchar_t *Title() const override { return L"Colors"; }
    bool checked = false;
    void PaintFurniture(const Painter &p) override {
        if (checked) return;
        p.rt->Clear(Rgb(0));
        ColorPicker picker(Rgb(0xff0000, .5f), true);
        picker.rect = {10, 20, 346, 244};
        picker.hover = true;
        picker.OnPointerMove(42, 52);
        picker.Tick(1);
        picker.OnActivate();
        picker.Paint(p);
        ColorPreview preview(picker.Color());
        preview.rect = {360, 20, 424, 52};
        preview.Paint(p);
        Microsoft::WRL::ComPtr<ID2D1Bitmap1> read;
        auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        CHECK(SUCCEEDED(dc->CreateBitmap(target->GetPixelSize(), nullptr, 0, &props, &read)));
        CHECK(SUCCEEDED(p.rt->Flush()));
        CHECK(SUCCEEDED(read->CopyFromBitmap(nullptr, target, nullptr)));
        D2D1_MAPPED_RECT data{};
        CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &data)));
        auto pixel = [&](float x, float y) {
            return data.bits + UINT(y * scale()) * data.pitch + 4 * UINT(x * scale());
        };
        // White arcs above and to the left of the red corner, outside the plane.
        CHECK(pixel(22, 25)[1] > 150 && pixel(15, 32)[1] > 150);
        auto green = pixel(102, 42);
        CHECK(green[1] > 245 && green[0] < 25 && green[2] < 25);
        CHECK(pixel(102, 222)[2] > 230);
        CHECK(pixel(286, 132)[2] > 120 && pixel(286, 132)[2] < 135);
        CHECK(pixel(322, 42)[1] < 25 && pixel(322, 222)[1] > 180);
        // The alpha handle leaves the gradient visible through its centre.
        CHECK(pixel(322, 132)[1] > 90 && pixel(322, 132)[1] < 140);
        CHECK(pixel(322, 129)[1] > 220);
        CHECK(pixel(322, 130.5f)[1] < 70);
        CHECK(pixel(270, 132)[0] + pixel(270, 132)[1] + pixel(270, 132)[2] > 40);
        CHECK(pixel(369, 29)[1] < 110 && pixel(377, 29)[1] > 120);
        read->Unmap();
        for (auto kind : {ColorPickerLayout::SaturationValue, ColorPickerLayout::WheelTriangle,
                          ColorPickerLayout::WheelSquare}) {
            ColorPicker control(Rgb(0xff0000), false, ColorPickerVariant::Compact, kind);
            control.preferredHeight = 224;
            control.rect = Rect(0, 0, control.PreferredWidth(), 224);
            p.rt->Clear(Rgb(0));
            control.Paint(p);
            CHECK(SUCCEEDED(p.rt->Flush()));
            CHECK(SUCCEEDED(read->CopyFromBitmap(nullptr, target, nullptr)));
            CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &data)));
            const bool wheel = kind != ColorPickerLayout::SaturationValue;
            const auto cyan = wheel ? pixel(112, 203) : pixel(276, 112);
            CHECK(cyan[0] > 245 && cyan[1] > 245 && cyan[2] < 10);
            const auto sample = pixel(wheel ? 112.f : 132.f, 112);
            const int red = kind == ColorPickerLayout::WheelTriangle ? 170 : 128;
            CHECK(std::abs(sample[2] - red) < 5 && std::abs(sample[1] - red / 2) < 5);
            read->Unmap();
        }
        ColorPicker rotating(Rgb(0x00ffff), false, ColorPickerVariant::Compact, ColorPickerLayout::WheelTriangle);
        rotating.preferredHeight = 224;
        rotating.rect = Rect(0, 0, 224, 224);
        rotating.SetTriangleFollowsHue(true);
        p.rt->Clear(Rgb(0));
        const auto before = p.Save();
        rotating.Paint(p);
        const auto after = p.Save();
        CHECK(after._11 == before._11 && after._12 == before._12 && after._31 == before._31 && after._32 == before._32);
        CHECK(SUCCEEDED(p.rt->Flush()));
        CHECK(SUCCEEDED(read->CopyFromBitmap(nullptr, target, nullptr)));
        CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &data)));
        CHECK(pixel(112, 52)[1] == 0 && pixel(112, 166)[1] > 225 && pixel(112, 166)[2] < 30);
        CHECK(pixel(112, 21)[2] > 245 && pixel(112, 21)[1] < 12);
        read->Unmap();
        checked = true;
    }
};

static void RotatingTriangle(Host &w) {
    auto *button = w.Add(new ColorPickerButton(Rgb(0x00ffff, .5f), true,
        ColorPickerVariant::WithInputs, ColorPickerLayout::WheelTriangle));
    button->rect = Rect(300, 100, 64, 32);
    CHECK(!button->TriangleFollowsHue());
    button->SetTriangleFollowsHue(true);
    w.ArrangeTree();
    button->SetOpen(true);
    w.ArrangeTree();
    PlaceSubtree(w.content.get());
    auto *fly = static_cast<Flyout *>(w.TopLayer());
    CHECK(fly && Width(fly->panel->rect) == 476);
    auto *picker = static_cast<ColorPicker *>(fly->panel);
    CHECK(picker->TriangleFollowsHue());
    const auto box = w.DrawnBox(picker);
    const float cx = box.left + 118, cy = box.top + 118;
    auto click = [&](float x, float y, bool hit) {
        w.PressAt(cx + x, cy + y, Surface::Hand::Mouse);
        CHECK(picker->Dragging() == hit);
        w.ReleaseAt(Surface::Hand::Mouse);
    };
    click(0, -60, false);
    click(0, 60, true);
    auto c = button->Color();
    CHECK(c.r < .1f && c.g > .9f && c.g == c.b && c.a == .5f);
    click(0, -96, true); // Hue is now red. Keep the same saturation and value.
    CHECK(std::abs(button->Color().r - c.g) < .001f && std::abs(button->Color().b - c.r) < .001f);
    click(0, 60, false);
    click(96, 0, true); // A quarter turn points the pure vertex to the right.
    click(60, 0, true);
    CHECK(std::abs(button->Color().g - c.g) < .001f && std::abs(button->Color().b - c.r) < .001f);
    const auto before = button->Color();
    button->SetTriangleFollowsHue(false);
    CHECK(!picker->TriangleFollowsHue() && color_detail::Equal(before, button->Color()));
    click(60, 0, false);
    click(0, -60, true);
    CHECK(fly->Escape());
}

static void CheckPopup(Host &w) {
    Animations(false);
    auto *button = w.Add(new ColorPickerButton(Rgb(0xff0000, .5f), true));
    int changes = 0, commits = 0;
    button->onChange = [&](ColorF) { ++changes; };
    button->onCommit = [&](ColorF) { ++commits; };
    w.ArrangeTree();
    PlaceSubtree(w.content.get());
    const auto at = w.DrawnBox(button);
    w.PressAt(at.left + 10, at.top + 10, Surface::Hand::Mouse);
    w.ReleaseAt(Surface::Hand::Mouse);
    w.ArrangeTree();
    CHECK(button->AccessibleExpanded() == 1 && w.TopLayer());
    auto *fly = static_cast<Flyout *>(w.TopLayer());
    CHECK(w.focused == fly->panel);
    const auto box = w.DrawnBox(fly->panel);
    CHECK(box.top >= at.bottom && Width(box) == 336);
    w.PressAt(box.left + 92, box.top + 12, Surface::Hand::Mouse);
    CHECK(changes == 1 && commits == 0 && button->Color().g == 1);
    w.ReleaseAt(Surface::Hand::Mouse);
    CHECK(commits == 1 && button->Color().a == .5f);
    button->SetAlphaEnabled(false);
    w.ArrangeTree();
    CHECK(Width(fly->panel->rect) == 300);
    auto *picker = static_cast<ColorPicker *>(fly->panel);
    picker->OnPress(picker->rect.left + 172, picker->rect.top + 12);
    picker->OnRelease();
    CHECK(picker->Color().b == 1 && picker->Color().g == 0);
    CHECK(button->Color().a == 1 && static_cast<ColorPicker *>(fly->panel)->Color().a == 1);
    CHECK(fly->Escape());
    CHECK(!button->AccessibleExpanded() && w.focused == button);
    button->OnActivate();
    w.ArrangeTree();
    CHECK(button->AccessibleExpanded() && w.TopLayer());
    w.PressAt(at.left + 10, at.top + 10, Surface::Hand::Mouse);
    w.ReleaseAt(Surface::Hand::Mouse);
    CHECK(!button->AccessibleExpanded());

    w.content->SetLayout(nullptr);
    const auto area = w.content->rect;
    button->rect = button->drawn = Rect(Width(area) - 72, Height(area) - 40, 64, 32);
    button->SetOpen(true);
    w.ArrangeTree();
    fly = static_cast<Flyout *>(w.TopLayer());
    CHECK(fly && fly->panel->rect.bottom < button->rect.top);
    CHECK(fly->panel->rect.right <= Width(area) - FlyoutLayout::kGap);
    CHECK(Width(fly->panel->rect) == 300 && Height(fly->panel->rect) == 216);
    w.content->Remove(button);
    w.ArrangeTree();
    CHECK(!w.TopLayer());
}

static void CheckFields(Host &w) {
    auto *button = w.Add(new ColorPickerButton(Rgb(0x123456), true, ColorPickerVariant::WithInputs));
    button->rect = Rect(360, 110, 64, 32);
    int changes = 0, commits = 0;
    button->onChange = [&](ColorF) { ++changes; };
    button->onCommit = [&](ColorF) { ++commits; };
    w.ArrangeTree();
    button->SetOpen(true);
    w.ArrangeTree();
    PlaceSubtree(w.content.get());
    w.Paint();
    auto *fly = static_cast<Flyout *>(w.TopLayer());
    CHECK(fly && Width(fly->panel->rect) == 540 && Height(fly->panel->rect) == 236);
    const float left = fly->panel->rect.left;
    auto ring = fly->FocusRing();
    CHECK(ring.size() == 8 && w.focused == ring[0]);
    auto *mode = static_cast<Segmented *>(ring[1]);
    auto field = [&](int i) { return static_cast<TextBox *>(ring[i ? 3 + i : 2]); };
    auto *copy = static_cast<Button *>(ring[3]);
    CHECK(copy->onClick && !copy->icon.empty());
    CHECK(Width(field(0)->rect) == 120 && Width(copy->rect) == 32);
    CHECK(copy->rect.left == field(0)->rect.right + 4 && copy->rect.top == field(0)->rect.top);
    const auto copyBox = w.DrawnBox(copy);
    CHECK(w.HitTest(copyBox.left + 16, copyBox.top + 16) == copy);
    auto edit = [&](int i, const wchar_t *text) {
        w.SetFocusTo(field(i));
        field(i)->SetText(text);
        CHECK(field(i)->OnKey(VK_RETURN));
    };
    CHECK(field(0)->text == L"#123456FF" && field(1)->text == L"18");
    edit(0, L"#ff000080");
    CHECK(field(1)->text == L"255" && field(4)->text == L"128");
    edit(2, L"255");
    CHECK(field(0)->text == L"#FFFF0080");
    w.SetFocusTo(mode);
    mode->Select(1);
    CHECK(field(1)->text == L"60" && field(2)->text == L"100");
    edit(1, L"240");
    CHECK(field(0)->text == L"#0000FF80");
    edit(3, L"0");
    edit(1, L"120");
    edit(3, L"100");
    CHECK(field(0)->text == L"#00FF0080" && button->Color().g == 1);
    edit(0, L"xyz");
    edit(2, L"101");
    CHECK(field(0)->text == L"#00FF0080" && field(2)->text == L"100");
    CHECK(changes == 5 && commits == 5);
    edit(0, L"112233");
    CHECK(field(0)->text == L"#11223380");
    edit(4, L"64");
    CHECK(field(0)->text == L"#11223340");
    button->SetAlphaEnabled(false);
    w.ArrangeTree();
    CHECK(Width(fly->panel->rect) == 504 && fly->FocusRing().size() == 7);
    CHECK(Width(field(0)->rect) == 120 && copy->rect.left == field(0)->rect.right + 4);
    CHECK(fly->panel->rect.left == left);
    CHECK(field(0)->text == L"#112233" && w.focused == ring[0]);
    w.MoveFocus(-1);
    CHECK(w.focused == field(3));
    w.MoveFocus(1);
    CHECK(w.focused == ring[0]);
    CHECK(fly->Escape() && w.focused == button);
}

static void CheckSizing(Host &w) {
    for (auto kind : {ColorPickerLayout::HueSaturation, ColorPickerLayout::SaturationValue,
                      ColorPickerLayout::WheelTriangle, ColorPickerLayout::WheelSquare}) {
        ColorPicker picker(Rgb(0xabcdef), true, ColorPickerVariant::WithInputs, kind);
        auto *hex = static_cast<TextBox *>(picker.children[1].get());
        for (float width : {600.f, 320.f, 260.f, 200.f, 600.f}) {
            for (bool alpha : {true, false}) {
                picker.SetAlphaEnabled(alpha);
                const auto want = picker.Measure({&w.fonts, &PlatformSpec(), width, 500});
                CHECK(want.w.size <= width);
                picker.rect = Rect(0, 0, want.w.size, want.h.size);
                ArrangeSubtree(&picker, w.fonts);
                CHECK(Width(hex->rect) == 120 && hex->InnerWidth() >= w.fonts.Measure(w.fonts.body, L"#DDDDDDDD"));
                CHECK((hex->rect.top > 200) == (width < 400));
                const bool wheel = kind == ColorPickerLayout::WheelSquare || kind == ColorPickerLayout::WheelTriangle;
                if (wheel && width == 320) CHECK(want.w.size == (alpha ? 272 : 236));
                for (int i = 3; i < (alpha ? 7 : 6); ++i) {
                    const auto &field = picker.children[i]->rect;
                    CHECK(Width(field) <= 56.01f);
                    if (width >= 260) CHECK(Width(field) >= 55.99f);
                }
                if (width == 600) {
                    CHECK(picker.children[3]->rect.top == picker.children[4]->rect.top);
                    CHECK(picker.children[5]->rect.left == picker.children[3]->rect.left);
                }
                for (const auto &c : picker.children) {
                    if (!c->visible) continue;
                    CHECK(c->rect.left >= 0 && c->rect.top >= 0 && c->rect.right <= want.w.size);
                    CHECK(c->rect.bottom <= want.h.size && Width(c->rect) > 0 && Height(c->rect) > 0);
                    for (const auto &b : picker.children) {
                        if (b == c || !b->visible) continue;
                        CHECK(b->rect.right <= c->rect.left || c->rect.right <= b->rect.left ||
                              b->rect.bottom <= c->rect.top || c->rect.bottom <= b->rect.top);
                    }
                }
            }
        }
        hex->SetFont(Font::Make(L"Segoe UI", 20));
        const auto wide = picker.Measure({&w.fonts, &PlatformSpec(), 900, 500});
        picker.rect = Rect(0, 0, wide.w.size, wide.h.size);
        ArrangeSubtree(&picker, w.fonts);
        CHECK(Width(hex->rect) > 120 && hex->InnerWidth() >= w.fonts.Measure(hex->TextFont(w.fonts), L"#DDDDDDDD"));
    }
}

static void NarrowLayer(Host &w) {
    auto *button = w.Add(new ColorPickerButton(Rgb(0x123456), true, ColorPickerVariant::WithInputs,
        ColorPickerLayout::WheelSquare));
    button->rect = Rect(200, 20, 64, 32);
    w.ArrangeTree();
    button->SetOpen(true);
    auto *fly = static_cast<Flyout *>(w.TopLayer());
    CHECK(fly);
    for (float area : {268.f, 328.f}) for (bool alpha : {true, false}) {
        button->SetAlphaEnabled(alpha);
        w.content->rect = Rect(0, 0, area, 400);
        ArrangeSubtree(w.content.get(), w.fonts);
        const auto panel = fly->panel->rect;
        const float full = (std::min)(area - 8, 272.f);
        CHECK(Width(panel) == full - (alpha ? 0 : 36) && Height(panel) == 368);
        CHECK(panel.left == area - 4 - full && panel.right <= area - 4 && panel.top >= 4 && panel.bottom <= 396);
        const auto hex = fly->panel->children[1]->rect;
        CHECK(hex.top > 200 && Width(hex) == 120);
    }
    fly->Close();
    w.content->Remove(button);
    w.ArrangeTree();
}

// Opt-in because an activating popup takes real keyboard focus.
static void NativePopup(Host &w) {
    App app;
    app.Add(w);
    auto *button = w.Add(new ColorPickerButton(Rgb(0x123456), true, ColorPickerVariant::WithInputs,
        ColorPickerLayout::WheelTriangle, ColorPickerHost::Popup));
    button->rect = Rect(20, 20, 64, 32);
    button->SetTriangleFollowsHue(true);
    w.ArrangeTree();
    int commits = 0;
    button->onCommit = [&](ColorF) { ++commits; };
    button->SetOpen(true);
    CHECK(app.surfaces.size() == 2 && !w.TopLayer() && button->AccessibleExpanded());
    auto *popup = static_cast<Popup *>(app.surfaces.back());
    CHECK(popup->Shown() && GetWindow(popup->hwnd, GW_OWNER) == w.hwnd);
    RECT bounds{};
    MONITORINFO mi{sizeof(mi)};
    CHECK(GetWindowRect(popup->hwnd, &bounds));
    CHECK(GetMonitorInfoW(MonitorFromWindow(popup->hwnd, MONITOR_DEFAULTTONEAREST), &mi));
    CHECK(bounds.left >= mi.rcWork.left && bounds.right <= mi.rcWork.right &&
          bounds.top >= mi.rcWork.top && bounds.bottom <= mi.rcWork.bottom);
    auto *picker = static_cast<ColorPicker *>(popup->focused);
    CHECK(picker && picker->TriangleFollowsHue());
    CHECK(std::abs(Width(picker->rect) - 476) <= 1 && std::abs(Height(picker->rect) - 236) <= 1);
    CHECK(std::abs(popup->ClientW() - 512) <= 1 && std::abs(popup->ClientH() - 272) <= 1);
    const auto panel = popup->ScreenBox(picker);
    auto hit = [&](int x, int y) {
        return SendMessageW(popup->hwnd, WM_NCHITTEST, 0, MAKELPARAM(x, y));
    };
    CHECK(hit(bounds.left + 1, (panel.top + panel.bottom) / 2) == HTTRANSPARENT);
    CHECK(hit(panel.left, panel.top) == HTTRANSPARENT);
    CHECK(hit((panel.left + panel.right) / 2, (panel.top + panel.bottom) / 2) == HTCLIENT);
    auto key = [&](WPARAM vk) { SendMessageW(popup->hwnd, WM_KEYDOWN, vk, 0); };
    key(VK_TAB);
    key(VK_TAB);
    CHECK(popup->focused == picker->children[1].get());
    auto *hex = static_cast<TextBox *>(popup->focused);
    hex->anchor = 0;
    hex->caret = hex->text.size();
    for (auto c : std::wstring(L"#FF000080")) SendMessageW(popup->hwnd, WM_CHAR, c, 0);
    key(VK_RETURN);
    CHECK(commits == 1 && button->Color().r == 1 && button->Color().g == 0);
    button->SetAlphaEnabled(false);
    CHECK(std::abs(Width(picker->rect) - 440) <= 1 && hex->text == L"#FF0000");
    CHECK(std::abs(popup->ClientW() - 476) <= 1 && popup->ScreenBox(picker).left == panel.left);
    key(VK_ESCAPE);
    CHECK(!popup->Shown() && !button->AccessibleExpanded());
    button->SetOpen(true);
    CHECK(popup->Shown() && popup->focused == picker && app.surfaces.size() == 2);
    SendMessageW(popup->hwnd, WM_ACTIVATE, WA_INACTIVE, 0);
    CHECK(!popup->Shown());
    button->SetPresentation(ColorPickerHost::Layer);
    button->SetOpen(true);
    w.ArrangeTree();
    CHECK(w.TopLayer() && !popup->Shown());
    button->SetOpen(false);
    button->SetPresentation(ColorPickerHost::Popup);
    button->SetOpen(true);
    button->onChange = [&](ColorF) { w.content->Remove(button); };
    key(VK_DOWN);
    MSG msg{};
    while (PeekMessageW(&msg, w.hwnd, InvokeMessage(), InvokeMessage(), PM_REMOVE)) DispatchMessageW(&msg);
    CHECK(app.surfaces.size() == 1);
}

int main(int argc, char **argv) {
    Interaction();
    Layouts();
    Host w;
    w.showCommand = SW_HIDE;
    w.SetLayout(new StackLayout);
    CHECK(w.Create(560, 360, true, nullptr));
    w.Paint();
    CHECK(w.checked);
    CheckPopup(w);
    CheckFields(w);
    RotatingTriangle(w);
    CheckSizing(w);
    NarrowLayer(w);
    if (argc > 1 && std::string(argv[1]) == "--popup") NativePopup(w);
    DestroyWindow(w.hwnd);
}
