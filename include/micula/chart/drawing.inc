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
        if (s.markerRadius > 0 || s.drawPoint) return;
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
        if (a.divisions < 1 || a.divisions > span) return;
        const float gap = a.ticksVisible ? 5.f : 0.f;
        float edge = horizontal ? box.left : box.bottom;
        for (int i = 0; i <= a.divisions; ++i) {
            const double t = double(i) / a.divisions;
            const float x = box.left + float(t) * Width(box);
            const float y = box.bottom - float(t) * Height(box);
            if (i && i < a.divisions && a.gridVisible) {
                if (horizontal) p.Fill(Rect(std::floor(x), box.top, 1, Height(box)), grid);
                else p.Fill(Rect(box.left, std::floor(y), Width(box), 1), grid);
            }
            if (a.ticksVisible) {
                if (horizontal) p.Fill(Rect((std::min)(x, box.right - 1), box.bottom, 1, 4), ink);
                else p.Fill(Rect(rightSide ? box.right : box.left - 4, (std::min)(y, box.bottom - 1), 4, 1), ink);
            }
            if (!a.labelsVisible) continue;
            const auto text = a.Label(range.min + t * (range.max - range.min));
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
    if (!s.drawPoint && s.markerRadius <= 0 && !s.labelsVisible) return;
    const auto ink = s.color.value_or(p.pal->accent);
    const auto &data = s.data_;
    const auto first = std::lower_bound(data.begin(), data.end(), map.x.min,
        [](ChartPoint pt, double x) { return pt.x < x; });
    for (size_t i = size_t(first - data.begin()); i < data.size() && data[i].x <= map.x.max; ++i) {
        const auto v = s.Displayed(i);
        if (v.y < map.y.min || v.y > map.y.max) continue;
        const auto pt = map.ToPoint(v);
        if (s.drawPoint) s.drawPoint(p, {s, i, v, pt, ink});
        else if (s.markerRadius > 0) p.FillEllipse(pt.x, pt.y, s.markerRadius, s.markerRadius, ink);
        if (s.labelsVisible) {
            const float gap = 3 + s.markerRadius;
            float y = pt.y - gap - 18;
            if (y < map.plot.top) y = pt.y + gap;
            const auto label = (s.useRightAxis ? rightAxis : yAxis).Label(v.y);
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
        for (const auto &s : series_) if (s->visible) DrawSeries(p, s->useRightAxis ? right : map, *s);
        for (const auto &s : series_) if (s->visible) DrawMarkers(p, s->useRightAxis ? right : map, *s);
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
