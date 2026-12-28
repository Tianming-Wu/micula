inline RadialNode &RadialNode::Add(std::wstring text, double value) {
    const bool first = !owner_.root_.Count();
    if (!first) owner_.BeginChange(owner_.animation.change);
    if (!(value >= 0 && std::isfinite(value))) value = 0;
    children_.emplace_back(new RadialNode(owner_, this, std::move(text), value));
    if (first && owner_.animation.appear) owner_.Replay();
    owner_.Invalidate();
    return *children_.back();
}

inline bool RadialNode::SetValue(double value) {
    if (Count() || value < 0 || !std::isfinite(value)) return false;
    if (value != value_) {
        owner_.BeginChange(owner_.animation.change);
        value_ = value;
        owner_.Invalidate();
    }
    return true;
}

inline void RadialChart::BeginChange(bool animate) {
    if (Motion(animate)) {
        before_ = Sectors();
        blend_.Set(0);
        blend_.To(1);
    } else {
        blend_.Set(1);
        before_.clear();
        retired_.clear();
    }
}

inline bool RadialChart::Remove(RadialNode &node) {
    if (!node.parent_ || !Under(&node, &root_)) return false;
    auto &group = *node.parent_;
    auto &list = group.children_;
    auto it = std::find_if(list.begin(), list.end(), [&](auto &item) { return item.get() == &node; });
    if (it == list.end()) return false;
    BeginChange(animation.change);
    if (Under(selected_, &node)) Select(nullptr);
    if (Under(hot_, &node)) hot_ = nullptr;
    if (Under(focus_, &node)) focus_ = &group;
    node.parent_ = nullptr;
    if (blend_.Moving()) retired_.push_back(std::move(*it));
    list.erase(it);
    if (focus_ != &root_ && !focus_->Count()) focus_ = focus_->parent_;
    Invalidate();
    return true;
}

inline void RadialChart::Clear() {
    FinishAnimations();
    focus_ = &root_;
    selected_ = nullptr;
    hot_ = nullptr;
    root_.children_.clear();
    Invalidate();
}

inline void RadialChart::Select(RadialNode *node) {
    if (node && (!Under(node, focus_) || node == focus_)) return;
    selected_ = node;
    lift_.Set(0);
    if (node && Motion(animation.selection)) lift_.To(1);
    else if (node) lift_.Set(1);
    Invalidate();
}

inline bool RadialChart::DrillTo(RadialNode &node) {
    if (kind_ != Kind::Tree || !node.Count() || !Under(&node, &root_) || &node == focus_) return false;
    BeginChange(animation.drill);
    focus_ = &node;
    Select(nullptr);
    return true;
}

inline void RadialChart::Replay() {
    reveal_.Set(Motion(animation.appear) ? 0.f : 1.f);
    reveal_.To(1);
    Invalidate();
}

inline void RadialChart::FinishAnimations() {
    BeginChange(false);
    reveal_.Set(1);
    highlight_.Set(1);
    lift_.Set(selected_ ? 1.f : 0.f);
    Invalidate();
}

inline void RadialChart::Tick(float dt) {
    Widget::Tick(dt);
    if (!Animations() || !(animation.duration > 0)) {
        if (blend_.Moving() || lift_.Moving() || reveal_.Moving() || highlight_.Moving()) FinishAnimations();
        return;
    }
    reveal_.Step(dt, animation.duration);
    lift_.Step(dt, animation.duration);
    highlight_.Step(dt, motion::kFaster);
    if (!hover) hot_ = nullptr;
    if (blend_.Moving() && !blend_.Step(dt, animation.duration)) {
        before_.clear();
        retired_.clear();
    }
}

inline void RadialChart::OnClick() {
    if (!enabled) return;
    if (auto *node = HitTest(pointer_)) {
        if (DrillTo(*node) || !selectable) return;
        Select(selected_ == node ? nullptr : node);
        if (onSelect) onSelect(selected_);
    } else if (kind_ == Kind::Tree) {
        const auto f = Bounds();
        if (std::hypot(pointer_.x-f.center.x, (pointer_.y-f.center.y)/f.scale) <= f.hole) Back();
    }
}

inline std::vector<RadialChart::Sector> RadialChart::Sectors() const {
    static constexpr unsigned palette[] = {0x3478ed,0x16ac97,0xffac49,0xee657d,0x9564e7,0x42b6db,0x81965a,0xc2784f};
    std::vector<Sector> result;
    const bool tree = kind_ == Kind::Tree, rings = kind_ == Kind::Rings, rose = kind_ == Kind::Rose;
    size_t levels = rings ? root_.Count() : 1;
    std::unordered_map<const RadialNode *, double> totals;
    auto measure = [&](auto &self, const RadialNode &node, size_t level) -> double {
        double sum = node.Count() ? 0 : node.value_;
        for (const auto &child : node.children_) sum += self(self, *child, level+1);
        if (tree && sum > 0) levels = (std::max)(levels, level);
        return totals[&node] = sum;
    };
    measure(measure, *focus_, 0);
    if (tree && maxLevels) levels = (std::min)(levels, maxLevels);
    auto partition = [&](auto &self, RadialNode &group, double begin, double span, size_t level, ColorF inherited) -> void {
        const double total = totals[&group];
        if (!(total > 0) || !std::isfinite(total) || level >= levels) return;
        double peak = 0, cursor = begin;
        if (rose) for (auto &child : group.children_) peak = (std::max)(peak, totals[child.get()]);
        for (size_t i = 0; i < group.Count(); ++i) {
            auto &node = group.Child(i);
            const double value = totals[&node], share = value/total;
            const double width = span * (rose ? 1.0/group.Count() : share);
            const double start = cursor;
            cursor += width;
            if (value <= 0 || width*360 < minimumAngle) continue;
            auto ink = tree && level ? Mix(inherited, Rgb(0xffffff), .10f + .07f * float(i%3))
                                     : Rgb(palette[i%8]);
            ink = node.color.value_or(ink);
            const float outer = rose ? float(value/peak) : float(level+1)/float(levels);
            result.push_back({&node, float(start), float(cursor), float(level)/float(levels), outer, ink, tree ? width : share});
            if (tree && node.Count()) self(self, node, start, width, level+1, ink);
        }
    };
    if (rings) {
        for (size_t i = 0; i < levels; ++i) partition(partition, root_.Child(i), 0, 1, i, {});
    } else partition(partition, *focus_, 0, 1, 0, {});

    if (!blend_.Moving() || !Animations()) return result;
    // Keep identity across changes in angular order and hierarchy depth.
    std::unordered_map<RadialNode *, const Sector *> old;
    for (auto &s : before_) old[s.node] = &s;
    const float t = blend_.value;
    auto tween = [t](float a, float b) { return a + (b-a)*t; };
    // A new pie slice grows from the displayed end of its previous sibling.
    // A deleted slice closes toward that sibling's new end.
    std::unordered_map<RadialNode *, float> ends;
    float boundary = 0;
    for (auto &s : result) {
        if (kind_ == Kind::Pie) ends[s.node] = s.last;
        auto it = old.find(s.node);
        if (it == old.end()) {
            const float from = kind_ == Kind::Pie ? boundary : s.first;
            s.first = tween(from, s.first);
            s.last = tween(from, s.last);
            continue;
        }
        const auto &a = *it->second;
        boundary = a.last;
        s.first = tween(a.first, s.first);
        s.last = tween(a.last, s.last);
        s.inner = tween(a.inner, s.inner);
        s.outer = tween(a.outer, s.outer);
        s.ink = Mix(a.ink, s.ink, t);
        old.erase(it);
    }
    boundary = 0;
    for (auto s : before_) {
        if (!old.count(s.node)) {
            if (kind_ == Kind::Pie) boundary = ends.at(s.node);
            continue;
        }
        const float to = kind_ == Kind::Pie ? boundary : s.first;
        s.first = tween(s.first, to);
        s.last = tween(s.last, to);
        s.ink.a *= 1-t;
        result.push_back(s);
    }
    return result;
}
