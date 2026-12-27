    void Translate(float x, float y) const {
        rt->SetTransform(D2D1::Matrix3x2F::Translation(x, y) * Save());
    }

    // Geometry and stroke styles are factory resources. Brushes stay local to each draw.
    struct Path {
    private:
        template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
        Ptr<ID2D1Factory> factory_;
        Ptr<ID2D1PathGeometry> path_;
        Ptr<ID2D1GeometrySink> sink_;
        Ptr<ID2D1StrokeStyle> stroke_;
        float length_ = -1, dash_ = 0, gap_ = 0, offset_ = 0;
        bool open_ = false, round_ = false;

        void End(D2D1_FIGURE_END kind) {
            if (open_) sink_->EndFigure(kind);
            open_ = false;
        }
    public:
        Path() = default;
        Path(const Path &) = delete;
        Path &operator=(const Path &) = delete;
        Path(const Painter &p, PointF start) { Begin(p); MoveTo(start); }

        bool Ready(const Painter &p) const {
            if (!path_ || sink_) return false;
            Ptr<ID2D1Factory> factory;
            p.rt->GetFactory(&factory);
            return factory.Get() == factory_.Get();
        }
        bool Begin(const Painter &p) {
            open_ = false;
            sink_.Reset();
            path_.Reset();
            stroke_.Reset();
            length_ = -1;
            p.rt->GetFactory(factory_.ReleaseAndGetAddressOf());
            if (!factory_ || FAILED(factory_->CreatePathGeometry(&path_)) ||
                FAILED(path_->Open(&sink_))) {
                path_.Reset();
                return false;
            }
            return true;
        }
        void MoveTo(PointF start) {
            if (!sink_) return;
            End(D2D1_FIGURE_END_OPEN);
            sink_->BeginFigure(start, D2D1_FIGURE_BEGIN_FILLED);
            open_ = true;
        }
        void LineTo(PointF end) { if (open_) sink_->AddLine(end); }
        void UnstrokedLineTo(PointF end) {
            if (!open_) return;
            sink_->SetSegmentFlags(D2D1_PATH_SEGMENT_FORCE_UNSTROKED);
            sink_->AddLine(end);
            sink_->SetSegmentFlags(D2D1_PATH_SEGMENT_NONE);
        }
        void QuadraticTo(PointF control, PointF end) {
            if (open_) sink_->AddQuadraticBezier({control, end});
        }
        void CubicTo(PointF a, PointF b, PointF end) {
            if (open_) sink_->AddBezier({a, b, end});
        }
        void ArcTo(PointF end, float rx, float ry, float degrees, bool large, bool clockwise) {
            if (open_) sink_->AddArc({end, {rx, ry}, degrees,
                clockwise ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE,
                large ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL});
        }
        void Close() { End(D2D1_FIGURE_END_CLOSED); }
        bool Finish() {
            if (!sink_) return path_ != nullptr;
            End(D2D1_FIGURE_END_OPEN);
            const auto result = sink_->Close();
            sink_.Reset();
            if (FAILED(result)) path_.Reset();
            return path_ != nullptr;
        }
    private:
        friend struct Painter;
        void Draw(const Painter &p, ColorF ink, const PathStyle &f, PointF start, PointF end) {
            if (!Ready(p)) return;
            if (!f.fill && !(f.duty > 0 && f.width > 0 && f.repeat)) return;
            Ptr<ID2D1LinearGradientBrush> gradient;
            ID2D1Brush *brush=nullptr;
            if (f.gradient) {
                const D2D1_GRADIENT_STOP stops[]={{0,f.from},{1,f.to}};
                Ptr<ID2D1GradientStopCollection> colors;
                if (FAILED(p.rt->CreateGradientStopCollection(stops,2,&colors)) ||
                    FAILED(p.rt->CreateLinearGradientBrush(
                        D2D1::LinearGradientBrushProperties(start,end),colors.Get(),&gradient))) return;
                brush=gradient.Get();
            } else brush=p.Brush(ink);

            if (!f.fill && !f.round && f.duty >= 1) {
                p.rt->DrawGeometry(path_.Get(), brush, f.width);
                return;
            }
            if (!f.fill) {
                auto props=D2D1::StrokeStyleProperties();
                if (f.round) {
                    props.startCap=props.endCap=props.dashCap=D2D1_CAP_STYLE_ROUND;
                    props.lineJoin=D2D1_LINE_JOIN_ROUND;
                }
                float pattern[2]{};
                if (f.duty<1) {
                    if (length_ < 0 && FAILED(path_->ComputeLength(nullptr,.01f,&length_))) return;
                    if (!(length_>0)) return;
                    const float period=length_/f.width/f.repeat;
                    pattern[0]=period*f.duty;
                    // A single stroke from the origin is a reveal. Keep the next
                    // dash beyond the endpoint, where Direct2D would otherwise
                    // draw its round cap even for a zero-length intersection.
                    const bool reveal = f.repeat == 1 && f.start == std::floor(f.start);
                    pattern[1] = reveal ? period + 1.f : period*(1-f.duty);
                    props.dashStyle=D2D1_DASH_STYLE_CUSTOM;
                    props.dashOffset=(std::ceil(f.start)-f.start)*period*f.repeat;
                }
                if (!stroke_ || round_!=f.round || dash_!=pattern[0] || gap_!=pattern[1] ||
                    offset_!=props.dashOffset) {
                    Ptr<ID2D1StrokeStyle> next;
                    if (FAILED(factory_->CreateStrokeStyle(props,f.duty<1 ? pattern : nullptr,
                                                          f.duty<1 ? 2 : 0,&next))) return;
                    stroke_=std::move(next);
                    round_=f.round;
                    dash_=pattern[0];
                    gap_=pattern[1];
                    offset_=props.dashOffset;
                }
            }
            if (f.fill) p.rt->FillGeometry(path_.Get(),brush);
            else p.rt->DrawGeometry(path_.Get(),brush,f.width,stroke_.Get());
        }
    };

    void DrawPath(Path &path, ColorF ink, const PathStyle &style = {},
                  PointF start = {0,0}, PointF end = {1,0}) const {
        path.Draw(*this, ink, style, start, end);
    }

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
