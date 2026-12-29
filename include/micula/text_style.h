#pragma once

#include "theme.h"
#include <optional>

namespace micula {

enum class TextColorRole { Primary, Secondary, Disabled, Accent, Error, Warning, Success };

struct TextColor {
    ColorF color{};
    std::optional<TextColorRole> role;

    TextColor(ColorF value) : color(value) {}
    TextColor(TextColorRole value) : role(value) {}
    ColorF Resolve(const Palette &pal) const {
        if (!role) return color;
        switch (*role) {
        case TextColorRole::Primary: return pal.textPrimary;
        case TextColorRole::Secondary: return pal.textSecondary;
        case TextColorRole::Disabled: return pal.textDisabled;
        case TextColorRole::Accent: return pal.accent;
        case TextColorRole::Error: return Rgb(pal.dark ? 0xff9999 : 0xc42b1c);
        case TextColorRole::Warning: return Rgb(pal.dark ? 0xffce75 : 0x895600);
        case TextColorRole::Success: return Rgb(pal.dark ? 0x81d994 : 0x107c10);
        }
        return color;
    }
};

// Sparse properties overlay in submission order. A supplied Font sets all
// typeface properties. Decorations and colors remain independently optional.
struct TextStyle {
    Font font;
    std::wstring family;
    std::optional<float> size;
    std::optional<TextColor> foreground, background;
    std::optional<bool> underline, bold, italic, strike;
    bool code = false;

    static TextStyle Bold() { TextStyle s; s.bold = true; return s; }
    static TextStyle Color(TextColor c) { TextStyle s; s.foreground = c; return s; }
};

struct TextSpan : TextStyle {
    size_t at = 0, len = 0;
    TextSpan() = default;
    TextSpan(size_t start, size_t length, TextStyle style = {})
        : TextStyle(std::move(style)), at(start), len(length) {}
    // Display-only replacement for a single U+00B7 in a rich label.
    bool separator = false;
    static TextSpan Separator(size_t at) {
        TextSpan span(at, 1);
        span.separator = true;
        return span;
    }
    static TextSpan Code(size_t start, size_t length) {
        TextSpan span(start, length);
        span.code = true;
        return span;
    }
};

namespace detail {

inline void ApplyRunFormat(IDWriteTextLayout *layout, const TextSpan &run, DWRITE_TEXT_RANGE range,
                           IDWriteTextFormat *fallback = nullptr) {
    if (auto *typeface = run.font.Empty() ? fallback : run.font.Get()) {
        layout->SetFontSize(typeface->GetFontSize(), range);
        layout->SetFontWeight(typeface->GetFontWeight(), range);
        layout->SetFontStyle(typeface->GetFontStyle(), range);
        const UINT32 length = typeface->GetFontFamilyNameLength();
        if (length) {
            std::wstring family(static_cast<size_t>(length) + 1, L'\0');
            if (SUCCEEDED(typeface->GetFontFamilyName(family.data(), length + 1)))
                layout->SetFontFamilyName(family.c_str(), range);
        }
    }
    if (!run.family.empty()) layout->SetFontFamilyName(run.family.c_str(), range);
    if (run.size && *run.size > 0) layout->SetFontSize(*run.size, range);
    if (run.bold) layout->SetFontWeight(*run.bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL, range);
    if (run.italic) layout->SetFontStyle(*run.italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL, range);
    if (run.strike) layout->SetStrikethrough(*run.strike, range);
    if (run.underline) layout->SetUnderline(*run.underline, range);
}

} // namespace detail
} // namespace micula
