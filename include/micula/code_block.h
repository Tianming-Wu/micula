#pragma once

#include "button.h"
#include "custom_layout.h"
#include "text.h"

namespace micula {

// Literal, wrapped text. A language tag is a caption, never a request to run a lexer.
struct CodeBlock : Label {
    explicit CodeBlock(micula::Text source, std::wstring language = {})
        : Label(std::move(source)), language_(std::move(language)) {}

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
            SetLayout(new CustomLayout([this](Widget *, const Room &, const RectF &box) {
                copy_->rect = CopyBox(box);
            }));
        } else {
            SetLayout(nullptr);
            Remove(copy_);
            copy_ = nullptr;
        }
        InvalidateLayout();
        Invalidate();
    }

    // Label normally passes every click through, including clicks on children.
    bool Covers(float x, float y) const override {
        return copy_ && Inside(copy_->VisualBounds(), x - rect.left, y - rect.top);
    }

    micula::Want Measure(const Room &room) const override {
        const auto &f = *room.fonts;
        const float width = (std::max)(1.f, room.width - 2 * pad);
        const float body = f.WrappedHeight(f.mono, GetText(), width);
        return {Axis::Fill(), Axis::Content(2 * pad + HeaderHeight() +
                                            (std::max)(body, room.spec->labelH))};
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
        const RectF inner{rect.left + pad, rect.top + header + pad, rect.right - pad, rect.bottom - pad};
        if (Width(inner) > 0 && Height(inner) > 0)
            p.TextWrapped(GetText(), inner, p.font->mono, p.pal->textPrimary);
        p.PopClip();
    }

private:
    static constexpr float pad = 12;
    std::wstring language_;
    Button *copy_ = nullptr;
    static constexpr float buttonSize = 28;
    static constexpr float barHeight = 36;

    float HeaderHeight() const { return copy_ || !language_.empty() ? barHeight : 0; }

    static RectF CopyBox(const RectF &box) {
        const float width = std::clamp(Width(box) - 12, 0.f, buttonSize);
        return Rect(box.right - 6 - width, box.top + (barHeight - buttonSize) / 2, width, buttonSize);
    }

    void PaintCaption(const Painter &p, const RectF &box) const {
        static const std::wstring plain = L"plain text";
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
