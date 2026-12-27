// Shared widget tree operations. Included inside namespace micula after Surface.
inline Layer *Surface::LeavingLayer() { return LeavingIn(content.get()); }

inline Layer *Surface::LeavingIn(Widget *w) {
    if (!w || !w->visible) return nullptr;
    if (Layer *l = w->AsLayer()) {
        if (l->Leaving()) return l;
    }
    for (const auto &child : w->children)
        if (Layer *l = LeavingIn(child.get())) return l;
    return nullptr;
}

inline Widget *Surface::HitTest(float x, float y) {
    // One fade's worth of "no": while a layer is on its way out, nothing answers the pointer. What
    // is being dismissed is not a place to be pressed again, the controls on it are on their way to
    // being gone, and the page under it was not clickable a moment ago either.
    if (LeavingLayer()) return nullptr;
    return content ? HitTestIn(content.get(), x, y) : nullptr;
}

// The last child that covers the point, depth first: the reverse of the order it is painted in, so
// whatever is drawn on top is whatever the click reaches. A modul layer covers the page by
// construction, so a click that misses its contents finds the layer itself and stops there -- there
// is no "under it" to reach, which is the whole of what modal means here.
//
// `x, y` arrive in the space `w`'s *rect* is measured in, and the first thing this does is take the
// point into `w`'s own space -- the space its children's rectangles are in -- by our own origin.
// Painting does the same thing from the other end, adding each widget's origin as it goes down, and
// the two walks agreeing about it is the whole of what makes a click land on what is under the
// pointer. Leaving it out is what made every click read as thirty-two DIPs below where it was made:
// the page's own origin is the caption bar, and nothing was taking it off.
inline Widget *Surface::HitTestIn(Widget *w, float x, float y, bool for_hover, const Widget *skip) {
    const RectF self = w->VisualBounds();
    x -= self.left;
    y -= self.top;
    for (auto it = w->children.rbegin(); it != w->children.rend(); ++it) {
        Widget *child = it->get();
        if (child == skip || !child->visible || (!child->enabled && (!for_hover || child->GetTips().empty()))) continue;
        // The point in the child's arranged space, and then in its own space. A widget on its way
        // somewhere is reached where it *looks*: the same difference between where it was arranged
        // and where it is drawn that painting puts on is taken off here.
        const RectF where = child->VisualBounds();
        if (!child->Covers(x - (where.left - child->rect.left), y - (where.top - child->rect.top)))
            continue;
        bool covered = w->layout && w->layout->IsEnteringChild(*child) &&
            !Inside(ChildRevealBox(*w, *child), x, y);
        VisitOccludingSiblings(*w, *child, [&](const RectF &sibling) {
            covered = covered || Inside(sibling, x, y);
        });
        if (covered) continue;
        // **A container answers for itself where the point is outside its window, and for nothing under
        // it.** What is not shown is not the reader's: a row a container is not showing -- one that is
        // still under the reveal of a panel arriving here -- is not a row a click can choose. A layer is
        // the other way round and the reason this returns the container rather than ignoring it: a flyout
        // covers the page, so a click outside the panel it is holding is a click the flyout has to hear,
        // and light dismissing is what it hears it as. See Widget::Clips.
        if (child->Clips() &&
            !Inside(child->ClipBox(), x - (where.left - child->rect.left),
                    y - (where.top - child->rect.top)))
            return child;
        if (child->enabled)
            if (Widget *deep = HitTestIn(child, x, y, for_hover, skip)) return deep;
        return child;
    }
    return nullptr;
}

// Where a widget's own space begins in the client area: the accumulated origins of the widgets
// above it. The root's rectangle is in client coordinates -- that is what the arrange pass gives it
// -- so the walk starts at the widget's parent.
inline PointF Surface::OriginOf(const Widget *w) const {
    float x = 0.0f, y = 0.0f;
    for (const Widget *at = w ? w->parent : nullptr; at; at = at->parent) {
        const RectF r = at->VisualBounds();
        x += r.left;
        y += r.top;
    }
    return Point(x, y);
}

inline void Surface::DismissOthers(Widget *except, float x, float y) {
    std::vector<Layer *> layers;
    CollectLayers(content.get(), layers);
    // Three things survive a click. What the click was over, and the widgets above it. What is
    // *above* it -- a layer over a layer keeps its place while the lower one is being used, and
    // "above" in a tree is "later in the order", which is where the walk found it. And any layer
    // whose own body holds the click, wherever the click was aimed: a dialog sits below the button
    // on it, so an order alone would read a click on that button as a click outside the dialog.
    size_t stop = layers.size();
    if (except) {
        for (size_t i = 0; i < layers.size(); i++) {
            if (!layers[i]->Holds(except)) continue;
            stop = i;
            break;
        }
    }
    for (size_t i = 0; i < stop; i++) {
        Layer *l = layers[i];
        if (l->Holds(except) || !l->BackdropReady()) continue;
        const PointF o = OriginOf(l);
        if (Inside(l->Body(), x - o.x, y - o.y)) continue;
        l->Dismiss();
    }
}

inline void Surface::CollectLayers(Widget *w, std::vector<Layer *> &out) {
    if (!w) return;
    for (const auto &child : w->children) {
        if (!child->visible) continue;
        if (Layer *l = child->AsLayer()) out.push_back(l);
        CollectLayers(child.get(), out);
    }
}

// The layer the window's keyboard goes to first: the last of the raised controls that is one,
// which is the same one the pointer would reach -- the hit test walks the list this way round.
inline Layer *Surface::TopLayer() {
    return content ? TopLayerIn(content.get()) : nullptr;
}

inline Layer *Surface::TopLayerIn(Widget *w) {
    for (auto it = w->children.rbegin(); it != w->children.rend(); ++it) {
        Widget *child = it->get();
        if (!child->visible) continue;
        // Depth first, and the deepest wins: a dialog with a flyout open over it has the flyout on
        // top, and the flyout's own contents are above the flyout.
        if (Layer *l = TopLayerIn(child)) return l;
        if (Layer *l = child->AsLayer()) return l;
    }
    return nullptr;
}

inline void Layer::Close() {
    if (leaving) return;
    leaving = true;
    // The focus goes before the page is told, so that whatever the page does about it wins and no
    // caret is left in a control that is on its way out. Everything else the layer owns is its own
    // subtree, which fades with it and is dropped with it -- what used to be marked with
    // `leavingWith` and hunted for in a flat list.
    if (Surface *w = surface()) {
        if (w->focused && Holds(w->focused)) w->SetFocusTo(nullptr);
    }
    if (Animations()) {
        arrive.To(0.0f);
    } else {
        // Nothing to watch: gone now. `visible` false rather than a fade of no frames, so that
        // nothing waits for a fade that is never going to run.
        arrive.Set(0.0f);
        visible = false;
    }
    if (Surface *w = surface()) {
        if (HasLeft()) w->layerCleanupPending = true;
        w->Invalidate();
    }
    if (onDismiss) onDismiss();
}

inline void Surface::DropGoneLayers() {
    layerCleanupPending = false;
    if (content) DropGoneIn(content.get());
}

inline void Surface::DropGoneIn(Widget *w) {
    for (size_t i = 0; i < w->children.size(); ) {
        Widget *child = w->children[i].get();
        Layer *l = child->AsLayer();
        if (!l || !l->HasLeft()) {
            DropGoneIn(child);
            i++;
            continue;
        }
        // A layer that has finished leaving takes its whole subtree with it: what came out with a
        // layer is its children now, so there is nothing to mark and nothing to hunt for. One at a
        // time, so that a second layer still fading is not taken with it.
        if (focused && child->Holds(focused)) focused = nullptr;
        DragRemoving(child);
        if (capture && child->Holds(capture)) capture = nullptr;
        if (hovered && child->Holds(hovered)) hovered = nullptr;
        // Retired rather than deleted while a message is being dispatched: the page was told inside
        // a callback of its own, and a page that kept a pointer to the layer has a live object to
        // read until that message returns. See Surface::retired.
        if (dispatchDepth > 0) retired.emplace_back(std::move(w->children[i]));
        w->children.erase(w->children.begin() + (ptrdiff_t)i);
    }
}

// One widget is hovered and every other one is not. A walk rather than a loop over a list, and the
// point of doing it from the tick is that the widget which is *not* under the pointer has to be told
// so whether or not it ever heard about a move: a page can change shape under a pointer that has not
// moved at all.
inline bool Surface::SetHover(Widget *w, Widget *over) {
    bool changed = false;
    for (const auto &child : w->children) {
        const bool now = (child.get() == over);
        if (child->hover != now) {
            child->hover = now;
            changed = true;
        }
        if (SetHover(child.get(), over)) changed = true;
    }
    return changed;
}

// The pointer is over `over`, or over nothing when that is null. The tree is told by `SetHover`, the
// surface remembers it, and whatever asked to hear about it hears about it -- in that order, because
// the thing being told is usually about to ask the tree what it just did.
//
// **Called from the move as well as from the frame.** The frame is where the *correction* is made (a
// page that changed shape under a stationary pointer), and the move is where the hover really happens:
// the frame loop only runs while something is animating, so a window sitting still under a still
// pointer has no frames to notice anything in. See `MoveTo` and `RefreshHover`.
inline bool Surface::HoverTo(Widget *over) {
    Widget *was = hovered;
    hovered = over;
    const bool changed = content ? SetHover(content.get(), over && over->enabled ? over : nullptr) : false;
    if (was != over && onHoverMoved) onHoverMoved(was, over);
    return changed;
}

// The pointer moved, in client DIPs. The widget under the pointer hears about it, and so does any
// widget whose watched region outside itself contains it -- a scroll bar showing itself when the
// pointer crosses the page it scrolls is what that exists for. Nobody else hears about it: being
// told about every move in the window is not the same offer, it is a coordinate space each control
// would then have to correct by hand.
//
// The same walk as HitTestIn, and it has to be: what a control is offered a point *by* has to be
// what the hit test would have chosen at that point, or a control is told about moves that are not
// over it. `x, y` are in the space `w`'s rect is measured in; the point goes into `w`'s own space
// here, once, and the children are then handed points in theirs.
inline bool Surface::SendMove(Widget *w, float x, float y, Widget *over) {
    const RectF self = w->VisualBounds();
    x -= self.left;
    y -= self.top;
    bool tracks = false;
    for (const auto &child : w->children) {
        Widget *c = child.get();
        if (!c->visible || !c->enabled) continue;
        const RectF where = c->VisualBounds();
        const float px = x - (where.left - c->rect.left);
        const float py = y - (where.top - c->rect.top);
        // The same walk the hit test makes, and it has to be: a container that is not showing the point
        // is not offered it, or a row under a reveal would light up before there is anything to light.
        // The container itself is still offered it, which is what a scroll bar at the edge of a page
        // hears the pointer through.
        const bool shown = !c->Clips() || Inside(c->ClipBox(), px, py);
        if ((c == over && shown) || (shown && Inside(c->ExternalRegion(), px, py))) {
            c->OnPointerMove(px, py);
            if (c->TracksPointer()) tracks = true;
        }
        if (shown && SendMove(c, x, y, over)) tracks = true;
    }
    return tracks;
}

// Everything puts away what it is showing -- an open list, a peeked pane. A walk rather than a
// broadcast to a list, and the reason it is a broadcast at all is that a control cannot see a click
// or a deactivation it did not get.
inline void Surface::DismissIn(Widget *w, DismissReason reason) {
    for (const auto &child : w->children) {
        if (reason == DismissReason::WindowDeactivated) child->OnWindowDeactivated();
        else child->Dismiss();
        child->hover = false;
        DismissIn(child.get(), reason);
    }
}

inline void Widget::InvalidateLayout() {
    if (Surface *w = surface()) w->layoutDirty = true;
}

inline void Widget::Invalidate() {
    if (Surface *w = surface()) w->Invalidate();
}

namespace detail {
// A detached subtree has no Surface::Dispatch to keep removed siblings alive.
struct DetachedLanguagePass {
    std::vector<std::unique_ptr<Widget>> retired;
    inline static thread_local DetachedLanguagePass *active = nullptr;
    DetachedLanguagePass() { active = this; }
    ~DetachedLanguagePass() { active = nullptr; }
};
} // namespace detail

inline void Widget::Remove(Widget *child) {
    // A tree on its way down takes every node with it, and this is the one moment a removal is not a
    // removal: the parent's vector of children is what is running this, and erasing from it is a write
    // into memory it no longer owns. See Surface::tearingDown.
    if (Surface *w = surface()) {
        if (w->tearingDown) return;
    }
    for (size_t i = 0; i < children.size(); i++) {
        if (children[i].get() != child) continue;
        // **What the surface was holding on this subtree goes with it**, and it goes first, while the
        // subtree is still there to be asked: the field the keyboard was in, the control the pointer has
        // hold of, the row the pointer is over. Each of those is a pointer the surface keeps past this
        // call, and the next frame reads it -- the caret, the drag, the tip that follows the pointer --
        // so a subtree taken out with one of them still set is one the frame reads after it is gone. A
        // layer that leaves does the same for the same reason: see DropGoneIn.
        Surface *w = surface();
        if (w) {
            if (w->focused && child->Holds(w->focused)) w->SetFocusTo(nullptr);
            w->DragRemoving(child);
            if (w->capture && child->Holds(w->capture)) w->capture = nullptr;
            if (w->hovered && child->Holds(w->hovered)) w->hovered = nullptr;
        }
        // Deferred while a message is being dispatched, and that is the whole of it: a control is
        // allowed to take itself out from inside its own callback, and the closure running that
        // callback lives in the block this would free. See Surface::retired.
        if (w && w->dispatchDepth > 0) {
            w->retired.emplace_back(std::move(children[i]));
            children.erase(children.begin() + i);
            return;
        }
        if (!w && detail::DetachedLanguagePass::active)
            detail::DetachedLanguagePass::active->retired.emplace_back(std::move(children[i]));
        children.erase(children.begin() + i);
        return;
    }
}

inline PointF Widget::Cursor() const {
    Surface *w = surface();
    if (!w) return Point(0.0f, 0.0f);
    // The surface's own memory of the pointer rather than the cursor's position: see `Surface::pointerX`.
    return w->LocalPoint(this, w->pointerX, w->pointerY);
}

inline RectF Widget::VisibleArea(bool includeOwnClip) const {
    Surface *w = surface();
    if (!w || !w->content) return RectF{ 0, 0, 0, 0 };
    // **Every container above it that is a window onto its children, intersected**, with the page's own
    // box as the one it starts from. The nearest of them alone is a box that something above it may
    // already have cut: a control inside a list inside a panel being uncovered is inside all three, and
    // the room it really has is the smallest of them. A control in a scrolling container that asked the
    // page instead would be told it has room it does not have.
    //
    // In this widget's own space, which is the space its `rect` is written in: `OriginOf` is where a
    // widget's rectangle is measured *from* in the client, so the difference between the two origins is
    // what carries one space's rectangle into another.
    const PointF mine = w->OriginOf(this);
    const Widget *root = w->content.get();
    const PointF at = w->OriginOf(root);
    RectF out = { root->rect.left + at.x - mine.x, root->rect.top + at.y - mine.y,
                        root->rect.right + at.x - mine.x, root->rect.bottom + at.y - mine.y };
    for (const Widget *box = includeOwnClip ? this : parent; box; box = box->parent) {
        if (!box->Clips()) continue;
        // The box is the one the window *shows*, which for a container that is showing only a part of
        // itself is that part -- a control in a panel that is still arriving is told the room it can be
        // reached in. See Widget::ClipBox.
        const PointF there = w->OriginOf(box);
        const RectF r = box->ClipBox();
        // ClipBox is in arranged space; PaintTree applies the widget's own glide translation too.
        const auto shown = box->VisualBounds();
        const float dx = there.x - mine.x + shown.left - box->rect.left;
        const float dy = there.y - mine.y + shown.top - box->rect.top;
        const RectF in = { r.left + dx, r.top + dy, r.right + dx, r.bottom + dy };
        out.left = (std::max)(out.left, in.left);
        out.top = (std::max)(out.top, in.top);
        out.right = (std::max)(out.left, (std::min)(out.right, in.right));
        out.bottom = (std::max)(out.top, (std::min)(out.bottom, in.bottom));
    }
    return out;
}

inline bool Widget::Seen(bool includeOwnClip) const {
    // Nowhere to be unseen: a tree with no surface runs no frames at all, and a widget that is still
    // being built would otherwise be quiet about its own animation.
    if (!surface()) return true;
    const RectF seen = VisibleArea(includeOwnClip);
    const RectF box = VisualBounds();
    return (std::max)(box.left, seen.left) < (std::min)(box.right, seen.right) &&
           (std::max)(box.top, seen.top) < (std::min)(box.bottom, seen.bottom);
}

inline bool Widget::ShowFocusRing() const {
    Surface *w = surface();
    return focus && w && w->showFocusRing;
}

inline RectF Widget::FocusRingBox(const RectF &bounds, float outsetX, float outsetY) const {
    const RectF outer = { bounds.left - outsetX, bounds.top - outsetY,
                          bounds.right + outsetX, bounds.bottom + outsetY };
    if (!surface()) return outer;
    const RectF clip = VisibleArea(false);
    const RectF shown = VisualBounds();
    const float dx = shown.left - rect.left;
    const float dy = shown.top - rect.top;
    return outer.left + dx >= clip.left && outer.top + dy >= clip.top &&
           outer.right + dx <= clip.right && outer.bottom + dy <= clip.bottom
        ? outer : bounds;
}

// Tab order is document order, which is the order a screen reader reads and the order the controls
// were added -- a page no longer has to keep anything in step. A layer that is on its way out is not
// in it: its ring is on its way to being gone, and Tab in the middle of a dismissal belongs to the
// page that is about to be the only thing there.
inline void Surface::CollectTab(Widget *w, std::vector<Widget *> &out) {
    for (const auto &child : w->children) {
        if (!child->visible || !child->enabled) continue;
        if (Layer *l = child->AsLayer()) {
            if (l->Leaving()) continue;
        }
        if (child->Focusable()) out.push_back(child.get());
        CollectTab(child.get(), out);
    }
}

inline void Surface::SetFocusTo(Widget *w) {
    if (focused == w) return;
    if (focused) { focused->focus = false; focused->OnBlur(); }
    focused = w;
    if (focused) { focused->focus = true; focused->OnFocus(); }
    SyncInputFocus();
}

inline void Surface::ArrangeRoot(RectF box) {
    if (!content) return;
    // **A surface that changed size is not a layout change worth animating.** The border is under
    // the pointer, every frame of the drag is the new size, and a tree gliding toward a box that
    // keeps moving trails it by however fast the pointer is going. So the arrangement that follows a
    // resize *places* what it arranged, and every other arrangement glides as usual.
    const bool resized = !SameRect(box, content->rect);
    content->rect = box;
    // Placed, and drawn where it is, every time. The root is not a child of any layout, so nothing
    // glides it -- and a drawn rectangle left behind by the old size would say "something is
    // moving" for the rest of the surface's life, with the frame loop turning frames for a tree that
    // is standing still.
    content->drawn = content->rect;
    content->placed = true;
    micula::ArrangeSubtree(content.get(), fonts);
    if (resized) micula::PlaceSubtree(content.get());
}

inline void Surface::AdvanceFrame(float dt) {
    scrollPending = false;
    // Keep real elapsed time for slow frames but bound the first step after a modal pause.
    if (!(dt >= 0.0f)) dt = 0.0f;
    if (dt > 0.1f) dt = 0.1f;
    // Arrange first, because everything after this reads rectangles: this is where a change made
    // by the message just handled becomes geometry, and the tick below is what glides the tree
    // toward it. Nothing else arranges -- a child added, a layout replaced and a widget hidden
    // all set the one flag, and it is cleared here.
    if (layoutDirty) ArrangeTree();
    // Then hover, from where the cursor is rather than from the last mouse message: a
    // rearrangement can have moved something under a pointer that has not moved at all.
    RefreshHover();
    Tick(dt);
    // And the page's own frame, which is a hook rather than part of `Tick`: a control's animation
    // is the tree's business and a page's is the page's.
    OnTick(dt);
    // A layer that has finished leaving is dropped here rather than from inside its own Tick:
    // the callback that told the page has long returned, the tick loop above is done walking the
    // list, and nothing is left that can be looking at it.
    DropGoneLayers();
}

inline const detail::LanguageRef &Widget::LanguageContext() const {
    for (auto *node = this; node; node = node->parent)
        if (node->language_) return node->language_;
    if (auto *s = surface()) return s->LanguageContext();
    static const detail::LanguageRef fallback;
    return fallback;
}

inline void Widget::SetLanguage(Language language) {
    ChangeLanguage(std::make_shared<Language>(std::move(language)));
}

inline void Widget::InheritLanguage() {
    if (language_) ChangeLanguage({});
}

inline void Widget::ChangeLanguage(detail::LanguageRef next) {
    language_ = std::move(next);
    InvalidateLayout();
    Invalidate();
    NotifyLanguage(LanguageContext());
}

inline void Widget::NotifyLanguage(detail::LanguageRef current) {
    // Snapshot the eligible nodes before calling application code. Remove() keeps
    // nodes alive during Dispatch. Only rescan the tree if callbacks unlink nodes.
    Surface *hostSurface = surface();
    std::optional<Surface::Dispatch> dispatch;
    std::optional<detail::DetachedLanguagePass> detached;
    if (hostSurface) dispatch.emplace(hostSurface);
    else if (!detail::DetachedLanguagePass::active) detached.emplace();
    const auto &removed = hostSurface ? hostSurface->retired : detail::DetachedLanguagePass::active->retired;
    std::vector<Widget *> pending{this};
    for (size_t i = 0; i < pending.size(); ++i)
        for (const auto &child : pending[i]->children)
            if (!child->language_) pending.push_back(child.get());

    const size_t retired = removed.size();
    for (Widget *node : pending) {
        if (std::any_of(removed.begin() + retired, removed.end(),
                        [node](const auto &item) { return item->Holds(node); })) continue;
        // A nested switch supersedes the rest of this pass.
        if (node->LanguageContext() == current) node->OnLanguageChanged();
    }
}

inline void Surface::LanguageChanged() {
    layoutDirty = true;
    Invalidate();
    const auto current = LanguageContext();
    const bool changed = notifiedLanguage_ != current;
    notifiedLanguage_ = current;
    SyncLanguage();
    if (!changed || tearingDown || LanguageContext() != current) return;
    OnLanguageChanged();
    if (content && LanguageContext() == current && !content->language_)
        content->NotifyLanguage(current);
}

inline Widget *Surface::FindUid(Widget *w, int uid) const {
    if (!w) return nullptr;
    if (w->uid == uid) return w;
    for (const auto &child : w->children)
        if (Widget *hit = FindUid(child.get(), uid)) return hit;
    return nullptr;
}
