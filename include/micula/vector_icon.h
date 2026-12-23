#pragma once
#include "icon.h"
#include "path_literal.h"
#include <cmath>
#include <functional>

namespace micula::vector_icon {
using Microsoft::WRL::ComPtr;

// Units are in a square viewBox. Start is measured forward in turns of
// the contour. Duty is the visible fraction of each of 'repeat' periods.
struct Frame {
    float width = 1.5f;
    float start = 0, duty = 1;
    unsigned repeat = 1;
    bool round = true, fill = false, gradient = false;
    ColorF from{}, to{};
};
using Sample = std::function<Frame(double seconds, ColorF foreground)>;

namespace detail {
inline bool build(ID2D1Factory *factory, const Command *commands, size_t count,
                  ID2D1PathGeometry **result) {
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return false;
    bool open = false;
    D2D1_POINT_2F at{};
    for (size_t i=0;i<count;++i) {
        const auto &c=commands[i];
        const auto *v=c.v;
        auto pt=[&](int j){ return D2D1::Point2F(v[j],v[j+1]); };
        switch (c.op) {
        case 'M':
            if (open) sink->EndFigure(D2D1_FIGURE_END_OPEN);
            sink->BeginFigure(at=pt(0),D2D1_FIGURE_BEGIN_FILLED);
            open=true;
            break;
        case 'L': sink->AddLine(at=pt(0)); break;
        case 'H': at.x=v[0]; sink->AddLine(at); break;
        case 'V': at.y=v[0]; sink->AddLine(at); break;
        case 'Q': sink->AddQuadraticBezier({pt(0),at=pt(2)}); break;
        case 'C': sink->AddBezier({pt(0),pt(2),at=pt(4)}); break;
        case 'A':
            sink->AddArc({at=pt(5),{v[0],v[1]},v[2],
                v[4] ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE,
                v[3] ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL});
            break;
        case 'Z': sink->EndFigure(D2D1_FIGURE_END_CLOSED); open=false; break;
        }
    }
    if (open) sink->EndFigure(D2D1_FIGURE_END_OPEN);
    if (FAILED(sink->Close())) return false;
    *result=path.Detach();
    return true;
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
    mutable ComPtr<ID2D1Factory> factory_;
    mutable ComPtr<ID2D1PathGeometry> path_;
    mutable float length_ = 0;
    // Stroke styles belong to the factory. Keep only the most recent one,
    // even when a moving dash produces a new combination on every frame.
    mutable ComPtr<ID2D1StrokeStyle> stroke_;
    mutable float dash_ = 0, gap_ = 0, offset_ = 0;
    mutable bool round_ = false;

public:
    template<auto &path>
    Shape(Source<path>, float view, float size, Frame still, Sample sample)
        : commands_(Source<path>::data.data()), count_(Source<path>::data.size()), view_(view), size_(size),
          still_(still), sample_(std::move(sample)) {}
    float Width(const Fonts &, IDWriteTextFormat *) const override { return size_; }
    bool AnimationWanted() const override { return sample_ && Animations(); }
    bool AnimationBounds(const RectF &box, RectF &bounds) const override {
        const float side=(std::min)({size_,box.right-box.left,box.bottom-box.top});
        bounds=Rect((box.left+box.right-side)/2,(box.top+box.bottom-side)/2,side,side);
        return true;
    }
    void Paint(const Painter &p, const RectF &box, const ColorF &ink, IDWriteTextFormat *) const override {
        PaintAt(p,box,ink,AnimationWanted() ? MonotonicSeconds() : 0.);
    }
    void PaintAt(const Painter &p, const RectF &box, ColorF ink, double seconds) const {
        Frame f = sample_ ? sample_(seconds,ink) : still_;
        RectF bounds{};
        AnimationBounds(box,bounds);
        const float side=micula::Width(bounds);
        if (!(side>0 && view_>0) || (!f.fill && !(f.duty>0 && f.width>0 && f.repeat))) return;
        ComPtr<ID2D1Factory> factory;
        p.rt->GetFactory(&factory);
        if (factory.Get()!=factory_.Get() || !path_) {
            path_.Reset();
            stroke_.Reset();
            factory_=factory;
            if (!detail::build(factory.Get(),commands_,count_,&path_)) return;
            if (FAILED(path_->ComputeLength(nullptr,.01f,&length_))) { path_.Reset(); return; }
        }

        ComPtr<ID2D1LinearGradientBrush> gradient;
        ID2D1Brush *brush=nullptr;
        if (f.gradient) {
            const D2D1_GRADIENT_STOP stops[]={{0,f.from},{1,f.to}};
            ComPtr<ID2D1GradientStopCollection> colors;
            if (FAILED(p.rt->CreateGradientStopCollection(stops,2,&colors)) ||
                FAILED(p.rt->CreateLinearGradientBrush(
                    D2D1::LinearGradientBrushProperties({0,0},{view_,0}),colors.Get(),&gradient))) return;
            brush=gradient.Get();
        } else brush=p.Brush(ink);

        if (!f.fill) {
            auto props=D2D1::StrokeStyleProperties();
            if (f.round) {
                props.startCap=props.endCap=props.dashCap=D2D1_CAP_STYLE_ROUND;
                props.lineJoin=D2D1_LINE_JOIN_ROUND;
            }
            float pattern[2]{};
            if (f.duty<1) {
                if (!(length_>0)) return;
                const float period=length_/f.width/f.repeat;
                pattern[0]=period*f.duty;
                pattern[1]=period*(1-f.duty);
                props.dashStyle=D2D1_DASH_STYLE_CUSTOM;
                props.dashOffset=(std::ceil(f.start)-f.start)*period*f.repeat;
            }
            if (!stroke_ || round_!=f.round || dash_!=pattern[0] || gap_!=pattern[1] ||
                offset_!=props.dashOffset) {
                ComPtr<ID2D1StrokeStyle> next;
                if (FAILED(factory->CreateStrokeStyle(props,f.duty<1 ? pattern : nullptr,
                                                      f.duty<1 ? 2 : 0,&next))) return;
                stroke_=std::move(next);
                round_=f.round;
                dash_=pattern[0];
                gap_=pattern[1];
                offset_=props.dashOffset;
            }
        }
        // A wide stroke or out-of-view path must never escape the promised damage box.
        p.PushClip(bounds);
        auto saved=p.Save();
        p.Restore(D2D1::Matrix3x2F::Scale(side/view_,side/view_) *
                  D2D1::Matrix3x2F::Translation(bounds.left,bounds.top) * saved);
        if (f.fill) p.rt->FillGeometry(path_.Get(),brush);
        else p.rt->DrawGeometry(path_.Get(),brush,f.width,stroke_.Get());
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
} // namespace micula::vector_icon
