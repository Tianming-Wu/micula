#pragma once

#include "button.h"
#include "custom_layout.h"
#include "text.h"
#include "text_selection.h"

namespace micula {

// Literal code with optional wrapping. A language tag is a caption, never a request to run a lexer.
struct CodeBlock : Label {
    static constexpr float defaultLineHeight = 1.5f;

    explicit CodeBlock(micula::Text source, std::wstring language = {})
        : Label(std::move(source)), language_(std::move(language)) {
        SetLayout(new CustomLayout([this](Widget *, const Room &room, const RectF &box) {
            if (copy_) copy_->rect = CopyBox(box);
            const float width = BodyWidth(Width(box));
            maximum_ = Overflow(Body(*room.fonts, width), width);
            offset_ = (std::min)(offset_, maximum_);
            if (maximum_ == 0) dragging_ = false;
        }));
    }

    const std::wstring &LanguageTag() const { return language_; }

    bool CopyButtonVisible() const { return copy_ != nullptr; }

    void SetCopyButtonVisible(bool show) {
        if (show == CopyButtonVisible()) return;
        if (show) {
            copy_ = Add(new Button(L"", ButtonStyle::Subtle, [this] {
                if (auto *s = surface(); s && s->hwnd) SetClipboardText(s->hwnd, GetText());
            }));
            copy_->glyph = glyph::kCopy;
            copy_->SetAccessibleName(L"Copy code");
            copy_->SetTips(L"Copy code");
        } else {
            Remove(copy_);
            copy_ = nullptr;
        }
        InvalidateLayout();
        Invalidate();
    }

    void SetWrap(bool value) {
        if (wrap == value) return;
        wrap = value;
        InvalidateLayout();
        Invalidate();
    }

    // CSS-style line-height, relative to the current mono font size.
    float LineHeight() const { return lineHeight_; }
    void SetLineHeight(float multiple) {
        if (!std::isfinite(multiple) || multiple <= 0 || multiple == lineHeight_) return;
        lineHeight_ = multiple;
        InvalidateLayout();
        Invalidate();
    }

    float ScrollMax() const { return maximum_; }
    float ScrollOffset() const { return offset_; }
    void ScrollTo(float x) {
        const float next = std::clamp(x, 0.f, maximum_);
        if (next == offset_) return;
        offset_ = next;
        Invalidate();
    }

    // HitOffset takes coordinates relative to the outer top-left corner.
    size_t HitOffset(const Fonts &fonts, float x, float y) const {
        auto &body = Body(fonts, BodyWidth(Width(rect)));
        return detail::TextHit(body.layout.Get(), x - pad + offset_, y - HeaderHeight() - pad, GetText().size());
    }
    void SetSelection(size_t first, size_t last) {
        const auto size = GetText().size();
        selection_ = {(std::min)(first, size), (std::min)(last, size)};
        Invalidate();
    }
    void SelectAll() { SetSelection(0, GetText().size()); }
    std::wstring SelectedText() const {
        const auto &s = GetText();
        const auto at = (std::min)(selection_.First(), s.size());
        return s.substr(at, selection_.Last() - at);
    }
    bool CopySelection() const {
        const auto text = SelectedText();
        return surface() && detail::CopyFormatted(surface()->hwnd, text,
            L"<pre><code>" + detail::EscapeHtml(text) + L"</code></pre>");
    }

    bool ControlHit(float x, float y) const {
        return (copy_ && Inside(copy_->VisualBounds(), x - rect.left, y - rect.top)) ||
               (maximum_ > 0 && Inside(Track(), x, y));
    }
    bool BodyHit(float x, float y) const {
        return Inside(rect, x, y) && y >= rect.top + HeaderHeight();
    }
    bool Covers(float x, float y) const override {
        return ControlHit(x, y) || BodyHit(x, y);
    }
    bool Focusable() const override { return true; }
    bool TextCursor() const override { return !ControlHit(Cursor().x, Cursor().y); }
    bool Dragging() const override { return dragging_ || selecting_; }
    bool TracksPointer() const override { return Dragging(); }
    void OnBlur() override { selecting_ = false; SetSelection(0, 0); }

    bool OnHorizontalWheel(float, float, float notches) override {
        if (maximum_ <= 0 || !notches) return false;
        ScrollTo(offset_ + notches * 48);
        return true;
    }
    bool OnWheel(float x, float y, float notches) override {
        // Plain wheel input still belongs to the enclosing vertical ScrollView.
        return (GetKeyState(VK_SHIFT) & 0x8000) && OnHorizontalWheel(x, y, -notches);
    }
    bool OnKey(WPARAM key) override {
        if (GetKeyState(VK_CONTROL) & 0x8000) {
            if (key == 'A') { SelectAll(); return true; }
            if (key == 'C') return CopySelection();
        }
        if (key == VK_ESCAPE && !selection_.Empty()) { SetSelection(0, 0); return true; }
        if (maximum_ <= 0) return false;
        switch (key) {
        case VK_LEFT:  ScrollTo(offset_ - 24); break;
        case VK_RIGHT: ScrollTo(offset_ + 24); break;
        case VK_HOME:  ScrollTo(0); break;
        case VK_END:   ScrollTo(maximum_); break;
        default: return false;
        }
        return true;
    }
    void OnPress(float x, float y) override {
        if (maximum_ <= 0 || !Inside(Track(), x, y)) {
            if (surface() && surface()->capturing == Surface::Hand::Finger) return;
            selecting_ = true;
            const auto at = HitOffset(surface() ? surface()->fonts : CurrentFonts(), x - rect.left, y - rect.top);
            SetSelection((GetKeyState(VK_SHIFT) & 0x8000) ? selection_.anchor : at, at);
            return;
        }
        const auto thumb = Thumb();
        if (x < thumb.left) ScrollTo(offset_ - Width(Track()));
        else if (x > thumb.right) ScrollTo(offset_ + Width(Track()));
        else {
            dragging_ = true;
            dragX_ = x;
            dragOffset_ = offset_;
        }
    }
    void OnDrag(float x, float y) override {
        if (selecting_) {
            FollowSelection(x - rect.left);
            SetSelection(selection_.anchor, HitOffset(surface() ? surface()->fonts : CurrentFonts(),
                                                      x - rect.left, y - rect.top));
            return;
        }
        const float travel = Width(Track()) - Width(Thumb());
        if (dragging_ && travel > 0) ScrollTo(dragOffset_ + (x - dragX_) * maximum_ / travel);
    }
    void FollowSelection(float x) {
        if (x < pad) ScrollTo(offset_ + x - pad);
        if (x > Width(rect) - pad) ScrollTo(offset_ + x - Width(rect) + pad);
    }
    void OnRelease() override { dragging_ = selecting_ = false; }
    void OnPressCanceled() override { OnRelease(); }

    micula::Want Measure(const Room &room) const override {
        const float width = BodyWidth(room.width);
        const auto &body = Body(*room.fonts, width);
        const float bar = Overflow(body, width) > 0 ? trackHeight : 0;
        return {Axis::Fill(), Axis::Content(2 * pad + HeaderHeight() + bar +
                                            (std::max)(body.height, room.spec->labelH))};
    }


    void Paint(const Painter &p) override {
        if (!p.IntersectsClip(rect) || Width(rect) <= 0 || Height(rect) <= 0) return;
        p.PushClip(rect);
        p.FillRound(rect, 6, p.pal->subtleHover);
        const float header = HeaderHeight();
        if (header > 0) {
            // Clip a second fill to the top strip so only its outer corners round.
            const float bottom = rect.top + header;
            p.PushClip({rect.left, rect.top, rect.right, bottom});
            p.FillRound(rect, 6, p.pal->subtleHover);
            p.PopClip();
            p.Fill({rect.left, bottom - 1, rect.right, bottom}, p.pal->controlStroke);
            const float right = copy_ ? CopyBox(rect).left - 8 : rect.right - pad;
            if (right > rect.left + pad)
                PaintCaption(p, {rect.left + pad, rect.top, right, bottom});
        }
        p.StrokeRound(rect, 6, p.pal->cardStroke);
        const auto &body = Body(*p.font, BodyWidth(Width(rect)));
        const RectF inner{rect.left + pad, rect.top + header + pad, rect.right - pad,
                          rect.bottom - pad - (maximum_ > 0 ? trackHeight : 0)};
        if (body.layout && Width(inner) > 0 && Height(inner) > 0) {
            p.PushClip(inner);
            selection_.Paint(p, body.layout.Get(), Point(inner.left - offset_, inner.top));
            p.rt->DrawTextLayout(Point(inner.left - offset_, inner.top), body.layout.Get(),
                                 p.Brush(p.pal->textPrimary));
            p.PopClip();
        }
        if (maximum_ > 0) {
            const auto track = Track(), thumb = Thumb();
            const float y = track.top + trackHeight / 2;
            const float r = dragging_ || hover || focus ? 3.f : 2.f;
            p.FillRound(Rect(track.left, y - 2, Width(track), 4), 2, p.pal->controlStroke);
            p.FillRound(Rect(thumb.left, y - r, Width(thumb), 2 * r), r, p.pal->controlStrong);
        }
        p.PopClip();
    }

private:
    static constexpr float pad = 12;
    std::wstring language_;
    Button *copy_ = nullptr;
    static constexpr float buttonSize = 28;
    static constexpr float barHeight = 36;

    static constexpr float trackHeight = 14;
    float lineHeight_ = defaultLineHeight;
    float offset_ = 0, maximum_ = 0, dragX_ = 0, dragOffset_ = 0;
    bool dragging_ = false, selecting_ = false;
    detail::TextSelection selection_;

    static float BodyWidth(float width) { return (std::max)(1.f, width - 2 * pad); }
    RectF Track() const {
        return Rect(rect.left + pad, rect.bottom - trackHeight - 4, BodyWidth(Width(rect)), trackHeight);
    }
    RectF Thumb() const {
        const auto track = Track();
        const float w = Width(track);
        const float thumb = (std::max)((std::min)(30.f, w / 2), w * w / (w + maximum_));
        const float x = maximum_ > 0 ? (w - thumb) * offset_ / maximum_ : 0;
        return Rect(track.left + x, track.top, thumb, trackHeight);
    }

    struct BodyLayout {
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
        IDWriteTextFormat *font = nullptr;
        unsigned generation = 0;
        std::wstring text;
        float wrapWidth = 0, multiple = 0;
        float width = 0, height = 0;
    };
    mutable BodyLayout body_;

    float Overflow(const BodyLayout &body, float width) const {
        return wrap ? 0.f : (std::max)(0.f, body.width - width);
    }

    // Measure, arrangement and paint use the same DirectWrite layout. A horizontal
    // scroll changes only the drawing origin, never the shaping or line breaks.
    const BodyLayout &Body(const Fonts &fonts, float width) const {
        auto &b = body_;
        const float wrapWidth = wrap ? width : 0;
        const auto &text = GetText();
        if (b.font == fonts.mono && b.generation == fonts.formatGeneration &&
            b.wrapWidth == wrapWidth && b.multiple == lineHeight_ && b.text == text) return b;
        b = {};
        b.font = fonts.mono;
        b.generation = fonts.formatGeneration;
        b.wrapWidth = wrapWidth;
        b.multiple = lineHeight_;
        b.text = text;
        if (!fonts.dw || !fonts.mono || text.empty() ||
            FAILED(fonts.dw->CreateTextLayout(text.data(), UINT32(text.size()), fonts.mono,
                                               wrap ? width : 100000.f, 100000.f, &b.layout))) return b;
        b.layout->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
        b.layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        DWRITE_TEXT_METRICS metrics{};
        if (!detail::UniformTextLines(b.layout.Get(), fonts.mono->GetFontSize(), lineHeight_, metrics))
            return b;
        b.width = metrics.widthIncludingTrailingWhitespace;
        b.height = metrics.height;
        return b;
    }


    float HeaderHeight() const { return copy_ || !language_.empty() ? barHeight : 0; }

    static RectF CopyBox(const RectF &box) {
        const float width = std::clamp(Width(box) - 12, 0.f, buttonSize);
        return Rect(box.right - 6 - width, box.top + (barHeight - buttonSize) / 2, width, buttonSize);
    }

    void PaintCaption(const Painter &p, const RectF &box) const {
        static const std::wstring plain = L"text";
        const auto &caption = language_.empty() ? plain : language_;
        auto *mono = p.font->mono;
        if (p.MeasureWidth(caption, mono) <= Width(box)) {
            p.Text(caption, box, mono, p.pal->textSecondary);
            return;
        }
        // Trim the local layout only. The shared mono format also draws the code.
        Microsoft::WRL::ComPtr<IDWriteTextLayout> line;
        Microsoft::WRL::ComPtr<IDWriteInlineObject> ellipsis;
        if (FAILED(p.font->dw->CreateTextLayout(caption.data(), UINT32(caption.size()), mono,
                                                Width(box), Height(box), &line))) return;
        const DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        if (SUCCEEDED(p.font->dw->CreateEllipsisTrimmingSign(mono, &ellipsis)))
            line->SetTrimming(&trim, ellipsis.Get());
        p.rt->DrawTextLayout(Point(box.left, box.top), line.Get(), p.Brush(p.pal->textSecondary),
                             D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
};

} // namespace micula
