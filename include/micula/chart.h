// Micula / chart.h
#pragma once

#include "window.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cwchar>
#include <deque>
#include <functional>
#include <string>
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
    bool labelsVisible = false;
    bool ticksVisible = false;
    std::wstring title;
    float labelWidth = 52;               // DIPs reserved for vertical-axis labels
    std::function<std::wstring(double)> format;

    std::wstring Label(double value) const {
        if (format) return format(value);
        wchar_t text[48];
        std::swprintf(text, 48, L"%.6g", value);
        return text;
    }
};

enum class ChartDrag { None, Pan, BoxZoom };

struct ChartInteraction {
    bool tooltip = false;
    bool crosshair = false;
    bool selectable = false;
    bool wheelZoom = false;
    ChartDrag drag = ChartDrag::None;
};

struct ChartGuide {
    double value;
    ColorF color;
    std::wstring label;
    bool vertical = false;
    bool useRightAxis = false;
};

enum class ChartInterpolation { Linear, Monotone };
enum class ChartAppear { None, Reveal, Fade };

struct ChartAnimation {
    ChartAppear appear = ChartAppear::None;
    bool morph = false;                  // SetData, matching X coordinates
    bool range = false;                  // zoom or reset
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
class ChartSeries;

struct ChartMarker {
    const ChartSeries &series;
    size_t index;
    ChartPoint value;
    PointF point;
    ColorF color;
};

class ChartSeries {
public:
    std::optional<ColorF> color, fill;   // palette accent and translucent stroke by default
    std::wstring name;
    bool useRightAxis = false;
    float markerRadius = 0;
    bool labelsVisible = false;
    std::function<void(const Painter &, const ChartMarker &)> drawPoint;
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
    ChartAxis xAxis{{}, 10}, yAxis, rightAxis{{}, 4, false};
    ChartInteraction interaction;
    std::vector<ChartGuide> guides;
    std::function<void(const ChartMarker &)> onSelect;
    ChartAnimation animation;
    float height = 160;
    bool borderVisible = false;
    bool legendVisible = false;
    std::wstring title;
    std::optional<ColorF> background, gridColor, borderColor;

    ChartSeries &AddLine() { return AddSeries(false); }
    ChartSeries &AddArea() { return AddSeries(true); }
    void ClearSeries() {
        selection_ = nullptr;
        view_.reset();
        OnPressCanceled();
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
        zoom_.Set(1);
        scroll_.Set(1);
        entrance_.Set(1);
        for (auto &s : series_) s->Finish();
        Invalidate();
    }

    bool Animating() const override {
        if (zoom_.Moving() || entrance_.Moving() || scroll_.Moving() || Widget::Animating()) return true;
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
        step(zoom_, animation.range);
        step(scroll_, xAxis.range.Fixed());
        for (auto &s : series_) {
            if (!s->blend_.Moving()) continue;
            step(s->blend_, s->visible);
            if (!s->blend_.Moving()) s->from_.clear();
        }
    }

    RectF PlotArea() const;
    ChartTransform Transform(bool right = false) const { return Map(DisplayRanges(), right); }
    std::optional<ChartMarker> Nearest(PointF point) const;
    std::optional<ChartMarker> Selection() const;
    void ClearSelection() { selection_ = nullptr; Invalidate(); }
    void ResetZoom();
    bool Zoomed() const { return view_.has_value(); }
    bool TracksPointer() const override {
        return interaction.tooltip || interaction.crosshair || Dragging();
    }
    bool Dragging() const override { return gesture_ != ChartDrag::None; }
    void OnPointerMove(float x, float y) override { pointer_ = Point(x, y); }
    bool OnWheel(float x, float y, float notches) override;
    void OnPress(float x, float y) override;
    void OnDrag(float x, float y) override;
    void OnRelease() override;
    void OnPressCanceled() override { gesture_ = ChartDrag::None; moved_ = false; }
    void OnClick() override;
    void OnDoubleClick() override {
        if (interaction.wheelZoom || interaction.drag != ChartDrag::None) ResetZoom();
        else OnClick();
    }
    void Paint(const Painter &p) override;

private:
    friend class ChartSeries;
    struct Ranges { ChartRange x, y, right; };
    Ranges BaseRanges() const;
    Ranges DisplayRanges() const;
    ChartTransform Map(const Ranges &r, bool right = false) const {
        return {PlotArea(), r.x, right ? r.right : r.y};
    }
    void ChangeView(const Ranges &base, double x0, double x1, double y0, double y1, bool animate);
    std::optional<Ranges> view_;
    Ranges source_{}, dragStart_{};
    motion::Track zoom_{1};
    ChartDrag gesture_ = ChartDrag::None;
    PointF anchor_{}, pointer_{};
    bool moved_ = false;
    const ChartSeries *selection_ = nullptr;
    double selectedX_ = 0;
    std::optional<ChartMarker> Hit(const Ranges &r, PointF point, bool selected) const;
    void DrawOverlay(const Painter &p, const Ranges &r) const;
    void DrawGuides(const Painter &p, const Ranges &r) const;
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
    bool Header() const { return legendVisible || !title.empty(); }
    void DrawAxes(const Painter &p, const ChartTransform &map, ChartRange rightY) const;
    void DrawMarkers(const Painter &p, const ChartTransform &map, const ChartSeries &s) const;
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

// Keep plot geometry independent of the current reading and the paint pass.
// Labels changing digit count during a pan must not move the pointer's anchor.
inline RectF Chart::PlotArea() const {
    auto box = rect;
    if (Header()) box.top += 30;
    if (yAxis.labelsVisible) box.left += (std::max)(0.f, yAxis.labelWidth) + 4;
    if (rightAxis.labelsVisible) box.right -= (std::max)(0.f, rightAxis.labelWidth) + 4;
    if (!rightAxis.title.empty()) box.right -= 22;
    if (rightAxis.ticksVisible) box.right -= 5;
    if (yAxis.labelsVisible || rightAxis.labelsVisible) {
        box.top += 9;
        box.bottom -= 9;
    }
    if (!yAxis.title.empty()) box.left += 22;
    if (!xAxis.title.empty()) box.bottom -= 22;
    if (xAxis.labelsVisible) box.bottom -= 22;
    if (xAxis.ticksVisible) box.bottom -= 5;
    if (yAxis.ticksVisible) box.left += 5;
    box.left = (std::min)(box.left, rect.right);
    box.top = (std::min)(box.top, rect.bottom);
    box.right = (std::max)(box.left, box.right);
    box.bottom = (std::max)(box.top, box.bottom);
    return box;
}

inline Chart::Ranges Chart::BaseRanges() const {
    Ranges r{DisplayX(), yAxis.range, rightAxis.range};
    if (r.x.Fixed() && r.y.Fixed() && r.right.Fixed()) return r;
    struct Extent {
        bool any = false;
        ChartRange bounds{};
        void Add(double v) {
            if (!any) bounds = {v, v};
            else { bounds.min = (std::min)(bounds.min, v); bounds.max = (std::max)(bounds.max, v); }
            any = true;
        }
        ChartRange Resolve(ChartRange fixed) const {
            if (fixed.Fixed()) return fixed;
            if (!any) return {0, 1};
            if (bounds.Fixed()) return bounds;
            const double pad = (std::max)(0.5, std::abs(bounds.min) * 1e-12);
            return {bounds.min - pad, bounds.min + pad};
        }
    } x, left, right;
    for (const auto &s : series_) {
        if (!s->visible || s->data_.empty()) continue;
        if (!r.x.Fixed()) {
            x.Add(s->data_.front().x);
            x.Add(s->data_.back().x);
        }
        auto &y = s->useRightAxis ? right : left;
        if ((s->useRightAxis ? r.right : r.y).Fixed()) continue;
        if (s->area_) y.Add(s->baseline);
        for (size_t k = 0; k < s->data_.size(); ++k) y.Add(s->Displayed(k).y);
    }
    return {x.Resolve(r.x), left.Resolve(r.y), right.Resolve(r.right)};
}

inline Chart::Ranges Chart::DisplayRanges() const {
    const auto to = view_ ? *view_ : BaseRanges();
    if (!zoom_.Moving() || !CanAnimate()) return to;
    const auto mix = [t = zoom_.value](ChartRange a, ChartRange b) {
        return ChartRange{a.min + (b.min - a.min)*t, a.max + (b.max - a.max)*t};
    };
    return {mix(source_.x, to.x), mix(source_.y, to.y), mix(source_.right, to.right)};
}

#include "chart/drawing.inc"
#include "chart/interaction.inc"

} // namespace micula
