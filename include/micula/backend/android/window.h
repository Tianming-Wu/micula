#pragma once
#include "painter.h"
#include "../../view.h"
#include "../../dispatch.h"
#include <functional>
#include <optional>
#include <memory>
#include <vector>

namespace micula {
inline double MonotonicSeconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

#include "../layer.inc"

struct Timer {
    struct State { bool active=false; std::uint64_t due=0; std::function<void()> fn; };
    std::shared_ptr<State> state = std::make_shared<State>();
    Timer()=default;
    Timer(const Timer &)=delete;
    Timer &operator=(const Timer &)=delete;
    ~Timer() { Stop(); }
    void Start(Surface *, unsigned ms, std::function<void()> fn);
    void Stop() { state->active=false; state->fn={}; }
};

struct Surface {
    std::unique_ptr<View> content;
    Fonts fonts;
    Palette pal=MakePalette(DarkTheme());
    bool layoutDirty=true, showFocusRing=false, tearingDown=false;
    bool layerCleanupPending=false;
    int dispatchDepth=0;
    struct Dispatch {
        Surface *s;
        explicit Dispatch(Surface *host):s(host){ ++s->dispatchDepth; }
        ~Dispatch(){ if(!--s->dispatchDepth) s->retired.clear(); }
        Dispatch(const Dispatch &)=delete;
    };
    detail::LanguageRef language_,notifiedLanguage_,systemLanguage;
    const detail::LanguageRef &LanguageContext() const {return language_?language_:systemLanguage;}
    virtual void OnLanguageChanged() {}
    virtual void SyncLanguage() {}
    void LanguageChanged();
    void SetLanguage(Language language) {
        language_=std::make_shared<Language>(std::move(language));
        LanguageChanged();
    }
    void InheritLanguage(){ language_.reset(); LanguageChanged(); }
    std::vector<std::unique_ptr<Widget>> retired;
    Widget *focused=nullptr, *capture=nullptr, *hovered=nullptr;
    Widget *panning=nullptr;
    float pointerX=0, pointerY=0, downX=0, downY=0, lastX=0,lastY=0;
    float clientW=0,clientH=0,slop=8;
    bool isPanning=false, dirty=true, hoverActive=false;
    std::function<void(const std::wstring &)> copyText;
    std::vector<std::weak_ptr<Timer::State>> timers;
    DispatchQueue dispatch;
    bool resumed=true;
    Surface() { EnsureContent(); }
    virtual ~Surface() { dispatch.Close();tearingDown=true; content.reset(); }
    float PopupTopInset() const { return 0; }
    enum class Hand { Finger, Mouse, Pen };
    Hand capturing=Hand::Finger;
    bool UsingTouch() const { return capturing==Hand::Finger; }
    RectF DrawnBox(const Widget *w) const {
        const auto at=OriginOf(w);
        const auto box=w->VisualBounds();
        return Rect(at.x+box.left,at.y+box.top,Width(box),Height(box));
    }
    bool Ready() const { return true; }
    bool Active() const { return resumed; }
    bool Visible() const { return resumed; }
    bool CaretVisible() const { return true; }
    void Invalidate() { dirty=true; }
    void TipChanged() {}
    View *EnsureContent() { if (!content) { content=std::make_unique<View>(); content->host=this; } return content.get(); }
    void ReloadTheme() { pal=MakePalette(DarkTheme()); Invalidate(); }
    bool Animating() const { return content && content->Animating(); }
    virtual bool AnimationWanted() const { return false; }
    virtual void OnTick(float) {}
    PointF OriginOf(const Widget *) const;
    Widget *FindUid(Widget *, int) const;
    Widget *HitTest(float,float);
    Widget *HitTestIn(Widget *,float,float,bool for_hover = false,const Widget *skip=nullptr);
    Layer *LeavingLayer();
    Layer *TopLayer();
    Layer *TopLayerIn(Widget *);
    void CollectLayers(Widget *,std::vector<Layer *> &);
    void DismissOthers(Widget *,float,float);
    enum class DismissReason { General, WindowDeactivated };
    bool HoverTo(Widget *);
    std::function<void(Widget *,Widget *)> onHoverMoved;
    void DragRemoving(Widget *w) { if(panning && w->Holds(panning)){panning=nullptr;isPanning=false;} }
    void SyncInputFocus() { Invalidate(); }
    bool scrollPending=false;
    void AdvanceFrame(float);
    void ArrangeRoot(RectF);
    void Tick(float dt) { if(content) content->Tick(dt); }
    Layer *LeavingIn(Widget *);
    void DropGoneLayers();
    void DropGoneIn(Widget *);
    void DismissIn(Widget *,DismissReason=DismissReason::General);
    void CollectTab(Widget *, std::vector<Widget *> &);
    bool SetHover(Widget *, Widget *);
    bool SendMove(Widget *, float, float, Widget *);
    void RefreshHover() {
        Widget *over=hoverActive && !capture && !isPanning ? HitTest(pointerX,pointerY) : nullptr;
        HoverTo(over);
    }
    void Hover(bool active,float x,float y) {
        ++dispatchDepth;
        hoverActive=active && !capture && !isPanning;
        if(hoverActive){pointerX=x;pointerY=y;}
        RefreshHover();
        if(hoverActive && content)SendMove(content.get(),x,y,hovered);
        --dispatchDepth;retired.clear();Invalidate();
    }
    void SetFocusTo(Widget *);
    bool Wheel(float x,float y,float notches) {
        if(!std::isfinite(notches) || notches==0 || capture || isPanning)return false;
        ++dispatchDepth;
        pointerX=x;pointerY=y;
        bool handled=false;
        // Start at the visual hit (including popup layers), then bubble to the
        // nearest ancestor which accepts the wheel, just as the Windows host does.
        for(Widget *w=HitTest(x,y);w;w=w->parent) {
            const auto at=LocalPoint(w,x,y);
            if(w->OnWheel(at.x,at.y,notches)){handled=true;break;}
        }
        --dispatchDepth;retired.clear();RefreshHover();Invalidate();return handled;
    }
    void CancelCapture() {
        Widget *old=capture; capture=nullptr;
        if (old) { old->pressed=false; old->OnPressCanceled(); old->OnRelease(MouseButton::Left); }
    }
    void ArrangeTree() {
        ArrangeRoot(Rect(0,0,clientW,clientH));
        layoutDirty=false;
    }
    PointF LocalPoint(const Widget *w,float x,float y) const {
        const auto o=OriginOf(w);
        const auto r=w->VisualBounds();
        return Point(x-o.x-(r.left-w->rect.left),y-o.y-(r.top-w->rect.top));
    }
    void Touch(int action,float x,float y,float vx=0,float vy=0) {
        ++dispatchDepth;
        pointerX=x; pointerY=y;
        if (action==0) {
            CancelCapture();
            showFocusRing=false;hoverActive=false;RefreshHover();
            downX=lastX=x; downY=lastY=y; isPanning=false; panning=nullptr;
            capture=HitTest(x,y);
            if (capture) {
                for (Widget *at=capture;at;at=at->parent) if (at->Pans()) { panning=at; break; }
                if (capture->Focusable()) SetFocusTo(capture);
                else {
                    auto *top=TopLayer();
                    if(!top||!top->Holds(capture)||(top->blurOnBlankPress&&top->Holds(focused)))
                        SetFocusTo(nullptr);
                }
                capture->pressed=true;
                const auto p=LocalPoint(capture,x,y); capture->OnPress(p.x,p.y,MouseButton::Left);
            }
        } else if (action==1) {
            if (!isPanning && panning && (!capture || !capture->Dragging()) &&
                std::hypot(x-downX,y-downY)>slop) { CancelCapture(); isPanning=panning!=nullptr; }
            if (isPanning) panning->PanMove(x-lastX,y-lastY);
            else if (capture) {
                const auto p=LocalPoint(capture,x,y);
                capture->pressed=capture->Covers(p.x,p.y);
                capture->OnDrag(p.x,p.y);
            }
            lastX=x; lastY=y;
        } else {
            if (isPanning && panning) panning->PanRelease(action==3?0:vx,action==3?0:vy);
            Widget *old=capture; capture=nullptr;
            if (old) {
                const auto p=LocalPoint(old,x,y);
                const bool click=action==2 && old->enabled && old->Covers(p.x,p.y);
                old->pressed=false;
                if(!click) old->OnPressCanceled();
                old->OnRelease(MouseButton::Left);
                if (click) old->OnClick(MouseButton::Left);
            }
            panning=nullptr; isPanning=false;
        }
        --dispatchDepth;
        retired.clear(); Invalidate();
    }
    int Frame(float dt) {
        ++dispatchDepth;
        dispatch.Drain();
        const auto now=TickMilliseconds();
        // A timer may replace itself while firing, and callbacks may add timers.
        const auto pending=timers;
        for (const auto &weak:pending) if (auto s=weak.lock()) {
            if (s->active && s->due<=now) { auto fn=s->fn; s->active=false; if (fn) fn(); }
        }
        AdvanceFrame(dt);
        // Layout glides and layer transitions can change the hit under a still pen.
        RefreshHover();
        --dispatchDepth; retired.clear();
        int delay=Animating()||AnimationWanted()||layoutDirty||layerCleanupPending?16:-1;
        timers.erase(std::remove_if(timers.begin(),timers.end(),[](auto &t){return t.expired();}),timers.end());
        for (const auto &weak:timers) if (auto s=weak.lock()) if (s->active) {
            const int left=static_cast<int>((std::min)(std::uint64_t(60000),s->due>now?s->due-now:1));
            delay=delay<0?left:(std::min)(delay,left);
        }
        return delay;
    }
};

inline void Timer::Start(Surface *s,unsigned ms,std::function<void()> fn) {
    Stop();
    if (!s) return;
    state->due=TickMilliseconds()+ms; state->fn=std::move(fn); state->active=true;
    bool found=false;
    for (auto &weak:s->timers) if (weak.lock()==state) {found=true;break;}
    if (!found) s->timers.emplace_back(state);
    s->Invalidate();
}

inline bool Widget::ContinuousAnimation(float,float) const { return true; }
#include "../child_geometry.inc"
#include "../tree_host.inc"
#include "../accessibility_tree.inc"

inline void StartAnimation(Surface *s) { if (s) s->Invalidate(); }

inline void PaintTree(const Painter &p,Widget *w,float ox,float oy,const Widget *skip=nullptr,bool paintHiddenRoot=false,float rootOpacity=1) {
    if ((!w->visible && !paintHiddenRoot)||w==skip) return;
    const auto r=w->VisualBounds();
    const int saved=p.Save();
    p.Origin(ox+r.left-w->rect.left,oy+r.top-w->rect.top);
    const float opacity=rootOpacity*w->PaintOpacity()*(w->AsLayer()?w->AsLayer()->Arrival():1);
    if (opacity<1) p.PushOpacity(opacity);
    w->Paint(p);
    if (w->Clips()) p.PushClip(w->ClipBox(),w->ClipCorners());
    const float cx = ox + r.left, cy = oy + r.top;
    Widget *front = w->FrontChild();
    for (const auto &child : w->children) {
        if (child.get() == front || child.get() == skip) continue;
        const RectF bounds = ChildRevealBox(*w, *child);
        if (Width(bounds) <= 0 || Height(bounds) <= 0) {
            if (w->layout && w->layout->IsEnteringChild(*child)) continue;
        }
        std::vector<RectF> regions;
        bool covered = !SameRect(bounds, ChildPaintBox(*child));
        if (covered) regions.push_back(bounds);
        if (child->visible) VisitOccludingSiblings(*w, *child, [&](const RectF &sibling) {
            if (sibling.right <= bounds.left || sibling.left >= bounds.right ||
                sibling.bottom <= bounds.top || sibling.top >= bounds.bottom) return;
            if (!covered) { regions.push_back(bounds); covered = true; }
            SubtractChildRect(regions, sibling);
        });
        if (!covered) { PaintTree(p, child.get(), cx, cy, skip); continue; }
        if (regions.empty()) continue;

        // The mask clips the whole child subtree, while the parent's background stays visible
        // underneath the sibling that owns the intersection.
        for (auto &region:regions) {
            p.Origin(cx,cy);
            p.PushClip(region);
            PaintTree(p,child.get(),cx,cy,skip);
            p.PopClip();
        }
    }
    if(front) PaintTree(p,front,cx,cy,skip);
    if (w->Clips()) p.PopClip();
    if (opacity<1) p.PopClip();
    p.Restore(saved);
}
} // namespace micula
