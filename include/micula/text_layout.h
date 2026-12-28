#pragma once

#include "window.h"
#include "text_style.h"
#ifdef _WIN32
#include <dwrite_1.h>
#endif
#include <string>
#include <vector>

namespace micula {

// Offsets are UTF-16 code units on both hosts. Coordinates are local to the layout.
struct TextLayoutHit {
    size_t caret = 0;
    size_t character = 0;
    bool inside = false;
};

struct TextLayoutOptions {
    float height = 100000.f;
    float lineHeight = 0; // multiple of the font size, zero keeps natural line metrics
    bool wrap = true;
    bool centerVertically = false;
    bool ellipsis = false;
    TextAlign align = TextAlign::Left;
};

struct TextLine {
    size_t start, length, newlineLength;
    float height, baseline;
};

#ifdef _WIN32
#include "backend/windows_text_layout.inc"
#elif defined(__ANDROID__)
#include "backend/android/text_layout.inc"
#endif
} // namespace micula
