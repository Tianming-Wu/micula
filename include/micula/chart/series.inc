inline float ChartSeries::Opacity() const {
    const float goal = visible ? 1.f : 0.f;
    if (opacity_.Moving() && opacity_.to == goal && owner_.CanAnimate())
        return std::clamp(opacity_.value, 0.f, 1.f);
    return goal;
}

inline void ChartSeries::SetVisible(bool show, std::optional<bool> animate) {
    const float start = Opacity();
    visible = show;
    const float goal = show ? 1.f : 0.f;
    const bool play = animate.value_or(owner_.animation.visibility) && owner_.CanAnimate();
    opacity_.Set(play ? start : goal);
    if (start != goal) opacity_.To(goal);
    owner_.Invalidate();
}

// Bind only to an earlier series. This also keeps the dependency graph acyclic.
inline bool ChartSeries::Bind(const ChartSeries &lower, bool stack) {
    if (&owner_ != &lower.owner_ || useRightAxis != lower.useRightAxis) return false;
    if (stack) {
        if (kind_ != lower.kind_ || (kind_ != ChartType::Area && kind_ != ChartType::Bar)) return false;
    } else {
        if (kind_ != ChartType::Area) return false;
        if (lower.kind_ != ChartType::Area && lower.kind_ != ChartType::Line) return false;
    }
    for (const auto &s : owner_.series_) {
        if (s.get() == this) return false;
        if (s.get() == &lower) {
            lower_ = &lower;
            stacked_ = stack;
            ++revision_;
            geometry_.path.reset();
            owner_.Invalidate();
            return true;
        }
    }
    return false;
}

inline void ChartSeries::Unbind() {
    lower_ = nullptr;
    stacked_ = false;
    ++revision_;
    geometry_.path.reset();
    owner_.Invalidate();
}

inline double ChartSeries::Bottom(size_t i) const {
    if (!lower_ || lower_->useRightAxis != useRightAxis) return baseline;
    const auto &points = lower_->data_;
    const double x = data_[i].x;
    if (i >= points.size() || points[i].x != x) {
        const auto it = std::lower_bound(points.begin(), points.end(), x,
            [](ChartPoint v, double key) { return v.x < key; });
        if (it == points.end() || it->x != x) return baseline;
        i = size_t(it - points.begin());
    }
    return lower_->Plotted(i).y;
}

// Reduce only the displayed geometry. Preserve order within each DIP column,
// including both extremes of a spike shorter than the screen can resolve.
inline const std::vector<size_t> &ChartSeries::Reduce(const ChartTransform &map,
                                                       size_t first, size_t last) const {
    auto &cache = reduced_;
    const float width = Width(map.plot);
    if (width == cache.width && cache.range.min == map.x.min && cache.range.max == map.x.max &&
        cache.range.logarithmic == map.x.logarithmic) return cache.indices;
    auto &indices = cache.indices;
    indices.clear();
    const auto column = [&](size_t i) { return std::floor(map.x.Fraction(data_[i].x) * width); };
    while (first <= last) {
        const double bin = column(first);
        size_t lo = first, hi = first, stop = first + 1;
        while (stop <= last && column(stop) == bin) {
            if (data_[stop].y < data_[lo].y) lo = stop;
            if (data_[stop].y > data_[hi].y) hi = stop;
            ++stop;
        }
        for (auto i : {first, (std::min)(lo, hi), (std::max)(lo, hi), stop - 1})
            if (indices.empty() || indices.back() != i) indices.push_back(i);
        first = stop;
    }
    cache.width = width;
    cache.range = map.x;
    return indices;
}
