// Micula / chart.h
#pragma once

#include "window.h"
#include "chart_data.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cwchar>
#include <ctime>
#include <deque>
#include <functional>
#include <string>
#include <tuple>
#include <memory>
#include <optional>
#include <vector>

namespace micula {

enum class ChartTime { None, UtcTime, UtcDate, UtcDateTime };

struct ChartAxis {
    ChartRange range;                    // {} fits the series
    int divisions = 4;                   // intervals, excluding the outer border
    bool gridVisible = true;
    bool labelsVisible = false;
    bool ticksVisible = false;
    std::wstring title;
    float labelWidth = 52;               // DIPs reserved for vertical-axis labels
    std::function<std::wstring(double)> format;

    bool autoTicks = false;
    std::vector<double> Ticks(ChartRange visible, float span, float spacing = 72) const;
    ChartTime time = ChartTime::None;
    std::vector<std::wstring> categories;
    void SetCategories(std::vector<std::wstring> names) {
        categories = std::move(names);
        range = categories.empty() ? ChartRange{} : ChartRange{-.5, double(categories.size()) - .5};
        labelsVisible = !categories.empty();
    }

    std::wstring Label(double value) const {
        if (format) return format(value);
        if (!categories.empty()) {
            const auto i = std::round(value);
            return i >= 0 && i < double(categories.size()) ? categories[size_t(i)] : std::wstring{};
        }
        wchar_t text[48];
        if (time != ChartTime::None && value >= 0 && value < 32503680000.) {
            const auto stamp = static_cast<std::time_t>(value);
            std::tm utc{};
            if (gmtime_s(&utc, &stamp) == 0 &&
                std::wcsftime(text, 48, time == ChartTime::UtcDate ? L"%Y-%m-%d" :
                             time == ChartTime::UtcDateTime ? L"%Y-%m-%d %H:%M:%S" : L"%H:%M:%S", &utc))
                return text;
        }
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

enum class ChartType { Line, Area, Scatter, Bar };
enum class ChartInterpolation { Linear, Monotone };
enum class ChartAppear { None, Reveal, Fade, Grow };

struct ChartAnimation {
    ChartAppear appear = ChartAppear::None;
    bool morph = false;                  // SetData, matching X coordinates
    bool visibility = false;             // SetVisible
    bool highlight = false;              // pointer entry
    bool range = false;                  // zoom or reset
    bool scroll = false;                 // ScrollTo, shared by all series
    float duration = motion::kNormal;     // seconds
    float (*easing)(float) = motion::Decel;
};

struct ChartTransform {
    RectF plot;
    ChartRange x, y;

    PointF ToPoint(ChartPoint v) const {
        return Point(plot.left + float(x.Fraction(v.x)) * Width(plot),
                     plot.bottom - float(y.Fraction(v.y)) * Height(plot));
    }
    ChartPoint ToValue(PointF pt) const {
        if (Width(plot) <= 0 || Height(plot) <= 0) return {x.min, y.min};
        return {x.At((pt.x - plot.left) / Width(plot)), y.At((plot.bottom - pt.y) / Height(plot))};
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
    double barWidth = .7;                // X units
    bool cacheGeometry = true;
    size_t GeometryBuilds() const { return builds_; }
    bool downsample = false;             // retain column extrema in dense linear traces
    ChartType Type() const { return kind_; }
    bool StackOn(const ChartSeries &lower) { return Bind(lower, true); }
    bool FillTo(const ChartSeries &lower) { return Bind(lower, false); }
    void Unbind();

    // Top of a stack in chart coordinates. Displayed() is this layer alone.
    ChartPoint Plotted(size_t index) const {
        auto v = Displayed(index);
        if (stacked_) v.y += Bottom(index);
        return v;
    }
    bool labelsVisible = false;
    std::function<void(const Painter &, const ChartMarker &)> drawPoint;
    float thickness = 2;
    double baseline = 0;
    ChartInterpolation interpolation = ChartInterpolation::Linear;
    bool visible = true;
    bool pulseOnPush = false;
    void SetVisible(bool show, std::optional<bool> animate = {});
    float Opacity() const;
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

    void SetSource(std::shared_ptr<ChartDataSource> source);
    ChartDataSource *Source() const { return source_.get(); }
    bool Pending() const { return pending_; }
    void SetCapacity(size_t count);
    bool Push(double y) { return Push(data_.empty() ? 0 : data_.back().x + 1, y); }
    bool Push(double x, double y);
    bool SetData(const std::vector<ChartPoint> &points, std::optional<bool> animate = {});
    void Clear() { SetData({}); }

private:
    friend struct Chart;
    ChartSeries(Chart &owner, ChartType kind) : owner_(owner), kind_(kind) {
        if (kind == ChartType::Scatter) markerRadius = 3;
    }
    Chart &owner_;
    ChartType kind_;
    const ChartSeries *lower_ = nullptr;
    bool stacked_ = false;
    bool Bind(const ChartSeries &lower, bool stack);
    double Bottom(size_t index) const;
    struct Reduction {
        ChartRange range;
        float width = 0;
        std::vector<size_t> indices;
    };
    mutable Reduction reduced_;
    mutable size_t builds_ = 0;
    size_t revision_ = 0;
    struct Geometry {
        std::optional<Painter::Path> path;
        ChartTransform map{};
        bool smooth = false, reduced = false, filled = false;
        std::vector<std::tuple<const ChartSeries *, size_t, double, bool, bool>> dependencies;
    };
    mutable Geometry geometry_;
    void DropFront(bool keepEdge = false);
    std::deque<ChartPoint> edge_;
    std::shared_ptr<ChartDataSource> source_;
    std::shared_ptr<ChartDataSource::Listener> listener_;
    std::optional<ChartQuery> lastQuery_;
    size_t request_ = 0;
    bool pending_ = false;
    void Request(ChartQuery q);
    bool Replace(const std::vector<ChartPoint> &points, std::optional<bool> animate);
    const std::vector<size_t> &Reduce(const ChartTransform &map, size_t first, size_t last) const;
    size_t capacity_ = 0;
    std::deque<ChartPoint> data_;
    std::vector<double> from_;
    motion::Track blend_{1}, opacity_{1}, pulse_{1};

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

    Chart() = default;
    explicit Chart(std::shared_ptr<ChartDataSource> source) { AddLine().SetSource(std::move(source)); }
    ChartSeries &Series(size_t index = 0) { return *series_.at(index); }
    void RefreshSources();

    ChartSeries &AddLine() { return AddSeries(ChartType::Line); }
    ChartSeries &AddArea() { return AddSeries(ChartType::Area); }
    ChartSeries &AddScatter() { return AddSeries(ChartType::Scatter); }
    ChartSeries &AddBar() { return AddSeries(ChartType::Bar); }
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
    // Advance in X units per real second, independent of sampling and frame rate.
    bool StartScrolling(double rate = 1) {
        if (!std::isfinite(rate) || !rate || !xAxis.range.Fixed() || xAxis.range.logarithmic ||
            !Animations()) return false;
        scroll_.Set(1);
        origin_ = xAxis.range;
        startedAt_ = MonotonicSeconds();
        rate_ = rate;
        Invalidate();
        return true;
    }
    void StopScrolling() { rate_ = 0; }
    bool Scrolling() const { return rate_ != 0; }

    bool ScrollTo(double right, std::optional<bool> animate = {}) {
        const auto old = xAxis.range;
        if (!old.Fixed() || old.logarithmic) return false;
        const ChartRange next{right - (old.max - old.min), right};
        if (!next.Fixed()) return false;
        StopScrolling();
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
        StopScrolling();
        zoom_.Set(1);
        scroll_.Set(1);
        entrance_.Set(1);
        for (auto &s : series_) {
            s->Finish();
            s->opacity_.Set(s->visible ? 1.f : 0.f);
            s->pulse_.Set(1);
        }
        Invalidate();
    }

    bool Animating() const override {
        if (Scrolling() && !view_ && ContinuousAnimation(Width(rect), Height(rect))) return true;
        if (zoom_.Moving() || entrance_.Moving() || scroll_.Moving() || Widget::Animating()) return true;
        for (const auto &s : series_)
            if (s->blend_.Moving() || s->opacity_.Moving() || s->pulse_.Moving()) return true;
        return false;
    }

    void Tick(float dt) override {
        Widget::Tick(dt);
        if (Scrolling()) {
            const double shift = rate_ * (MonotonicSeconds() - startedAt_);
            const ChartRange next{origin_.min + shift, origin_.max + shift};
            if (Animations() && next.Fixed()) xAxis.range = next;
            else StopScrolling();
        }
        const auto step = [&](motion::Track &track, bool active) {
            if (!track.Moving()) return;
            if (!active || !CanAnimate()) track.Set(track.to);
            else track.Step(dt, animation.duration, animation.easing ? animation.easing : motion::Decel);
        };
        step(entrance_, animation.appear != ChartAppear::None);
        step(zoom_, animation.range);
        step(scroll_, xAxis.range.Fixed());
        RefreshSources();
        for (auto &s : series_) {
            step(s->opacity_, s->opacity_.to == (s->visible ? 1.f : 0.f));
            step(s->pulse_, s->visible && s->pulseOnPush);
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
    size_t selectedIndex_ = 0;
    ChartRange origin_{};
    double startedAt_ = 0, rate_ = 0;
    std::optional<ChartMarker> Hit(const Ranges &r, PointF point, bool selected) const;
    void DrawOverlay(const Painter &p, const Ranges &r) const;
    void DrawGuides(const Painter &p, const Ranges &r) const;
    std::vector<std::unique_ptr<ChartSeries>> series_;
    motion::Track entrance_{1}, scroll_{1};
    double scrollStart_ = 0;
    bool started_ = false;

    ChartSeries &AddSeries(ChartType kind) {
        series_.push_back(std::unique_ptr<ChartSeries>(new ChartSeries(*this, kind)));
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
    PointF Project(const ChartTransform &map, const ChartSeries &s, ChartPoint value) const {
        auto pt = map.ToPoint(value);
        if (animation.appear == ChartAppear::Grow && entrance_.Moving() && CanAnimate()) {
            const double y = std::clamp(s.baseline, map.y.min, map.y.max);
            const float base = map.ToPoint({value.x, y}).y;
            pt.y = base + (pt.y - base) * entrance_.value;
        }
        return pt;
    }
    void DrawMarkers(const Painter &p, const ChartTransform &map, const ChartSeries &s) const;
    void DrawSeries(const Painter &p, const ChartTransform &map, const ChartSeries &s) const;
};

inline void ChartSeries::DropFront(bool keepEdge) {
    if (kind_ == ChartType::Scatter && owner_.selection_ == this) {
        if (!owner_.selectedIndex_) owner_.selection_ = nullptr;
        else --owner_.selectedIndex_;
    }
    if (keepEdge && (kind_ == ChartType::Line || kind_ == ChartType::Area)) {
        edge_.push_back(data_.front());
        if (edge_.size() > 2) edge_.pop_front();
    }
    data_.pop_front();
}

inline void ChartSeries::SetCapacity(size_t count) {
    ++revision_;
    geometry_.path.reset();
    reduced_.width = 0;
    capacity_ = count;
    if (source_) return;
    if (!count || data_.size() <= count) return;
    edge_.clear();
    Finish();
    while (data_.size() > count) DropFront();
    owner_.Invalidate();
}

inline bool ChartSeries::Push(double x, double y) {
    if (source_) return false;
    if (!std::isfinite(x) || !std::isfinite(y) || (kind_ != ChartType::Scatter && !data_.empty() && x <= data_.back().x))
        return false;
    Finish();
    ++revision_;
    geometry_.path.reset();
    reduced_.width = 0;
    data_.push_back({x, y});
    if (capacity_ && data_.size() > capacity_) DropFront(true);
    owner_.Start(pulse_, visible && pulseOnPush);
    owner_.Changed(true);
    return true;
}

inline bool ChartSeries::SetData(const std::vector<ChartPoint> &points, std::optional<bool> animate) {
    return !source_ && Replace(points, animate);
}

inline bool ChartSeries::Replace(const std::vector<ChartPoint> &points, std::optional<bool> animate) {
    for (size_t i = 0; i < points.size(); ++i) {
        const auto &v = points[i];
        if (!std::isfinite(v.x) || !std::isfinite(v.y) || (kind_ != ChartType::Scatter && i && v.x <= points[i-1].x))
            return false;
    }
    const auto count = !source_ && capacity_ ? (std::min)(capacity_, points.size()) : points.size();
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
    pulse_.Set(1);
    owner_.Start(blend_, play);
    ++revision_;
    geometry_.path.reset();
    reduced_.width = 0;
    if (kind_ == ChartType::Scatter && owner_.selection_ == this) owner_.selection_ = nullptr;
    edge_.clear();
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
        if (!s->visible && s->Opacity() == 0) continue;
        if (!r.x.Fixed() && s->source_) {
            const auto domain = s->source_->Domain();
            if (domain.Fixed()) { x.Add(domain.min); x.Add(domain.max); }
        }
        if (s->data_.empty()) continue;
        if (!r.x.Fixed() && !s->source_ && s->kind_ == ChartType::Scatter) {
            for (const auto &v : s->data_) x.Add(v.x);
        } else if (!r.x.Fixed() && !s->source_) {
            const auto half = s->kind_ == ChartType::Bar ? std::abs(s->barWidth) / 2 : 0;
            x.Add(s->data_.front().x - half);
            x.Add(s->data_.back().x + half);
        }
        auto &y = s->useRightAxis ? right : left;
        if ((s->useRightAxis ? r.right : r.y).Fixed()) continue;
        const bool filled = s->kind_ == ChartType::Area || s->kind_ == ChartType::Bar;
        if (filled && !s->lower_) y.Add(s->baseline);
        for (size_t k = 0; k < s->data_.size(); ++k) {
            y.Add(s->Plotted(k).y);
            if (s->lower_) y.Add(s->Bottom(k));
        }
    }
    return {x.Resolve(r.x), left.Resolve(r.y), right.Resolve(r.right)};
}

inline Chart::Ranges Chart::DisplayRanges() const {
    const auto to = view_ ? *view_ : BaseRanges();
    if (!zoom_.Moving() || !CanAnimate()) return to;
    const auto mix = [t = zoom_.value](ChartRange a, ChartRange b) {
        return ChartRange{a.min + (b.min - a.min)*t, a.max + (b.max - a.max)*t, a.logarithmic && b.logarithmic};
    };
    return {mix(source_.x, to.x), mix(source_.y, to.y), mix(source_.right, to.right)};
}

#include "chart/ticks.inc"
#include "chart/source.inc"
#include "chart/series.inc"
#include "chart/drawing.inc"
#include "chart/interaction.inc"

} // namespace micula
