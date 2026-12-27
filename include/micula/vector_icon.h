#pragma once
#include "icon.h"
#include "path_literal.h"
#include <cmath>
#include <functional>
#include <vector>

namespace micula::vector_icon {
using Frame = PathStyle;
using Sample = std::function<Frame(double seconds, ColorF foreground)>;

namespace detail {
inline bool build(Painter::Path &path, const Painter &p, const Command *commands, size_t count) {
    if (!path.Begin(p)) return false;
    PointF at{};
    for (size_t i = 0; i < count; ++i) {
        const auto &c = commands[i];
        const auto *v = c.v;
        auto pt = [&](int j) { return Point(v[j], v[j+1]); };
        switch (c.op) {
        case 'M': path.MoveTo(at = pt(0)); break;
        case 'L': path.LineTo(at = pt(0)); break;
        case 'H': at.x = v[0]; path.LineTo(at); break;
        case 'V': at.y = v[0]; path.LineTo(at); break;
        case 'Q': path.QuadraticTo(pt(0), at = pt(2)); break;
        case 'C': path.CubicTo(pt(0), pt(2), at = pt(4)); break;
        case 'A': path.ArcTo(at = pt(5), v[0], v[1], v[2], v[3]!=0, v[4]!=0); break;
        case 'Z': path.Close(); break;
        }
    }
    return path.Finish();
}
}

// Keep only the used prefix of the parser's scratch buffer in the executable.
// A reference template parameter also rules out temporaries and stack paths.
template<auto &path>
struct Source {
    static constexpr auto data=[] {
        std::array<Command,path.count> out{};
        for (size_t i=0;i<path.count;++i) out[i]=path.commands[i];
        return out;
    }();
};

// Each shape is used on one UI thread. No device brush is kept across frames.
class Shape final : public IconShape {
    const Command *commands_;
    size_t count_;
    float view_, size_;
    Frame still_;
    Sample sample_;
    mutable Painter::Path path_;

public:
    template<auto &path>
    Shape(Source<path>, float view, float size, Frame still, Sample sample)
        : commands_(Source<path>::data.data()), count_(Source<path>::data.size()), view_(view), size_(size),
          still_(still), sample_(std::move(sample)) {}
    float Width(const Fonts &, TextFormat *) const override { return size_; }
    bool AnimationWanted() const override { return sample_ && Animations(); }
    bool AnimationBounds(const RectF &box, RectF &bounds) const override {
        const float side=(std::min)({size_,box.right-box.left,box.bottom-box.top});
        bounds=Rect((box.left+box.right-side)/2,(box.top+box.bottom-side)/2,side,side);
        return true;
    }
    void Paint(const Painter &p, const RectF &box, const ColorF &ink, TextFormat *) const override {
        PaintAt(p,box,ink,AnimationWanted() ? MonotonicSeconds() : 0.);
    }
    void PaintAt(const Painter &p, const RectF &box, ColorF ink, double seconds) const {
        Frame f = sample_ ? sample_(seconds,ink) : still_;
        RectF bounds{};
        AnimationBounds(box,bounds);
        const float side=micula::Width(bounds);
        if (!(side>0 && view_>0) || (!f.fill && !(f.duty>0 && f.width>0 && f.repeat))) return;
        if (!path_.Ready(p) && !detail::build(path_,p,commands_,count_)) return;
        p.PushClip(bounds);
        const auto saved = p.Save();
        p.Translate(bounds.left,bounds.top);
        p.Scale(side/view_,side/view_,0,0);
        p.DrawPath(path_, ink, f, Point(0,0), Point(view_,0));
        p.Restore(saved);
        p.PopClip();
    }
};

// Reference template arguments require static storage for the compiled path.
template<auto &path>
Icon Static(float view, Frame frame={}, float size=16) {
    return Icon{std::make_shared<Shape>(Source<path>{},view,size,frame,nullptr)};
}
template<auto &path>
Icon Animated(float view, Sample sample, float size=16) {
    return Icon{std::make_shared<Shape>(Source<path>{},view,size,Frame{},std::move(sample))};
}
// Each layer receives the host's normalized progress. No clock or mutable
// animation state lives in the shared artwork.
struct LayerFrame {
    PathStyle style;
    ColorF ink;
    PointF pivot;
    PointF offset{};
    float scaleX = 1, scaleY = 1, degrees = 0, opacity = 1;
};
using LayerSample = std::function<void(LayerFrame &, float)>;

struct LayerSpec {
    const Command *commands;
    size_t count;
    PathStyle style;
    LayerSample sample;
};

template<auto &path>
LayerSpec Layer(PathStyle style = {}, LayerSample sample = {}) {
    return {Source<path>::data.data(), Source<path>::data.size(), style, std::move(sample)};
}

namespace detail {
class LayeredShape final : public IconShape {
    float view_, size_;
    std::vector<LayerSpec> layers_;
    std::unique_ptr<Painter::Path[]> paths_;
public:
    LayeredShape(float view, std::vector<LayerSpec> layers, float size)
        : view_(view), size_(size), layers_(std::move(layers)),
          paths_(std::make_unique<Painter::Path[]>(layers_.size())) {}
    float Width(const Fonts &, TextFormat *) const override { return size_; }
    void Paint(const Painter &p, const RectF &box, const ColorF &ink, TextFormat *format) const override {
        PaintProgress(p, box, ink, format, 0);
    }
    void PaintProgress(const Painter &p, const RectF &box, const ColorF &ink,
                       TextFormat *, float t) const override {
        const float side = (std::min)({size_, micula::Width(box), Height(box)});
        if (!(side > 0 && view_ > 0)) return;
        const auto bounds = Rect((box.left+box.right-side)/2, (box.top+box.bottom-side)/2, side, side);
        const auto original = p.Save();
        p.PushClip(bounds);
        p.Translate(bounds.left, bounds.top);
        p.Scale(side/view_, side/view_, 0, 0);
        const auto base = p.Save();
        for (size_t i = 0; i < layers_.size(); ++i) {
            const auto &layer = layers_[i];
            LayerFrame frame{layer.style, ink, Point(view_/2,view_/2)};
            if (layer.sample) layer.sample(frame, t);
            if (!(frame.opacity > 0) || !frame.scaleX || !frame.scaleY) continue;
            auto &path = paths_[i];
            if (!path.Ready(p) && !build(path, p, layer.commands, layer.count)) continue;
            const float alpha = (std::min)(1.f, frame.opacity);
            frame.ink.a *= alpha;
            frame.style.from.a *= alpha;
            frame.style.to.a *= alpha;
            if (frame.offset.x || frame.offset.y) p.Translate(frame.offset.x, frame.offset.y);
            if (frame.degrees) p.Rotate(frame.degrees, frame.pivot.x, frame.pivot.y);
            if (frame.scaleX != 1 || frame.scaleY != 1)
                p.Scale(frame.scaleX, frame.scaleY, frame.pivot.x, frame.pivot.y);
            p.DrawPath(path, frame.ink, frame.style, Point(0,0), Point(view_,0));
            p.Restore(base);
        }
        p.Restore(original);
        p.PopClip();
    }
};
} // namespace detail

inline Icon Layers(float view, std::vector<LayerSpec> layers, float size = 16) {
    if (layers.empty() || !(view > 0 && size > 0)) return {};
    return std::make_shared<detail::LayeredShape>(view, std::move(layers), size);
}
} // namespace micula::vector_icon
