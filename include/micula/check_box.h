// Micula / check_box.h

#pragma once

#include "window.h"
#include "glyphs.h"   // the check mark

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <functional>
#include <string>
#include <vector>

namespace micula {


namespace detail {
inline void PaintCheckMark(const Painter &p, RectF box, float k, bool enabled, D2D1_COLOR_F off,
                           D2D1_COLOR_F on, D2D1_COLOR_F tick, float opacity = 1.0f) {
    const auto &c = *p.pal;
    p.FillRound(box, 3.0f, Fade(enabled ? Mix(off, on, k) : c.controlBg, opacity));
    // Fade the outline as the fill appears to avoid a second edge.
    if (k < 1.0f)
        p.StrokeRound(box, 3.0f, Fade(enabled ? c.controlStroke : c.controlBg, (1.0f - k) * opacity));
    if (k > 0.0f)
        p.Text(glyph::kCheck, {box.left + 2, box.top, box.right, box.bottom},
               p.font->icon, Fade(tick, k * opacity));
}
} // namespace detail

struct CheckBox : Widget {
private:
    detail::ControlText label_, detail_;
public:
    const std::wstring &GetLabel() const { return label_.Get(LanguageContext()); }
    void SetLabel(micula::Text value) {
        label_.Set(std::move(value));
        InvalidateLayout();
        Invalidate();
    }
    const std::wstring &GetDetail() const { return detail_.Get(LanguageContext()); }
    void SetDetail(micula::Text value) {
        detail_.Set(std::move(value));
        InvalidateLayout();
        Invalidate();
    }
    bool  checked = false;
    bool  readOnly = false;          // shows a state rather than taking one
    std::function<void(bool)> onChange;
    // The box filling and the tick arriving, rather than both appearing between two
    // frames. WinUI's checkbox animates its glyph in; this is that, one storyboard at
    // ControlFastAnimationDuration.
    motion::Track checkT;

    CheckBox(micula::Text text, bool on, std::function<void(bool)> f)
        : label_(std::move(text)), checked(on), onChange(std::move(f)),
          checkT(on ? 1.0f : 0.0f) {}

    // **The state is the page's to set, and nobody else's.** A read-only box takes no click, no
    // Space and no Enter -- all three land in `OnClick` -- and a screen reader's `Toggle` is
    // refused rather than answered and quietly ignored. The difference from `enabled = false` is
    // in `Paint`: the *label* stays at full strength, so a page showing a state somebody else owns
    // -- a log level, a value read back from a device -- is not left with a greyed row. `checked`
    // is still the page's field, the way `SetText` is a read-only field's.
    void SetReadOnly(bool on) {
        readOnly = on;
        Invalidate();
    }

    // The box, the gap after it, and whichever of the two lines is wider.
    micula::Want Measure(const Room &room) const override {
        const Fonts *f = room.fonts;
        const float text = (std::max)(f->Measure(f->body, GetLabel()), f->Measure(f->caption, GetDetail()));
        return micula::Want(Axis::Content(20.0f + 12.0f + text),
                            Axis::Fixed(room.spec->controlH));
    }

    bool Focusable() const override { return true; }
    void OnClick() override {
        if (!enabled || readOnly) return;
        checked = !checked;
        if (onChange) onChange(checked);
    }

    // What it is to a screen reader: a labelled check box, and the state it is showing. `checked`
    // rather than the animated fill, so a client is told what was decided and not what is still
    // crossing -- see the UIA section of window.h.
    const wchar_t *AccessibleName() const override { return GetLabel().c_str(); }
    AccessibleRole DescribeRole() const override { return AccessibleRole::CheckBox; }
    int AccessibleToggle() const override { return checked ? 1 : 0; }
    // Whether a client may press it, which is the one question the Toggle pattern asks before it
    // acts: a read-only box is refused rather than told yes, called, and left where it was.
    bool AccessibleWritable() const override { return !readOnly; }
    bool Animating() const override {
        return Widget::Animating() || checkT.Wants(checked ? 1.0f : 0.0f);
    }
    void Tick(float dt) override {
        Widget::Tick(dt);
        checkT.To(checked ? 1.0f : 0.0f);
        checkT.Step(dt, motion::kFast);
    }

    void Paint(const Painter &p) override {
        const Palette &c = *p.pal;
        const float side = 20.0f;
        const float y = rect.top + (Height(rect) - side) / 2;
        const D2D1_RECT_F box = { rect.left, y, rect.left + side, y + side };

        // **A read-only box answers nobody**, so the hover and press washes are mixed in for a box
        // that takes a press and for nothing else: what a read-only one draws is the state, and
        // nothing about where the pointer is. Checked, it takes Fluent's own pair for a disabled
        // accent -- the fill a disabled accent button has, and the text that reads on it -- which
        // is a box showing a decision without offering to take one.
        const bool live = enabled && !readOnly;
        const D2D1_COLOR_F off  = live ? Mix(c.controlBg, c.controlBgHover, hoverT) : c.controlBg;
        const D2D1_COLOR_F on   = live
            ? Mix(Mix(c.accent, c.accentHover, hoverT), c.accentPressed, pressT) : c.accentDisabled;
        const D2D1_COLOR_F tick = !enabled ? c.textDisabled
                                           : (readOnly ? c.accentTextDisabled : c.accentText);
        detail::PaintCheckMark(p, box, checkT.value, enabled, off, on, tick);
        if (ShowFocusRing()) {
            p.StrokeRound(FocusRingBox(rect, 2.0f, 1.0f), 5.0f, c.textPrimary, 2.0f);
        }

        const D2D1_COLOR_F fg = enabled ? c.textPrimary : c.textDisabled;
        const float tx = rect.left + side + 12;
        if (GetDetail().empty()) {
            p.Text(GetLabel(), { tx, rect.top, rect.right, rect.bottom }, p.font->body, fg);
        } else {
            const float half = Height(rect) / 2;
            p.Text(GetLabel(), { tx, rect.top, rect.right, rect.top + half }, p.font->body, fg);
            p.Text(GetDetail(), { tx, rect.top + half, rect.right, rect.bottom },
                   p.font->caption, c.textSecondary);
        }
    }
};

}  // namespace micula
