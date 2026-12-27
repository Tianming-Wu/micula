// Included in namespace micula after Surface and Widget are defined.
inline bool Surface::DragWidgetAttached(const Widget *widget) const {
    // Search by address before reading the widget. A query may have replaced the tree.
    const auto find = [&](const auto &self, const Widget *node) -> bool {
        if (!node || !node->visible || !node->enabled) return false;
        if (node == widget) return true;
        for (const auto &child : node->children)
            if (self(self, child.get())) return true;
        return false;
    };
    return widget && find(find, content.get());
}

inline bool Widget::ArmDrag(LocalDrag drag) {
    auto *w = surface();
    if (!w || w->capture != this || w->localDrag ||
        (w->capturing == Surface::Hand::Finger && drag.touch == TouchDrag::Disabled)) return false;
    if (!drag.visual) drag.visual = this;
    if (!w->DragWidgetAttached(drag.visual)) return false;
    auto session = std::make_shared<Surface::DragSession>();
    session->position.press = session->position.pointer = {w->pressX, w->pressY};
    session->position.origin = session->position.preview = drag.origin.value_or(w->DrawnBox(drag.visual));
    session->position.previewAnchor = session->position.press;
    session->position.button = w->captureButton;
    session->started = MonotonicSeconds();
    session->source = std::move(drag);
    w->localDrag = std::move(session);
    return true;
}

inline Widget *Surface::LiftedWidget() const {
    if (!localDrag || !localDrag->source.lift ||
        localDrag->position.phase != DragPhase::Dragging) return nullptr;
    auto *visual = localDrag->source.visual;
    return DragWidgetAttached(visual) ? visual : nullptr;
}

inline void Surface::EndLocalDrag() {
    if (!localDrag) return;
    ResetDragPresentation();
    if (localDrag->position.phase == DragPhase::Dragging) {
        if (localDrag->source.relayout) layoutDirty = true;
        ResetDragClick();
        Invalidate();
    }
    localDrag.reset();
}

inline void Surface::DragRemoving(Widget *subtree) {
    if (!localDrag || (!subtree->Holds(capture) && !subtree->Holds(localDrag->source.visual) &&
                       !subtree->Holds(localDrag->target))) return;
    EndLocalDrag();
    if (capture) capture->pressed = false;
    capture = panning = nullptr;
    ReleaseDragCapture();
}

inline std::optional<LocalDrop> Surface::ResolveLocalDrop(float x, float y) {
    const auto session = localDrag;
    auto &position = session->position;
    const auto &source = session->source;
    const auto valid = [&] {
        return localDrag == session && DragWidgetAttached(capture) &&
            DragWidgetAttached(source.visual) && (!session->target || DragWidgetAttached(session->target));
    };
    if (!valid() || (source.valid && !source.valid()) || !valid()) {
        if (localDrag == session) CancelCapture();
        return {};
    }
    if (source.currentBounds) {
        session->source.bounds = source.currentBounds();
        if (!valid()) return {};
    }
    position.pointer = {x, y};
    const auto &origin = position.origin;
    float left = origin.left + (source.axis == DragAxis::Vertical ? 0 : x - position.press.x);
    float top = origin.top + (source.axis == DragAxis::Horizontal ? 0 : y - position.press.y);
    if (source.bounds) {
        const auto &bounds = *source.bounds;
        left = std::clamp(left, bounds.left, (std::max)(bounds.left, bounds.right - Width(origin)));
        top = std::clamp(top, bounds.top, (std::max)(bounds.top, bounds.bottom - Height(origin)));
    }
    position.preview = Rect(left, top, Width(origin), Height(origin));
    position.previewAnchor = {position.press.x + left - origin.left, position.press.y + top - origin.top};
    position.target.reset();
    session->target = nullptr;
    if (!content || LeavingLayer() || (!source.sourceOnly && !Inside(DrawnBox(content.get()), x, y))) return {};
    auto *first = source.sourceOnly ? source.visual : HitTestIn(content.get(), x, y, false, LiftedWidget());
    for (auto *target = first; target; target = source.sourceOnly ? nullptr : target->parent) {
        const auto uid = target->uid;
        session->target = target;
        auto offer = target->QueryDrop(source, position);
        if (!valid() || target->uid != uid) {
            if (localDrag == session) CancelCapture();
            return {};
        }
        if (offer) {
            if (session->finishing && offer->commit && source.valid && (!source.valid() || !valid())) {
                if (localDrag == session) CancelCapture();
                return {};
            }
            position.target = DragPosition::Target{offer->id, offer->bounds, offer->anchor, bool(offer->commit)};
            return offer;
        }
    }
    session->target = nullptr;
    return {};
}

inline bool Surface::UpdateLocalDrag(float x, float y, bool allowStart) {
    const auto session = localDrag;
    if (!DragWidgetAttached(capture) || !DragWidgetAttached(session->source.visual)) {
        if (!DragWidgetAttached(capture)) capture = nullptr;
        CancelCapture();
        return true;
    }
    auto &position = session->position;
    const auto previousPointer = position.pointer;
    bool started = false;
    if (position.phase == DragPhase::Prepared) {
        position.pointer = {x, y};
        const float distance = std::hypot(x - position.press.x, y - position.press.y);
        const bool hold = capturing == Hand::Finger && session->source.touch == TouchDrag::Hold;
        if (hold && (distance >= kTouchSlop || panning)) {
            EndLocalDrag();
            return false;
        }
        if (!allowStart || (hold ? MonotonicSeconds() - session->started < session->source.holdSeconds
                                 : distance < session->source.threshold)) return false;
        position.phase = DragPhase::Dragging;
        started = true;
        capture->pressed = false;
        panning = nullptr;
        capture->OnPressCanceled();
        if (localDrag != session) return true;
#ifdef _WIN32
        if (session->External()) {
            BeginOleDrag(session);
            return true;
        }
#endif
    }
    if (session->External()) return true;
    const auto previous = position.target;
    const auto preview = position.preview;
    ResolveLocalDrop(x, y);
    if (localDrag == session) {
        const auto &target = position.target;
        const bool changed = bool(previous) != bool(target) ||
            (previous && target && (previous->id != target->id || previous->accepted != target->accepted));
        const bool previewMoved = !SameRect(preview, position.preview);
        if (session->source.relayout && (started || changed || previewMoved)) layoutDirty = true;
        if (started || changed || previewMoved ||
            previousPointer.x != x || previousPointer.y != y ||
            (previous && target && (!SameRect(previous->bounds, target->bounds) ||
             previous->anchor.x != target->anchor.x || previous->anchor.y != target->anchor.y))) Invalidate();
    }
    return true;
}

inline void Surface::TickLocalDrag(float dt) {
    if (localDrag) {
        UpdateLocalDrag(pointerX, pointerY, capturing == Hand::Finger);
        if (localDrag && localDrag->position.phase == DragPhase::Dragging && localDrag->source.autoScroll) {
            const auto cfg = *localDrag->source.autoScroll;
            for (Widget *v = localDrag->source.visual; v; v = v->parent) {
                if (!v->Pans()) continue;
                auto box = DrawnBox(v);
                auto clip = v->VisibleArea();
                auto origin = OriginOf(v);
                box.top = (std::max)(box.top, clip.top + origin.y);
                box.bottom = (std::min)(box.bottom, clip.bottom + origin.y);
                const float edge = (std::min)(cfg.edge, Height(box) * 0.5f);
                if (edge <= 0 || !localDrag->position.target || !localDrag->position.target->accepted) break;
                const float up = pointerY - box.top, down = box.bottom - pointerY;
                const float speed = cfg.Speed((std::min)(up, down), edge);
                if (speed > 0 && v->DragScroll((up < down ? -speed : speed) * dt))
                    layoutDirty = true;
                break;
            }
        }
    }
}

inline bool Surface::FinishLocalDrag() {
    if (localDrag && localDrag->position.phase == DragPhase::Dragging) {
        if (localDrag->finishing) return true;
        PrepareDragDrop();
        if (!localDrag) return true;
        const auto session = localDrag;
        session->finishing = true;
        auto drop = session->External() ? std::optional<LocalDrop>{} : ResolveLocalDrop(pointerX, pointerY);
        if (localDrag != session) return true;
        const bool commit = drop && drop->commit;
        EndLocalDrag();
        capture = nullptr;
        panning = nullptr;
        ReleaseDragCapture();
        if (commit) drop->commit(session->source, session->position);
        else if (!drop && !session->External() && session->source.onUnhandledDrop)
            session->source.onUnhandledDrop(session->position);
        return true;
    }
    EndLocalDrag();
    return false;
}
