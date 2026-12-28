namespace detail {

// A fallback face can need more ascent or descent than the mono font. Reserve
// the largest of each once for the whole layout, independent of line order.
inline bool UniformTextLines(IDWriteTextLayout *layout, float em, float multiple, DWRITE_TEXT_METRICS &metrics) {
    if (FAILED(layout->GetMetrics(&metrics))) return false;
    std::vector<DWRITE_LINE_METRICS> lines(metrics.lineCount);
    UINT32 count = 0;
    if (FAILED(layout->GetLineMetrics(lines.data(), metrics.lineCount, &count)) || !count) return false;
    float above = 0, below = 0;
    for (const auto &line : lines) {
        above = (std::max)(above, line.baseline);
        below = (std::max)(below, line.height - line.baseline);
    }
    // Use the same nominal baseline across paragraphs, including paragraphs
    // whose every glyph falls back to a different face. Reserve extra ascent
    // or descent only when an actual glyph or inline object needs it.
    const float requested = em * multiple;
    const float anchor = std::round(requested * .5f + em * .4f);
    const float baseline = (std::max)(anchor, above);
    const float height = baseline + (std::max)(requested - anchor, below);
    return SUCCEEDED(layout->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, height, baseline)) &&
           SUCCEEDED(layout->GetMetrics(&metrics));
}

} // namespace detail

class TextLayout {
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout_;
    size_t length_ = 0;
public:
    using InlineObject = Microsoft::WRL::ComPtr<IDWriteInlineObject>;
    struct InlineContext {
        const Painter *painter;
        Surface *owner;
        float width;
        float fontSize;
    };
    using InlineFactory = std::function<InlineObject(const InlineContext &)>;
    struct Inline {
        DWRITE_TEXT_RANGE range;
        InlineFactory make;
    };

    TextLayout() = default;
    explicit TextLayout(IDWriteTextLayout *native) : layout_(native), length_(UINT32_MAX) {}
    TextLayout(const Fonts &fonts, TextFormat *format, const std::wstring &text, float width,
               TextLayoutOptions options = {}, const std::vector<TextSpan> &runs = {},
               const std::vector<Inline> &objects = {}, const Painter *p = nullptr, Surface *owner = nullptr)
        : length_(text.size()) {
        if (!fonts.dw || !format || !(width > 0) || !(options.height > 0) || text.size() > UINT32_MAX) return;
        if (FAILED(fonts.dw->CreateTextLayout(text.data(), UINT32(text.size()), format,
                                               width, options.height, &layout_))) return;
        layout_->SetParagraphAlignment(options.centerVertically ? DWRITE_PARAGRAPH_ALIGNMENT_CENTER
                                                                : DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        layout_->SetWordWrapping(options.wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
        if (options.align == TextAlign::Center) layout_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        if (options.align == TextAlign::Right) layout_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
        if (options.ellipsis) {
            InlineObject ellipsis;
            const DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
            if (SUCCEEDED(fonts.dw->CreateEllipsisTrimmingSign(format, &ellipsis)))
                layout_->SetTrimming(&trim, ellipsis.Get());
        }
        for (const TextSpan &run : runs) {
            if (run.len == 0 || run.at >= text.size()) continue;
            const DWRITE_TEXT_RANGE range = {
                static_cast<UINT32>(run.at),
                static_cast<UINT32>((std::min)(run.len, text.size() - run.at))
            };
            detail::ApplyRunFormat(layout_.Get(), run, range, run.code ? fonts.mono : nullptr);
            if (p && run.foreground) {
                // The layout retains the brush for the duration of this paint.
                Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
                if (SUCCEEDED(p->rt->CreateSolidColorBrush(run.foreground->Resolve(*p->pal), brush.GetAddressOf())))
                    layout_->SetDrawingEffect(brush.Get(), range);
            }
        }
        // Reserve space inside the first and last clusters without adding
        // characters to the accessible text or changing any UTF-16 offsets.
        // Collect all boundaries before changing spacing so each hit test can
        // reuse the same shaped paragraph.
        struct Spacing { DWRITE_TEXT_RANGE cluster; float before, after; };
        std::vector<Spacing> spacing;
        Microsoft::WRL::ComPtr<IDWriteTextLayout1> spaced;
        for (const auto &run : runs) {
            if (!run.code || !run.len || run.at >= text.size()) continue;
            if (!spaced && FAILED(layout_.As(&spaced))) break;
            const auto start = UINT32(run.at);
            const auto length = UINT32((std::min)(run.len, text.size() - run.at));
            DWRITE_HIT_TEST_METRICS first{}, last{};
            float x, y;
            if (FAILED(layout_->HitTestTextPosition(start, FALSE, &x, &y, &first)) ||
                FAILED(layout_->HitTestTextPosition(start + length - 1, FALSE, &x, &y, &last))) continue;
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
        for (const auto &object : objects) {
            if (!object.make || object.range.startPosition >= text.size() ||
                object.range.length > text.size() - object.range.startPosition) continue;
            if (auto item = object.make({p, owner, width, format->GetFontSize()})) {
                // An indivisible object wider than the column would be clipped.
                // Let the original text wrap in that case.
                DWRITE_INLINE_OBJECT_METRICS metrics{};
                if (SUCCEEDED(item->GetMetrics(&metrics)) && (!options.wrap || metrics.width <= width))
                    layout_->SetInlineObject(item.Get(), object.range);
            }
        }
        if (options.lineHeight > 0 && std::isfinite(options.lineHeight)) {
            DWRITE_TEXT_METRICS metrics{};
            detail::UniformTextLines(layout_.Get(), format->GetFontSize(), options.lineHeight, metrics);
        }
    }
    explicit operator bool() const { return layout_ != nullptr; }
    IDWriteTextLayout *Native() const { return layout_.Get(); }
    SizeF Extent() const { return Extent(false); }
    SizeF Extent(bool trailingWhitespace) const {
        DWRITE_TEXT_METRICS m{};
        if (!layout_ || FAILED(layout_->GetMetrics(&m))) return {};
        return Size(trailingWhitespace ? m.widthIncludingTrailingWhitespace : m.width, m.height);
    }
    std::vector<TextLine> Lines() const {
        DWRITE_TEXT_METRICS m{};
        if (!layout_ || FAILED(layout_->GetMetrics(&m))) return {};
        std::vector<DWRITE_LINE_METRICS> lines(m.lineCount);
        UINT32 count = 0;
        if (FAILED(layout_->GetLineMetrics(lines.data(), m.lineCount, &count))) return {};
        std::vector<TextLine> result;
        result.reserve(count);
        size_t start = 0;
        for (UINT32 i=0; i<count; ++i) {
            const auto &line = lines[i];
            result.push_back({start, line.length, line.newlineLength, line.height, line.baseline});
            start += line.length;
        }
        return result;
    }
    PointF Caret(size_t offset, bool trailing = false) const {
        DWRITE_HIT_TEST_METRICS m{};
        PointF point{};
        if (!layout_ || offset > length_ ||
            FAILED(layout_->HitTestTextPosition(UINT32(offset), trailing, &point.x, &point.y, &m))) return {};
        return point;
    }
    TextLayoutHit Hit(PointF point) const {
        DWRITE_HIT_TEST_METRICS m{};
        BOOL trailing = FALSE, inside = FALSE;
        if (!layout_ || FAILED(layout_->HitTestPoint(point.x, point.y, &trailing, &inside, &m))) return {};
        return {size_t(m.textPosition) + (trailing ? m.length : 0), m.textPosition, inside != FALSE};
    }
    std::vector<RectF> RangeBoxes(size_t first, size_t last, PointF origin = {}) const {
        if (!layout_ || first >= last || last > length_) return {};
        UINT32 count = 0;
        layout_->HitTestTextRange(UINT32(first), UINT32(last-first), origin.x, origin.y, nullptr, 0, &count);
        if (!count) return {};
        std::vector<DWRITE_HIT_TEST_METRICS> boxes(count);
        if (FAILED(layout_->HitTestTextRange(UINT32(first), UINT32(last-first), origin.x, origin.y,
                                             boxes.data(), count, &count))) return {};
        std::vector<RectF> result;
        result.reserve(count);
        for (UINT32 i=0; i<count; ++i) {
            const auto &b = boxes[i];
            result.push_back(Rect(b.left, b.top, b.width, b.height));
        }
        return result;
    }
    void PaintSelection(const Painter &p, PointF origin, size_t first, size_t last, ColorF color) const {
        for (auto box : RangeBoxes(first, last, origin)) {
            box.right = (std::max)(box.right, box.left + 2.f);
            p.Fill(box, color);
        }
    }
    void Paint(const Painter &p, PointF origin, ColorF color) const {
        if (layout_) p.rt->DrawTextLayout(origin, layout_.Get(), p.Brush(color));
    }
    void PaintClipped(const Painter &p, PointF origin, ColorF color) const {
        if (layout_) p.rt->DrawTextLayout(origin, layout_.Get(), p.Brush(color), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
};
