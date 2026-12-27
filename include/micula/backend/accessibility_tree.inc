// Borrowed until the next tree mutation. Retain widget uid and item key across callbacks.
struct AccessibleNode {
    Widget *widget = nullptr;
    int item = -1;
};

struct AccessibilityTree {
    static bool Visible(const Widget *w) {
        for (auto *at = w; at; at = at->parent)
            if (!at->AccessibleVisible()) return false;
        return w != nullptr;
    }

    static RectF Bounds(const Surface &surface, const Widget &w, const RectF &box) {
        const auto origin = surface.OriginOf(&w);
        const auto seen = w.VisibleArea();
        const float l = (std::max)(box.left, seen.left), t = (std::max)(box.top, seen.top);
        const float r = (std::max)(l, (std::min)(box.right, seen.right));
        const float b = (std::max)(t, (std::min)(box.bottom, seen.bottom));
        return {origin.x + l, origin.y + t, origin.x + r, origin.y + b};
    }
    static RectF Bounds(const Surface &surface, const Widget &w) {
        return Bounds(surface, w, w.VisualBounds());
    }

    static AccessibleNode Hit(Surface &surface, PointF point) {
        auto *w = surface.HitTest(point.x, point.y);
        if (!Visible(w)) return {};
        auto local = surface.LocalPoint(w, point.x, point.y);
        return {w, w->AccessibleKeyAt(local.x, local.y)};
    }

    static AccessibleNode Navigate(AccessibleNode from, AccessibleDirection direction) {
        using Dir = AccessibleDirection;
        auto *w = from.widget;
        if (!w) return {};
        const int item = from.item;
        const bool first = direction == Dir::FirstChild, last = direction == Dir::LastChild;
        if (w->AccessibleHierarchy() && (item >= 0 || first || last)) {
            const int key = w->AccessibleNeighbor(item, direction);
            if (item >= 0) {
                // A row's embedded widget precedes the row's virtual children.
                if (first || (last && key < 0))
                    if (auto *child = w->AccessibleItemContent(item)) return {child};
                if (direction == Dir::PreviousSibling && key < 0)
                    return {w->AccessibleItemContent(w->AccessibleNeighbor(item, Dir::Parent))};
            }
            if (key >= 0 || direction == Dir::Parent) return {w, key};
            return {};
        }
        if (item >= 0) {
            if (direction == Dir::Parent) return {w};
            if (direction == Dir::NextSibling && item + 1 < w->AccessibleItems()) return {w, item + 1};
            if (direction == Dir::PreviousSibling && item > 0) return {w, item - 1};
            return {};
        }
        if (first || last) {
            const int count = w->AccessibleItems();
            if (count > 0) return {w, last ? count - 1 : 0};
            return Child(w, nullptr, first);
        }
        auto *parent = w->parent;
        if (!parent) return {};
        if (direction == Dir::Parent) return {parent, parent->AccessibleContentKey(w)};
        if (parent->AccessibleHierarchy()) {
            const int owner = parent->AccessibleContentKey(w);
            if (owner >= 0 && direction == Dir::NextSibling) {
                int key = parent->AccessibleNeighbor(owner, Dir::FirstChild);
                if (key >= 0) return {parent, key};
            }
            return {};
        }
        if (parent->AccessibleItems() > 0 || !w->AccessibleVisible()) return {};
        return Child(parent, w, direction == Dir::NextSibling);
    }

private:
    static AccessibleNode Child(Widget *host, Widget *after, bool forward) {
        const auto &children = host->children;
        for (size_t i = 0; i < children.size(); ++i) {
            Widget *child = children[forward ? i : children.size()-1-i].get();
            if (after) {
                if (child == after) after = nullptr;
            } else if (child->AccessibleVisible()) return {child};
        }
        return {};
    }
};
