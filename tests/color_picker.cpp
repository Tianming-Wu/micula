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
        checked = true;
    }
};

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
    CHECK(copy->onClick && !copy->glyph.empty());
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

int main() {
    Interaction();
    Host w;
    w.showCommand = SW_HIDE;
    w.SetLayout(new StackLayout);
    CHECK(w.Create(560, 360, true, nullptr));
    w.Paint();
    CHECK(w.checked);
    CheckPopup(w);
    CheckFields(w);
    DestroyWindow(w.hwnd);
}
