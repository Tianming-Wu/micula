#pragma once

#include "theme.h"

namespace micula {

// A range of UTF-16 code units in the widget's text. An empty Font inherits
// the widget's font. Font owns a reference to any supplied format.
struct Run {
    size_t at = 0;
    size_t len = 0;
    Font font;
    bool hasColor = false;
    ColorF color = {};
    bool underline = false;
    bool bold = false;
    bool italic = false;
    bool strike = false;
    bool code = false; // RichLabel: use the window's mono font and a shaded background.

    static Run Code(size_t at, size_t len) {
        Run run;
        run.at = at;
        run.len = len;
        run.code = true;
        return run;
    }
};

#ifdef _WIN32
namespace detail {

inline void ApplyRunFormat(IDWriteTextLayout *layout, const Run &run, DWRITE_TEXT_RANGE range,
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
    if (run.bold) layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, range);
    if (run.italic) layout->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, range);
    if (run.strike) layout->SetStrikethrough(TRUE, range);
    layout->SetUnderline(run.underline ? TRUE : FALSE, range);
}

} // namespace detail
#endif
} // namespace micula
