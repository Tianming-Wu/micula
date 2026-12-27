    // Open contours fill across the endpoints without stroking the closing edge.
    struct Path {
        Path(const Path &) = delete;
        Path &operator=(const Path &) = delete;
        Microsoft::WRL::ComPtr<ID2D1PathGeometry> geometry;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        explicit Path(const Painter &p, PointF start) {
            Microsoft::WRL::ComPtr<ID2D1Factory> factory;
            p.rt->GetFactory(&factory);
            if (factory && SUCCEEDED(factory->CreatePathGeometry(&geometry)) && SUCCEEDED(geometry->Open(&sink)))
                sink->BeginFigure(start, D2D1_FIGURE_BEGIN_FILLED);
        }
        void LineTo(PointF end) { if (sink) sink->AddLine(end); }
        // Extend the fill to a baseline without adding vertical edges to the outline.
        void UnstrokedLineTo(PointF end) {
            if (!sink) return;
            sink->SetSegmentFlags(D2D1_PATH_SEGMENT_FORCE_UNSTROKED);
            sink->AddLine(end);
            sink->SetSegmentFlags(D2D1_PATH_SEGMENT_NONE);
        }
        void CubicTo(PointF a, PointF b, PointF end) { if (sink) sink->AddBezier({a, b, end}); }
        void Paint(const Painter &p, ColorF fill, ColorF stroke, float width = 1) {
            if (!sink) { geometry.Reset(); return; }
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
            const auto result = sink->Close();
            sink.Reset();
            if (FAILED(result)) { geometry.Reset(); return; }
            if (fill.a > 0) p.rt->FillGeometry(geometry.Get(), p.Brush(fill));
            if (stroke.a > 0) p.rt->DrawGeometry(geometry.Get(), p.Brush(stroke), width);
        }
    };

    struct FadeMask {
        Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> brush;
        ID2D1DeviceContext *context = nullptr;
    };
    bool PushFade(RectF body, FadeMask &mask) const {
        if (mask.context != rt) {
            mask.brush.Reset();
            mask.context = rt;
        }
        PointF start{body.left, body.top}, end{body.left, body.bottom};
        if (!mask.brush) {
            D2D1_GRADIENT_STOP stops[] = {{0, Rgb(0)}, {.55f, Rgb(0)}, {1, Rgb(0, 0)}};
            Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> colors;
            if (FAILED(rt->CreateGradientStopCollection(stops, 3, &colors)) ||
                FAILED(rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(start, end),
                                                     colors.Get(), &mask.brush))) return false;
        }
        mask.brush->SetStartPoint(start);
        mask.brush->SetEndPoint(end);
        rt->PushLayer(D2D1::LayerParameters(body, nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                            D2D1::IdentityMatrix(), 1, mask.brush.Get()), nullptr);
        return true;
    }

    struct ArcStyle {
        Microsoft::WRL::ComPtr<ID2D1StrokeStyle> stroke;
    };
    // Signed degrees from the positive x axis. Positive sweeps turn clockwise.
    void Arc(float cx, float cy, float r, float start, float sweep, ColorF color, float width,
             ArcStyle *cached = nullptr) const {
        if (!(r > 0) || !sweep || !std::isfinite(start) || !std::isfinite(sweep)) return;
        Microsoft::WRL::ComPtr<ID2D1Factory> factory;
        rt->GetFactory(&factory);
        if (!factory) return;
        ArcStyle local;
        auto &style = (cached ? cached : &local)->stroke;
        if (!style) {
            const auto props = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
            factory->CreateStrokeStyle(props, nullptr, 0, &style);
        }
        if (std::fabs(sweep) >= 360) {
            rt->DrawEllipse(D2D1::Ellipse(Point(cx, cy), r, r), Brush(color), width, style.Get());
            return;
        }
        Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(factory->CreatePathGeometry(&geo)) || FAILED(geo->Open(&sink))) return;
        const auto point = [&](float degrees) {
            const float a = degrees * 3.14159265f / 180.0f;
            return Point(cx + r * std::cos(a), cy + r * std::sin(a));
        };
        sink->BeginFigure(point(start), D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddArc(D2D1::ArcSegment(point(start + sweep), Size(r, r), 0,
            sweep > 0 ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE,
            std::fabs(sweep) > 180 ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        if (FAILED(sink->Close())) return;
        rt->DrawGeometry(geo.Get(), Brush(color), width, style.Get());
    }
