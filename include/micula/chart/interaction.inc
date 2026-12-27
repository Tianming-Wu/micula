// Pointer coordinates and the drawing pass share exactly the same plot and ranges.
inline void Chart::ChangeView(const Ranges &base, double x0, double x1, double y0, double y1,
                              bool animate) {
    const auto crop = [](ChartRange a, double lo, double hi) {
        return ChartRange{a.At(lo), a.At(hi), a.logarithmic};
    };
    Ranges next{crop(base.x, x0, x1), crop(base.y, y0, y1), crop(base.right, y0, y1)};
    if (!next.x.Fixed() || !next.y.Fixed() || !next.right.Fixed()) return;
    source_ = base;
    view_ = next;
    Start(zoom_, animate && animation.range);
    Invalidate();
}

inline void Chart::ResetZoom() {
    if (!view_) return;
    source_ = DisplayRanges();
    view_.reset();
    Start(zoom_, animation.range);
    Invalidate();
}

inline bool Chart::OnWheel(float x, float y, float notches) {
    const auto box = PlotArea();
    if (!enabled || !interaction.wheelZoom || Dragging() || !Inside(box, x, y) || !notches)
        return false;
    const double u = (x - box.left) / Width(box), v = (box.bottom - y) / Height(box);
    const double factor = std::pow(1.25, -std::clamp(double(notches), -8., 8.));
    const double left = u*(1-factor), bottom = v*(1-factor);
    // Accumulate wheel steps on the destination but animate from the visible window.
    const auto current = DisplayRanges();
    ChangeView(view_ ? *view_ : current, left, left + factor, bottom, bottom + factor, true);
    source_ = current;
    return true;
}

inline void Chart::OnPress(float x, float y) {
    moved_ = false;
    pointer_ = anchor_ = Point(x, y);
    gesture_ = Inside(PlotArea(), x, y) ? interaction.drag : ChartDrag::None;
    if (Dragging()) dragStart_ = DisplayRanges();
}

inline void Chart::OnDrag(float x, float y) {
    const auto box = PlotArea();
    if (!Dragging() || Width(box) <= 0 || Height(box) <= 0) return;
    pointer_ = Point(std::clamp(x, box.left, box.right), std::clamp(y, box.top, box.bottom));
    if (std::abs(x - anchor_.x) < 3 && std::abs(y - anchor_.y) < 3 && !moved_) return;
    moved_ = true;
    if (gesture_ == ChartDrag::Pan) {
        const double dx = (anchor_.x - x) / Width(box);
        const double dy = (y - anchor_.y) / Height(box);
        ChangeView(dragStart_, dx, 1+dx, dy, 1+dy, false);
    }
    Invalidate();
}

inline void Chart::OnRelease() {
    const auto box = PlotArea();
    if (gesture_ == ChartDrag::BoxZoom && moved_ && Width(box) > 0 && Height(box) > 0 &&
        std::abs(pointer_.x - anchor_.x) >= 4 && std::abs(pointer_.y - anchor_.y) >= 4) {
        const double x0 = (anchor_.x - box.left) / Width(box);
        const double x1 = (pointer_.x - box.left) / Width(box);
        const double y0 = (box.bottom - anchor_.y) / Height(box);
        const double y1 = (box.bottom - pointer_.y) / Height(box);
        ChangeView(dragStart_, (std::min)(x0,x1), (std::max)(x0,x1),
                   (std::min)(y0,y1), (std::max)(y0,y1), true);
    }
    gesture_ = ChartDrag::None;
}

inline std::optional<ChartMarker> Chart::Nearest(PointF point) const {
    return Hit(DisplayRanges(), point, false);
}

inline std::optional<ChartMarker> Chart::Selection() const {
    return selection_ ? Hit(DisplayRanges(), {}, true) : std::nullopt;
}

inline std::optional<ChartMarker> Chart::Hit(const Ranges &r, PointF point, bool selected) const {
    const auto box = PlotArea();
    if (!selected && !Inside(box, point.x, point.y)) return {};
    const double x = selected ? selectedX_ : Map(r).ToValue(point).x;
    std::optional<ChartMarker> best;
    double distance = 0;
    for (const auto &series : series_) {
        const auto &s = *series;
        if (!s.visible || (selected && &s != selection_)) continue;
        const auto map = Map(r, s.useRightAxis);
        const auto &data = s.data_;
        const auto consider = [&](size_t i) {
            auto v = s.Plotted(i);
            if (selected && v.x != x) return;
            if (v.x < map.x.min || v.x > map.x.max || v.y < map.y.min || v.y > map.y.max) return;
            const auto pt = Project(map, s, v);
            if (!selected && animation.appear == ChartAppear::Reveal && CanAnimate() &&
                pt.x > box.left + Width(box) * entrance_.value) return;
            const double d = std::hypot(pt.x - point.x, pt.y - point.y);
            if (best && d >= distance) return;
            distance = d;
            best.emplace(ChartMarker{s, i, s.data_[i], pt, s.color.value_or(CurrentPalette().accent)});
        };
        if (s.kind_ == ChartType::Scatter) {
            if (selected) {
                if (selectedIndex_ < data.size()) consider(selectedIndex_);
            } else {
                for (size_t i = 0; i < data.size(); ++i) consider(i);
            }
            continue;
        }
        auto it = std::lower_bound(data.begin(), data.end(), x,
            [](ChartPoint v, double key) { return v.x < key; });
        if (it != data.end()) consider(size_t(it - data.begin()));
        if (selected) continue;
        // Search outwards until X distance alone exceeds the best screen distance.
        const size_t mid = size_t(it - data.begin());
        const auto candidate = [&](size_t i) {
            auto v = data[i];
            return v.x >= map.x.min && v.x <= map.x.max &&
                   (!best || std::abs(map.ToPoint(v).x - point.x) < distance);
        };
        for (size_t i = mid + 1; i < data.size() && candidate(i); ++i) consider(i);
        for (size_t i = mid; i && candidate(i-1); --i) consider(i-1);
    }
    return best;
}

inline void Chart::OnClick() {
    if (moved_ || !interaction.selectable) return;
    const auto hit = Nearest(pointer_);
    if (!hit) { ClearSelection(); return; }
    selection_ = &hit->series;
    selectedX_ = hit->value.x;
    selectedIndex_ = hit->index;
    Invalidate();
    if (onSelect) onSelect(*hit);
}

inline void Chart::DrawGuides(const Painter &p, const Ranges &r) const {
    for (const auto &g : guides) {
        const auto map = Map(r, g.useRightAxis);
        const auto box = map.plot;
        const auto range = g.vertical ? map.x : map.y;
        if (!(g.value >= range.min && g.value <= range.max)) continue;
        const auto pt = map.ToPoint(g.vertical ? ChartPoint{g.value, map.y.min}
                                               : ChartPoint{map.x.min, g.value});
        if (g.vertical) p.Line(pt.x, box.top, pt.x, box.bottom, g.color, 1, StrokePattern::Dash);
        else p.Line(box.left, pt.y, box.right, pt.y, g.color, 1, StrokePattern::Dash);
        if (!g.label.empty()) p.Text(g.label, Rect(pt.x + 4, g.vertical ? box.top : pt.y - 19,
                                                  Width(box), 18), p.font->caption, g.color);
    }
}

inline void Chart::DrawOverlay(const Painter &p, const Ranges &r) const {
    const auto box = PlotArea();
    if (gesture_ == ChartDrag::BoxZoom && moved_) {
        RectF area{(std::min)(anchor_.x, pointer_.x), (std::min)(anchor_.y, pointer_.y),
                   (std::max)(anchor_.x, pointer_.x), (std::max)(anchor_.y, pointer_.y)};
        if (Width(area) >= 1 && Height(area) >= 1) {
            auto shade = p.pal->accent;
            shade.a = .15f;
            p.Fill(area, shade);
            p.StrokeRound(area, 0, p.pal->accent);
        }
        return;
    }
    if (selection_) {
        if (const auto hit = Hit(r, {}, true))
            p.StrokeEllipse(hit->point.x, hit->point.y, 7, 7,
                            hit->series.color.value_or(p.pal->accent), 2);
    }
    if (!hover || !enabled || Dragging() || !(interaction.tooltip || interaction.crosshair)) return;
    const auto hit = Hit(r, pointer_, false);
    if (!hit) return;
    const auto pt = hit->point;
    if (interaction.crosshair) {
        p.Line(pt.x, box.top, pt.x, box.bottom, p.pal->controlStrong, 1, StrokePattern::Dash);
        p.Line(box.left, pt.y, box.right, pt.y, p.pal->controlStrong, 1, StrokePattern::Dash);
    }
    const float radius = animation.highlight && CanAnimate() ? 2 + 3*hoverT : 5;
    p.FillEllipse(pt.x, pt.y, radius, radius, hit->series.color.value_or(p.pal->accent));
    p.StrokeEllipse(pt.x, pt.y, radius, radius, p.pal->windowBg, 1.5f);
    if (!interaction.tooltip || Width(box) < 32 || Height(box) < 30) return;
    const auto &axis = hit->series.useRightAxis ? rightAxis : yAxis;
    auto text = xAxis.Label(hit->value.x) + L"   " + hit->series.name + L"  " + axis.Label(hit->value.y);
    const float w = (std::min)(Width(box), std::ceil(p.MeasureWidth(text, p.font->body)) + 20);
    const float x = (std::max)(box.left, (std::min)(pt.x - w/2, box.right - w));
    const float gap = hit->series.labelsVisible ? 27 + hit->series.markerRadius : 12;
    const float y = pt.y - gap - 30 < box.top ? (std::min)(box.bottom - 30, pt.y + gap)
                                             : pt.y - gap - 30;
    p.FillRound(Rect(x, y, w, 30), 5, p.pal->flyoutBg);
    p.StrokeRound(Rect(x, y, w, 30), 5, p.pal->flyoutStroke);
    p.Text(text, Rect(x + 10, y, w - 20, 30), p.font->body, p.pal->textPrimary);
}
