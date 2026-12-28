#pragma once

#include "text.h"
#include "rich_text.h"
#include "syntax_paint.h"
#include "text_selection.h"

#include <vector>

namespace micula {

struct RichLabel : Label {
    RichLabel(micula::Text s, TextRole r = TextRole::Body, MiddleDotMode dots = MiddleDotMode::Literal)
        : Label(std::move(s), r, dots) {}

    void SetHighlighter(SyntaxRules rules) {
        syntax_.SetHighlighter(std::move(rules));
        Invalidate();
    }
    void SetSyntaxTheme(const SyntaxTheme &theme) {
        syntax_.SetTheme(theme);
        Invalidate();
    }
    void SetRichText(RichText value) {
        objects_.clear();
        runs_ = std::move(value.spans);
        Label::SetText(std::move(value.text));
    }
    void SetMarkup(std::wstring_view value) { SetRichText(RichText::FromMarkup(value)); }

    using InlineContext = TextLayout::InlineContext;
    using InlineFactory = TextLayout::InlineFactory;
    using Inline = TextLayout::Inline;

    void SetInlines(std::vector<Inline> objects) {
        objects_ = std::move(objects);
        InvalidateLayout();
        Invalidate();
    }

    void SetSpans(std::vector<TextSpan> runs) {
        runs_ = std::move(runs);
        InvalidateLayout();
        Invalidate();
    }

    // Zero restores the default DirectWrite line metrics.
    void SetLineHeight(float multiple) {
        if (!std::isfinite(multiple) || multiple < 0 || multiple == lineHeight_) return;
        lineHeight_ = multiple;
        InvalidateLayout();
        Invalidate();
    }

    const std::vector<TextSpan> &Spans() const { return runs_; }

    size_t HitOffset(const Fonts &fonts, float x, float y) const {
        const auto layout = MakeLayout(fonts, Width(rect), Height(rect));
        return detail::TextHit(layout, x, y, GetText().size());
    }

    // Unlike the nearest caret, a link hit must be inside the actual text.
    bool HitCharacter(const Fonts &fonts, float x, float y, size_t &at) const {
        const auto layout = MakeLayout(fonts, Width(rect), Height(rect));
        const auto hit = layout.Hit(Point(x, y));
        if (!hit.inside) return false;
        at = hit.character;
        return true;
    }

    void SetSelection(size_t first, size_t last) {
        const auto size = GetText().size();
        selection_ = {(std::min)(first, size), (std::min)(last, size)};
        Invalidate();
    }

    float NaturalWidth(const Fonts &fonts) const {
        if (!runs_.empty() || !objects_.empty() || HasMiddleDots()) {
            const auto layout = MakeLayout(fonts, 100000.f, 100000.f);
            if (layout) return layout.Extent().width;
        }
        return fonts.Measure(FormatOf(fonts, role), GetText());
    }

    micula::Want Measure(const Room &room) const override {
        if ((runs_.empty() && objects_.empty() && !lineHeight_) || GetText().empty() || (wrap && room.width <= 0.0f))
            return Label::Measure(room);
        const auto layout = MakeLayout(*room.fonts, wrap ? room.width : 100000.0f, 100000.0f);
        if (!layout) return Label::Measure(room);
        const auto metrics = layout.Extent();
        if (wrap) return micula::Want(Axis::Fill(), Axis::Content(metrics.height));
        return micula::Want(Axis::Content(metrics.width),
                            Axis::Fixed((std::max)(metrics.height, room.spec->labelH)));
    }

    void Paint(const Painter &p) override {
        if (runs_.empty() && objects_.empty() && !lineHeight_ && !syntax_ && selection_.Empty()) {
            Label::Paint(p);
            return;
        }
        if (Width(rect) <= 0.0f || Height(rect) <= 0.0f || !p.IntersectsClip(rect) || GetText().empty()) return;
        const auto layout = MakeLayout(*p.font, Width(rect), Height(rect), &p);
        if (!layout) {
            Label::Paint(p);
            return;
        }
        const auto fg = secondary ? p.pal->textSecondary : p.pal->textPrimary;
        p.PushClip(rect);
        for (const auto &run : runs_) {
            if ((!run.code && !run.background) || !run.len || run.at >= GetText().size()) continue;
            const auto len = (std::min)(run.len, GetText().size() - run.at);
            for (const auto &box : layout.RangeBoxes(run.at, run.at + len, Point(rect.left, rect.top)))
                if (Width(box) > 0) {
                    if (run.background) p.Fill(box, run.background->Resolve(*p.pal));
                    else p.FillRound(box, 3, p.pal->subtlePressed);
                }
        }
        if (syntax_) {
            syntax_.Update(GetText());
            bool bound = false;
            syntax_.Paint(p, bound, layout);
        }
        selection_.Paint(p, layout, Point(rect.left, rect.top));
        layout.Paint(p, Point(rect.left, rect.top), fg);
        p.PopClip();
    }

private:
    detail::SyntaxPaint syntax_;
    detail::TextSelection selection_;
    float lineHeight_ = 0;
    std::vector<TextSpan> runs_;
    std::vector<Inline> objects_;

    TextLayout MakeLayout(const Fonts &fonts, float width, float height, const Painter *p = nullptr) const {
        TextLayoutOptions options;
        options.height = height;
        options.wrap = wrap;
        options.centerVertically = !wrap;
        options.align = align;
        options.lineHeight = lineHeight_;
        return StyledLayout(fonts, width, options, runs_, objects_, p);
    }
};

} // namespace micula
