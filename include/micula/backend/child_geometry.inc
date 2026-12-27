inline bool MovingChild(const Widget &child) {
    return child.placed && !SameRect(child.drawn, child.rect);
}

inline RectF ChildPaintBox(const Widget &child) {
    const auto box = child.VisualBounds();
    return Rect(box.left, box.top, Width(child.rect), Height(child.rect));
}

inline RectF ChildRevealBox(Widget &host, Widget &child) {
    auto bounds = ChildPaintBox(child);
    if (!host.layout || !host.layout->IsEnteringChild(child)) return bounds;
    const Widget *before = nullptr;
    bool afterChild = false;
    for (const auto &entry : host.children) {
        auto &sibling = *entry;
        if (&sibling == &child) { afterChild = true; continue; }
        if (!sibling.visible || sibling.AsLayer() || host.layout->IsEnteringChild(sibling)) continue;
        if (afterChild) {
            const float gap = std::clamp(sibling.rect.top - child.rect.bottom, 0.0f,
                                         (std::max)(0.0f, host.layout->occlusionGap));
            bounds.bottom = (std::min)(bounds.bottom, ChildPaintBox(sibling).top - gap);
            break;
        }
        before = &sibling;
    }
    if (before) {
        const float gap = std::clamp(child.rect.top - before->rect.bottom, 0.0f,
                                     (std::max)(0.0f, host.layout->occlusionGap));
        bounds.top = (std::max)(bounds.top, ChildPaintBox(*before).bottom + gap);
    }
    return bounds;
}

template <typename Visit>
inline void VisitOccludingSiblings(Widget &host, Widget &child, Visit visit) {
    if (!host.layout || !host.layout->occludeMovingChildren || child.AsLayer() ||
        (!MovingChild(child) && !host.layout->IsEnteringChild(child))) return;
    const bool entering = host.layout->IsEnteringChild(child);
    bool later = false;
    for (const auto &entry : host.children) {
        auto &sibling = *entry;
        if (&sibling == &child) { later = true; continue; }
        if (!sibling.visible || sibling.opacity <= 0 || sibling.AsLayer()) continue;
        if (host.layout->IsEnteringChild(sibling) && !entering) continue;
        if (later || (entering && !host.layout->IsEnteringChild(sibling)))
            visit(ChildPaintBox(sibling));
    }
}

inline void SubtractChildRect(std::vector<RectF> &regions, const RectF &cover) {
    for (size_t i = regions.size(); i > 0; --i) {
        const RectF box = regions[i - 1];
        const RectF inside = { (std::max)(box.left, cover.left), (std::max)(box.top, cover.top),
                               (std::min)(box.right, cover.right), (std::min)(box.bottom, cover.bottom) };
        if (Width(inside) <= 0 || Height(inside) <= 0) continue;
        regions.erase(regions.begin() + (i - 1));
        if (box.top < inside.top) regions.push_back({ box.left, box.top, box.right, inside.top });
        if (inside.bottom < box.bottom) regions.push_back({ box.left, inside.bottom, box.right, box.bottom });
        if (box.left < inside.left) regions.push_back({ box.left, inside.top, inside.left, inside.bottom });
        if (inside.right < box.right) regions.push_back({ inside.right, inside.top, box.right, inside.bottom });
    }
}
