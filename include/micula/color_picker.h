// Micula / color_picker.h
#pragma once

#include "flyout.h"
#include "button.h"
#include "custom_layout.h"
#include "segmented.h"
#include "text_box.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>

namespace micula {

namespace color_detail {
inline float Unit(float x) { return x >= 0 ? (std::min)(x, 1.f) : 0.f; }

inline ColorF Normalize(ColorF c) { return {Unit(c.r), Unit(c.g), Unit(c.b), Unit(c.a)}; }

inline bool Equal(ColorF x, ColorF y) {
    return x.r == y.r && x.g == y.g && x.b == y.b && x.a == y.a;
}

inline std::wstring Hex(ColorF c) {
    std::wstring s = L"#";
    for (float channel : {c.r, c.g, c.b, c.a}) {
        const int byte = int(channel * 255 + .5f);
        s += L"0123456789ABCDEF"[byte >> 4];
        s += L"0123456789ABCDEF"[byte & 15];
    }
    return s;
}

inline void Checker(const Painter &p, RectF r) {
    p.Fill(r, Rgb(0xffffff));
    constexpr float tile = 8;
    for (int row = 0; row * tile < Height(r); ++row) {
        const float y = r.top + row * tile;
        for (int col = row % 2; col * tile < Width(r); col += 2) {
            const float x = r.left + col * tile;
            p.Fill({x, y, (std::min)(x + tile, r.right), (std::min)(y + tile, r.bottom)}, Rgb(0xc8c8c8));
        }
    }
}

template<size_t N>
inline void Gradient(const Painter &p, RectF r, bool horizontal, const D2D1_GRADIENT_STOP (&stops)[N]) {
    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> colors;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> brush;
    auto axis = D2D1::LinearGradientBrushProperties({r.left, r.top},
        horizontal ? Point(r.right, r.top) : Point(r.left, r.bottom));
    if (SUCCEEDED(p.rt->CreateGradientStopCollection(stops, UINT32(N), &colors)) &&
        SUCCEEDED(p.rt->CreateLinearGradientBrush(axis, colors.Get(), &brush)))
        p.rt->FillRectangle(r, brush.Get());
}

inline ColorF Hsv(float h, float s, float v, float a) {
    const auto channel = [=](float offset) {
        const float k = std::fmod(offset + h * 6, 6.f);
        return v * (1 - s * Unit((std::min)(k, 4 - k)));
    };
    return {channel(5), channel(3), channel(1), a};
}
} // namespace color_detail

struct ColorPreview : Widget {
    explicit ColorPreview(ColorF color = Rgb(0)) : color_(color_detail::Normalize(color)) {}
    ColorF Color() const { return color_; }
    virtual void SetColor(ColorF color) {
        color_ = color_detail::Normalize(color);
        Invalidate();
    }
    micula::Want Measure(const Room &room) const override {
        return micula::Want(Axis::Fixed(2 * room.spec->controlH), Axis::Fixed(room.spec->controlH));
    }
    bool AccessibleValue(std::wstring &out) const override {
        out = color_detail::Hex(color_);
        return true;
    }
    void Paint(const Painter &p) override {
        if (Width(rect) <= 0 || Height(rect) <= 0) return;
        const auto &c = *p.pal;
        const auto bg = Mix(Mix(c.controlBg, c.controlBgHover, hoverT), c.controlBgPressed, pressT);
        p.FillRound(rect, metric::kRadiusControl, bg);
        p.StrokeRound(rect, metric::kRadiusControl, c.controlStroke);
        if (ShowFocusRing()) p.StrokeRound(FocusRingBox(rect), metric::kRadiusControl, c.textPrimary, 2);
        constexpr float pad = 5;
        const RectF chip{rect.left + pad, rect.top + pad, rect.right - pad, rect.bottom - pad};
        if (Width(chip) <= 0 || Height(chip) <= 0) return;
        if (color_.a < 1) color_detail::Checker(p, chip);
        p.Fill(chip, color_);
        p.StrokeRound(chip, 0, c.controlStroke);
    }
private:
    ColorF color_;
};

enum class ColorPickerVariant { Compact, WithInputs };

struct ColorPicker : Widget {
    std::function<void(ColorF)> onChange, onCommit;
    float preferredHeight = 180;

    explicit ColorPicker(ColorF color = Rgb(0xff0000), bool alphaEnabled = false,
                         ColorPickerVariant variant = ColorPickerVariant::Compact)
        : alpha_(alphaEnabled) {
        Assign(color);
        if (variant == ColorPickerVariant::WithInputs) BuildInputs();
    }

    ColorF Color() const { return color_; }
    bool AlphaEnabled() const { return alpha_; }
    // Programmatic updates are silent, including an echo from an onChange handler.
    void SetColor(ColorF c) {
        c = color_detail::Normalize(c);
        if (!alpha_) c.a = 1;
        if (color_detail::Equal(c, color_)) return;
        Assign(c);
        SyncInputs();
        Invalidate();
    }
    void SetAlphaEnabled(bool enabledAlpha) {
        if (alpha_ == enabledAlpha) return;
        OnPressCanceled();
        alpha_ = enabledAlpha;
        if (!alpha_) {
            color_.a = 1;
            if (active_ == Alpha) active_ = Plane;
            if (mode_ && fields_[4]->focus && surface()) surface()->SetFocusTo(this);
        }
        SyncInputs();
        InvalidateLayout();
        Invalidate();
    }
    // Size the panel from its contents. Alpha owns a whole bar and its gap.
    float PreferredWidth() const {
        return 2 * kPad + kPlaneWidth + kBarSlot + (alpha_ ? kBarSlot : 0) + (mode_ ? kInputs : 0);
    }
    micula::Want Measure(const Room &room) const override {
        const float width = room.width > 0 ? (std::min)(room.width, PreferredWidth()) : PreferredWidth();
        return micula::Want(Axis::Fixed(width), Axis::Fixed(preferredHeight));
    }
    bool Focusable() const override { return true; }
    void OnPointerMove(float x, float y) override {
        const bool over = Inside(Region(Plane), x, y);
        if (over != overPlane_) {
            overPlane_ = over;
            Invalidate();
        }
    }
    bool Animating() const override {
        return Widget::Animating() || planeHover_ != PlaneHover() ||
               planePress_ != Want(dragging_ && active_ == Plane);
    }
    void Tick(float dt) override {
        Widget::Tick(dt);
        motion::Ramp(&planeHover_, PlaneHover(), dt, motion::kFaster);
        motion::Ramp(&planePress_, Want(dragging_ && active_ == Plane), dt, motion::kFaster);
    }
    bool TracksPointer() const override { return dragging_; }
    bool Dragging() const override { return dragging_; }
    bool PressedVisual() const override { return dragging_; }
    bool AccessibleValue(std::wstring &out) const override {
        out = color_detail::Hex(color_);
        return true;
    }

    void OnPress(float x, float y) override {
        OnPressCanceled();
        keyboardFocus_ = false;
        OnPointerMove(x, y);
        if (!enabled) return;
        for (auto part : {Plane, Value, Alpha}) {
            if (!Inside(Region(part), x, y)) continue;
            active_ = part;
            dragging_ = true;
            OnDrag(x, y);
            return;
        }
    }
    void OnDrag(float x, float y) override {
        if (!dragging_) return;
        const auto r = Region(active_);
        if (Width(r) <= 0 || Height(r) <= 0) return;
        const float level = color_detail::Unit((r.bottom - y) / Height(r));
        if (active_ == Plane) {
            const float hue = color_detail::Unit((x - r.left) / Width(r));
            if (h_ == hue && s_ == level) return;
            h_ = hue;
            s_ = level;
        } else if (active_ == Value) {
            if (v_ == level) return;
            v_ = level;
        }
        Update(level);
    }
    void OnPressCanceled() override { dragging_ = changed_ = false; }
    void OnRelease() override {
        const bool commit = dragging_ && changed_;
        OnPressCanceled();
        if (commit && onCommit) onCommit(color_);
    }
    void OnBlur() override { keyboardFocus_ = false; }
    void OnActivate() override {
        if (!enabled || dragging_) return;
        keyboardFocus_ = true;
        active_ = active_ == Plane ? Value : active_ == Value && alpha_ ? Alpha : Plane;
        Invalidate();
    }
    bool OnKey(WPARAM key) override {
        if (!enabled || dragging_) return false;
        const bool horizontal = key == VK_LEFT || key == VK_RIGHT;
        if (!horizontal && key != VK_UP && key != VK_DOWN && key != VK_HOME && key != VK_END)
            return false;
        keyboardFocus_ = true;
        float level = color_.a;
        float &channel = active_ == Alpha ? level : active_ == Value ? v_ : horizontal ? h_ : s_;
        const float before = channel;
        const float step = active_ == Plane && horizontal ? 1.f / 360 : 1.f / 255;
        if (key == VK_HOME) channel = 0;
        else if (key == VK_END) channel = 1;
        else channel = color_detail::Unit(channel + (key == VK_LEFT || key == VK_DOWN ? -step : step));
        if (before != channel) Update(level);
        return true;
    }

    void Paint(const Painter &p) override {
        if (Width(rect) <= 0 || Height(rect) <= 0) return;
        if (mode_) PaintLabels(p);
        const auto plane = Region(Plane), value = Region(Value);
        if (Width(plane) <= 0 || Height(plane) <= 0) return;
        // Full brightness hue ramp, washed to white at zero saturation.
        color_detail::Gradient(p, plane, true, {
            {0, Rgb(0xff0000)}, {1.f/6, Rgb(0xffff00)}, {2.f/6, Rgb(0x00ff00)},
            {.5f, Rgb(0x00ffff)}, {4.f/6, Rgb(0x0000ff)}, {5.f/6, Rgb(0xff00ff)}, {1, Rgb(0xff0000)}});
        color_detail::Gradient(p, plane, false, {{0, Rgb(0xffffff, 0)}, {1, Rgb(0xffffff)}});
        color_detail::Gradient(p, value, false, {{0, color_detail::Hsv(h_, s_, 1, 1)}, {1, Rgb(0)}});
        if (alpha_) {
            const auto bar = Region(Alpha);
            color_detail::Checker(p, bar);
            auto opaque = color_, clear = color_;
            opaque.a = 1;
            clear.a = 0;
            color_detail::Gradient(p, bar, false, {{0, opaque}, {1, clear}});
        }
        for (auto part : {Plane, Value, Alpha}) {
            if (part == Alpha && !alpha_) break;
            const auto r = Region(part);
            p.StrokeRound(r, 0, p.pal->controlStroke);
            if ((keyboardFocus_ || ShowFocusRing()) && part == active_) {
                p.StrokeRound({r.left - 5, r.top - 5, r.right + 5, r.bottom + 5},
                              5, p.pal->accent, 2);
            }
            const float level = part == Plane ? s_ : part == Value ? v_ : color_.a;
            const float y = r.bottom - Height(r) * level;
            if (part == Plane) {
                const float radius = 6 + planeHover_ - 2 * planePress_;
                const auto ring = D2D1::Ellipse(Point(r.left + Width(r) * h_, y), radius, radius);
                p.rt->DrawEllipse(ring, p.Brush(Rgb(0)), 4);
                p.rt->DrawEllipse(ring, p.Brush(Rgb(0xffffff)), 2);
            } else {
                // The open centre shows the exact sample, even at either end.
                const auto handle = D2D1::RoundedRect({r.left - 3, y - 3, r.right + 3, y + 3}, 3, 3);
                p.rt->DrawRoundedRectangle(handle, p.Brush(Rgb(0, .85f)), 4);
                p.rt->DrawRoundedRectangle(handle, p.Brush(Rgb(0xffffff)), 2);
            }
            if (!enabled) p.Fill(r, Rgb(0x888888, .55f));
        }
    }

private:
    friend struct ColorPickerButton;
    static constexpr float kPlaneWidth = 240, kPad = 12, kBarSlot = 36;
    static constexpr float kLabelWidth = 36, kHexWidth = 120, kCopySize = 32, kCopyGap = 4;
    static constexpr float kInputs = kLabelWidth + kHexWidth + kCopyGap + kCopySize + kPad;
    enum Part { Plane, Value, Alpha };
    Part active_ = Plane;
    bool alpha_, dragging_ = false, changed_ = false;
    bool keyboardFocus_ = false, overPlane_ = false;
    float planeHover_ = 0, planePress_ = 0;
    float PlaneHover() const {
        return Want(hover && overPlane_ && (!dragging_ || active_ == Plane));
    }
    ColorF color_{};
    float h_ = 0, s_ = 0, v_ = 0;

    Segmented *mode_ = nullptr;
    TextBox *fields_[5]{}; // HEX, three components, alpha
    Button *copyHex_ = nullptr;

    float InputWidth(float width) const {
        const float minimum = 2 * kPad + 24 + kBarSlot + (alpha_ ? kBarSlot : 0);
        return mode_ ? std::clamp(width - minimum, 0.f, kInputs) : 0;
    }
    const wchar_t *LabelFor(int index) const {
        static constexpr const wchar_t *labels[][5] = {
            {L"HEX", L"R", L"G", L"B", L"A"}, {L"HEX", L"H\u00b0", L"S%", L"V%", L"A"}
        };
        return labels[mode_->selected][index];
    }
    std::wstring HexText() const {
        auto hex = color_detail::Hex(color_);
        if (!alpha_) hex.resize(7);
        return hex;
    }
    void BuildInputs() {
        preferredHeight = 236;
        mode_ = Add(new Segmented({L"RGB", L"HSV"}, 0, [this](int) {
            for (int i = 1; i <= 3; ++i) fields_[i]->SetAccessibleName(LabelFor(i));
            SyncInputs();
            Invalidate();
        }));
        mode_->SetAccessibleName(L"RGB / HSV");
        for (int i = 0; i < 5; ++i) {
            auto *field = fields_[i] = Add(new TextBox);
            field->SetAccessibleName(LabelFor(i));
            field->onCommit = [this, i](const std::wstring &text) {
                if (!ApplyInput(i, text)) SyncInputs();
            };
            if (i == 0) {
                copyHex_ = Add(new Button(L"", ButtonStyle::Subtle, [this] {
                    if (auto *s = surface(); s && s->hwnd) SetClipboardText(s->hwnd, HexText());
                }));
                copyHex_->glyph = glyph::kCopy;
                copyHex_->SetAccessibleName(L"Copy HEX");
                copyHex_->SetTips(L"Copy HEX");
            }
        }
        SetLayout(new CustomLayout([this](Widget *, const Room &, const RectF &box) {
            const float panel = (std::min)(Width(box), PreferredWidth());
            const float side = InputWidth(panel);
            const float left = box.left + panel - side;
            const float step = std::clamp((Height(box) - 20) / 6, 0.f, 36.f);
            const float height = (std::max)(0.f, step - 4);
            const float width = (std::max)(0.f, side - kPad);
            const float fieldWidth = (std::max)(0.f, width - kLabelWidth);
            const float copyWidth = (std::min)(kCopySize, fieldWidth);
            const float hexWidth = (std::max)(0.f, fieldWidth - copyWidth - kCopyGap);
            mode_->rect = Rect(left, kPad, width, height);
            for (int i = 0; i < 5; ++i)
                fields_[i]->rect = Rect(left + kLabelWidth, kPad + (i + 1) * step, i ? fieldWidth : hexWidth, height);
            copyHex_->rect = Rect(left + width - copyWidth, kPad + step, copyWidth, height);
        }));
        SyncInputs();
    }
    void PaintLabels(const Painter &p) const {
        for (int i = 0; i < (alpha_ ? 5 : 4); ++i) {
            const auto r = fields_[i]->rect;
            p.Text(LabelFor(i), Rect(rect.left + r.left - kLabelWidth, rect.top + r.top, kLabelWidth - 2, Height(r)),
                   p.font->body, p.pal->textSecondary);
        }
    }
    void SyncInputs() {
        if (!mode_) return;
        const bool hsv = mode_->selected == 1;
        const auto hex = HexText();
        fields_[4]->visible = alpha_;
        const float values[] = {0, hsv ? h_ * 360 : color_.r * 255, hsv ? s_ * 100 : color_.g * 255,
                                hsv ? v_ * 100 : color_.b * 255, color_.a * 255};
        for (int i = 0; i < 5; ++i) {
            auto *field = fields_[i];
            const auto value = i ? std::to_wstring(int(values[i] + .5f)) : hex;
            if (field->text != value) field->SetTextRaw(value);
            if (field->focus) field->atFocus = value;
        }
    }
    bool ApplyInput(int index, const std::wstring &text) {
        if (text.empty()) return false;
        auto next = color_;
        if (index == 0) {
            const size_t start = text.front() == L'#' ? 1 : 0;
            const size_t digits = text.size() - start;
            if (digits != 6 && !(alpha_ && digits == 8)) return false;
            unsigned value = 0;
            for (size_t i = start; i < text.size(); ++i) {
                const wchar_t c = text[i];
                value <<= 4;
                if (c >= L'0' && c <= L'9') value += c - L'0';
                else if (c >= L'a' && c <= L'f') value += c - L'a' + 10;
                else if (c >= L'A' && c <= L'F') value += c - L'A' + 10;
                else return false;
            }
            if (digits == 8) {
                next.a = (value & 255) / 255.f;
                value >>= 8;
            }
            next = Rgb(value, next.a);
        } else {
            if (text.size() > 3) return false;
            int value = 0;
            for (wchar_t c : text) {
                if (c < L'0' || c > L'9') return false;
                value = value * 10 + (c - L'0');
            }
            if (index != 4 && mode_->selected == 1) {
                const float limit = index == 1 ? 360.f : 100.f;
                if (value > limit) return false;
                (index == 1 ? h_ : index == 2 ? s_ : v_) = value / limit;
                Publish(color_detail::Hsv(h_, s_, v_, color_.a));
                return true;
            }
            if (value > 255 || (index == 4 && !alpha_)) return false;
            float *channels[] = {&next.r, &next.g, &next.b, &next.a};
            *channels[index - 1] = value / 255.f;
        }
        if (next.r != color_.r || next.g != color_.g || next.b != color_.b) ReadHsv(next);
        Publish(next);
        return true;
    }

    RectF Region(Part part) const {
        // The hovered ring extends nine DIPs past its centre, including its stroke.
        // Keep that space outside the hit regions, including between the plane and bars.
        const float panel = (std::min)(Width(rect), PreferredWidth());
        const float width = panel - InputWidth(panel) - 2 * kPad - kBarSlot - (alpha_ ? kBarSlot : 0);
        if (width <= 0 || Height(rect) <= 2 * kPad || (part == Alpha && !alpha_)) return {};
        const RectF plane = Rect(rect.left + kPad, rect.top + kPad, width, Height(rect) - 2 * kPad);
        if (part == Plane) return plane;
        const float left = plane.right + kPad + (part == Alpha ? kBarSlot : 0);
        return Rect(left, plane.top, kBarSlot - kPad, Height(plane));
    }
    void Assign(ColorF c) {
        color_ = color_detail::Normalize(c);
        if (!alpha_) color_.a = 1;
        ReadHsv(color_);
    }
    void ReadHsv(ColorF color) {
        const auto [r, g, b, a] = color;
        v_ = (std::max)({r, g, b});
        const float delta = v_ - (std::min)({r, g, b});
        // Black has no unique saturation, and grays have no unique hue.
        if (v_ > 0) s_ = delta / v_;
        if (delta == 0) return;
        float sector = v_ == r ? (g - b) / delta : v_ == g ? 2 + (b - r) / delta : 4 + (r - g) / delta;
        h_ = (sector < 0 ? sector + 6 : sector) / 6;
    }
    void Update(float level) {
        auto next = color_;
        if (active_ == Alpha) next.a = level;
        else next = color_detail::Hsv(h_, s_, v_, color_.a);
        Publish(next);
    }
    void Publish(ColorF next) {
        const bool changed = !color_detail::Equal(next, color_);
        color_ = next;
        SyncInputs();
        Invalidate(); // The marker can move even when the result stays black.
        if (!changed) return;
        const bool commit = !dragging_;
        if (!commit) changed_ = true;
        if (onChange) onChange(next);
        if (commit && onCommit) onCommit(next);
    }
};

// A compact swatch that opens the same editor in a page-level flyout.
struct ColorPickerButton : ColorPreview {
    std::function<void(ColorF)> onChange, onCommit;

    explicit ColorPickerButton(ColorF color = Rgb(0xff0000), bool alphaEnabled = false,
                               ColorPickerVariant variant = ColorPickerVariant::Compact)
        : ColorPreview(color), alpha_(alphaEnabled), variant_(variant) {
        if (!alpha_) SetColor(color);
    }
    bool Focusable() const override { return true; }
    int AccessibleType() const override { return UIA_ButtonControlTypeId; }
    int AccessibleExpanded() const override { return Editor() ? 1 : 0; }
    bool AccessibleSetExpanded(bool open) override {
        SetOpen(open);
        return (Editor() != nullptr) == open;
    }
    bool AlphaEnabled() const { return alpha_; }
    void SetAlphaEnabled(bool enable) {
        alpha_ = enable;
        if (auto *editor = Editor()) editor->SetAlphaEnabled(enable);
        SetColor(Color());
    }
    void SetColor(ColorF color) override {
        if (!alpha_) color.a = 1;
        ColorPreview::SetColor(color);
        if (auto *editor = Editor()) editor->SetColor(Color());
    }
    void OnClick() override { SetOpen(true); }
    void SetOpen(bool open) {
        if (auto *editor = Editor()) {
            if (!open) editor->parent->AsLayer()->Close();
            return;
        }
        auto *s = surface();
        if (!open || !enabled || !s || !parent) return;
        auto *page = this->parent;
        while (page->parent) page = page->parent;
        auto *fly = new PickerFlyout();
        fly->SetLayout(new Placement(uid));
        auto *editor = fly->Add(new ColorPicker(Color(), alpha_, variant_));
        if (variant_ == ColorPickerVariant::Compact) editor->preferredHeight = 216;
        if (const auto *label = AccessibleLabel()) editor->SetAccessibleName(label);
        editorId_ = editor->uid;
        // The page owns the flyout. Its opener can disappear before dismissal.
        auto owner = [s, id = uid] {
            return static_cast<ColorPickerButton *>(s->FindUid(s->content.get(), id));
        };
        editor->onChange = [owner](ColorF color) {
            if (auto *button = owner()) {
                button->ColorPreview::SetColor(color);
                if (button->onChange) button->onChange(color);
            }
        };
        editor->onCommit = [owner](ColorF color) {
            if (auto *button = owner(); button && button->onCommit) button->onCommit(color);
        };
        fly->onClose = [owner, s] {
            if (auto *button = owner()) {
                button->editorId_ = 0;
                if (!s->focused && button->enabled && button->visible) s->SetFocusTo(button);
            }
        };
        page->Add(fly);
        s->SetFocusTo(editor);
    }

private:
    struct PickerFlyout : Flyout {
        PickerFlyout() : Flyout({}) {}
        std::vector<Widget *> FocusRing() override {
            std::vector<Widget *> ring{panel};
            if (auto *s = surface()) s->CollectTab(panel, ring);
            return ring;
        }
    };
    bool alpha_;
    ColorPickerVariant variant_;
    int editorId_ = 0;
    ColorPicker *Editor() const {
        auto *s = surface();
        return editorId_ && s ? static_cast<ColorPicker *>(s->FindUid(s->content.get(), editorId_)) : nullptr;
    }
    struct Placement : FlyoutLayout {
        int opener;
        explicit Placement(int id) : opener(id) {}
        void Arrange(const Room &room, const RectF &box) override {
            auto *fly = static_cast<Flyout *>(host());
            auto *s = fly->surface();
            auto *button = s ? static_cast<ColorPickerButton *>(s->FindUid(s->content.get(), opener)) : nullptr;
            if (!button || !button->visible || !button->enabled) {
                fly->Close();
                return;
            }
            if (!fly->Leaving()) {
                const auto bounds = s->DrawnBox(button);
                const auto page = s->DrawnBox(fly->parent);
                auto *editor = static_cast<ColorPicker *>(fly->panel);
                const float hidden = editor->AlphaEnabled() ? 0.f : ColorPicker::kBarSlot;
                const float available = (std::max)(0.f, Width(box) - 2 * gap);
                // Fit the larger variant once so the plane stays put even near the right edge.
                const float full = (std::min)(available, editor->PreferredWidth() + hidden);
                const float left = (std::min)(bounds.left - page.left, box.right - gap - full);
                fly->anchor = Rect(left, bounds.top - page.top, (std::max)(0.f, full - hidden), Height(bounds));
                // Keep the input rows usable when neither side has room for six controls.
                const float sideRoom = (std::max)(fly->anchor.top, Height(box) - fly->anchor.bottom);
                fly->linedUp = button->variant_ == ColorPickerVariant::WithInputs && sideRoom < 216 + 2 * gap;
                if (fly->linedUp) {
                    fly->anchorLine = (fly->anchor.top + fly->anchor.bottom) / 2;
                    fly->panelLine = editor->preferredHeight / 2;
                }
            }
            FlyoutLayout::Arrange(room, box);
        }
    };
};

} // namespace micula
