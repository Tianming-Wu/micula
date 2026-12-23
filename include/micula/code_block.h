#pragma once

#include "text.h"

namespace micula {

// Literal, wrapped text. A language tag is a caption, never a request to run a lexer.
struct CodeBlock : Label {
    explicit CodeBlock(micula::Text source, std::wstring language = {})
        : Label(std::move(source)), language_(std::move(language)) {}

    const std::wstring &LanguageTag() const { return language_; }

    micula::Want Measure(const Room &room) const override {
        const auto &f = *room.fonts;
        const float width = (std::max)(1.f, room.width - 2 * pad);
        const float body = f.WrappedHeight(f.mono, GetText(), width);
        return {Axis::Fill(), Axis::Content(2 * pad + Header(f, width) +
                                            (std::max)(body, room.spec->labelH))};
    }

    void Paint(const Painter &p) override {
        if (!p.IntersectsClip(rect) || Width(rect) <= 0 || Height(rect) <= 0) return;
        p.PushClip(rect);
        p.FillRound(rect, 6, p.pal->subtleHover);
        p.StrokeRound(rect, 6, p.pal->cardStroke);
        auto inner = Rect(rect.left + pad, rect.top + pad, Width(rect) - 2 * pad, Height(rect) - 2 * pad);
        if (Width(inner) > 0 && Height(inner) > 0) {
            if (!language_.empty()) {
                p.TextWrapped(language_, inner, p.font->caption, p.pal->textSecondary);
                inner.top += Header(*p.font, Width(inner));
            }
            p.TextWrapped(GetText(), inner, p.font->mono, p.pal->textPrimary);
        }
        p.PopClip();
    }

private:
    static constexpr float pad = 12;
    std::wstring language_;
    float Header(const Fonts &f, float width) const {
        return language_.empty() ? 0 : f.WrappedHeight(f.caption, language_, width) + 6;
    }
};

} // namespace micula
