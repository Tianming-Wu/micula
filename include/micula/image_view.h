// Micula / image_view.h

#pragma once

#include "window.h"

#ifdef _WIN32
#include <algorithm>
#include <string>
#include <utility>

namespace micula {

// A static image from disk, centered and fitted inside its layout rectangle.
struct ImageView : Widget {
    ImageView(std::wstring path, float width, float height, UINT maxDecodeWidth = 0,
              UINT maxDecodeHeight = 0)
        : path_(std::move(path)), width_(width), height_(height),
          maxDecodeWidth_(maxDecodeWidth), maxDecodeHeight_(maxDecodeHeight) {}

    void SetSource(std::wstring path) {
        pixels_.reset();
        path_ = std::move(path);
        Invalidate();
    }

    // Call on the UI thread. Null clears the image while a request is pending.
    void SetPixels(std::shared_ptr<const ImagePixels> pixels) {
        path_.clear();
        pixels_ = std::move(pixels);
        Invalidate();
    }

    micula::Want Measure(const Room &) const override {
        return micula::Want(Axis::Fixed(width_), Axis::Fixed(height_));
    }

    void Paint(const Painter &p) override { PaintSource(p, pixels_); }

protected:
    void PaintSource(const Painter &p, const std::shared_ptr<const ImagePixels> &pixels) const {
        p.DrawImageFit(surface(), rect, path_, pixels, maxDecodeWidth_, maxDecodeHeight_);
    }

private:
    std::wstring path_;
    float width_;
    float height_;
    UINT maxDecodeWidth_;
    UINT maxDecodeHeight_;
    std::shared_ptr<const ImagePixels> pixels_;
};

}  // namespace micula
#endif
