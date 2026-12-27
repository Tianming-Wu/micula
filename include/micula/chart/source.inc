inline void ChartSeries::SetSource(std::shared_ptr<ChartDataSource> source) {
    listener_.reset();
    source_ = std::move(source);
    lastQuery_.reset();
    pending_ = false;
    ++request_;
    Replace({}, false);
    if (!source_) return;
    listener_ = std::make_shared<ChartDataSource::Listener>([this] {
        lastQuery_.reset();
        ++request_;
        pending_ = false;
        owner_.Invalidate();
    });
    source_->Subscribe(listener_);
}

inline void ChartSeries::Request(ChartQuery q) {
    if (lastQuery_ && *lastQuery_ == q) return;
    lastQuery_ = q;
    const size_t ticket = ++request_;
    pending_ = true;
    // The source may outlive the binding. Never touch a detached series.
    std::weak_ptr<ChartDataSource::Listener> live = listener_;
    source_->Query(q, [this, live, ticket](ChartDataSource::Points points) {
        if (live.expired() || request_ != ticket || !pending_) return;
        pending_ = false;
        if (!Replace(points, false)) Replace({}, false);
    });
}

// Ask for the destination once, not every intermediate zoom/scroll frame.
// A continuously moving window requests at most once per column of motion.
inline void Chart::RefreshSources() {
    const auto width = Width(PlotArea());
    if (!(width > 0)) return;
    const auto columns = size_t(std::ceil(width));
    for (auto &s : series_) {
        if (!s->source_ || !s->visible) continue;
        auto x = view_ ? view_->x : xAxis.range;
        if (!x.Fixed()) x = s->source_->Domain();
        if (!x.Fixed()) {
            if (!s->data_.empty()) s->Replace({}, false);
            ++s->request_;
            s->pending_ = false;
            s->lastQuery_.reset();
            continue;
        }
        const bool trace = s->kind_ == ChartType::Line || s->kind_ == ChartType::Area;
        const bool reduce = trace && s->downsample && !s->lower_ &&
                            s->interpolation == ChartInterpolation::Linear;
        if (Scrolling() && !view_ && s->pending_) continue;
        if (Scrolling() && !view_ && s->lastQuery_ && s->lastQuery_->columns == columns &&
            s->lastQuery_->reduce == reduce &&
            std::abs(x.min - s->lastQuery_->x.min) * columns < x.max - x.min) continue;
        s->Request({x, columns, reduce});
    }
}
