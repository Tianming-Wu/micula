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
                const float side = (std::min)(buttonSize, (std::max)(0.f, Width(box) - 2 * pad));
                copy_->rect = Rect(box.right - pad - side, box.top + pad, side, buttonSize);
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
        return {Axis::Fill(), Axis::Content(2 * pad + Header(f, width).height +
                                            (std::max)(body, room.spec->labelH))};
    }

    void Paint(const Painter &p) override {
        if (!p.IntersectsClip(rect) || Width(rect) <= 0 || Height(rect) <= 0) return;
        p.PushClip(rect);
        p.FillRound(rect, 6, p.pal->subtleHover);
        p.StrokeRound(rect, 6, p.pal->cardStroke);
        auto inner = Rect(rect.left + pad, rect.top + pad, Width(rect) - 2 * pad, Height(rect) - 2 * pad);
        if (Width(inner) > 0 && Height(inner) > 0) {
            const auto header = Header(*p.font, Width(inner));
            if (!language_.empty()) {
                auto caption = inner;
                caption.right = caption.left + header.width;
                caption.top += header.offset;
                p.TextWrapped(language_, caption, p.font->caption, p.pal->textSecondary);
            }
            inner.top += header.height;
            p.TextWrapped(GetText(), inner, p.font->mono, p.pal->textPrimary);
        }
        p.PopClip();
    }

private:
    static constexpr float pad = 12;
    std::wstring language_;
    Button *copy_ = nullptr;
    static constexpr float buttonSize = 28;
    struct HeaderBox { float width, offset, height; };

    HeaderBox Header(const Fonts &f, float width) const {
        // Stack the caption below the button when they cannot share a row.
        const bool stacked = copy_ && !language_.empty() && width < buttonSize + 48;
        const float available = copy_ && !stacked ? width - buttonSize - 6 : width;
        const float h = language_.empty() ? 0 : f.WrappedHeight(f.caption, language_, available);
        const float row = copy_ ? buttonSize : 0;
        if (stacked) return {width, row + 4, row + 4 + h + 6};
        const float height = (std::max)(row, h);
        return {available, (height - h) / 2, height > 0 ? height + 6 : 0};
    }
};

} // namespace micula
