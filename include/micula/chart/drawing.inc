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
    if (data.empty() || s.kind_ == ChartType::Scatter) return;
    const auto stroke = s.color.value_or(p.pal->accent);
    const auto firstAt = [&](double x) {
        return size_t(std::lower_bound(data.begin(), data.end(), x,
            [](ChartPoint v, double key) { return v.x < key; }) - data.begin());
    };
    if (s.kind_ == ChartType::Bar) {
        const double half = std::abs(s.barWidth) / 2;
        if (!(half > 0 && std::isfinite(half))) return;
        for (size_t i = firstAt(map.x.min - half); i < data.size() && data[i].x - half <= map.x.max; ++i) {
            const auto v = s.Plotted(i);
            const auto a = Project(map, s, {v.x - half, v.y});
            const auto b = Project(map, s, {v.x + half, s.Bottom(i)});
            p.Fill({a.x, (std::min)(a.y, b.y), b.x, (std::max)(a.y, b.y)}, s.fill.value_or(stroke));
        }
        return;
    }
    // Capacity describes retained samples. Two private predecessors keep the
    // outgoing segment and its incoming tangent intact until the window passes.
    const size_t extra = !s.lower_ && !s.edge_.empty() && map.x.min <= data.front().x
                       ? s.edge_.size() : 0;
    if ((extra ? s.edge_.front().x : data.front().x) > map.x.max || data.back().x < map.x.min) return;
    auto fill = stroke;
    fill.a *= .18f;
    fill = s.kind_ == ChartType::Area ? s.fill.value_or(fill) : Rgb(0, 0);
    const float width = (std::max)(0.f, s.thickness);
    if (data.size() == 1 && !extra) {
        if (s.markerRadius > 0 || s.drawPoint) return;
        const auto pt = Project(map, s, s.Plotted(0));
        p.FillEllipse(pt.x, pt.y, width, width, stroke);
        return;
    }

    // Keep the segment crossing each clip edge, with original neighbours for tangents.
    size_t first = firstAt(map.x.min);
    if (first) --first;
    const size_t last = (std::min)(data.size() - 1, firstAt(map.x.max));
    const bool smooth = s.interpolation == ChartInterpolation::Monotone;
    const bool reduce = s.downsample && !smooth && !s.lower_ && !s.blend_.Moving() &&
                        last - first > Width(map.plot) * 4;
    // Direct2D geometries are factory resources. Reuse them across brush and
    // opacity changes, never across a factory change or an active data tween.
    auto &cache = s.geometry_;
    const auto paintPath = [&](Painter::Path &path) {
        PathStyle style;
        style.round = false;
        style.width = width;
        if (fill.a > 0) {
            style.fill = true;
            p.DrawPath(path, fill, style);
        }
        style.fill = false;
        if (width > 0 && stroke.a > 0) p.DrawPath(path, stroke, style);
    };
    bool reusable = s.cacheGeometry && !(animation.appear == ChartAppear::Grow && entrance_.Moving());
    size_t depth = 0;
    bool same = true;
    for (auto *layer = &s; layer; layer = layer->lower_) {
        if (layer->blend_.Moving()) reusable = false;
        const auto key = std::make_tuple(layer, layer->revision_, layer->baseline,
                                         layer->useRightAxis, layer->stacked_);
        if (depth == cache.dependencies.size()) {
            cache.dependencies.push_back(key);
            same = false;
        } else if (cache.dependencies[depth] != key) {
            cache.dependencies[depth] = key;
            same = false;
        }
        ++depth;
    }
    const auto equal = [](ChartRange a, ChartRange b) {
        return a.min == b.min && a.max == b.max && a.logarithmic == b.logarithmic;
    };
    const auto &old = cache.map.plot;
    if (reusable && same && depth == cache.dependencies.size() && cache.path &&
        old.left == map.plot.left && old.top == map.plot.top &&
        old.right == map.plot.right && old.bottom == map.plot.bottom &&
        equal(cache.map.x, map.x) && equal(cache.map.y, map.y) &&
        cache.smooth == smooth && cache.reduced == reduce && cache.filled == (fill.a > 0)) {
        if (cache.path->Ready(p)) {
            paintPath(*cache.path);
            return;
        }
    }
    cache.path.reset();
    cache.dependencies.resize(depth);
    ++s.builds_;
    const auto *indices = reduce ? &s.Reduce(map, first, last) : nullptr;
    const auto count = extra + (indices ? indices->size() : last - first + 1);
    const auto vertex = [&](size_t j) {
        if (j < extra) return s.edge_[j];
        return s.Plotted(indices ? (*indices)[j-extra] : first + j-extra);
    };
    auto a = vertex(0);
    auto &path = cache.path.emplace(p, Project(map, s, a));
    for (size_t j = 1; j < count; ++j) {
        const auto b = vertex(j);
        if (smooth) {
            const double dx = b.x - a.x, slope = (b.y - a.y) / dx;
            const double left = j >= 2 ? detail::ChartSlope(vertex(j-2), a, b)
                              : first ? detail::ChartSlope(s.Plotted(first-1), a, b) : slope;
            const double right = j+1 < count ? detail::ChartSlope(a, b, vertex(j+1))
                               : last+1 < data.size() ? detail::ChartSlope(a, b, s.Plotted(last+1)) : slope;
            path.CubicTo(Project(map, s, {a.x + dx/3, a.y + left*dx/3}),
                         Project(map, s, {b.x - dx/3, b.y - right*dx/3}), Project(map, s, b));
        } else {
            path.LineTo(Project(map, s, b));
        }
        a = b;
    }
    if (fill.a > 0) {
        if (s.lower_) {
            for (size_t i = last + 1; i > first; --i)
                path.UnstrokedLineTo(Project(map, s, {data[i-1].x, s.Bottom(i-1)}));
        } else {
            const double y = std::clamp(s.baseline, map.y.min, map.y.max);
            path.UnstrokedLineTo(Project(map, s, {data[last].x, y}));
            path.UnstrokedLineTo(Project(map, s, {vertex(0).x, y}));
        }
    }
    if (!path.Finish()) { cache.path.reset(); return; }
    paintPath(path);
    if (reusable) {
        cache.map = map;
        cache.smooth = smooth;
        cache.reduced = reduce;
        cache.filled = fill.a > 0;
    } else cache.path.reset();
}

namespace detail {
inline void ChartText(const Painter &p, const std::wstring &text, RectF box, ColorF ink,
                      TextAlign align = TextAlign::Center) {
    if (text.empty() || Width(box) <= 0 || Height(box) <= 0) return;
    const float extra = (std::max)(0.f, Width(box) - std::ceil(p.MeasureWidth(text, p.font->caption)));
    if (align == TextAlign::Center) box.left += extra * .5f;
    if (align == TextAlign::Right) box.left += extra;
    p.Text(text, box, p.font->caption, ink);
}
} // namespace detail

inline void Chart::DrawAxes(const Painter &p, const ChartTransform &map, ChartRange rightY) const {
    const auto box = map.plot;
    const auto ink = p.pal->textSecondary;
    if (Header()) {
        float right = rect.right;
        const float limit = title.empty() ? rect.left :
            rect.left + p.MeasureWidth(title, p.font->bodyStrong) + 12;
        if (legendVisible) {
            for (auto it = series_.rbegin(); it != series_.rend(); ++it) {
                const auto &s = **it;
                if (!s.visible || s.name.empty()) continue;
                const float w = std::ceil(p.MeasureWidth(s.name, p.font->caption));
                if (right - w - 20 < limit) break;
                p.FillRound(Rect(right - w - 20, rect.top + 10, 14, 3), 1.5f, s.color.value_or(p.pal->accent));
                p.Text(s.name, Rect(right - w, rect.top, w, 23), p.font->caption, ink);
                right -= w + 34;
            }
        }
        if (!title.empty()) p.Text(title, {rect.left, rect.top, right, rect.top + 23},
                                    p.font->bodyStrong, p.pal->textPrimary);
    }
    if (Width(box) <= 0 || Height(box) <= 0) return;
    const auto grid = gridColor.value_or(p.pal->controlStroke);
    const auto axis = [&](const ChartAxis &a, ChartRange range, bool horizontal, bool rightSide = false) {
        const float span = horizontal ? Width(box) : Height(box);
        if (!a.gridVisible && !a.labelsVisible && !a.ticksVisible) return;
        const float gap = a.ticksVisible ? 5.f : 0.f;
        float edge = horizontal ? box.left : box.bottom;
        const auto ticks = a.Ticks(range, span, horizontal ? 72.f : 32.f);
        for (size_t i = 0; i < ticks.size(); ++i) {
            const double t = range.Fraction(ticks[i]);
            if (t < 0 || t > 1) continue;
            const float x = box.left + float(t) * Width(box);
            const float y = box.bottom - float(t) * Height(box);
            if (t > 0 && t < 1 && a.gridVisible) {
                if (horizontal) p.Fill(Rect(std::floor(x), box.top, 1, Height(box)), grid);
                else p.Fill(Rect(box.left, std::floor(y), Width(box), 1), grid);
            }
            if (a.ticksVisible) {
                if (horizontal) p.Fill(Rect((std::min)(x, box.right - 1), box.bottom, 1, 4), ink);
                else p.Fill(Rect(rightSide ? box.right : box.left - 4, (std::min)(y, box.bottom - 1), 4, 1), ink);
            }
            if (!a.labelsVisible) continue;
            const auto text = a.Label(ticks[i]);
            if (horizontal) {
                const float w = (std::min)(Width(box), std::ceil(p.MeasureWidth(text, p.font->caption)) + 1);
                const float left = std::clamp(x - w/2, box.left, (std::max)(box.left, box.right - w));
                if (left < edge) continue;
                p.Text(text, Rect(left, box.bottom + gap, w, 21), p.font->caption, ink);
                edge = left + w + 4;
            } else {
                if (i && y + 18 > edge) continue;
                const float left = rightSide ? box.right + gap + 4 : box.left - gap - a.labelWidth - 4;
                detail::ChartText(p, text, Rect(left, y - 9, a.labelWidth, 18), ink,
                                  rightSide ? TextAlign::Left : TextAlign::Right);
                edge = y;
            }
        }
    };
    axis(xAxis, map.x, true);
    axis(yAxis, map.y, false);
    axis(rightAxis, rightY, false, true);
    if (!xAxis.title.empty())
        detail::ChartText(p, xAxis.title, Rect(box.left, rect.bottom - 22, Width(box), 22), ink);
    for (const auto *a : {&yAxis, &rightAxis}) {
        if (a->title.empty()) continue;
        const float x = a == &yAxis ? rect.left + 10 : rect.right - 10;
        const float y = box.top + Height(box)/2;
        const auto saved = p.Save();
        p.Rotate(-90, x, y);
        detail::ChartText(p, a->title, Rect(x - Height(box)/2, y - 10, Height(box), 20), ink);
        p.Restore(saved);
    }
}

inline void Chart::DrawMarkers(const Painter &p, const ChartTransform &map, const ChartSeries &s) const {
    const auto ink = s.color.value_or(p.pal->accent);
    const auto &data = s.data_;
    if (s.pulse_.Moving() && CanAnimate() && !data.empty()) {
        const auto pt = Project(map, s, s.Plotted(data.size() - 1));
        const float t = std::clamp(s.pulse_.value, 0.f, 1.f);
        auto pulse = ink;
        pulse.a *= 1 - t;
        const float radius = 3 + 9*t;
        p.StrokeEllipse(pt.x, pt.y, radius, radius, pulse, 2);
    }
    if (!s.drawPoint && s.markerRadius <= 0 && !s.labelsVisible) return;
    const bool scatter = s.kind_ == ChartType::Scatter;
    const auto first = scatter ? data.begin() : std::lower_bound(data.begin(), data.end(), map.x.min,
        [](ChartPoint pt, double x) { return pt.x < x; });
    for (size_t i = size_t(first - data.begin()); i < data.size(); ++i) {
        if (!scatter && data[i].x > map.x.max) break;
        if (data[i].x < map.x.min || data[i].x > map.x.max) continue;
        const auto v = s.Plotted(i);
        if (v.y < map.y.min || v.y > map.y.max) continue;
        const auto pt = Project(map, s, v);
        if (s.drawPoint) s.drawPoint(p, {s, i, v, pt, ink});
        else if (s.markerRadius > 0) p.FillEllipse(pt.x, pt.y, s.markerRadius, s.markerRadius, ink);
        if (s.labelsVisible) {
            const float gap = 3 + s.markerRadius;
            float y = pt.y - gap - 18;
            if (y < map.plot.top) y = pt.y + gap;
            const auto label = (s.useRightAxis ? rightAxis : yAxis).Label(s.Displayed(i).y);
            const float w = (std::min)(Width(map.plot), std::ceil(p.MeasureWidth(label, p.font->caption)) + 1);
            const float x = (std::max)(map.plot.left, (std::min)(pt.x - w/2, map.plot.right - w));
            p.Text(label, Rect(x, y, w, 18), p.font->caption, p.pal->textPrimary);
        }
    }
}

inline void Chart::Paint(const Painter &p) {
    if (Width(rect) <= 0 || Height(rect) <= 0 || !p.IntersectsClip(rect)) return;
    const auto ranges = DisplayRanges();
    const auto map = Map(ranges);
    const auto right = Map(ranges, true);
    const auto box = map.plot;
    p.PushClip(rect);
    if (background) p.Fill(rect, *background);
    DrawAxes(p, map, ranges.right);
    if (Width(box) > 0 && Height(box) > 0) {
        const float t = CanAnimate() ? entrance_.value : 1.f;
        const bool fade = t < 1 && animation.appear == ChartAppear::Fade;
        auto clip = box;
        if (animation.appear == ChartAppear::Reveal) clip.right = box.left + Width(box) * t;
        p.PushClip(clip);
        if (fade) p.PushOpacity(box, t);
        for (const auto &s : series_) {
            const float seriesOpacity = s->Opacity();
            if (seriesOpacity <= 0) continue;
            const auto &axes = s->useRightAxis ? right : map;
            if (seriesOpacity < 1) p.PushOpacity(box, seriesOpacity);
            DrawSeries(p, axes, *s);
            DrawMarkers(p, axes, *s);
            if (seriesOpacity < 1) p.PopOpacity();
        }
        if (fade) p.PopOpacity();
        p.PopClip();
        p.PushClip(box);
        DrawGuides(p, ranges);
        DrawOverlay(p, ranges);
        p.PopClip();
        if (borderVisible && Width(box) >= 1 && Height(box) >= 1)
            p.StrokeRound(box, 0, borderColor.value_or(p.pal->controlStrong));
    }
    p.PopClip();
}
