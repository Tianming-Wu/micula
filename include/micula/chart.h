// Micula / chart.h
#pragma once

#include "window.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <deque>
#include <memory>
#include <optional>
#include <vector>

namespace micula {

struct ChartPoint { double x, y; };

struct ChartRange {
    double min = 0, max = 0;
    bool Fixed() const { return max > min && std::isfinite(max - min); }
};

struct ChartAxis {
    ChartRange range;                    // {} fits the series
    int divisions = 4;                   // intervals, excluding the outer border
    bool gridVisible = true;
};

enum class ChartInterpolation { Linear, Monotone };
enum class ChartAppear { None, Reveal, Fade };

struct ChartAnimation {
    ChartAppear appear = ChartAppear::None;
    bool morph = false;                  // SetData, matching X coordinates
    bool scroll = false;                 // ScrollTo, shared by all series
    float duration = motion::kNormal;     // seconds
    float (*easing)(float) = motion::Decel;
};

struct ChartTransform {
    RectF plot;
    ChartRange x, y;

    PointF ToPoint(ChartPoint v) const {
        return Point(plot.left + float((v.x - x.min) / (x.max - x.min)) * Width(plot),
                     plot.bottom - float((v.y - y.min) / (y.max - y.min)) * Height(plot));
    }
    ChartPoint ToValue(PointF pt) const {
        if (Width(plot) <= 0 || Height(plot) <= 0) return {x.min, y.min};
        return {x.min + (pt.x - plot.left) / Width(plot) * (x.max - x.min),
                y.min + (plot.bottom - pt.y) / Height(plot) * (y.max - y.min)};
    }
};

struct Chart;

class ChartSeries {
public:
    std::optional<ColorF> color, fill;   // palette accent and translucent stroke by default
    float thickness = 2;
    double baseline = 0;
    ChartInterpolation interpolation = ChartInterpolation::Linear;
    bool visible = true;
    std::optional<bool> morph;           // unset inherits Chart::animation.morph

    ChartSeries(const ChartSeries &) = delete;
    ChartSeries &operator=(const ChartSeries &) = delete;

    // The data belongs to the caller's time line, even during a transition.
    const std::deque<ChartPoint> &Data() const { return data_; }
    ChartPoint Displayed(size_t index) const {
        auto v = data_[index];
        if (blend_.Moving() && Animations())
            v.y = from_[index] * (1 - blend_.value) + v.y * blend_.value;
        return v;
    }

    void SetCapacity(size_t count);
    bool Push(double y) { return Push(data_.empty() ? 0 : data_.back().x + 1, y); }
    bool Push(double x, double y);
    bool SetData(const std::vector<ChartPoint> &points, std::optional<bool> animate = {});
    void Clear() { SetData({}); }

private:
    friend struct Chart;
    ChartSeries(Chart &owner, bool area) : owner_(owner), area_(area) {}
    Chart &owner_;
    bool area_;
    size_t capacity_ = 0;
    std::deque<ChartPoint> data_;
    std::vector<double> from_;
    motion::Track blend_{1};

    void Finish() {
        blend_.Set(1);
        from_.clear();
    }
};

struct Chart : Widget {
    ChartAxis xAxis{{}, 10}, yAxis;
    ChartAnimation animation;
    float height = 160;
    bool borderVisible = false;
    std::optional<ColorF> background, gridColor, borderColor;

    ChartSeries &AddLine() { return AddSeries(false); }
    ChartSeries &AddArea() { return AddSeries(true); }
    void ClearSeries() {
        series_.clear();
        started_ = false;
        FinishAnimations();
    }

    micula::Want Measure(const Room &) const override {
        return {Axis::Fill(), height > 0 ? Axis::Fixed(height) : Axis::Fill()};
    }
    AccessibleRole DescribeRole() const override { return AccessibleRole::Image; }

    // Keep scrolling independent of sample arrival. Several feeds can append before
    // the caller advances their common time window once.
    bool ScrollTo(double right, std::optional<bool> animate = {}) {
        const auto old = xAxis.range;
        if (!old.Fixed()) return false;
        const ChartRange next{right - (old.max - old.min), right};
        if (!next.Fixed()) return false;
        scrollStart_ = DisplayX().min;
        xAxis.range = next;
        Start(scroll_, animate.value_or(animation.scroll) && scrollStart_ != next.min);
        Invalidate();
        return true;
    }

    void Replay() {
        Start(entrance_, animation.appear != ChartAppear::None);
        Invalidate();
    }

    void FinishAnimations() {
        scroll_.Set(1);
        entrance_.Set(1);
        for (auto &s : series_) s->Finish();
        Invalidate();
    }

    bool Animating() const override {
        if (entrance_.Moving() || scroll_.Moving() || Widget::Animating()) return true;
        for (const auto &s : series_) if (s->blend_.Moving()) return true;
        return false;
    }

    void Tick(float dt) override {
        Widget::Tick(dt);
        const auto step = [&](motion::Track &track, bool active) {
            if (!active || !CanAnimate()) track.Set(1);
            else track.Step(dt, animation.duration, animation.easing ? animation.easing : motion::Decel);
        };
        step(entrance_, animation.appear != ChartAppear::None);
        step(scroll_, xAxis.range.Fixed());
        for (auto &s : series_) {
            if (!s->blend_.Moving()) continue;
            step(s->blend_, s->visible);
            if (!s->blend_.Moving()) s->from_.clear();
        }
    }

    ChartTransform Transform() const;
    void Paint(const Painter &p) override;

private:
    friend class ChartSeries;
    std::vector<std::unique_ptr<ChartSeries>> series_;
    motion::Track entrance_{1}, scroll_{1};
    double scrollStart_ = 0;
    bool started_ = false;

    ChartSeries &AddSeries(bool area) {
        series_.push_back(std::unique_ptr<ChartSeries>(new ChartSeries(*this, area)));
        return *series_.back();
    }
    bool CanAnimate() const {
        return Animations() && animation.duration > 0 && std::isfinite(animation.duration);
    }
    void Start(motion::Track &t, bool play) const {
        t.Set(play && CanAnimate() ? 0.f : 1.f);
        t.To(1);
    }
    ChartRange DisplayX() const {
        const auto x = xAxis.range;
        if (!scroll_.Moving() || !CanAnimate() || !x.Fixed()) return x;
        const double offset = (scrollStart_ - x.min) * (1 - scroll_.value);
        return {x.min + offset, x.max + offset};
    }
    void Changed(bool hasData) {
        if (!hasData && std::all_of(series_.begin(), series_.end(),
                                   [](const auto &s) { return s->data_.empty(); })) {
            started_ = false;
            entrance_.Set(1);
        } else if (hasData && !started_) {
            started_ = true;
            Start(entrance_, animation.appear != ChartAppear::None);
        }
        Invalidate();
    }
    void DrawSeries(const Painter &p, const ChartTransform &map, const ChartSeries &s) const;
};

inline void ChartSeries::SetCapacity(size_t count) {
    capacity_ = count;
    if (!count || data_.size() <= count) return;
    Finish();
    while (data_.size() > count) data_.pop_front();
    owner_.Invalidate();
}

inline bool ChartSeries::Push(double x, double y) {
    if (!std::isfinite(x) || !std::isfinite(y) || (!data_.empty() && x <= data_.back().x))
        return false;
    Finish();
    data_.push_back({x, y});
    if (capacity_ && data_.size() > capacity_) data_.pop_front();
    owner_.Changed(true);
    return true;
}

inline bool ChartSeries::SetData(const std::vector<ChartPoint> &points, std::optional<bool> animate) {
    for (size_t i = 0; i < points.size(); ++i) {
        const auto &v = points[i];
        if (!std::isfinite(v.x) || !std::isfinite(v.y) || (i && v.x <= points[i-1].x))
            return false;
    }
    const auto count = capacity_ ? (std::min)(capacity_, points.size()) : points.size();
    const auto begin = points.end() - static_cast<std::ptrdiff_t>(count);
    bool play = count && count == data_.size() && owner_.CanAnimate() && visible &&
                animate.value_or(morph.value_or(owner_.animation.morph));
    // Matching by array slot alone would turn a sliding history into fabricated samples.
    for (size_t i = 0; play && i < count; ++i)
        if (data_[i].x != begin[i].x) play = false;
    if (play) {
        from_.resize(count);
        bool changed = false;
        for (size_t i = 0; i < count; ++i) {
            from_[i] = Displayed(i).y;
            if (from_[i] != begin[i].y) changed = true;
        }
        play = changed;
    }
    if (!play) from_.clear();
    owner_.Start(blend_, play);
    data_.assign(begin, points.end());
    owner_.Changed(count != 0);
    return true;
}

inline ChartTransform Chart::Transform() const {
    auto x = DisplayX(), y = yAxis.range;
    const bool fitX = !x.Fixed(), fitY = !y.Fixed();
    bool any = false;
    if (!fitX && !fitY) return {rect, x, y};
    for (const auto &s : series_) {
        if (!s->visible || s->data_.empty()) continue;
        if (fitX) {
            const double first = s->data_.front().x, last = s->data_.back().x;
            x = any ? ChartRange{(std::min)(x.min, first), (std::max)(x.max, last)}
                    : ChartRange{first, last};
        }
        if (fitY) {
            if (!any) y.min = y.max = s->Displayed(0).y;
            const auto include = [&](double v) {
                y.min = (std::min)(y.min, v);
                y.max = (std::max)(y.max, v);
            };
            if (s->area_) include(s->baseline);
            for (size_t i = 0; i < s->data_.size(); ++i) include(s->Displayed(i).y);
        }
        any = true;
    }
    const auto resolve = [any](ChartRange r) {
        if (r.Fixed()) return r;
        if (!any) return ChartRange{0, 1};
        const double pad = (std::max)(0.5, std::abs(r.min) * 1e-12);
        return ChartRange{r.min - pad, r.min + pad};
    };
    return {rect, resolve(x), resolve(y)};
}

namespace detail {
// A horizontal tangent at a turning point, a harmonic mean on a rising or
// falling run. Each tangent is bounded by twice either adjacent secant.
inline double ChartSlope(ChartPoint a, ChartPoint b, ChartPoint c) {
    const double l = (b.y - a.y) / (b.x - a.x);
    const double r = (c.y - b.y) / (c.x - b.x);
    if (l == 0 || r == 0 || (l < 0) != (r < 0)) return 0;
    return 2 / (1 / l + 1 / r);
}
} // namespace detail

inline void Chart::DrawSeries(const Painter &p, const ChartTransform &map, const ChartSeries &s) const {
    const auto &data = s.data_;
    if (data.empty() || data.front().x > map.x.max || data.back().x < map.x.min) return;
    const auto stroke = s.color.value_or(p.pal->accent);
    auto fill = stroke;
    fill.a *= .18f;
    fill = s.area_ ? s.fill.value_or(fill) : Rgb(0, 0);
    const float width = (std::max)(0.f, s.thickness);
    if (data.size() == 1) {
        const auto pt = map.ToPoint(s.Displayed(0));
        p.FillEllipse(pt.x, pt.y, width, width, stroke);
        return;
    }

    // Include the segment crossing the left clip and evaluate tangents with
    // neighbours beyond both edges so a pan does not change the curve.
    auto it = std::lower_bound(data.begin(), data.end(), map.x.min,
        [](ChartPoint v, double x) { return v.x < x; });
    size_t i = size_t(it - data.begin());
    if (i) --i;
    auto a = s.Displayed(i);
    const auto first = map.ToPoint(a);
    Painter::Path path(p, first);
    for (; i + 1 < data.size() && a.x < map.x.max; ++i) {
        const auto b = s.Displayed(i + 1);
        if (s.interpolation == ChartInterpolation::Monotone) {
            const double dx = b.x - a.x, slope = (b.y - a.y) / dx;
            const double left = i ? detail::ChartSlope(s.Displayed(i - 1), a, b) : slope;
            const double right = i + 2 < data.size() ? detail::ChartSlope(a, b, s.Displayed(i + 2)) : slope;
            path.CubicTo(map.ToPoint({a.x + dx/3, a.y + left*dx/3}),
                         map.ToPoint({b.x - dx/3, b.y - right*dx/3}), map.ToPoint(b));
        } else {
            path.LineTo(map.ToPoint(b));
        }
        a = b;
    }
    if (fill.a > 0) {
        const auto bottom = map.ToPoint({a.x, std::clamp(s.baseline, map.y.min, map.y.max)});
        path.UnstrokedLineTo(bottom);
        path.UnstrokedLineTo(Point(first.x, bottom.y));
    }
    path.Paint(p, fill, width > 0 ? stroke : Rgb(0, 0), width);
}

inline void Chart::Paint(const Painter &p) {
    if (Width(rect) <= 0 || Height(rect) <= 0 || !p.IntersectsClip(rect)) return;
    const auto map = Transform();
    p.PushClip(rect);
    if (background) p.Fill(rect, *background);
    const auto grid = gridColor.value_or(p.pal->controlStroke);
    const auto drawGrid = [&](const ChartAxis &axis, bool vertical) {
        if (!axis.gridVisible) return;
        const float span = vertical ? Width(rect) : Height(rect);
        if (axis.divisions > span) return;
        for (int i = 1; i < axis.divisions; ++i) {
            const float at = std::floor(span * i / axis.divisions);
            if (vertical) p.Fill(Rect(rect.left + at, rect.top, 1, Height(rect)), grid);
            else p.Fill(Rect(rect.left, rect.top + at, Width(rect), 1), grid);
        }
    };
    drawGrid(xAxis, true);
    drawGrid(yAxis, false);
    const float t = CanAnimate() ? entrance_.value : 1.f;
    const bool reveal = t < 1 && animation.appear == ChartAppear::Reveal;
    const bool fade = t < 1 && animation.appear == ChartAppear::Fade;
    if (reveal) p.PushClip(Rect(rect.left, rect.top, Width(rect) * t, Height(rect)));
    if (fade) p.PushOpacity(rect, t);
    for (const auto &s : series_) if (s->visible) DrawSeries(p, map, *s);
    if (fade) p.PopOpacity();
    if (reveal) p.PopClip();
    if (borderVisible && Width(rect) >= 1 && Height(rect) >= 1)
        p.StrokeRound(rect, 0, borderColor.value_or(p.pal->controlStrong));
    p.PopClip();
}

} // namespace micula
