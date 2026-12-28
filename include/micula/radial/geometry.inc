inline RadialChart::Frame RadialChart::Bounds() const {
    const float w = Width(rect), h = Height(rect);
    const float scale = std::clamp(tilt, .1f, 1.f);
    const float thickness = std::clamp(depth, 0.f, (std::max)(0.f,h*.45f));
    const float gutter = labels != RadialLabel::None && w >= 300 ? (std::min)(110.f,w*.24f) : 0;
    const float radius = (std::max)(0.f, (std::min)(w*.5f-gutter, (h-thickness)*.5f/scale)
                                    - (std::max)(0.f,selectionOffset) - 3);
    return {Point(rect.left+w*.5f, rect.top+(h-thickness)*.5f), radius,
            radius*std::clamp(innerRadius,0.f,1.f), scale, thickness, gutter};
}

inline RadialNode *RadialChart::Scene::Hit(PointF point) const {
    // Reverse paint order includes visible cut faces and the back of a donut hole.
    for (auto it = faces.rbegin(); it != faces.rend(); ++it) {
        bool inside = false;
        auto a = it->polygon.back();
        for (auto b : it->polygon) {
            if ((a.y > point.y) != (b.y > point.y) &&
                point.x < a.x + (point.y-a.y)*(b.x-a.x)/(b.y-a.y)) inside = !inside;
            a = b;
        }
        if (inside) return it->node;
    }
    return nullptr;
}

inline RadialNode *RadialChart::HitTest(PointF point) const {
    return Build(Bounds()).Hit(point);
}

inline RadialChart::Scene RadialChart::Build(const Frame &f) const {
    Scene scene;
    if (!(f.radius > f.hole) || !std::isfinite(startAngle)) return scene;
    std::vector<Face> tops;
    const float sweep = Animations() ? reveal_.value : 1;
    const float origin = std::fmod(startAngle,360.f)*tau/360;
    for (auto &s : Sectors()) {
        const float span = (s.last-s.first)*sweep*tau;
        if (!(span > .000001f)) continue;
        const float padding = (std::max)(0.f,gap)*.5f;
        const float inner = f.hole + s.inner*(f.radius-f.hole) + (s.inner > 0 ? padding : 0);
        const float outer = f.hole + s.outer*(f.radius-f.hole) - (s.outer < 1 && kind_ != Kind::Rose ? padding : 0);
        if (!(outer > inner)) continue;
        const bool full = span >= tau-.000001f;
        const float a = origin + s.first*sweep*tau;
        const float b = a+span, mid = (a+b)*.5f;
        // Offset each radial edge by half the gap in screen space. After undoing
        // the ellipse projection the two offsets can have different lengths.
        const auto inset = [&](float angle) {
            return full ? 0.f : padding*std::hypot(std::cos(angle)/f.scale,std::sin(angle));
        };
        const float left = inset(a), right = inset(b);
        if (outer <= (std::max)(left,right)) continue;
        const auto remaining = [&](float r) {
            return span-std::asin(left/r)-std::asin(right/r);
        };
        if (remaining(outer) <= .000001f) continue;
        const bool hole = inner > (std::max)(left,right) && remaining(inner) > .000001f;
        const float offset = selected_ == s.node ? (std::max)(0.f,selectionOffset)*(Animations() ? lift_.value : 1) : 0;
        const auto point = [&](float r, float angle) {
            return Point(f.center.x + offset*std::cos(mid) + r*std::cos(angle),
                         f.center.y + (offset*std::sin(mid) + r*std::sin(angle))*f.scale);
        };
        const auto owner = Under(s.node,focus_) && s.node != focus_ ? s.node : nullptr;
        Face top{owner, {}, s.ink, 0};
        auto &v = top.polygon;
        const float rounding = full ? 0.f : std::clamp(cornerRadius,0.f,(outer-inner)*.5f);
        const auto corner = [&](PointF control, PointF end) {
            const auto start = v.back();
            for (int i=1; i<=5; ++i) {
                const float t = i*.2f, u = 1-t;
                v.push_back(Point(u*u*start.x + 2*u*t*control.x + t*t*end.x,
                                  u*u*start.y + 2*u*t*control.y + t*t*end.y));
            }
        };
        const auto arc = [&](float r, float sign) {
            const float begin = sign > 0 ? a : b, end = sign > 0 ? b : a;
            const float start = begin+sign*std::asin((sign > 0 ? left : right)/r);
            const float stop = end-sign*std::asin((sign > 0 ? right : left)/r);
            const float d = (std::min)(rounding, r*remaining(r)*.4f);
            const float from = start+sign*d/r, to = stop-sign*d/r;
            auto along = [&](float angle, float edge) {
                auto pt = point(r,angle);
                return Point(pt.x-sign*d*std::cos(edge),pt.y-sign*d*std::sin(edge)*f.scale);
            };
            if (d > 0) {
                v.push_back(along(start,begin));
                corner(point(r,start),point(r,from));
            } else v.push_back(point(r,from));
            // Subdivide for a subpixel chord error. Painting and hit tests use identical edges.
            const int steps = std::clamp(int(std::ceil(std::abs(to-from)*std::sqrt(r*2.f))), 2, 4096);
            for (int i=1; i<=steps; ++i) v.push_back(point(r,from+(to-from)*i/steps));
            if (d > 0) corner(point(r,stop),along(stop,end));
        };
        arc(outer,1);
        const size_t outerEnd = v.size();
        if (hole) arc(inner,-1);
        else if (!padding || full) v.push_back(point(0,a));
        else {
            // The offset edges meet before a narrow slice reaches the hole.
            const auto angle = [&](float t) { return std::atan2(f.scale*std::sin(t),std::cos(t)); };
            const float start = angle(a);
            float delta = angle(b)-start;
            if (delta <= 0) delta += tau;
            const auto center = point(0,a);
            if (delta <= tau*.5f) {
                const float distance = padding/std::sin(delta*.5f);
                v.push_back(Point(center.x + distance*std::cos(start+delta*.5f),
                                  center.y + distance*std::sin(start+delta*.5f)));
            } else {
                // A reflex sector wraps around the origin. Round the inside join.
                for (int k=12; k>=0; --k) {
                    const float t = start+tau*.25f+(delta-tau*.5f)*k/12;
                    v.push_back(Point(center.x+padding*std::cos(t),center.y+padding*std::sin(t)));
                }
            }
        }

        // Extrude runs of front-facing edges. The radial seam of a full turn is internal.
        if (f.thickness > 0) {
            for (size_t i=0; i<v.size();) {
                const auto front = [&](size_t j) {
                    if (full && (j+1 == outerEnd || j+1 == v.size())) return false;
                    return v[j].x > v[(j+1)%v.size()].x + .00001f;
                };
                if (!front(i)) { ++i; continue; }
                Face wall{owner, {v[i]}, s.ink, v[i].y};
                do {
                    ++i;
                    auto pt = v[i%v.size()];
                    wall.order = (std::max)(wall.order, pt.y);
                    wall.polygon.push_back(pt);
                } while (i < v.size() && front(i));
                for (size_t k = wall.polygon.size(); k; --k) {
                    auto pt = wall.polygon[k-1];
                    wall.polygon.push_back(Point(pt.x, pt.y+f.thickness));
                }
                const float shade = wall.order < f.center.y ? .46f : .28f;
                wall.ink = Mix(s.ink, Rgb(0,s.ink.a), shade);
                scene.faces.push_back(std::move(wall));
            }
        }
        tops.push_back(std::move(top));
        if (owner && f.gutter > 0 && (kind_ != Kind::Tree || !s.node->Count()) &&
            (kind_ != Kind::Rings || s.outer == 1)) {
            wchar_t buf[64];
            swprintf(buf,64,L"%.1f%%",s.share*100);
            std::wstring text = s.node->name;
            if (labels == RadialLabel::Percent) text = buf;
            if (labels == RadialLabel::NamePercent) text += std::wstring(L"  ") + buf;
            if (labels == RadialLabel::Value) {
                swprintf(buf,64,L"%.5g",s.node->Value());
                text = buf;
            }
            auto anchor = point(outer,mid);
            auto elbow = point(f.radius+2,mid);
            if (std::sin(mid) > 0) {
                anchor.y += f.thickness;
                elbow.y += f.thickness;
            }
            scene.captions.push_back({anchor,elbow,std::move(text),s.ink});
        }
    }
    std::stable_sort(scene.faces.begin(), scene.faces.end(), [](auto &a, auto &b) { return a.order < b.order; });
    for (auto &face : tops) scene.faces.push_back(std::move(face));
    return scene;
}
