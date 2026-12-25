// Micula / segmented.h

#pragma once

#include "window.h"

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <functional>
#include <string>
#include <vector>

namespace micula {


// Three or four mutually exclusive words, side by side. Used where a dropdown would
// be heavier than the choice deserves -- a setting that is auto/on/off is a worse
// answer behind a click than with all three showing.
struct Segmented : Widget {
private:
    TextOptions options_;
public:
    const std::vector<std::wstring> &Options() const { return options_.Get(LanguageContext()); }
    int selected = 0;
    std::function<void(int)> onChange;

    // The indicator, in cells: 0 is `rect.left`, 1 the far edge of the first option.
    //
    // Two values, because the block's two edges do not move together: `pillPos` is where the
    // move has got to and `pillLag` is a follower that trails behind it -- see Tick. At rest
    // both are `selected`, so a control that is not moving has nothing to remember and one
    // that Layout() has just built is right on its first paint.
    motion::Track pillPos;
    float pillLag = 0.0f;
    bool  dragging = false;

    // How far behind the leading edge the trailing one trails, in seconds. The block is
    // longer than a cell by about the distance covered in that time: 45 ms of a 167 ms move
    // is a quarter of a cell, which is as much as reads as deliberate.
    static constexpr float kPillLag = 0.045f;

    Segmented(TextOptions opts, int sel, std::function<void(int)> f)
        : options_(std::move(opts)), selected(sel), onChange(std::move(f)),
          pillPos((float)sel), pillLag((float)sel) {}

    // Replacing the model is silent, even if the old index no longer fits.
    void SetOptions(TextOptions opts) { SetOptions(std::move(opts), selected); }
    void SetOptions(TextOptions opts, int index) {
        options_ = std::move(opts);
        selected = options_.Size() == 0 ? -1 : std::clamp(index, 0, int(options_.Size()) - 1);
        dragging = false;
        pillPos.Set(float(selected));
        pillLag = float(selected);
        InvalidateLayout();
        Invalidate();
    }

    bool Focusable() const override { return true; }
    // The hovered cell follows the pointer across the control, and a drag follows it out of
    // the control altogether, so the window has to keep repainting either way.
    bool TracksPointer() const override { return hover || dragging; }
    bool Dragging() const override { return dragging; }
    // PaintTree and hit testing translate the origin to the gliding left edge.
    // Use the width from the same frame so the other edge follows the layout too.
    RectF CellStrip() const {
        return Rect(rect.left, rect.top, Width(placed ? drawn : rect), Height(rect));
    }
    bool Covers(float x, float y) const override { return Inside(CellStrip(), x, y); }
    float CellW() const { return Width(placed ? drawn : rect) / float((std::max)(size_t(1), options_.Size())); }

    // Every cell is the same width -- that is what makes the labels line up with the indicator --
    // so the control is the widest word's cell, repeated.
    micula::Want Measure(const Room &room) const override {
        const Fonts *f = room.fonts;
        float widest = 0.0f;
        for (const auto &o : Options()) widest = (std::max)(widest, f->Measure(f->body, o));
        const float cells = (float)(std::max)(size_t(1), Options().size());
        return micula::Want(Axis::Content((widest + 24.0f) * cells),
                            Axis::Fixed(room.spec->controlH));
    }

    // The cell under `x`, or -1 past either end. Asked of the cursor where it is needed
    // rather than cached in a field written by Paint: a cached one stays right only as long
    // as the control is repainted on every move, and anything reading it -- a click, an IME
    // position -- then depends on a frame having been drawn since the pointer last moved.
    int IndexAtX(float x) const {
        const auto &box = placed ? drawn : rect;
        return x >= box.left && x < box.right ? ClampedIndexX(x) : -1;
    }

    // The same, kept between the ends -- what a drag wants, since dragging past the last
    // option means the last option.
    int ClampedIndexX(float x) const {
        const int n = (int)options_.Size();
        if (n <= 0) return -1;
        const auto &box = placed ? drawn : rect;
        if (x <= box.left) return 0;
        if (x >= box.right) return n - 1;
        return (std::min)(int((x - box.left) / CellW()), n - 1);
    }

    // The indicator's two edges, in cells. The leading one is where the move has got to and
    // the trailing one is behind it, so the block spans a cell plus however far apart they
    // are: that gap is the stretch, which opens as the move sets off and closes as it lands.
    void PillEdges(float *lo, float *hi) const {
        *lo = (std::min)(pillPos.value, pillLag);
        *hi = (std::max)(pillPos.value, pillLag) + 1.0f;
    }

    // Take the new index. Nothing starts here: the indicator is aimed at whatever `selected`
    // is, once a frame, in Tick. That is what makes a drag that crosses three cells inside one
    // frame one move rather than three, and crossing back again continuous rather than a
    // rewind.
    void Select(int index) {
        if (index < 0 || index >= (int)Options().size() || index == selected) return;
        selected = index;
        if (onChange) onChange(selected);
    }

    // A press takes the option under the pointer and a drag carries the selection along;
    // the release only ends the gesture. The same shape as Slider, including following the
    // pointer out of the control -- and out of the window.
    void OnPress(float x, float /*y*/) override { dragging = true; Select(ClampedIndexX(x)); }
    void OnDrag(float x, float /*y*/) override { if (dragging) Select(ClampedIndexX(x)); }
    void OnRelease() override { dragging = false; }

    bool OnKey(WPARAM vk) override {
        if (vk != VK_LEFT && vk != VK_RIGHT) return false;
        const int n = (int)Options().size();
        if (n <= 0) return false;
        // Wraps, and the indicator wraps with it: the one move that crosses the control.
        Select((selected + (vk == VK_RIGHT ? 1 : n - 1)) % n);
        return true;
    }

    bool Animating() const override {
        return Widget::Animating() || pillPos.Wants((float)selected) || pillLag != pillPos.value;
    }

    // **A segmented control is a set of cells, and a client reads them one at a time** -- "Entrance, 3
    // of 3, selected" -- which is exactly what WinUI's own RadioButtons report. The control's own name
    // is the page's to give it, and the words beside it are page text: what `Card::Set` puts on it.
    int AccessibleType() const override { return UIA_GroupControlTypeId; }
    int AccessibleItems() const override { return (int)Options().size(); }
    std::vector<int> AccessibleSelection() const override {
        return SelectedIndex(selected, AccessibleItems());
    }
    bool AccessibleItem(int i, Item &out) const override {
        if (i < 0 || i >= (int)Options().size()) return false;
        out.name = Options()[i].c_str();
        out.type = UIA_RadioButtonControlTypeId;
        out.index = i;
        out.selected = (i == selected);
        const auto box = VisualBounds();
        const float x = box.left + CellW() * (float)i;
        out.box = { x, box.top, x + CellW(), box.bottom };
        const D2D1_RECT_F seen = VisibleArea();
        out.onscreen = out.box.right > seen.left && out.box.left < seen.right;
        return true;
    }
    bool AccessibleWritable() const override { return true; }
    // The same `Select` a press and a drag go through, `onChange` included: choosing a cell from a
    // screen reader is choosing it.
    bool AccessibleSelect(int index) override {
        if (index < 0 || index >= (int)Options().size()) return false;
        Select(index);
        return true;
    }

    void Tick(float dt) override {
        Widget::Tick(dt);
        // Aimed every frame rather than at the press: a page that assigns `selected` itself is
        // followed too, and the target is always the last cell the pointer crossed.
        pillPos.To((float)selected);
        pillPos.Step(dt, motion::kFaster);
        // The trailing edge is a lag of the leading one. A follower is continuous through a
        // change of target by construction, which is the whole reason it is not a second
        // curve: a drag retargets this several times a frame, and a curve restarted each time
        // would jump to whichever cell it was last pointed at -- the block teleporting from
        // cell to cell while the pointer was dragged across them.
        // Snapped when it is close, or the two are never quite equal and the window animates
        // for the rest of its life, a thousandth of a cell out.
        motion::Follow(pillLag, pillPos.value, dt, kPillLag, 0.002f);
    }

    void Paint(const Painter &p) override {
        const Palette &c = *p.pal;
        // Read here rather than in a mouse handler: this control never sees a move, only
        // its own hover flag, so the cell to light comes from the cursor at paint time --
        // which is also why TracksPointer is true. Nothing is stored: which cell the
        // pointer is over is a question about the pointer, not state this control keeps.
        const int hot = hover ? IndexAtX(Cursor().x) : -1;
        const auto strip = CellStrip();
        p.FillRound(strip, metric::kRadiusControl, c.controlBg);
        p.StrokeRound(strip, metric::kRadiusControl, c.controlStroke);
        if (options_.Size() == 0) return;
        // The hover fill goes under the indicator, so a block on its way to a cell the
        // pointer is already on is not covered by that cell's own highlight.
        if (hot >= 0 && enabled) {
            const float x = rect.left + CellW() * hot;
            p.FillRound({ x + 2, rect.top + 2, x + CellW() - 2, rect.bottom - 2 },
                        metric::kRadiusControl - 1, c.controlBgHover);
        }
        float lo = 0.0f, hi = 0.0f;
        PillEdges(&lo, &hi);
        const float w = CellW();
        const float blockLo = rect.left + lo * w, blockHi = rect.left + hi * w;
        p.FillRound({ blockLo + 2, rect.top + 2, blockHi - 2, rect.bottom - 2 },
                    metric::kRadiusControl - 1, enabled ? c.accent : c.controlBgHover);
        // **The label colour follows the block rather than the selection.** Each label is drawn
        // in the colour of what is behind it, and one the block is halfway across is drawn on
        // either side of the block's edge -- which cuts the glyph in two exactly where the fill
        // changes. Turning the whole word over the moment the option is chosen instead reads as
        // the text arriving before the block does, which is what it is.
        // Centre the full label while the cells resize. Clip the ink separately
        // so neighbouring labels keep a gap even on the first frame of a switch.
        constexpr float inset = 4.0f;
        const auto &labels = Options();
        for (size_t i = 0; i < labels.size() && w > 2 * inset; ++i) {
            const float x = rect.left + w * i;
            const float left = x + inset, right = x + w - inset;
            const float tw = p.MeasureWidth(labels[i], p.font->body);
            const float start = x + (w - tw) / 2;
            const RectF text = { start, rect.top, (std::max)(x + w, start + tw + 1), rect.bottom };
            if (!enabled) {
                Label(p, labels[i], text, left, right, c.textDisabled);
                continue;
            }
            const float cutLo = std::clamp(blockLo, left, right);
            const float cutHi = std::clamp(blockHi, left, right);
            Label(p, labels[i], text, left, cutLo, c.textPrimary);
            Label(p, labels[i], text, cutLo, cutHi, c.accentText);
            Label(p, labels[i], text, cutHi, right, c.textPrimary);
        }
        if (ShowFocusRing()) {
            const RectF ring = FocusRingBox(strip);
            p.StrokeRound(ring, metric::kRadiusControl + rect.left - ring.left, c.textPrimary, 2.0f);
        }
    }

    // One slice of a label: the text drawn through its own box, so that it stays where the
    // layout put it, and clipped to `[from, to)` across that box. The clip is never the text's
    // box -- narrowing that would move the glyphs instead of cutting them.
    static void Label(const Painter &p, const std::wstring &s, const D2D1_RECT_F &text,
                      float from, float to, const D2D1_COLOR_F &c) {
        if (to <= from) return;
        p.rt->PushAxisAlignedClip({ from, text.top, to, text.bottom },
                                  D2D1_ANTIALIAS_MODE_ALIASED);
        p.Text(s, text, p.font->body, c);
        p.rt->PopAxisAlignedClip();
    }
};

}  // namespace micula
