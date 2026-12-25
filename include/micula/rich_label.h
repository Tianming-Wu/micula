#pragma once

#include "text.h"
#include "text_run.h"
#include "text_selection.h"

#include <dwrite_1.h>
#include <vector>

namespace micula {

struct RichLabel : Label {
    using Label::Label;

    // A layout is local to Measure or Paint. Only the latter supplies a painter.
    struct InlineContext {
        const Painter *painter;
        Surface *owner;
        float width;
        float fontSize;
    };
    using InlineFactory = std::function<Microsoft::WRL::ComPtr<IDWriteInlineObject>(const InlineContext &)>;
    struct Inline {
        DWRITE_TEXT_RANGE range;
        InlineFactory make;
    };

    void SetInlines(std::vector<Inline> objects) {
        objects_ = std::move(objects);
        InvalidateLayout();
        Invalidate();
    }

    void SetRuns(std::vector<Run> runs) {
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

    const std::vector<Run> &Runs() const { return runs_; }

    size_t HitOffset(const Fonts &fonts, float x, float y) const {
        const auto layout = MakeLayout(fonts, Width(rect), Height(rect));
        return detail::TextHit(layout.Get(), x, y, GetText().size());
    }

    // Unlike the nearest caret, a link hit must be inside the actual text.
    bool HitCharacter(const Fonts &fonts, float x, float y, size_t &at) const {
        const auto layout = MakeLayout(fonts, Width(rect), Height(rect));
        DWRITE_HIT_TEST_METRICS hit{};
        BOOL trailing = FALSE, inside = FALSE;
        if (!layout || FAILED(layout->HitTestPoint(x, y, &trailing, &inside, &hit)) || !inside) return false;
        at = hit.textPosition;
        return true;
    }

    void SetSelection(size_t first, size_t last) {
        const auto size = GetText().size();
        selection_ = {(std::min)(first, size), (std::min)(last, size)};
        Invalidate();
    }

    float NaturalWidth(const Fonts &fonts) const {
        if (!runs_.empty() || !objects_.empty()) {
            const auto layout = MakeLayout(fonts, 100000.f, 100000.f);
            DWRITE_TEXT_METRICS metrics{};
            if (layout && SUCCEEDED(layout->GetMetrics(&metrics))) return metrics.width;
        }
        return fonts.Measure(FormatOf(fonts, role), GetText());
    }

    micula::Want Measure(const Room &room) const override {
        if ((runs_.empty() && objects_.empty() && !lineHeight_) || GetText().empty() || (wrap && room.width <= 0.0f))
            return Label::Measure(room);
        const auto layout = MakeLayout(*room.fonts, wrap ? room.width : 100000.0f, 100000.0f);
        DWRITE_TEXT_METRICS metrics = {};
        if (!layout || FAILED(layout->GetMetrics(&metrics))) return Label::Measure(room);
        if (wrap) return micula::Want(Axis::Fill(), Axis::Content(metrics.height));
        return micula::Want(Axis::Content(metrics.width),
                            Axis::Fixed((std::max)(metrics.height, room.spec->labelH)));
    }

    void Paint(const Painter &p) override {
        if (runs_.empty() && objects_.empty() && !lineHeight_ && selection_.Empty()) {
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
        p.rt->PushAxisAlignedClip(rect, D2D1_ANTIALIAS_MODE_ALIASED);
        // DirectWrite splits a range at line wraps and changes of reading direction.
        std::vector<DWRITE_HIT_TEST_METRICS> boxes;
        for (const auto &run : runs_) {
            if (!run.code || !run.len || run.at >= GetText().size()) continue;
            const auto len = static_cast<UINT32>((std::min)(run.len, GetText().size() - run.at));
            UINT32 count = 0;
            auto hit = [&] {
                return layout->HitTestTextRange(static_cast<UINT32>(run.at), len, rect.left, rect.top,
                                                boxes.data(), static_cast<UINT32>(boxes.size()), &count);
            };
            HRESULT hr = hit();
            if (count > boxes.size()) {
                boxes.resize(count);
                hr = hit();
            }
            if (FAILED(hr)) continue;
            for (UINT32 i = 0; i < count; ++i) {
                const auto &b = boxes[i];
                if (b.width > 0)
                    p.FillRound(Rect(b.left, b.top, b.width, b.height), 3, p.pal->subtlePressed);
            }
        }
        selection_.Paint(p, layout.Get(), Point(rect.left, rect.top));
        p.rt->DrawTextLayout(D2D1::Point2F(rect.left, rect.top), layout.Get(), p.Brush(fg));
        p.rt->PopAxisAlignedClip();
    }

private:
    detail::TextSelection selection_;
    float lineHeight_ = 0;
    std::vector<Run> runs_;
    std::vector<Inline> objects_;

    Microsoft::WRL::ComPtr<IDWriteTextLayout> MakeLayout(const Fonts &fonts, float width, float height,
                                                       const Painter *p = nullptr) const {
        auto layout = MakeTextLayout(fonts, width, height);
        if (!layout) return {};
        for (const Run &run : runs_) {
            if (run.len == 0 || run.at >= GetText().size()) continue;
            const DWRITE_TEXT_RANGE range = {
                static_cast<UINT32>(run.at),
                static_cast<UINT32>((std::min)(run.len, GetText().size() - run.at))
            };
            detail::ApplyRunFormat(layout.Get(), run, range, run.code ? fonts.mono : nullptr);
            if (p && run.hasColor) {
                // The layout retains the brush for the duration of this paint.
                Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
                if (SUCCEEDED(p->rt->CreateSolidColorBrush(run.color, brush.GetAddressOf())))
                    layout->SetDrawingEffect(brush.Get(), range);
            }
        }
        // Reserve space inside the first and last clusters without adding
        // characters to the accessible text or changing any UTF-16 offsets.
        // Collect all boundaries before changing spacing so each hit test can
        // reuse the same shaped paragraph.
        struct Spacing { DWRITE_TEXT_RANGE cluster; float before, after; };
        std::vector<Spacing> spacing;
        Microsoft::WRL::ComPtr<IDWriteTextLayout1> spaced;
        for (const auto &run : runs_) {
            if (!run.code || !run.len || run.at >= GetText().size()) continue;
            if (!spaced && FAILED(layout.As(&spaced))) break;
            const auto start = UINT32(run.at);
            const auto length = UINT32((std::min)(run.len, GetText().size() - run.at));
            DWRITE_HIT_TEST_METRICS first{}, last{};
            float x, y;
            if (FAILED(layout->HitTestTextPosition(start, FALSE, &x, &y, &first)) ||
                FAILED(layout->HitTestTextPosition(start + length - 1, FALSE, &x, &y, &last))) continue;
            constexpr float pad = 5;
            if (first.textPosition == last.textPosition) {
                spacing.push_back({{first.textPosition, first.length}, pad, pad});
            } else {
                spacing.push_back({{first.textPosition, first.length}, pad, 0});
                spacing.push_back({{last.textPosition, last.length}, 0, pad});
            }
        }
        for (const auto &s : spacing)
            spaced->SetCharacterSpacing(s.before, s.after, 0, s.cluster);
        for (const auto &object : objects_) {
            if (!object.make || object.range.startPosition >= GetText().size() ||
                object.range.length > GetText().size() - object.range.startPosition) continue;
            if (auto item = object.make({p, surface(), width, FormatOf(fonts, role)->GetFontSize()})) {
                // An indivisible object wider than the column would be clipped.
                // Let the original text wrap in that case.
                DWRITE_INLINE_OBJECT_METRICS metrics{};
                if (SUCCEEDED(item->GetMetrics(&metrics)) && (!wrap || metrics.width <= width))
                    layout->SetInlineObject(item.Get(), object.range);
            }
        }
        if (lineHeight_ > 0) {
            DWRITE_TEXT_METRICS metrics{};
            detail::UniformTextLines(layout.Get(), FormatOf(fonts, role)->GetFontSize(), lineHeight_, metrics);
        }
        return layout;
    }
};

} // namespace micula
