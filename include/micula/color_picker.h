// Micula / color_picker.h
#pragma once

#include "flyout.h"
#include "popup.h"
#include "button.h"
#include "custom_layout.h"
#include "segmented.h"
#include "text_box.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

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
inline void Gradient(const Painter &p, RectF r, bool horizontal, const GradientStop (&stops)[N]) {
    p.FillLinearGradient(r, Point(r.left, r.top),
        horizontal ? Point(r.right, r.top) : Point(r.left, r.bottom), stops);
}

inline ColorF Hsv(float h, float s, float v, float a) {
    const auto channel = [=](float offset) {
        const float k = std::fmod(offset + h * 6, 6.f);
        return v * (1 - s * Unit((std::min)(k, 4 - k)));
    };
    return {channel(5), channel(3), channel(1), a};
}
// Wheel space has unit radius and screen-oriented axes. Red is at the top.
inline constexpr float tau = 6.28318530718f, inner = .82f, tip = .72f, base = tip * .866025404f;
inline float Hue(float x, float y) {
    const float h = std::atan2(x, -y) / tau;
    return h < 0 ? h + 1 : h;
}
struct Weights { float pure, white, black; };
inline Weights TriangleWeights(float x, float y) {
    const float pure = (tip * .5f - y) / (1.5f * tip);
    return {pure, (1 - pure - x / base) * .5f, (1 - pure + x / base) * .5f};
}
inline PointF TrianglePoint(float s, float v) {
    const float pure = s * v;
    return Point(base * (1 - 2 * v + pure), tip * (.5f - 1.5f * pure));
}
inline bool InTriangle(Weights w) {
    return (std::min)({w.pure, w.white, w.black}) >= -.000001f;
}
// Project a drag outside the equilateral triangle onto its nearest edge.
inline Weights Project(Weights w) {
    if (InTriangle(w)) return w;
    if (w.pure <= w.white && w.pure <= w.black) {
        const float white = Unit(w.white + .5f * w.pure);
        return {0, white, 1 - white};
    }
    if (w.white <= w.black) {
        const float pure = Unit(w.pure + .5f * w.white);
        return {pure, 0, 1 - pure};
    }
    const float pure = Unit(w.pure + .5f * w.black);
    return {pure, 1 - pure, 0};
}

// Over a solid hue, premultiplied gray = white weight and alpha = 1 - pure
// weight. The same mask works at every hue, including while the ring is dragged.
inline std::shared_ptr<const ImagePixels> MakeWheelLayer(bool triangle) {
    constexpr int n = 512;
    auto pixels = std::make_shared<ImagePixels>();
    pixels->width = pixels->height = n;
    pixels->bytes.resize(n * n * 4);
    for (int row = 0; row < n; ++row) {
        for (int col = 0; col < n; ++col) {
            const float x = (2.f * col + 1) / n - 1, y = (2.f * row + 1) / n - 1;
            auto *dst = pixels->bytes.data() + (row * n + col) * 4;
            if (!triangle) {
                const float r = std::sqrt(x*x + y*y);
                const float coverage = Unit(.5f + (std::min)(1 - r, r - inner) * (n / 2));
                if (coverage == 0) continue;
                const auto hue = Hsv(Hue(x, y), 1, 1, 1);
                const float scale = coverage * 255;
                dst[0] = std::uint8_t(hue.b * scale + .5f);
                dst[1] = std::uint8_t(hue.g * scale + .5f);
                dst[2] = std::uint8_t(hue.r * scale + .5f);
                dst[3] = std::uint8_t(scale + .5f);
            } else {
                const auto w = TriangleWeights(x, y);
                const float edge = (std::min)({w.pure, w.white, w.black});
                const float scale = 255 * Unit(.5f + edge * 1.5f * tip * (n / 2));
                dst[3] = std::uint8_t(Unit(1 - w.pure) * scale + .5f);
                dst[0] = dst[1] = dst[2] = (std::min)(dst[3], std::uint8_t(Unit(w.white) * scale + .5f));
            }
        }
    }
    return pixels;
}
inline const std::shared_ptr<const ImagePixels> &TriangleMask() {
    static const auto mask = MakeWheelLayer(true);
    return mask;
}
inline const std::shared_ptr<const ImagePixels> &HueRing() {
    static const auto ring = MakeWheelLayer(false);
    return ring;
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
enum class ColorPickerLayout { HueSaturation, SaturationValue, WheelTriangle, WheelSquare };
enum class ColorPickerHost { Layer, Popup };

struct ColorPicker : Widget {
    std::function<void(ColorF)> onChange, onCommit;
    float preferredHeight = 180;

    explicit ColorPicker(ColorF color = Rgb(0xff0000), bool alphaEnabled = false,
                         ColorPickerVariant variant = ColorPickerVariant::Compact,
                         ColorPickerLayout layoutKind = ColorPickerLayout::HueSaturation)
        : kind_(layoutKind), alpha_(alphaEnabled) {
        Assign(color);
        if (variant == ColorPickerVariant::WithInputs) BuildInputs();
    }

    ColorF Color() const { return color_; }
    bool AlphaEnabled() const { return alpha_; }
    bool TriangleFollowsHue() const { return followHue_; }
    void SetTriangleFollowsHue(bool follow) {
        followHue_ = follow;
        Invalidate();
    }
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
    float PreferredWidth(const Fonts *fonts = nullptr) const {
        return NaturalWidth(Inputs(fonts));
    }
    micula::Want Measure(const Room &room) const override {
        const auto metrics = Inputs(room.fonts);
        const float natural = NaturalWidth(metrics);
        float width = room.width > 0 ? (std::min)(room.width, natural) : natural;
        const bool below = Below(width, metrics);
        if (below) width = (std::min)(width, BelowWidth(metrics));
        return micula::Want(Axis::Fixed(width), Axis::Fixed(preferredHeight + (below ? kBottom : 0)));
    }
    bool Focusable() const override { return true; }
    void OnPointerMove(float x, float y) override {
        const bool over = Hit(Plane, x, y);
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
        for (auto part : {Plane, Selector, Alpha}) {
            if (!Hit(part, x, y)) continue;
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
        const float beforeH = h_, beforeS = s_, beforeV = v_;
        if (IsWheel() && active_ == Selector) {
            const auto at = WheelPoint(r, x, y);
            if (at.x == 0 && at.y == 0) return;
            h_ = color_detail::Hue(at.x, at.y);
        } else if (Triangle() && active_ == Plane) {
            const auto w = color_detail::Project(TriangleAt(r, x, y));
            v_ = color_detail::Unit(1 - w.black);
            if (v_ > 0) s_ = color_detail::Unit(w.pure / v_);
        } else if (active_ == Plane) {
            const float across = color_detail::Unit((x - r.left) / Width(r));
            if (IsHS()) { h_ = across; s_ = level; }
            else { s_ = across; v_ = level; }
        } else if (active_ == Selector) {
            if (IsHS()) v_ = level;
            else h_ = level;
        }
        if (active_ != Alpha && h_ == beforeH && s_ == beforeS && v_ == beforeV) return;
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
        active_ = active_ == Plane ? Selector : active_ == Selector && alpha_ ? Alpha : Plane;
        Invalidate();
    }
    bool OnKey(KeyCode key) override {
        if (!enabled || dragging_) return false;
        const bool horizontal = key == Key::Left || key == Key::Right;
        if (!horizontal && key != Key::Up && key != Key::Down && key != Key::Home && key != Key::End)
            return false;
        keyboardFocus_ = true;
        float level = color_.a;
        float &channel = active_ == Alpha ? level : active_ == Selector ? (IsHS() ? v_ : h_) :
                         IsHS() ? (horizontal ? h_ : s_) : (horizontal ? s_ : v_);
        const float before = channel;
        const float step = &channel == &h_ ? 1.f / 360 : 1.f / 255;
        if (key == Key::Home) channel = 0;
        else if (key == Key::End) channel = 1;
        else {
            channel += key == Key::Left || key == Key::Down ? -step : step;
            if (IsWheel() && active_ == Selector) channel -= std::floor(channel);
            else channel = color_detail::Unit(channel);
        }
        if (before != channel) Update(level);
        return true;
    }

    void Paint(const Painter &p) override {
        if (Width(rect) <= 0 || Height(rect) <= 0) return;
        if (mode_) PaintLabels(p);
        const auto plane = Region(Plane), selector = Region(Selector);
        if (Width(plane) <= 0 || Height(plane) <= 0) return;
        const auto pure = color_detail::Hsv(h_, 1, 1, 1);
        if (IsWheel()) {
            p.DrawPixels(selector, color_detail::HueRing());
        } else {
            const auto rainbow = IsHS() ? plane : selector;
            p.FillLinearGradient(rainbow, Point(rainbow.left, IsHS() ? rainbow.top : rainbow.bottom),
                Point(IsHS() ? rainbow.right : rainbow.left, rainbow.top), {
                    {0, Rgb(0xff0000)}, {1.f/6, Rgb(0xffff00)}, {2.f/6, Rgb(0x00ff00)},
                    {.5f, Rgb(0x00ffff)}, {4.f/6, Rgb(0x0000ff)}, {5.f/6, Rgb(0xff00ff)}, {1, Rgb(0xff0000)}});
        }
        if (IsHS()) {
            color_detail::Gradient(p, plane, false, {{0, Rgb(0xffffff, 0)}, {1, Rgb(0xffffff)}});
            color_detail::Gradient(p, selector, false, {{0, color_detail::Hsv(h_, s_, 1, 1)}, {1, Rgb(0)}});
        } else if (!Triangle()) {
            color_detail::Gradient(p, plane, true, {{0, Rgb(0xffffff)}, {1, pure}});
            color_detail::Gradient(p, plane, false, {{0, Rgb(0, 0)}, {1, Rgb(0)}});
        }
        if (alpha_) {
            const auto bar = Region(Alpha);
            color_detail::Checker(p, bar);
            auto opaque = color_, clear = color_;
            opaque.a = 1;
            clear.a = 0;
            color_detail::Gradient(p, bar, false, {{0, opaque}, {1, clear}});
        }
        for (auto part : {Plane, Selector, Alpha}) {
            if (part == Alpha && !alpha_) break;
            const auto r = Region(part);
            const bool focused = (keyboardFocus_ || ShowFocusRing()) && part == active_;
            if (IsWheel() && part == Selector) {
                const auto center = At(r, 0, 0);
                const float radius = Width(r) / 2;
                if (focused) p.StrokeEllipse(center.x, center.y, radius + 4, radius + 4, p.pal->accent, 2);
                const float angle = h_ * color_detail::tau;
                Marker(p, At(r, .91f * std::sin(angle), -.91f * std::cos(angle)), radius * .066f);
                if (!enabled) p.FillEllipse(center.x, center.y, radius, radius, Rgb(0x888888, .55f));
                continue;
            }
            if (Triangle() && part == Plane) {
                PaintTriangle(p, r, pure, focused);
                continue;
            }
            p.StrokeRound(r, 0, p.pal->controlStroke);
            if (focused) p.StrokeRound({r.left - 5, r.top - 5, r.right + 5, r.bottom + 5}, 5, p.pal->accent, 2);
            if (part == Plane) {
                const auto pos = Point(r.left + Width(r) * (IsHS() ? h_ : s_), r.bottom - Height(r) * (IsHS() ? s_ : v_));
                Marker(p, pos, 6 + planeHover_ - 2 * planePress_);
            } else {
                const float level = part == Alpha ? color_.a : IsHS() ? v_ : h_;
                const float y = r.bottom - Height(r) * level;
                // StrokeRound draws inside its bounds. Both outlines share a centre line.
                p.StrokeRound({r.left - 5, y - 5, r.right + 5, y + 5}, 5, Rgb(0, .85f), 4);
                p.StrokeRound({r.left - 4, y - 4, r.right + 4, y + 4}, 4, Rgb(0xffffff), 2);
            }
            if (!enabled && !(IsWheel() && part == Plane)) p.Fill(r, Rgb(0x888888, .55f));
        }
    }

private:
    void PaintTriangle(const Painter &p, RectF r, ColorF pure, bool focused) const {
        const auto saved = p.Save();
        const auto center = At(r, 0, 0);
        if (followHue_) p.Rotate(h_ * 360, center.x, center.y);
        const auto top = At(r, 0, -color_detail::tip);
        const auto left = At(r, -color_detail::base, color_detail::tip / 2);
        const auto right = At(r, color_detail::base, color_detail::tip / 2);
        p.FillTriangle(top, left, right, pure);
        p.DrawPixels(r, color_detail::TriangleMask());
        if (focused) {
            for (auto edge : {std::pair{top, left}, std::pair{left, right}, std::pair{right, top}})
                p.Line(edge.first.x, edge.first.y, edge.second.x, edge.second.y, p.pal->accent, 2);
        }
        const auto sv = color_detail::TrianglePoint(s_, v_);
        Marker(p, At(r, sv.x, sv.y), 6 + planeHover_ - 2 * planePress_);
        p.Restore(saved);
    }
    static void Marker(const Painter &p, PointF at, float radius) {
        p.StrokeEllipse(at.x, at.y, radius, radius, Rgb(0), 4);
        p.StrokeEllipse(at.x, at.y, radius, radius, Rgb(0xffffff), 2);
    }
    friend struct ColorPickerButton;
    static constexpr float kPlaneWidth = 240, kPad = 12, kBarSlot = 36;
    static constexpr float kLabelWidth = 36, kHexWidth = 120, kCopySize = 32, kCopyGap = 4;
    static constexpr float kBottom = 132;
    struct InputMetrics {
        float label = kLabelWidth, hex = kHexWidth, number = 56;
        float Width() const {
            return kPad + (std::max)(label + hex + kCopyGap + kCopySize, 2 * (label + number) + 8);
        }
    };
    InputMetrics metrics_;
    bool below_ = false;
    float bottom_ = 0;
    enum Part { Plane, Selector, Alpha };
    ColorPickerLayout kind_;
    bool followHue_ = false;
    bool IsHS() const { return kind_ == ColorPickerLayout::HueSaturation; }
    bool Triangle() const { return kind_ == ColorPickerLayout::WheelTriangle; }
    bool IsWheel() const { return Triangle() || kind_ == ColorPickerLayout::WheelSquare; }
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

    float PickerWidth() const {
        const float picker = IsWheel() ? preferredHeight : 2 * kPad + kPlaneWidth + kBarSlot;
        return picker + (alpha_ ? kBarSlot : 0);
    }
    float NaturalWidth(InputMetrics metrics) const {
        return PickerWidth() + (mode_ ? metrics.Width() : 0);
    }
    float BelowWidth(InputMetrics metrics) const {
        return (std::max)(PickerWidth(), metrics.Width() + kPad);
    }
    InputMetrics Inputs(const Fonts *fonts) const {
        if (!mode_ || !fonts) return metrics_;
        InputMetrics m;
        for (const auto *label : {L"HEX", L"H\u00b0", L"S%", L"V%", L"A", L"R", L"G", L"B"})
            m.label = (std::max)(m.label, std::ceil(fonts->Measure(fonts->body, label)) + 6);
        // Reserve eight digits even when alpha is hidden. Include the TextBox padding and caret.
        const auto format = fields_[0]->TextFont(*fonts);
        float widest = 0;
        for (wchar_t c : std::wstring_view(L"0123456789"))
            widest = (std::max)(widest, fonts->Measure(format, std::wstring(1, c)));
        m.number = (std::max)(m.number, std::ceil(3 * widest) + 24);
        for (wchar_t c : std::wstring_view(L"ABCDEF"))
            widest = (std::max)(widest, fonts->Measure(format, std::wstring(1, c)));
        m.hex = (std::max)(m.hex, std::ceil(fonts->Measure(format, L"#") + 8 * widest) + 24);
        return m;
    }
    bool Below(float width, InputMetrics m) const {
        const float minPicker = 2 * kPad + (IsWheel() ? 128.f : 96.f + kBarSlot);
        return mode_ && width < m.Width() + minPicker + (alpha_ ? kBarSlot : 0);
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
                copyHex_->icon = glyph::kCopy;
                copyHex_->SetAccessibleName(L"Copy HEX");
                copyHex_->SetTips(L"Copy HEX");
            }
        }
        SetLayout(new CustomLayout([this](Widget *, const Room &room, const RectF &box) {
            metrics_ = Inputs(room.fonts);
            const float panel = (std::min)(Width(box), PreferredWidth());
            below_ = Below(panel, metrics_);
            bottom_ = below_ ? std::clamp(Height(box) - 72, 0.f, kBottom) : 0;
            if (below_) {
                ArrangeBelow((std::min)(panel, BelowWidth(metrics_)), Height(box));
                return;
            }
            const float side = metrics_.Width();
            const float left = box.left + panel - side;
            const float step = (std::max)(0.f, (Height(box) - 2 * kPad + 4) / 4);
            const float height = std::clamp(step - 4, 0.f, 32.f);
            const float top = kPad + (step - height - 4) / 2;
            const float width = side - kPad;
            mode_->rect = Rect(left, top, width, height);
            fields_[0]->rect = Rect(left + metrics_.label, top + step, metrics_.hex, height);
            copyHex_->rect = Rect(fields_[0]->rect.right + kCopyGap, top + step, kCopySize, height);
            for (int i = 0; i < 4; ++i) {
                const float x = i % 2 ? left + width - metrics_.number : left + metrics_.label;
                fields_[i + 1]->rect = Rect(x, top + (2 + i / 2) * step, metrics_.number, height);
            }
        }));
        SyncInputs();
    }
    void ArrangeBelow(float panel, float height) {
        const float top = height - bottom_;
        const float available = (std::max)(0.f, panel - 2 * kPad);
        const float row = (std::max)(0.f, (bottom_ - kPad - 24) / 3);
        const float h = (std::max)(0.f, row - 4);
        mode_->rect = Rect(kPad, top, available, h);
        const float copy = (std::min)(kCopySize, available);
        const float input = (std::max)(0.f, available - copy - kCopyGap);
        const float label = input >= metrics_.label + metrics_.hex ? metrics_.label : 0;
        fields_[0]->rect = Rect(kPad + label, top + row, (std::min)(input - label, metrics_.hex), h);
        copyHex_->rect = Rect(fields_[0]->rect.right + kCopyGap, top + row, copy, h);
        const int count = alpha_ ? 4 : 3;
        const float number = std::clamp((available - 4 * (count - 1)) / count, 0.f, metrics_.number);
        const float step = (available - number) / (count - 1);
        for (int i = 0; i < count; ++i)
            fields_[i + 1]->rect = Rect(kPad + i * step, top + row * 2 + 20, number, h);
    }
    void PaintLabels(const Painter &p) const {
        for (int i = 0; i < (alpha_ ? 5 : 4); ++i) {
            const auto r = fields_[i]->rect;
            if (below_ && i == 0 && r.left == kPad) continue;
            const auto label = below_ && i ? Rect(rect.left + r.left, rect.top + r.top - 20, Width(r), 20)
                : Rect(rect.left + r.left - metrics_.label, rect.top + r.top, metrics_.label - 2, Height(r));
            p.Text(LabelFor(i), label, p.font->body, p.pal->textSecondary);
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

    static PointF At(RectF box, float x, float y) {
        return Point(box.left + (1 + x) * Width(box) * .5f, box.top + (1 + y) * Height(box) * .5f);
    }
    static PointF WheelPoint(RectF box, float x, float y) {
        return Point(2 * (x - box.left) / Width(box) - 1, 2 * (y - box.top) / Height(box) - 1);
    }
    color_detail::Weights TriangleAt(RectF r, float x, float y) const {
        const auto at = WheelPoint(r, x, y);
        if (!followHue_) return color_detail::TriangleWeights(at.x, at.y);
        const float angle = h_ * color_detail::tau;
        const float c = std::cos(angle), s = std::sin(angle);
        return color_detail::TriangleWeights(at.x * c + at.y * s, at.y * c - at.x * s);
    }
    bool Hit(Part part, float x, float y) const {
        const auto r = Region(part);
        if (!Inside(r, x, y)) return false;
        if (!IsWheel() || part == Alpha || (part == Plane && !Triangle())) return true;
        if (part == Plane) return color_detail::InTriangle(TriangleAt(r, x, y));
        const auto at = WheelPoint(r, x, y);
        const float d = at.x * at.x + at.y * at.y;
        return d >= color_detail::inner * color_detail::inner && d <= 1;
    }
    RectF Region(Part part) const {
        // The hovered ring extends nine DIPs past its centre, including its stroke.
        // Keep that space outside the hit regions, including between the plane and bars.
        const float panel = (std::min)(Width(rect), PreferredWidth());
        const float side = mode_ && !below_ ? metrics_.Width() : 0;
        const float width = (std::min)(IsWheel() ? preferredHeight - 2 * kPad : kPlaneWidth,
            panel - side - 2 * kPad - (IsWheel() ? 0 : kBarSlot) - (alpha_ ? kBarSlot : 0));
        const float height = Height(rect) - bottom_ - 2 * kPad;
        if (width <= 0 || height <= 0 || (part == Alpha && !alpha_)) return {};
        const RectF plane = Rect(rect.left + kPad, rect.top + kPad, width, height);
        if (IsWheel()) {
            if (part == Alpha) return Rect(plane.right + kPad, plane.top, kBarSlot - kPad, Height(plane));
            const float size = (std::min)(width, Height(plane)) * (part == Plane && !Triangle() ? .5f : 1.f);
            return Rect(plane.left + (width - size) / 2, plane.top + (Height(plane) - size) / 2, size, size);
        }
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

// A swatch can open the same editor inside the page or in its own popup.
struct ColorPickerButton : ColorPreview {
    std::function<void(ColorF)> onChange, onCommit;

    explicit ColorPickerButton(ColorF color = Rgb(0xff0000), bool alphaEnabled = false,
                               ColorPickerVariant variant = ColorPickerVariant::Compact,
                               ColorPickerLayout layoutKind = ColorPickerLayout::HueSaturation,
                               ColorPickerHost presentation = ColorPickerHost::Layer)
        : ColorPreview(color), alpha_(alphaEnabled), variant_(variant), kind_(layoutKind), presentation_(presentation) {
        if (!alpha_) SetColor(color);
    }
    ~ColorPickerButton() override {
        // A notification from the popup can remove the swatch on the other surface.
        // Keep the popup alive through the rest of its native message.
        if (popup_ && popup_->dispatchDepth && popup_->ownerWindow)
            Post(popup_->ownerWindow, [hold = popup_] {});
    }
    bool Focusable() const override { return true; }
    AccessibleRole DescribeRole() const override { return AccessibleRole::Button; }
    int AccessibleExpanded() const override { return Editor() ? 1 : 0; }
    bool AccessibleSetExpanded(bool open) override {
        SetOpen(open);
        return (Editor() != nullptr) == open;
    }
    bool AlphaEnabled() const { return alpha_; }
    ColorPickerHost Presentation() const { return presentation_; }
    void SetPresentation(ColorPickerHost presentation) {
        if (presentation == presentation_) return;
        SetOpen(false);
        presentation_ = presentation;
    }
    bool TriangleFollowsHue() const { return followHue_; }
    void SetTriangleFollowsHue(bool follow) {
        followHue_ = follow;
        if (auto *editor = Editor()) editor->SetTriangleFollowsHue(follow);
    }
    void SetAlphaEnabled(bool enable) {
        if (enable == alpha_) return;
        alpha_ = enable;
        if (auto *editor = Editor()) editor->SetAlphaEnabled(enable);
        SetColor(Color());
        if (popup_ && popup_->Shown()) popup_->Position(*this);
    }
    void SetColor(ColorF color) override {
        if (!alpha_) color.a = 1;
        ColorPreview::SetColor(color);
        if (auto *editor = Editor()) editor->SetColor(Color());
    }
    void OnClick() override { SetOpen(true); }
    void SetOpen(bool open) {
        if (auto *editor = Editor()) {
            if (!open) {
                if (presentation_ == ColorPickerHost::Popup) {
                    auto popup = popup_;
                    popup->Dismiss();
                }
                else editor->parent->AsLayer()->Close();
            }
            return;
        }
        auto *s = surface();
        if (!open || !enabled || !s || !parent) return;
        const bool native = presentation_ == ColorPickerHost::Popup;
        if (native && !s->hwnd) return;
        if (native && !popup_) popup_ = std::make_shared<PickerPopup>();
        auto *fly = native ? nullptr : new PickerFlyout();
        if (fly) fly->SetLayout(new Placement(uid));
        auto *editor = native ? popup_->editor : nullptr;
        if (!editor) {
            editor = new ColorPicker(Color(), alpha_, variant_, kind_);
            if (native) popup_->editor = popup_->Add(editor);
            else fly->Add(editor);
        }
        editor->SetAlphaEnabled(alpha_);
        editor->SetColor(Color());
        editor->SetTriangleFollowsHue(followHue_);
        if (variant_ == ColorPickerVariant::Compact) editor->preferredHeight = 216;
        if (const auto *label = AccessibleLabel()) editor->SetAccessibleName(label);
        if (fly) editorId_ = editor->uid;
        // The page owns the flyout. Its opener can disappear before dismissal.
        auto owner = [s, id = uid] {
            return static_cast<ColorPickerButton *>(s->FindUid(s->content.get(), id));
        };
        editor->onChange = [owner](ColorF color) {
            if (auto *button = owner()) {
                button->ColorPreview::SetColor(color);
                if (auto notify = button->onChange) notify(color);
            }
        };
        editor->onCommit = [owner](ColorF color) {
            if (auto *button = owner()) {
                if (auto notify = button->onCommit) notify(color);
            }
        };
        if (native) {
            auto popup = popup_;
            popup->Position(*this);
            return;
        }
        fly->onClose = [owner, s] {
            if (auto *button = owner()) {
                button->editorId_ = 0;
                if (!s->focused && button->enabled && button->visible) s->SetFocusTo(button);
            }
        };
        auto *page = parent;
        while (page->parent) page = page->parent;
        page->Add(fly);
        s->SetFocusTo(editor);
    }

private:
    struct PanelSize { float width, height, full; };
    static PanelSize Fit(const ColorPicker &editor, const Fonts &fonts, float available) {
        const float hidden = editor.AlphaEnabled() ? 0.f : ColorPicker::kBarSlot;
        const auto want = editor.Measure({&fonts, &PlatformSpec(), (std::max)(1.f, available - hidden), 0});
        return {want.w.size, want.h.size, want.w.size + hidden};
    }
    struct PickerPopup : Popup {
        static constexpr float kRadius = 8, kReach = 14, kDrop = 4;
        static constexpr int kMargin = int(kReach + kDrop);
        static RectF PanelBox(RectF box) {
            return {box.left + kMargin, box.top + kMargin, box.right - kMargin, box.bottom - kMargin};
        }
        struct Panel : View {
            void Paint(const Painter &p) override {
                const auto box = PanelBox(rect);
                p.Shadow(box, kRadius, 1.f, kReach, kDrop);
                p.FillRound(box, kRadius, p.pal->flyoutBg);
                p.StrokeRound(box, kRadius, p.pal->flyoutStroke);
            }
        };
        ColorPicker *editor = nullptr;
        Window *ownerWindow = nullptr;
        bool closing = false;
        PickerPopup() {
            content.reset(new Panel());
            content->host = this;
            SetLayout(new CustomLayout([this](Widget *, const Room &, const RectF &box) {
                if (editor) editor->rect = PanelBox(box);
            }));
        }
        const wchar_t *ClassName() const override { return L"Micula.ColorPickerPopup"; }
        bool OnHitTest(POINT screen, LRESULT &out) override {
            ScreenToClient(hwnd, &screen);
            const auto box = PanelBox(RootBox());
            const float x = screen.x / scale(), y = screen.y / scale();
            const float dx = (std::max)({box.left + kRadius - x, x - box.right + kRadius, 0.f});
            const float dy = (std::max)({box.top + kRadius - y, y - box.bottom + kRadius, 0.f});
            out = dx * dx + dy * dy <= kRadius * kRadius ? HTCLIENT : HTTRANSPARENT;
            return true;
        }
        void Position(ColorPickerButton &button) {
            auto *owner = button.surface();
            ownerWindow = owner->AsWindow();
            const RECT anchor = owner->ScreenBox(&button);
            const POINT at{(anchor.left + anchor.right) / 2, (anchor.top + anchor.bottom) / 2};
            const UINT monitorDpi = dpiapi::ForPoint(at);
            const float scaleFactor = monitorDpi / 96.f;
            MONITORINFO info{sizeof(info)};
            if (!GetMonitorInfoW(MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST), &info)) return;
            const auto work = info.rcWork;
            constexpr float gap = FlyoutLayout::kGap;
            constexpr float edge = gap + kMargin;
            const float left = work.left / scaleFactor + edge, right = work.right / scaleFactor - edge;
            const float top = work.top / scaleFactor + edge, bottom = work.bottom / scaleFactor - edge;
            const auto size = Fit(*editor, owner->fonts, std::floor(right - left));
            const int width = int(std::ceil(size.width)), height = int((std::min)(size.height, bottom - top));
            const float x = (std::max)(left, (std::min)(anchor.left / scaleFactor, right - size.full));
            float y = anchor.bottom / scaleFactor + gap;
            if (y + height > bottom) y = anchor.top / scaleFactor - gap - height;
            y = (std::max)(top, (std::min)(y, bottom - height));
            // Anchor the visible panel. Only the native window includes the shadow.
            const int px = int(std::round(x)) - kMargin, py = int(std::round(y)) - kMargin;
            const int outerW = width + 2 * kMargin, outerH = height + 2 * kMargin;
            const bool opening = !Shown();
            if (opening) {
                Arrive();
                if (!owner->app) {
                    arrive.Set(1);
                    content->opacity = 1;
                }
            }
            if (!hwnd) {
                if (!Show(px, py, outerW, outerH, monitorDpi)) return;
                SetWindowLongPtrW(hwnd, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(owner->hwnd));
            } else {
                dpi = monitorDpi;
                Place(px, py, outerW, outerH);
                if (opening) ShowWindow(hwnd, SW_SHOW);
            }
            if (owner->app && !app) owner->app->Add(*this);
            if (opening) {
                showFocusRing = owner->showFocusRing;
                SetFocusTo(editor);
                SetFocus(hwnd);
            }
            ArrangeTree();
            Invalidate();
        }
        void Dismiss() {
            if (closing || !Shown()) return;
            closing = true;
            CancelCapture();
            SetFocusTo(nullptr);
            HoverTo(nullptr);
            Hide();
            closing = false;
        }
        bool OnMessage(UINT msg, WPARAM key, LPARAM) override {
            switch (msg) {
            case WM_NCDESTROY:
                if (app) app->Remove(*this);
                hwnd = nullptr;
                return false;
            case WM_ACTIVATE:
                if (LOWORD(key) == WA_INACTIVE) Dismiss();
                return false;
            case WM_CLOSE:
                Dismiss();
                return true;
            case WM_CHAR:
            case WM_IME_CHAR:
                if (focused && key >= 32 && key != 127 && focused->OnChar(wchar_t(key))) WakeCaret();
                return true;
            case WM_KEYDOWN:
                if (key == Key::Escape) { Dismiss(); return true; }
                if (focused && focused->OnKey(key)) { WakeCaret(); Invalidate(); return true; }
                if (key == Key::Tab) {
                    std::vector<Widget *> ring;
                    CollectTab(content.get(), ring);
                    if (ring.empty()) return true;
                    const auto found = std::find(ring.begin(), ring.end(), focused);
                    const bool reverse = KeyDown(Key::Shift);
                    const auto index = found == ring.end() ? (reverse ? 0 : ring.size() - 1) : size_t(found - ring.begin());
                    showFocusRing = true;
                    SetFocusTo(ring[(index + (reverse ? ring.size() - 1 : 1)) % ring.size()]);
                } else if (focused && (key == Key::Space || key == Key::Enter)) focused->OnActivate();
                else return false;
                Invalidate();
                return true;
            }
            return false;
        }
    };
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
    ColorPickerLayout kind_;
    ColorPickerHost presentation_;
    std::shared_ptr<PickerPopup> popup_;
    bool followHue_ = false;
    int editorId_ = 0;
    ColorPicker *Editor() const {
        if (presentation_ == ColorPickerHost::Popup)
            return popup_ && popup_->Shown() ? popup_->editor : nullptr;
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
                const float available = (std::max)(0.f, Width(box) - 2 * gap);
                // Fit the larger variant once so the plane stays put even near the right edge.
                const auto size = Fit(*editor, *room.fonts, available);
                const float left = (std::min)(bounds.left - page.left, box.right - gap - size.full);
                fly->anchor = Rect(left, bounds.top - page.top, size.width, Height(bounds));
                // Keep the input rows usable when neither side has room for six controls.
                const float sideRoom = (std::max)(fly->anchor.top, Height(box) - fly->anchor.bottom);
                fly->linedUp = button->variant_ == ColorPickerVariant::WithInputs && sideRoom < size.height + 2 * gap;
                if (fly->linedUp) {
                    fly->anchorLine = (fly->anchor.top + fly->anchor.bottom) / 2;
                    fly->panelLine = size.height / 2;
                }
            }
            FlyoutLayout::Arrange(room, box);
        }
    };
};

} // namespace micula
