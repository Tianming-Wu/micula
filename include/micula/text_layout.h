#pragma once

#include "window.h"
#include <string>
#include <vector>

namespace micula {

// Offsets are UTF-16 code units on both hosts. Coordinates are local to the layout.
struct TextLayoutHit {
    size_t caret = 0;
    size_t character = 0;
    bool inside = false;
};

#ifdef _WIN32
class TextLayout {
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout_;
public:
    TextLayout() = default;
    // Adopt an already shaped paragraph, including runs and inline objects.
    explicit TextLayout(IDWriteTextLayout *native) : layout_(native) {}
    TextLayout(const Fonts &fonts, TextFormat *format, const std::wstring &text, float width) {
        if (!fonts.dw || !format || !(width > 0) || text.size() > UINT32_MAX) return;
        if (SUCCEEDED(fonts.dw->CreateTextLayout(text.data(), UINT32(text.size()), format,
                                                width, 100000.f, &layout_))) {
            layout_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
            layout_->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
        }
    }
    explicit operator bool() const { return layout_ != nullptr; }
    SizeF Extent() const {
        DWRITE_TEXT_METRICS m{};
        if (!layout_ || FAILED(layout_->GetMetrics(&m))) return {};
        return Size(m.width, m.height);
    }
    TextLayoutHit Hit(PointF point) const {
        DWRITE_HIT_TEST_METRICS m{};
        BOOL trailing = FALSE, inside = FALSE;
        if (!layout_ || FAILED(layout_->HitTestPoint(point.x, point.y, &trailing, &inside, &m))) return {};
        return {size_t(m.textPosition) + (trailing ? m.length : 0), m.textPosition, inside != FALSE};
    }
    void PaintSelection(const Painter &p, PointF origin, size_t first, size_t last, ColorF color) const {
        if (!layout_ || first >= last || last > UINT32_MAX) return;
        UINT32 count = 0;
        layout_->HitTestTextRange(UINT32(first), UINT32(last-first), origin.x, origin.y, nullptr, 0, &count);
        if (!count) return;
        std::vector<DWRITE_HIT_TEST_METRICS> boxes(count);
        if (FAILED(layout_->HitTestTextRange(UINT32(first), UINT32(last-first), origin.x, origin.y,
                                             boxes.data(), count, &count))) return;
        for (UINT32 i = 0; i < count; ++i) {
            const auto &b = boxes[i];
            p.Fill(Rect(b.left, b.top, (std::max)(b.width, 2.f), b.height), color);
        }
    }
    void Paint(const Painter &p, PointF origin, ColorF color) const {
        if (layout_) p.rt->DrawTextLayout(origin, layout_.Get(), p.Brush(color));
    }
};
#elif defined(__ANDROID__)
#include "backend/android/text_layout.inc"
#endif
} // namespace micula
