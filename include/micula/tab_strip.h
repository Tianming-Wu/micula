#pragma once

#include "window.h"
#include <limits>

namespace micula {

enum class TabMotion { None, Slide, Stretch, Rise };

struct TabItem {
    detail::ControlText title;
    Icon icon;
    bool closable = false;
};

// A selector only. The application owns the pages and decides whether to honour requests.
struct TabStrip : Widget {
    // Selection and hit targets change immediately. Scrolling remains
    // available independently of the selection and hover effects.
    TabMotion Motion() const { return motionMode_; }
    void SetMotion(TabMotion mode) {
        if (motionMode_ == mode) return;
        motionMode_ = mode;
        ResetMotion();
        Invalidate();
    }
    float transitionSeconds = motion::kNormal;
    float tabWidth = 180, minTabWidth = 92, tabHeight = 32;
    bool shrinkToFit = false;
    bool flushLeft = false;
    TextAlign titleAlign = TextAlign::Left;
    std::function<void(int)> onSelectionChanged;
    std::function<void()> onAddRequested;
    std::function<void(int)> onCloseRequested;
    // Providing a handler enables reordering. Mirror the move in the application's page list.
    std::function<void(int from, int to)> onReordered;
    int fixedPrefix = 0, fixedSuffix = 0;
    float fixedTabWidth = 0; // zero follows tabWidth, or 44 DIP in icon-only mode
    bool fixedIconOnly = false, keepFixedVisible = false;
    std::function<void(int, POINT)> onDetachRequested; // screen pixels

    int Count() const { return static_cast<int>(items_.size()); }
    int Selected() const { return selected_; }
    const TabItem &At(int index) const { return items_.at(index); }
    const std::wstring &TitleAt(int i) const { return At(i).title.Get(LanguageContext()); }
    int AddTab(micula::Text title, Icon icon = {}, bool closable = false) {
        ResetMotion();
        ++revision_;
        const int at = MiddleEnd();
        items_.insert(items_.begin()+at,TabItem{std::move(title),icon,closable});
        if (selected_ >= at) ++selected_;
        if (selected_ < 0) selected_ = 0;
        Reveal(placed);
        Invalidate();
        return at;
    }
    void SetTab(int index, TabItem item) {
        items_.at(index) = std::move(item);
        ResetMotion();
        ++revision_;
        Invalidate();
    }
    bool Select(int index) {
        if (index < 0 || index >= Count()) return false;
        const bool changed = index != selected_;
        if (changed) StartMotion(index);
        selected_ = index;
        Reveal(placed);
        Invalidate();
        if (changed && onSelectionChanged) onSelectionChanged(index);
        return changed;
    }
    void RemoveTab(int index) {
        if (index < 0 || index >= Count()) return;
        const bool notify = index <= selected_;
        if (index < Prefix()) --fixedPrefix;
        else if (index >= MiddleEnd()) --fixedSuffix;
        ResetMotion();
        ++revision_;
        items_.erase(items_.begin() + index);
        if (index < selected_ || selected_ == Count()) --selected_;
        down_ = {};
        Jump(Geometry().offset);
        Reveal(placed);
        Invalidate();
        if (notify && onSelectionChanged) onSelectionChanged(selected_);
    }
    micula::Want Measure(const Room &) const override {
        return { Axis::Fill(), Axis::Fixed((std::max)(26.f, tabHeight)) };
    }
    bool Focusable() const override { return Count() || onAddRequested; }
    void OnFocus() override { if (ShowFocusRing()) Reveal(placed); }
    bool TracksPointer() const override { return hover; }
    bool AcceptsMouseButton(MouseButton b) const override {
        return b == MouseButton::Left || b == MouseButton::Middle;
    }
    bool Covers(float x, float y) const override {
        if (x < coveredUntil_) return false;
        return (Reordering() && Inside(rect,x,y)) || Hit(x,y).part != Blank;
    }
    void OnPress(float x, float y, MouseButton button) override;
    std::optional<LocalDrop> QueryDrop(const LocalDrag &, const DragPosition &) override;
    void OnPressCanceled() override { down_ = {}; }
    void OnDoubleClick() override { OnClick(MouseButton::Left); }
    void OnClick(MouseButton b) override {
        const auto pt = Cursor();
        const auto hit = Hit(pt.x, pt.y);
        const auto down = down_;
        down_ = {};
        if (hit.part != down.part || hit.index != down.index) return;
        if (b == MouseButton::Middle || hit.part == Close) RequestClose(hit.index);
        else if (hit.part == Tab) Select(hit.index);
        else if (hit.part == Plus && onAddRequested) onAddRequested();
        else if (hit.part == Prev || hit.part == Next) Scroll(hit.part == Prev ? -1.f : 1.f);
    }
    bool OnWheel(float, float, float delta) override {
        if (!Geometry().overflow || !delta) return false;
        Scroll(-delta);
        return true;
    }
    bool OnHorizontalWheel(float x, float y, float delta) override { return OnWheel(x,y,-delta); }
    bool Pans() const override { return Geometry().overflow; }
    void PanMove(float dx, float) override {
        Jump(scroll_.value - dx);
        Invalidate();
    }
    void PanRelease(float vx, float) override {
        if (!Animations() || std::fabs(vx) < fling::kSlowest) return;
        const float speed = (std::min)(std::fabs(vx), fling::kFastest);
        flingFrom_ = scroll_.value;
        flingBy_ = -std::copysign(fling::Distance(speed),vx);
        flingTime_ = 0;
        flingDuration_ = fling::Duration(speed);
        Invalidate();
    }
    bool Animating() const override {
        if (scroll_.Moving() || flingDuration_ > 0 || Widget::Animating()) return true;
        const auto g = Geometry();
        if (MotionEnabled() && (travel_.Moving() || hoverFade_.Moving() ||
                HoverIndex() != hotIndex_)) return true;
        bool moving = false;
        VisibleSlots(g, [&](int i) {
            if (moving || !At(i).icon.AnimationWanted()) return;
            if (!surface()) { moving = true; return; }
            auto clip = VisibleCell(g,i);
            clip.left = (std::max)(clip.left,coveredUntil_);
            if (Width(clip) <= 0) return;
            Painter measure{};
            measure.font = &surface()->fonts;
            auto cell = Cell(g,i);
            const auto slot = LayoutIcon(measure,g,i,cell);
            if (Width(slot) > 0)
                moving = At(i).icon.AnimatingIn(*this,[&]{ return slot; },&clip);
        });
        return moving;
    }
    void Tick(float dt) override;
    bool OnKey(KeyCode key) override {
        if (key == Key::Insert && onAddRequested) { onAddRequested(); return true; }
        if (!Count()) return false;
        switch (key) {
        case Key::Left: Select((selected_ + Count() - 1) % Count()); break;
        case Key::Right: Select((selected_ + 1) % Count()); break;
        case Key::Home: Select(0); break;
        case Key::End: Select(Count() - 1); break;
        case Key::Delete: RequestClose(selected_); break;
        default: return false;
        }
        return true;
    }
    AccessibleRole DescribeRole() const override { return AccessibleRole::Tab; }
    int AccessibleItems() const override { return Count(); }
    std::vector<int> AccessibleSelection() const override {
        return SelectedIndex(selected_, AccessibleItems());
    }
    bool AccessibleSelect(int i) override {
        if (!enabled || i < 0 || i >= Count()) return false;
        Select(i);
        return true;
    }
    bool AccessibleItem(int i, Item &out) const override {
        if (i < 0 || i >= Count()) return false;
        const auto g = Geometry();
        const auto box = VisibleCell(g,i);
        out = {TitleAt(i).c_str(), detail::LegacyControlType(AccessibleRole::TabItem), i, i == selected_,box,Width(box)>0};
        return true;
    }
    Tip TipAt(float x, float y) const override {
        const auto h = Hit(x,y);
        if (h.part == Tab) return {TitleAt(h.index), VisibleCell(Geometry(),h.index), false};
        return {};
    }
    void Paint(const Painter &p) override;
    void OnGeometryChanged() override {
        if (previousWidth_ == Width(rect)) return;
        previousWidth_ = Width(rect);
        Reveal();
    }
    // stripLeft is the strip's origin in the panel parent's coordinates.
    void PaintPagePanel(const Painter &p, RectF page, float stripLeft,
                        unsigned edges = edge::kAll) const;

private:
    friend struct NavigationView;
    float coveredUntil_ = -(std::numeric_limits<float>::max)(); // a peeking pane covers a page-level strip
    float detachedUntil_ = 0.f; // caption tabs stay interactive above a covering pane
    float PaintJoinedPanel(const Painter &p, RectF page, float stripLeft, unsigned edges) const;
    std::vector<TabItem> items_;
    int selected_ = -1;
    unsigned revision_ = 0;
    motion::Track scroll_;
    float flingFrom_ = 0, flingBy_ = 0, flingTime_ = 0, flingDuration_ = 0;
    enum Part { Blank, Tab, Close, Plus, Prev, Next };
    struct Target { Part part = Blank; int index = -1; };
    Target down_;
    int Prefix() const { return std::clamp(fixedPrefix,0,Count()); }
    int MiddleEnd() const { return Count()-std::clamp(fixedSuffix,0,Count()-Prefix()); }
    struct Metrics {
        float start, width, end, offset, limit, pinnedWidth, viewportLeft, viewportRight;
        int begin, endIndex;
        bool overflow, sticky;
        bool Fixed(int i) const { return i < begin || i >= endIndex; }
        float MiddleLeft() const { return (sticky ? viewportLeft : start+begin*pinnedWidth)-offset; }
        float DragLeft() const { return (std::max)(viewportLeft,MiddleLeft()); }
        float DragRight() const {
            return (std::min)(viewportRight,MiddleLeft() + (endIndex-begin)*width);
        }
    };
    // Scroll the cells behind a clipped viewport. Arrow and add buttons stay stationary.
    Metrics Geometry() const {
        const float inset = flushLeft ? 0.f : 8.f;
        const float room = (std::max)(0.f, Width(rect) - inset - 8 - (onAddRequested ? 30 : 0));
        const float preferred = (std::max)(64.f, tabWidth);
        const float minimum = shrinkToFit ? std::clamp(minTabWidth,64.f,preferred) : preferred;
        const int begin = Prefix(), end = MiddleEnd(), middle = end-begin, fixed = Count()-middle;
        const float pin = fixedTabWidth > 0 ? (std::max)(36.f,fixedTabWidth)
                                           : (fixedIconOnly ? 44.f : preferred);
        const bool overflow = Count() > 1 && fixed*pin + middle*minimum > room;
        const float available = (std::max)(0.f, room - (overflow ? 56 : 0));
        // Keep a usable middle viewport. If even one middle cell cannot fit, scroll all groups.
        const bool sticky = keepFixedVisible && fixed && fixed*pin + (middle ? 64.f : 0.f) <= available;
        const float pins = (std::min)(pin,available);
        const float free = available - fixed*pins;
        const float width = (std::min)(sticky ? free : available,
            std::clamp(free / (std::max)(1,middle),minimum,preferred));
        const float start = rect.left + inset + (overflow && !sticky ? 28 : 0);
        const float total = fixed*pins + middle*width;
        const float limit = overflow ? (std::max)(0.f,total-available) : 0;
        const float offset = std::clamp(scroll_.value,0.f,limit);
        const float arrow = overflow && sticky ? 28.f : 0.f;
        const float right = start + (overflow ? available+2*arrow : total);
        return {start,width,right,offset,limit,pins,start+(sticky ? begin*pins+arrow : 0),
                right-(sticky ? (Count()-end)*pins+arrow : 0),begin,end,overflow,sticky};
    }
    TabMotion motionMode_ = TabMotion::None;
    motion::Track travel_{1}, hoverFade_{1};
    int hotIndex_ = -1, fadingIndex_ = -1;
    struct RisingTab { int index; float height; };
    std::vector<RisingTab> rising_;
    float leftDelta_ = 0, rightDelta_ = 0;
    bool MotionEnabled() const {
        return motionMode_ != TabMotion::None && Animations() && transitionSeconds > 0 &&
               std::isfinite(transitionSeconds);
    }
    int HoverIndex() const {
        if (!hover || !enabled || Reordering()) return -1;
        const auto pt = Cursor();
        const int i = Hit(pt.x,pt.y).index;
        return i == selected_ ? -1 : i;
    }
    void ResetMotion() {
        revealMotion_ = false;
        rising_.clear();
        travel_.Set(1);
        hoverFade_.Set(1);
        hotIndex_ = fadingIndex_ = -1;
    }
    // The joined page and the tab must use the same contour on every frame.
    // Keep offsets relative to the destination so scrolling carries them along.
    RectF Contour(const Metrics &g, int slot) const {
        auto r = Cell(g,slot);
        if (!MotionEnabled() || !travel_.Moving() || !rising_.empty() || Reordering()) return r;
        const float t = travel_.value;
        const float tail = motion::InOut(t);
        const float lead = motionMode_ == TabMotion::Stretch ? motion::Decel(t)-tail : 0.f;
        const float limit = (std::max)(0.f,Width(r)*0.75f);
        r.left += leftDelta_ * (1-tail) - std::clamp(leftDelta_*lead,0.f,limit);
        r.right += rightDelta_ * (1-tail) + std::clamp(-rightDelta_*lead,0.f,limit);
        return r;
    }
    float RiseHeight(RisingTab tab) const {
        const float remaining = 1-travel_.value;
        const float target = tab.index == selected_ ? 1.f : 0.f;
        return target + (tab.height-target)*remaining*remaining;
    }
    bool Rising() const {
        return MotionEnabled() && travel_.Moving()
            && !rising_.empty() && !Reordering();
    }
    // Keep departing tabs in index order so the panel can close the gaps
    // between contours in one pass, even after several rapid selections.
    template<class Visit> void Contours(const Metrics &g, int slot, Visit visit) const {
        if (slot < 0) return;
        if (!Rising()) return visit(slot,Contour(g,slot));
        for (auto tab : rising_) {
            const float h = RiseHeight(tab);
            auto r = Cell(g,tab.index);
            r.top = r.bottom-Height(r)*h;
            if (Height(r) < 0.5f) continue;
            if (Width(r) > 12) visit(tab.index,r);
        }
    }
    void StartMotion(int next) {
        if (!MotionEnabled() || !placed || !visible || selected_ < 0 || Reordering()) {
            travel_.Set(1);
            return;
        }
        const auto g = Geometry();
        // A partially visible selection moves with its cell during Reveal.
        // Never sweep a contour across a scroll arrow or a pinned boundary.
        const auto from = Contour(g,selected_), to = Cell(g,next);
        const bool crossBoundary = g.overflow && ((g.sticky && (g.Fixed(next) || g.Fixed(selected_))) ||
             to.right <= g.viewportLeft || to.left >= g.viewportRight ||
             from.right <= g.viewportLeft || from.left >= g.viewportRight);
        if (motionMode_ == TabMotion::Rise || crossBoundary || Rising()) {
            if (Rising()) {
                for (auto &tab : rising_) tab.height = RiseHeight(tab);
                rising_.erase(std::remove_if(rising_.begin(),rising_.end(),
                    [](RisingTab tab){ return tab.height < 0.001f; }),rising_.end());
            } else rising_ = {{selected_,1.f}};
            auto at = std::lower_bound(rising_.begin(),rising_.end(),next,
                [](RisingTab tab,int i){ return tab.index < i; });
            if (at == rising_.end() || at->index != next) rising_.insert(at,{next,0.f});
            travel_.Set(0);
            travel_.To(1);
            return;
        }
        rising_.clear();
        leftDelta_ = from.left-to.left;
        rightDelta_ = from.right-to.right;
        travel_.Set(0);
        travel_.To(1);
    }
    bool revealMotion_ = false;
    void Jump(float at) {
        revealMotion_ = false;
        flingDuration_ = 0;
        scroll_.Set(std::clamp(at,0.f,Geometry().limit));
    }
    void Seek(float at, bool animate) {
        revealMotion_ = false;
        flingDuration_ = 0;
        if (animate && Animations()) scroll_.To(std::clamp(at,0.f,Geometry().limit));
        else Jump(at);
    }
    void Reveal(bool animate = false) {
        const auto g = Geometry();
        if (!g.overflow || selected_ < 0) return Jump(0);
        if (g.sticky && g.Fixed(selected_)) return Jump(g.offset);
        const auto r = Cell(g,selected_);
        const float target = g.offset + (std::min)(0.f,r.left-g.viewportLeft)
                                     + (std::max)(0.f,r.right-g.viewportRight);
        // Use the same clock for the selection and its automatic scroll.
        // A new wheel or pan gesture takes over immediately.
        const bool sync = animate && MotionEnabled() && travel_.Moving();
        if (sync) scroll_.Set(g.offset);
        Seek(target,animate);
        revealMotion_ = sync;
    }
    float previousWidth_ = -1;
    void Scroll(float step) {
        const auto g = Geometry();
        Seek((scroll_.Moving() ? scroll_.to : g.offset) + step*g.width,true);
        Invalidate();
    }
    void RequestClose(int i) {
        if (i >= 0 && i < Count() && At(i).closable && onCloseRequested) onCloseRequested(i);
    }
    // Return the icon slot and leave the remaining title box in r.
    RectF LayoutIcon(const Painter &p, const Metrics &g, int i, RectF &r) const {
        const auto &item = At(i);
        if (g.Fixed(i) && fixedIconOnly && item.icon)
            return item.icon.Centered(r,*p.font,p.font->icon);
        r.left += 10;
        r.right -= ShowClose(g,i) ? 30.f : 10.f;
        const float width = item.icon ? item.icon.Width(*p.font,p.font->icon) : 0.f;
        const float advance = (std::max)(16.f,width) + 8.f;
        const bool show = width > 0 && Width(r) >= advance + 20.f;
        p.AlignTitle(r,titleAlign,item.title.Get(LanguageContext()),p.font->body,show ? advance : 0.f);
        if (!show) return {};
        const RectF slot{r.left,r.top,r.left+width,r.bottom};
        r.left += advance;
        return slot;
    }
    float CellTop() const { return rect.top + 1; }
    RectF Cell(const Metrics &g, int i) const {
        // Compute both sides from the same origin, even for fractional shrink-to-fit widths.
        float x = g.MiddleLeft(), width = g.width;
        int slot = i-g.begin;
        if (g.Fixed(i)) {
            width = g.pinnedWidth;
            const float offset = g.sticky ? 0.f : g.offset;
            if (i < g.begin) {
                x = g.start-offset;
                slot = i;
            } else {
                x = g.start+g.begin*width+(g.endIndex-g.begin)*g.width-offset;
                if (g.sticky) x = g.end-(Count()-g.endIndex)*width;
                slot = i-g.endIndex;
            }
        }
        return {x+slot*width,CellTop(),x+(slot+1)*width,rect.bottom};
    }
    RectF VisibleCell(const Metrics &g, int i) const {
        auto r = Cell(g,i);
        if (g.sticky && g.Fixed(i)) return r;
        r.left = std::clamp(r.left,g.viewportLeft,g.viewportRight);
        r.right = std::clamp(r.right,g.viewportLeft,g.viewportRight);
        return r;
    }
    template<class F> void VisibleSlots(const Metrics &g, F visit) const {
        auto range = [&](int first, int last, float width) {
            if (first == last || width <= 0) return;
            const float x = Cell(g,first).left;
            const int lo = (std::max)(0,int(std::floor((g.start-x)/width)));
            const int hi = (std::min)(last-first,int(std::ceil((g.end-x)/width)));
            for (int k=lo;k<hi;++k) if (Width(VisibleCell(g,first+k)) > 0) visit(first+k);
        };
        range(0,g.begin,g.pinnedWidth);
        range(g.begin,g.endIndex,g.width);
        range(g.endIndex,Count(),g.pinnedWidth);
    }
    bool ShowClose(const Metrics &g, int i) const {
        return At(i).closable && (!g.Fixed(i) || (!fixedIconOnly && g.pinnedWidth >= 64));
    }
    RectF ButtonBox(const Metrics &g, Part part, int i = -1) const {
        float x = part == Prev ? g.viewportLeft - 28 : g.viewportRight + 4;
        if (part == Plus)
            x = (std::min)(g.end + 4 + (g.overflow && !g.sticky ? 28.f : 0.f),rect.right - 24);
        if (part == Close) x = Cell(g,i).right - 29;
        const float y = (CellTop() + rect.bottom - 24) / 2;
        return {x, y, x+24, y+24};
    }
    Target Hit(float x, float y) const {
        if (!Inside(rect,x,y)) return {};
        const auto g = Geometry();
        if (onAddRequested && Inside(ButtonBox(g,Plus),x,y)) return {Plus};
        if (g.overflow) {
            if (Inside(ButtonBox(g,Prev),x,y)) return {Prev};
            if (Inside(ButtonBox(g,Next),x,y)) return {Next};
        }
        if (x < g.start || x >= g.end) return {};
        Target result;
        VisibleSlots(g,[&](int i) {
            if (Inside(VisibleCell(g,i),x,y))
                result = {ShowClose(g,i) && Inside(ButtonBox(g,Close,i),x,y) ? Close : Tab,i};
        });
        return result;
    }
    static void SelectedShape(const Painter &p, RectF r, bool flush,
                              const RectF *steps = nullptr, size_t count = 0);
    struct Reorder { int from; float grab; };
    bool Detaching(const DragPosition &pos) const {
        if (!onDetachRequested) return false;
        const auto box = surface()->DrawnBox(this);
        return pos.pointer.y < box.top-16 || pos.pointer.y > box.bottom+16 ||
               pos.pointer.x < box.left-16 || pos.pointer.x > box.right+16;
    }
    const Reorder *Reordering() const;
    int Destination(const Metrics &g, const Reorder &drag) const;
    void MoveTab(int from, int to);
};

inline void TabStrip::PaintPagePanel(const Painter &p, RectF page, float stripLeft,
                                    unsigned edges) const {
    PaintJoinedPanel(p,page,stripLeft,edges);
}

inline float TabStrip::PaintJoinedPanel(const Painter &p, RectF page, float stripLeft,
                                        unsigned edges) const {
    if (Width(page) <= 0 || Height(page) <= 0) return 0.f;
    const auto g = Geometry();
    const auto *drag = Reordering();
    int slot = selected_;
    if (drag) {
        const int to = Destination(g,*drag);
        if (slot == drag->from) slot = -1;
        else if (drag->from < slot && slot <= to) --slot;
        else if (to <= slot && slot < drag->from) ++slot;
    }
    const float dx = stripLeft - rect.left;
    constexpr float radius = metric::kRadiusCard;
    auto joins = [&](auto visit) {
        Contours(g,slot,[&](int i,RectF cell) {
            const bool middle = g.sticky && !g.Fixed(i);
            const float first = g.overflow ? dx+(middle ? g.viewportLeft : g.start) : stripLeft;
            const float last = g.overflow ? dx+(middle ? g.viewportRight : g.end) : page.right;
            if (cell.right+dx <= first || cell.left+dx >= last) return;
            const float start = (std::max)(first,cell.left+dx-6);
            const float end = (std::min)(last,cell.right+dx+6);
            if (end > start) visit(i,cell,start,end);
        });
    };
    float corner = radius;
    joins([&](int i,RectF cell,float start,float end) {
        if ((MotionEnabled() && travel_.Moving()) || detachedUntil_ > 0 || coveredUntil_ > rect.left)
            corner = (std::min)(corner,std::clamp((std::max)(start-page.left,page.left-end),0.f,radius));
        else if (flushLeft && i == 0 && std::fabs(cell.left+dx-page.left) < 0.01f)
            corner = 0.f;
    });
    const Corners corners(corner, edges & edge::kRight ? radius : 0.f,
                          edges == edge::kAll ? radius : 0.f, edges & edge::kBottom ? radius : 0.f);
    auto panel = [&](float left, float right, unsigned mask) {
        if (right <= left) return;
        p.PushClip({left,page.top,right,page.bottom});
        p.Panel(page,corners,p.pal->layerBg,p.pal->cardStroke,mask);
        p.PopClip();
    };
    float cursor = page.left;
    joins([&](int,RectF,float start,float end) {
        if (end <= cursor || start >= page.right) return;
        panel(cursor,start,edges);
        cursor = (std::max)(cursor,start);
        const float stop = (std::min)(page.right,end);
        panel(cursor,stop,edges & ~edge::kTop);
        cursor = stop;
    });
    panel(cursor,page.right,edges);
    return corner;
}

inline void TabStrip::OnPress(float x, float y, MouseButton button) {
    Jump(Geometry().offset);
    down_ = Hit(x,y);
    const auto g = Geometry();
    if (down_.part != Tab || g.Fixed(down_.index) || button == MouseButton::Middle ||
        (!onDetachRequested && (!onReordered || g.endIndex-g.begin < 2))) return;
    LocalDrag drag;
    drag.axis = DragAxis::Horizontal;
    drag.touch = TouchDrag::Hold;
    const int index = down_.index;
    drag.data = Reorder{index,x - Cell(g,index).left};
    drag.valid = [this, version = revision_, prefix = fixedPrefix, suffix = fixedSuffix] {
        return (onReordered || onDetachRequested) && revision_ == version &&
               fixedPrefix == prefix && fixedSuffix == suffix;
    };
    if (onDetachRequested) {
        // A little vertical tolerance keeps an imprecise reorder from tearing off a page.
        drag.onUnhandledDrop = [this,index](const DragPosition &pos) {
            if (!Detaching(pos)) return;
            const auto *s = surface();
            POINT pt{std::lround(pos.pointer.x*s->scale()),std::lround(pos.pointer.y*s->scale())};
            if (ClientToScreen(s->hwnd,&pt)) onDetachRequested(index,pt);
        };
        const auto preview = [this,width=g.width](const DragPosition &pos) {
            return Detaching(pos) ? Rect(pos.pointer.x-width/2,pos.pointer.y-16,width,32) : RectF{};
        };
        drag.desktopOverlay = true;
        drag.desktopFeedbackBounds = preview;
        drag.feedback = [title=TitleAt(index),preview](const Painter &p,const DragPosition &pos) {
            auto box = preview(pos);
            if (Width(box) <= 0) return;
            p.FillRound(box,6,p.pal->flyoutBg);
            p.StrokeRound(box,6,p.pal->accent);
            box.left += 10;
            box.right -= 10;
            p.Text(title,box,p.font->body,p.pal->textPrimary);
        };
    }
    ArmDrag(std::move(drag));
}

inline const TabStrip::Reorder *TabStrip::Reordering() const {
    const auto *s = surface();
    const auto *drag = s ? s->DragSource() : nullptr;
    if (!drag || drag->visual != this || s->DragState()->phase != DragPhase::Dragging) return nullptr;
    const auto *move = std::any_cast<Reorder>(&drag->data);
    return move && drag->valid() ? move : nullptr;
}

inline int TabStrip::Destination(const Metrics &g, const Reorder &drag) const {
    if (!onReordered || g.width <= 0) return drag.from;
    const float x = Cursor().x - drag.grab - g.MiddleLeft();
    return std::clamp(g.begin+int(std::round(x/g.width)),g.begin,g.endIndex-1);
}

inline std::optional<LocalDrop> TabStrip::QueryDrop(const LocalDrag &source, const DragPosition &) {
    const auto *drag = Reordering();
    if (!drag || source.visual != this) return {};
    const auto g = Geometry();
    const auto at = Cursor();
    if (!onReordered || at.x < g.DragLeft() || at.x >= g.DragRight()) return {};
    const int to = Destination(g,*drag);
    const auto slot = Cell(g,to);
    const auto origin = surface()->OriginOf(this);
    const auto bounds = Rect(origin.x+slot.left,origin.y+slot.top,g.width,Height(slot));
    return LocalDrop{static_cast<std::uint64_t>(to),bounds,{bounds.left,bounds.top},
        [this,from=drag->from,to](const auto &,const auto &) { MoveTab(from,to); }};
}

inline void TabStrip::MoveTab(int from, int to) {
    if (from == to) return;
    auto item = std::move(items_[from]);
    items_.erase(items_.begin()+from);
    items_.insert(items_.begin()+to,std::move(item));
    ResetMotion();
    ++revision_;
    if (selected_ == from) selected_ = to;
    else if (from < selected_ && selected_ <= to) --selected_;
    else if (to <= selected_ && selected_ < from) ++selected_;
    if (selected_ == to) Reveal(true);
    Invalidate();
    onReordered(from,to);
}

inline void TabStrip::Tick(float dt) {
    Widget::Tick(dt);
    const auto g = Geometry();
    if (!MotionEnabled() || Reordering()) {
        if (travel_.Moving() || hoverFade_.Moving() || hotIndex_ >= 0) ResetMotion();
    }
    else {
        travel_.Step(dt,transitionSeconds,[](float t){ return t; });
        const int hot = HoverIndex();
        if (hot != hotIndex_) {
            fadingIndex_ = hotIndex_;
            hotIndex_ = hot;
            hoverFade_.Set(0);
            hoverFade_.To(1);
        }
        hoverFade_.Step(dt,motion::kFaster);
    }
    if (Reordering() && g.overflow) {
        const auto pt = Cursor();
        if (!Inside(rect,pt.x,pt.y) ||
            (g.sticky && (pt.x < g.viewportLeft || pt.x >= g.viewportRight))) return;
        const float edge = (std::min)(32.f,(g.viewportRight-g.viewportLeft)*0.25f);
        if (edge <= 0) return;
        const float speed = std::clamp((pt.x-g.viewportRight+edge)/edge,0.f,1.f)
                          - std::clamp((g.viewportLeft+edge-pt.x)/edge,0.f,1.f);
        Jump(g.offset + dt*speed*600.f);
    } else if (flingDuration_ > 0) {
        flingTime_ += dt;
        const float t = (std::min)(1.f,flingTime_/flingDuration_);
        const float at = flingFrom_ + flingBy_*fling::Position(t);
        scroll_.Set(std::clamp(at,0.f,g.limit));
        if (!Animations() || t >= 1 || at <= 0 || at >= g.limit) flingDuration_ = 0;
    } else {
        if (revealMotion_ && MotionEnabled()) scroll_.Step(dt,transitionSeconds,motion::InOut);
        else scroll_.Step(dt,motion::kFast,motion::Decel);
    }
}

// One open contour. Fill closes along the page edge, stroke leaves the join open.
inline void TabStrip::SelectedShape(const Painter &p, RectF r, bool flush,
                                    const RectF *steps, size_t count) {
    // At the strip's outer clip, keep the full 1 DIP stroke inside like Painter::Panel.
    const float l=r.left+(flush ? 0.5f : 0.f), t=r.top, b=r.bottom, right=r.right;
    const float v = (std::min)(6.f,Height(r)*0.5f);
    constexpr float k = 0.55228475f;
    Painter::Path path(p, {flush ? l : l-6,b});
    if (!flush) path.CubicTo({l-6+6*k,b},{l,b-v+v*k},{l,b-v});
    path.LineTo({l,t+v});
    path.CubicTo({l,t+v-v*k},{l+6-6*k,t},{l+6,t});
    // Adjacent tabs share one outline. Only the vertical step changes,
    // flattening into a straight line when both tabs reach the same height.
    float y = t;
    for (size_t i=0; i<count; ++i) {
        const float x = steps[i].left, next = steps[i].top;
        const float d = std::clamp((next-y)*0.5f,-6.f,6.f);
        path.LineTo({x-6,y});
        path.CubicTo({x-6+6*k,y},{x,y+d-d*k},{x,y+d});
        path.LineTo({x,next-d});
        path.CubicTo({x,next-d+d*k},{x+6-6*k,next},{x+6,next});
        y = next;
    }
    const float rv = (std::min)(6.f,(b-y)*0.5f);
    path.LineTo({right-6,y});
    path.CubicTo({right-6+6*k,y},{right,y+rv-rv*k},{right,y+rv});
    path.LineTo({right,b-rv});
    path.CubicTo({right,b-rv+rv*k},{right+6-6*k,b},{right+6,b});
    if (!path.Finish()) return;
    PathStyle background;
    background.fill = true;
    p.DrawPath(path, p.pal->layerBg, background);
    PathStyle border;
    border.width = 1;
    border.round = false;
    p.DrawPath(path, p.pal->cardStroke, border);
}

inline void TabStrip::Paint(const Painter &p) {
    if (Width(rect) <= 0 || Height(rect) <= 0) return;
    const auto g = Geometry();
    const auto &c = *p.pal;
    const auto pt = Cursor();
    const auto *drag = Reordering();
    const Target hot = hover && enabled && !drag ? Hit(pt.x,pt.y) : Target{};
    const auto fg = enabled ? c.textPrimary : c.textDisabled;
    auto clip = rect;
    clip.left = (std::max)(clip.left,coveredUntil_);
    if (clip.left >= clip.right) return;
    p.PushClip(clip);
    auto action = [&](Part part, Glyph icon, bool available, int i = -1, float shift = 0) {
        auto r = ButtonBox(g,part,i);
        r.left += shift;
        r.right += shift;
        if (available && hot.part == part && hot.index == i)
            p.FillRound(r,4,pressed ? c.cardStroke : c.controlBgHover);
        r.left += (24 - p.MeasureWidth(icon,p.font->iconSmall))/2;
        p.Text(icon,r,p.font->iconSmall,enabled && available ? fg : c.textDisabled);
    };
    if (g.overflow) {
        action(Prev,glyph::kChevronLeft,g.offset > 0);
        action(Next,glyph::kChevronRight,g.offset < g.limit);
    }
    if (onAddRequested) action(Plus,glyph::kAdd,true);
    if (g.overflow) p.PushClip({g.start,rect.top,g.end,rect.bottom});
    const auto middleClip = RectF{g.viewportLeft,rect.top,g.viewportRight,rect.bottom};
    auto highlight = [&](int i,float strength) {
        if (i < 0 || i >= Count() || i == selected_ || strength <= 0) return;
        if (g.sticky && !g.Fixed(i)) p.PushClip(middleClip);
        p.FillRound(Cell(g,i),6,Fade(c.subtleHover,strength));
        if (g.sticky && !g.Fixed(i)) p.PopClip();
    };
    if (MotionEnabled() && !drag) {
        highlight(fadingIndex_,1-hoverFade_.value);
        highlight(hotIndex_,hoverFade_.value);
    } else highlight(hot.index,1);
    const bool moving = MotionEnabled() && travel_.Moving() && !drag && selected_ >= 0;
    auto selection = [&](RectF r,const RectF *steps = nullptr,size_t count = 0) {
        const bool flush = flushLeft && std::fabs(r.left-rect.left)<0.01f;
        SelectedShape(p,r,flush,steps,count);
        const float left = flush ? r.left : r.left-6;
        const float right = (std::min)(detachedUntil_,r.right+6);
        if (right > left) p.Fill({left,r.bottom-1,right,r.bottom},c.cardStroke);
    };
    std::vector<RectF> risingCells;
    if (moving) {
        bool clipMiddle = false;
        size_t first = 0;
        auto drawGroup = [&] {
            if (first == risingCells.size()) return;
            auto bounds = risingCells[first];
            bounds.right = risingCells.back().right;
            if (clipMiddle) p.PushClip(middleClip);
            selection(bounds,risingCells.data()+first+1,risingCells.size()-first-1);
            if (clipMiddle) p.PopClip();
            first = risingCells.size();
        };
        Contours(g,selected_,[&](int i,RectF r) {
            const bool middle = g.sticky && g.overflow && !g.Fixed(i);
            if (!risingCells.empty() && (middle != clipMiddle ||
                    std::fabs(r.left-risingCells.back().right)>0.01f)) drawGroup();
            clipMiddle = middle;
            risingCells.push_back(r);
        });
        drawGroup();
    }
    auto paintTab = [&](int i, RectF r, bool lifted) {
        const auto &item = At(i);
        if (lifted) {
            p.FillRound(r,6,c.flyoutBg);
            p.StrokeRound(r,6,c.accent);
        } else if (i == selected_ && !moving) selection(r);
        const bool under = std::any_of(risingCells.begin(),risingCells.end(),[&](RectF box) {
            return r.left >= box.left-6 && r.left <= box.right+6;
        });
        if (!under && !drag && i > 0 && r.left > g.start && i != selected_ && i-1 != selected_ && hot.index != i && hot.index != i-1)
            p.Line(r.left,r.top+7,r.left,r.bottom-7,c.controlStroke);
        if (ShowFocusRing() && i == selected_)
            p.StrokeRound({r.left+3,r.top+1,r.right-3,r.bottom-2},5,fg,1.5f);
        const bool only = g.Fixed(i) && fixedIconOnly && item.icon;
        if (!only && ShowClose(g,i))
            action(Close,glyph::kClose,bool(onCloseRequested),i,r.left-Cell(g,i).left);
        const auto slot = LayoutIcon(p,g,i,r);
        if (Width(slot)>0) item.icon.Paint(p,slot,enabled ? c.accent : fg,p.font->icon);
        if (only) return;
        if (Width(r)>0) p.Text(item.title.Get(LanguageContext()),r,p.font->body,fg);
    };
    // Preview the insertion without changing the page model until a successful drop.
    const int to = drag ? Destination(g,*drag) : -1;
    VisibleSlots(g,[&](int slot) {
        if (slot == to) return;
        int i = slot;
        if (drag && drag->from <= slot && slot < to) ++i;
        if (drag && to < slot && slot <= drag->from) --i;
        if (g.sticky && g.overflow && !g.Fixed(slot)) p.PushClip(middleClip);
        paintTab(i,Cell(g,slot),false);
        if (g.sticky && g.overflow && !g.Fixed(slot)) p.PopClip();
    });
    // Keep the in-strip preview until the desktop preview takes over, including
    // the tolerance band just outside the strip. Fixed tabs still bound its motion.
    if (drag && g.DragRight() > g.DragLeft() &&
        !(surface()->DragSource()->desktopFeedbackBounds && Detaching(*surface()->DragState()))) {
        const float left = std::clamp(pt.x-drag->grab,g.DragLeft(),(std::max)(g.DragLeft(),g.DragRight()-g.width));
        p.PushClip({g.DragLeft(),rect.top,g.DragRight(),rect.bottom});
        paintTab(drag->from,{left,CellTop(),left+g.width,rect.bottom},true);
        p.PopClip();
    }
    if (g.overflow) p.PopClip();
    p.PopClip();
}

} // namespace micula
