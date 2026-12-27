// Included inside Surface. Native drag windows and OLE data only exist on Windows.
    struct DragSession {
        LocalDrag source;
#ifdef _WIN32
        std::optional<OleDrag> ole;
        bool External() const { return ole.has_value(); }
#else
        bool External() const { return false; }
#endif
        DragPosition position;
#ifdef _WIN32
        std::unique_ptr<Overlay> overlay;
        std::unique_ptr<Overlay> feedbackOverlay;
#endif
        Widget *target = nullptr;
        double started{};
        bool finishing{};
    };
    std::shared_ptr<DragSession> localDrag;
    const DragPosition *DragState() const { return localDrag && !localDrag->External() ? &localDrag->position : nullptr; }
    const LocalDrag *DragSource() const { return localDrag && !localDrag->External() ? &localDrag->source : nullptr; }
    const Widget *DragTarget() const {
        return localDrag && localDrag->position.target ? localDrag->target : nullptr;
    }
    bool UpdateLocalDrag(float x, float y, bool allowStart);
    std::optional<LocalDrop> ResolveLocalDrop(float x, float y);
    void EndLocalDrag();
    void DragRemoving(Widget *subtree);
    bool DragWidgetAttached(const Widget *widget) const;
    Widget *LiftedWidget() const;
    bool FinishLocalDrag();
    void TickLocalDrag(float dt);
    bool DragAnimating() const {
        return localDrag && (localDrag->position.phase == DragPhase::Dragging ||
            (capturing == Hand::Finger && localDrag->source.touch == TouchDrag::Hold));
    }
