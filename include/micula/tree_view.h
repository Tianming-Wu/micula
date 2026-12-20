#pragma once

#include "window.h"
#include "scroll_view.h"
#include "icon.h"
#include <unordered_map>

namespace micula {

using TreeNodeId = int;
enum class TreeOrder { Unknown, Before, After };
enum class TreeSelectionReason { Programmatic, Pointer, Keyboard, Collapse, Removal, Automation };
enum class TreeReorderMode { None, Siblings, Hierarchy };
enum class TreeTouchReorder { Auto, Disabled, Hold, SelectedHandle, AlwaysHandle };
enum class TreeDragBoundary { Clamp, CancelOutside, CancelHorizontal };

struct TreeSelectionChanged {
    TreeNodeId previous, current;
    TreeOrder order;
    TreeSelectionReason reason;
};

struct TreeView;
struct TreeNode {
    TreeNode(const TreeNode &) = delete;
    TreeNode &operator=(const TreeNode &) = delete;
    const TreeNodeId id;
    std::wstring text;
    Icon icon, expandedIcon;
    std::any data;
    bool enabled = true;
    TreeNode *Add(std::wstring text, Icon icon = {}, std::any data = {});
    TreeNode *Parent() const { return parent_; }
    bool Expanded() const { return open_; }
    bool Leaf() const { return children_.empty(); }
    void Expand(bool open = true);
    void Collapse() { Expand(false); }
    void SetText(std::wstring value);

private:
    friend struct TreeView;
    TreeNode(TreeView *owner, int key, TreeNode *container) : id(key), owner_(owner), parent_(container) {}
    TreeView *owner_;
    TreeNode *parent_;
    std::vector<TreeNode *> children_;
    bool open_ = false;
    int depth_ = 0, slot_ = 0, order_ = 0, row_ = -1, end_ = 0;
};

struct TreeRowContext {
    const TreeNode &node;
    RectF rowRect, contentRect;
    int depth;
    bool selected, hovered, focused, preview;
};

struct TreeView : ScrollView {
    float rowHeight = 36, indent = 20;
    float rootOpacity = .90f, childOpacity = .70f;
    bool previewStroke = false;
    TreeReorderMode reorderMode = TreeReorderMode::None;
    TreeTouchReorder touchReorder = TreeTouchReorder::Auto;
    TreeDragBoundary dragBoundary = TreeDragBoundary::Clamp;
    std::optional<DragAutoScroll> autoScroll = DragAutoScroll{};
    std::function<void(const TreeSelectionChanged &)> onSelectionChanged;
    std::function<void(TreeNode &)> onInvoked, onExpanded, onCollapsed;
    std::function<void(TreeNode &, PointF)> onContextRequested;
    std::function<void(const Painter &, const TreeRowContext &)> onDrawContent;
    std::function<bool(const TreeNode &, const TreeNode *, int)> canMove;
    std::function<void(TreeNode &)> onNodeMoved;

    TreeView() {
        content->enabled = false;
        content->SetLayout(new Column(this));
    }
    TreeNode *Find(int key) const {
        auto i = nodes_.find(key);
        return i == nodes_.end() ? nullptr : i->second.get();
    }
    TreeNode *At(int index, TreeNode *container = nullptr) const {
        if (container && container->owner_ != this)
            return nullptr;
        const auto &list = container ? container->children_ : roots_;
        return index >= 0 && index < int(list.size()) ? list[index] : nullptr;
    }
    int Count(TreeNode *container = nullptr) const {
        return container ? (container->owner_ == this ? int(container->children_.size()) : 0) : int(roots_.size());
    }
    TreeNode *Selected() const { return Find(selected_); }
    TreeNode *FocusedNode() const { return Find(focus_); }
    TreeNode *Add(std::wstring text, Icon icon = {}, std::any data = {}) {
        return Insert(nullptr, -1, std::move(text), std::move(icon), std::move(data));
    }
    TreeNode *Insert(TreeNode *container, int at, std::wstring text, Icon icon = {}, std::any data = {}) {
        if (container && container->owner_ != this)
            return nullptr;
        auto &list = Children(container);
        if (at < 0 || at > int(list.size()))
            at = int(list.size());
        auto *n = new TreeNode(this, ++next_, container);
        nodes_[n->id].reset(n);
        n->text = std::move(text);
        n->icon = std::move(icon);
        n->data = std::move(data);
        list.insert(list.begin() + at, n);
        Changed();
        return n;
    }
    TreeOrder CompareOrder(int a, int b) const {
        Rebuild();
        auto *x = Find(a), *y = Find(b);
        if (!x || !y || x == y)
            return TreeOrder::Unknown;
        return x->order_ < y->order_ ? TreeOrder::Before : TreeOrder::After;
    }
    bool Move(TreeNode *node, TreeNode *container, int index) {
        if (!node || node->owner_ != this || (container && container->owner_ != this) || Under(container, node))
            return false;
        Rebuild();
        auto &from = Children(node->parent_);
        auto &to = Children(container);
        const int last = int(to.size()) - (&from == &to);
        if (index < 0 || index > last)
            return false;
        if (&from == &to && index == node->slot_)
            return true;
        auto *old = node->parent_;
        from.erase(from.begin() + node->slot_);
        if (old && from.empty() && old != container)
            old->open_ = false;
        to.insert(to.begin() + index, node);
        node->parent_ = container;
        if (Under(Selected(), node) || Under(FocusedNode(), node))
            OpenPath(node);
        Changed();
        if (onNodeMoved)
            onNodeMoved(*node);
        return true;
    }
    using Widget::Remove;
    void Remove(TreeNode *node) {
        if (!node || node->owner_ != this)
            return;
        Rebuild();
        const bool selected = Under(Selected(), node);
        const int old = selected_;
        TreeNode *next = nullptr;
        if (node->row_ >= 0) {
            next = Row(node->end_);
            if (!next)
                next = Row(node->row_ - 1);
        }
        auto order = CompareOrder(next ? next->id : 0, old);
        if (Under(FocusedNode(), node))
            focus_ = next ? next->id : 0;
        if (selected)
            selected_ = next ? next->id : 0;
        auto &list = Children(node->parent_);
        list.erase(list.begin() + node->slot_);
        if (node->parent_ && list.empty())
            node->parent_->open_ = false;
        std::vector<TreeNode *> pending{node};
        while (!pending.empty()) {
            auto *n = pending.back();
            pending.pop_back();
            pending.insert(pending.end(), n->children_.begin(), n->children_.end());
            nodes_.erase(n->id);
        }
        Changed();
        if (selected && onSelectionChanged)
            onSelectionChanged({old, selected_, order, TreeSelectionReason::Removal});
    }
    void Clear() {
        int old = selected_;
        selected_ = focus_ = 0;
        roots_.clear();
        nodes_.clear();
        Changed();
        if (old && onSelectionChanged)
            onSelectionChanged({old, 0, TreeOrder::Unknown, TreeSelectionReason::Removal});
    }
    void EnsureVisible(TreeNode *n) {
        if (!n || n->owner_ != this)
            return;
        OpenPath(n);
        Rebuild();
        const float y = n->row_ * H();
        extent = rows_.size() * H();
        if (Height(rect) <= 0)
            return;
        if (y < scroll)
            ScrollTo(y, true);
        else if (y + H() > scroll + Height(rect))
            ScrollTo(y + H() - Height(rect), true);
    }
    bool Select(TreeNode *n, TreeSelectionReason reason = TreeSelectionReason::Programmatic) {
        if (n && (n->owner_ != this || !n->enabled))
            return false;
        int old = selected_, key = n ? n->id : 0;
        EnsureVisible(n);
        Rebuild();
        focus_ = key;
        Invalidate();
        if (old == key)
            return true;
        auto *before = Selected();
        // Only the selection delta is animated. Scrolling and row motion apply once in Top().
        marker_ = before && before->row_ >= 0 && n && placed ? Top(before) - Top(n) + marker_ : 0;
        selected_ = key;
        if (onSelectionChanged)
            onSelectionChanged({old, key, CompareOrder(key, old), reason});
        return true;
    }
    void ExpandTo(TreeNode *n) {
        if (n && n->owner_ == this)
            OpenPath(n);
    }
    void SetExpanded(TreeNode *n, bool open) {
        if (!n || n->owner_ != this || n->Leaf() || n->open_ == open)
            return;
        Rebuild();
        const int key = n->id;
        const bool reverse = branch_ == key;
        if (!reverse)
            progress_ = open ? 0.f : 1.f;
        // Retain outgoing rows for painting only. Navigation immediately uses the new tree.
        if (!open && n->row_ >= 0) {
            leaving_.assign(rows_.begin() + n->row_ + 1, rows_.begin() + n->end_);
            if (Under(FocusedNode(), n))
                focus_ = key;
        } else
            leaving_.clear();
        n->open_ = open;
        ++revision_;
        branch_ = placed && Animations() && n->row_ >= 0 ? key : 0;
        if (!branch_)
            leaving_.clear();
        dirty_ = true;
        InvalidateLayout();
        Invalidate();
        if (!open && Under(Selected(), n) && Selected() != n)
            Select(n->enabled ? n : nullptr, TreeSelectionReason::Collapse);
        auto notify = open ? onExpanded : onCollapsed;
        if (notify && Find(key))
            notify(*Find(key));
    }
    void ExpandAll(bool open = true) {
        for (auto &entry : nodes_)
            entry.second->open_ = open && !entry.second->Leaf();
        Changed();
        if (!open && FocusedNode()) {
            auto *f = FocusedNode();
            while (f->parent_)
                f = f->parent_;
            focus_ = f->id;
        }
        if (!open && Selected()) {
            auto *n = Selected();
            while (n->parent_)
                n = n->parent_;
            Select(n, TreeSelectionReason::Collapse);
        }
    }
    void CollapseAll() { ExpandAll(false); }

private:
    struct Column : Layout {
        TreeView *tree;
        explicit Column(TreeView *t) : tree(t) {}
        micula::Want Measure(const Room &) const override {
            tree->Rebuild();
            return {Axis::Fill(), Axis::Content(tree->DisplayHeight())};
        }
        void Arrange(const Room &, const RectF &) override {}
    };
    std::unordered_map<int, std::unique_ptr<TreeNode>> nodes_;
    std::vector<TreeNode *> roots_, leaving_;
    mutable std::vector<TreeNode *> rows_;
    mutable bool dirty_ = true;
    int next_ = 0, selected_ = 0, focus_ = 0, branch_ = 0;
    float marker_ = 0, progress_ = 0;
    int revision_ = 1;
    float H() const { return (std::max)(1.f, rowHeight); }
    std::vector<TreeNode *> &Children(TreeNode *p) { return p ? p->children_ : roots_; }
    static bool Under(TreeNode *n, TreeNode *p) {
        for (; n; n = n->parent_)
            if (n == p)
                return true;
        return false;
    }
    void Changed() {
        ++revision_;
        dirty_ = true;
        branch_ = 0;
        leaving_.clear();
        marker_ = 0;
        InvalidateLayout();
        Invalidate();
    }
    void OpenPath(TreeNode *n) {
        for (auto *p = n->parent_; p; p = p->parent_)
            if (!p->open_) {
                p->open_ = true;
                Changed();
            }
    }
    // Logical order includes collapsed descendants. Visible descendants occupy [row+1,end).
    void Rebuild() const {
        if (!dirty_)
            return;
        rows_.clear();
        int order = 0;
        auto walk = [&](auto &self, const auto &list, int depth, bool shown) -> void {
            int slot = 0;
            for (auto *n : list) {
                n->depth_ = depth;
                n->order_ = order++;
                n->slot_ = slot++;
                n->row_ = shown ? int(rows_.size()) : -1;
                if (shown)
                    rows_.push_back(n);
                self(self, n->children_, depth + 1, shown && n->open_);
                n->end_ = int(rows_.size());
            }
        };
        walk(walk, roots_, 0, true);
        dirty_ = false;
    }
    TreeNode *Row(int i) const { return i >= 0 && i < int(rows_.size()) ? rows_[i] : nullptr; }
    float Offset() const { return content->placed ? content->drawn.top : -scroll; }
    float Shift() const {
        auto *b = Find(branch_);
        if (!b)
            return 0;
        return H() * (b->open_ ? (progress_ - 1) * (b->end_ - b->row_ - 1) : progress_ * leaving_.size());
    }
    float DisplayHeight() const {
        if (auto *s = Sorting())
            return (s->remaining.size() + 1) * H();
        return rows_.size() * H() + Shift();
    }
    float Top(const TreeNode *n) const {
        auto *b = Find(branch_);
        return rect.top + Offset() + n->row_ * H() + (b && n->row_ > b->row_ ? Shift() : 0);
    }
    RectF Box(const TreeNode *n) const {
        auto r = Rect(rect.left + 4, Top(n), Width(rect) - 8, H());
        if (auto *b = Find(branch_); b && n->row_ > b->row_)
            r.top = (std::max)(r.top, Top(b) + H());
        r.top = (std::max)(r.top, rect.top);
        r.bottom = (std::min)(r.bottom, rect.bottom);
        return r;
    }
    TreeNode *Hit(float x, float y) const {
        Rebuild();
        if (!Inside(rect, x, y))
            return nullptr;
        float at = y - rect.top - Offset();
        if (auto *b = Find(branch_); b && y >= Top(b) + H()) {
            at -= Shift();
            if (at < (b->row_ + 1) * H())
                return nullptr;
        }
        return Row(int(std::floor(at / H())));
    }
    float ArrowX(const TreeNode *n) const { return rect.left + 8 + n->depth_ * indent; }
    bool Handle(const TreeNode *n) const {
        auto *hostWindow = surface();
        if (!hostWindow || reorderMode == TreeReorderMode::None ||
            !(hostWindow->capture == this ? hostWindow->capturing == Surface::Hand::Finger
                                          : hostWindow->UsingTouch()))
            return false;
        const auto mode = TouchMode();
        return mode == TreeTouchReorder::AlwaysHandle ||
               (mode == TreeTouchReorder::SelectedHandle && n == Selected());
    }
    int down_ = 0;
    bool arrow_ = false, handle_ = false;
    double contextAt_ = 0;
    void DrawRow(const Painter &p, const TreeNode *n, RectF r, bool hot, bool preview = false) const {
        const auto &c = *p.pal;
        const bool sel = n == Selected(), focusedRow = n == FocusedNode() && ShowFocusRing();
        const auto fg = enabled && n->enabled ? c.textPrimary : c.textDisabled;
        if (!preview && (sel || hot)) {
            auto color = hot && pressed ? c.subtlePressed : c.subtleHover;
            if (sel && hot)
                color.a *= 1.6f;
            p.FillRound(r, 4, color);
        }
        if (!preview && focusedRow)
            p.StrokeRound(r, 4, fg, 1.5f);
        float right = r.right - 12;
        if (!preview && Handle(n)) {
            right -= 36;
            for (int i = -1; i <= 1; ++i)
                p.FillRound(Rect(right + 11, (r.top + r.bottom) * .5f + 4 * i - 1, 14, 2), 1, c.textSecondary);
        }
        const int depth = n->depth_;
        const float x = r.left + 4 + depth * indent;
        if (right <= x)
            return;
        p.PushClip({x, r.top, right, r.bottom});
        if (!n->Leaf()) {
            float t = n->id == branch_ ? progress_ : n->open_ ? 1.f : 0.f;
            auto mid = D2D1::Point2F(x + 12, (r.top + r.bottom) * .5f);
            D2D1::Matrix3x2F old;
            p.rt->GetTransform(&old);
            p.rt->SetTransform(D2D1::Matrix3x2F::Rotation(90 * t, mid) * old);
            p.Text(glyph::kChevronRight, Rect(mid.x - 6, mid.y - 9, 12, 18), p.font->iconSmall, fg);
            p.rt->SetTransform(old);
        }
        RectF area{x + 24, r.top, right, r.bottom};
        if (Width(area) > 0) {
            p.PushClip(area);
            if (onDrawContent)
                onDrawContent(p, {*n, r, area, depth, sel, hot, focusedRow, preview});
            else {
                auto &icon = n->open_ && n->expandedIcon ? n->expandedIcon : n->icon;
                if (icon) {
                    icon.Paint(p, Rect(area.left, (r.top + r.bottom) * .5f - 8, 16, 16), fg, p.font->icon);
                    area.left += 24;
                }
                if (Width(area) > 0)
                    p.Text(n->text, area, p.font->body, fg);
            }
            p.PopClip();
        }
        p.PopClip();
    }

public:
    TreeTouchReorder TouchMode() const {
        if (touchReorder != TreeTouchReorder::Auto)
            return touchReorder;
        return onContextRequested ? TreeTouchReorder::SelectedHandle : TreeTouchReorder::Hold;
    }
    bool Focusable() const override { return true; }
    bool TracksPointer() const override { return hover; }
    void OnFocus() override {
        Rebuild();
        if (!focus_)
            for (auto *n : rows_)
                if (n->enabled) {
                    focus_ = n->id;
                    break;
                }
        if (ShowFocusRing())
            EnsureVisible(FocusedNode());
    }
    bool AcceptsMouseButton(MouseButton b) const override {
        return b == MouseButton::Left || (b == MouseButton::Right && onContextRequested);
    }
    void OnPress(float x, float y, MouseButton button) override {
        auto *n = Hit(x, y);
        contextAt_ = 0;
        down_ = n && n->enabled ? n->id : 0;
        if (!down_ || button == MouseButton::Right)
            return;
        bool touch = surface() && surface()->capturing == Surface::Hand::Finger;
        handle_ = Handle(n) && x >= rect.right - 52;
        arrow_ = !handle_ && !n->Leaf() && x >= ArrowX(n) - (touch ? 8 : 0) && x < ArrowX(n) + 24;
        if (arrow_)
            return;
        if (touch && onContextRequested && !handle_ &&
            (TouchMode() != TreeTouchReorder::Hold || reorderMode == TreeReorderMode::None))
            contextAt_ = MonotonicSeconds() + .5;
        if (reorderMode != TreeReorderMode::None && (!touch || handle_ || TouchMode() == TreeTouchReorder::Hold))
            ArmRow(n, handle_);
    }
    void OnPressCanceled() override {
        contextAt_ = 0;
        down_ = 0;
    }
    void OnRelease() override { contextAt_ = 0; }
    void OnClick(MouseButton button) override {
        auto pt = Cursor();
        auto *n = Hit(pt.x, pt.y);
        if (!n || n->id != down_)
            return;
        if (button == MouseButton::Right) {
            if (onContextRequested)
                onContextRequested(*n, pt);
        } else if (arrow_)
            SetExpanded(n, !n->open_);
        else if (!handle_)
            Select(n, TreeSelectionReason::Pointer);
    }
    void OnDoubleClick() override {
        auto *n = Find(down_);
        if (!n || arrow_ || handle_)
            return;
        if (!n->Leaf())
            SetExpanded(n, !n->open_);
        else if (onInvoked)
            onInvoked(*n);
    }
    void OnActivate() override { OnKey(VK_SPACE); }
    bool OnKey(WPARAM key) override {
        Rebuild();
        auto *n = FocusedNode();
        int i = n ? n->row_ : -1;
        int page = (std::max)(1, int(Height(rect) / H()));
        int dir = 1;
        switch (key) {
        case VK_F10:
            if (!(GetKeyState(VK_SHIFT) & 0x8000))
                return false;
            [[fallthrough]];
        case VK_APPS:
            if (!n || !onContextRequested)
                return false;
            onContextRequested(*n, {ArrowX(n) + 24, Top(n) + H()});
            return true;
        case VK_UP:
            --i;
            dir = -1;
            break;
        case VK_DOWN:
            ++i;
            break;
        case VK_HOME:
            i = 0;
            break;
        case VK_END:
            i = int(rows_.size()) - 1;
            dir = -1;
            break;
        case VK_PRIOR:
            i = (std::max)(0, i - page);
            dir = -1;
            break;
        case VK_NEXT:
            i = (std::min)(int(rows_.size()) - 1, i + page);
            break;
        case VK_LEFT:
            if (n && n->open_)
                SetExpanded(n, false);
            else if (n && n->parent_)
                Select(n->parent_, TreeSelectionReason::Keyboard);
            return true;
        case VK_RIGHT:
            if (n && !n->open_)
                SetExpanded(n, true);
            else if (n && !n->Leaf())
                Select(n->children_.front(), TreeSelectionReason::Keyboard);
            return true;
        case VK_RETURN:
            if (n && n->enabled && onInvoked)
                onInvoked(*n);
            return true;
        case VK_SPACE:
            break;
        default:
            return false;
        }
        while (Row(i) && !Row(i)->enabled)
            i += dir;
        if (Row(i))
            Select(Row(i), TreeSelectionReason::Keyboard);
        return true;
    }
    bool Animating() const override {
        return branch_ || marker_ || contextAt_ || Sorting() || ScrollView::Animating();
    }
    void Tick(float dt) override {
        ScrollView::Tick(dt);
        Rebuild();
        motion::Follow(marker_, 0, dt, layout->glideLag, layout->glideSnap);
        if (auto *b = Find(branch_)) {
            if (!motion::Follow(progress_, b->open_ ? 1.f : 0.f, dt, layout->glideLag, .001f)) {
                branch_ = 0;
                leaving_.clear();
            }
            InvalidateLayout();
        }
        if (Sorting())
            TickSort(dt);
        if (contextAt_ && (!pressed || MonotonicSeconds() >= contextAt_)) {
            contextAt_ = 0;
            auto *n = Find(down_);
            if (pressed && n && onContextRequested) {
                down_ = 0;
                onContextRequested(*n, Cursor());
            }
        }
    }
    void Paint(const Painter &p) override {
        Rebuild();
        if (Height(rect) <= 0 || Width(rect) <= 8)
            return;
        p.PushClip(rect);
        if (Sorting())
            PaintSort(p);
        else {
            auto pt = Cursor();
            auto *hot = hover && enabled ? Hit(pt.x, pt.y) : nullptr;
            auto draw = [&](const auto &list, int first, int end, float base, float clip) {
                if (first >= end || clip >= rect.bottom)
                    return;
                p.PushClip({rect.left, clip, rect.right, rect.bottom});
                int start = (std::max)(first, int(std::floor((clip - base) / H())));
                for (int i = start; i < end && base + i * H() < rect.bottom; ++i) {
                    auto *n = list[i];
                    DrawRow(p, n, Rect(rect.left + 4, base + i * H(), Width(rect) - 8, H()), hot == n);
                }
                p.PopClip();
            };
            const float base = rect.top + Offset();
            auto *b = Find(branch_);
            const int split = b ? b->row_ + 1 : int(rows_.size());
            draw(rows_, 0, split, base, rect.top);
            if (b) {
                const float clip = (std::max)(rect.top, base + split * H());
                draw(leaving_, 0, int(leaving_.size()), base + split * H() + Shift() - leaving_.size() * H(), clip);
                draw(rows_, split, int(rows_.size()), base + Shift(), clip);
            }
            if (auto *n = Selected(); n && n->row_ >= 0) {
                float y = Top(n) + H() * .5f + marker_;
                float clip = rect.top;
                if (b && n->row_ > b->row_ && n->row_ < b->end_)
                    clip = (std::max)(clip, Top(b) + H());
                if (clip < rect.bottom) {
                    p.PushClip({rect.left, clip, rect.right, rect.bottom});
                    p.FillRound(Rect(rect.left + 4, y - 8, 3, 16), 1.5f, p.pal->accent);
                    p.PopClip();
                }
            }
        }
        p.PopClip();
    }

    int AccessibleType() const override { return UIA_TreeControlTypeId; }
    bool AccessibleHierarchy() const override { return true; }
    int AccessibleStructureVersion() const override { return revision_; }
    int AccessibleSelectedKey() const override { return selected_ ? selected_ : -1; }
    int AccessibleItems() const override {
        Rebuild();
        return int(rows_.size());
    }
    int AccessibleKey(int i) const override {
        Rebuild();
        return Row(i) ? Row(i)->id : -1;
    }
    int AccessibleFocusedKey() const override { return focus_ ? focus_ : -1; }
    int AccessibleKeyAt(float x, float y) const override {
        auto *n = Hit(x, y);
        return n ? n->id : -1;
    }
    bool AccessibleFocusKey(int key) override {
        auto *n = Find(key);
        if (!n || !n->enabled)
            return false;
        focus_ = key;
        EnsureVisible(n);
        return true;
    }
    bool AccessibleSelect(int key) override {
        return (!key || Find(key)) && Select(Find(key), TreeSelectionReason::Automation);
    }
    bool AccessibleExpandKey(int key, bool open) override {
        auto *n = Find(key);
        if (!n || n->Leaf() || !n->enabled)
            return false;
        SetExpanded(n, open);
        return true;
    }
    int AccessibleRelative(int key, int dir) const override {
        Rebuild();
        auto *n = Find(key);
        if (key >= 0 && !n)
            return -1;
        if (dir == NavigateDirection_FirstChild || dir == NavigateDirection_LastChild) {
            const auto &kids = n ? n->children_ : roots_;
            if (kids.empty() || (n && !n->open_))
                return -1;
            return (dir == NavigateDirection_FirstChild ? kids.front() : kids.back())->id;
        }
        if (!n)
            return -1;
        if (dir == NavigateDirection_Parent)
            return n->parent_ ? n->parent_->id : -1;
        auto &list = n->parent_ ? n->parent_->children_ : roots_;
        int i = n->slot_ + (dir == NavigateDirection_NextSibling ? 1 : -1);
        return i >= 0 && i < int(list.size()) ? list[i]->id : -1;
    }
    bool AccessibleItem(int key, Item &it) const override {
        Rebuild();
        auto *n = Find(key);
        if (!n)
            return false;
        it.type = UIA_TreeItemControlTypeId;
        it.name = n->text.c_str();
        it.index = key;
        it.selected = n == Selected();
        it.enabled = n->enabled;
        it.level = n->depth_ + 1;
        it.position = n->slot_ + 1;
        it.siblings = int((n->parent_ ? n->parent_->children_ : roots_).size());
        it.expanded = n->Leaf()  ? ExpandCollapseState_LeafNode
                      : n->open_ ? ExpandCollapseState_Expanded
                                 : ExpandCollapseState_Collapsed;
        it.box = n->row_ < 0 ? RectF{} : Box(n);
        it.onscreen = Height(it.box) > 0;
        return true;
    }

private:
    struct Pickup {
        int key, revision;
        std::vector<int> remaining;
        std::vector<float> positions;
        int gap, targetDepth;
        int inside = 0;
        bool initialized = false;
        Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> fade;
        ID2D1DeviceContext *context = nullptr;
    };
    Pickup *Sorting() const {
        auto *w = surface();
        auto *s = w ? w->DragSource() : nullptr;
        if (!s || s->visual != this || w->DragState()->phase != DragPhase::Dragging)
            return nullptr;
        auto *state = std::any_cast<std::shared_ptr<Pickup>>(&s->data);
        return state && (*state)->revision == revision_ ? state->get() : nullptr;
    }
    void ArmRow(TreeNode *n, bool handle) {
        auto state = std::make_shared<Pickup>();
        state->key = n->id;
        state->revision = revision_;
        state->gap = n->row_;
        state->targetDepth = n->depth_;
        LocalDrag drag;
        drag.data = state;
        drag.axis = DragAxis::Vertical;
        drag.touch = handle ? TouchDrag::Handle : TouchDrag::Hold;
        drag.sourceOnly = true;
        drag.relayout = true;
        drag.autoScroll = autoScroll;
        drag.currentBounds = [this] { return surface()->DrawnBox(this); };
        auto b = drag.currentBounds();
        drag.origin = Rect(b.left, b.top + Top(n) - rect.top, Width(b), H());
        drag.valid = [this, state] { return state->revision == revision_ && Find(state->key); };
        drag.feedback = [this](const Painter &p, const DragPosition &pos) { PaintPickup(p, pos); };
        ArmDrag(std::move(drag));
    }
    // Only the root occupies a slot. Descendants are composited in PaintPickup.
    void TickSort(float dt) {
        auto *s = Sorting();
        for (int i = 0; i < int(s->positions.size()); ++i)
            motion::Follow(s->positions[i], (i + (i >= s->gap)) * H(), dt, layout->glideLag, layout->glideSnap);
    }
    void PaintSort(const Painter &p) const {
        auto *s = Sorting();
        const float top = rect.top + Offset();
        for (int i = 0; i < int(s->remaining.size()); ++i) {
            float y = top + s->positions[i];
            if (y + H() < rect.top || y >= rect.bottom)
                continue;
            auto *n = Find(s->remaining[i]);
            auto r = Rect(rect.left + 4, y, Width(rect) - 8, H());
            if (n->id == s->inside)
                p.FillRound(r, 4, p.pal->subtleHover);
            DrawRow(p, n, r, false);
            if (n == Selected())
                p.FillRound(Rect(rect.left + 4, y + H() / 2 - 8, 3, 16), 1.5f, p.pal->accent);
        }
    }
    void PaintPickup(const Painter &p, const DragPosition &pos) const {
        auto *s = Sorting();
        if (!s)
            return;
        auto *n = Find(s->key);
        auto r = pos.preview;
        auto viewport = surface()->DrawnBox(this);
        // Keep the original grab point independent of slot motion and target depth.
        r.left += 4;
        r.right -= 4;
        const int count = n->end_ - n->row_ - 1;
        const int shown = (std::min)(count, 4);
        auto body = Rect(r.left, r.bottom, Width(r), shown * H());
        auto bg = p.pal->flyoutBg;
        bg.a = std::clamp(rootOpacity, 0.f, 1.f);
        p.PushClip(viewport);
        // Clip the same silhouette at the row boundary to keep the outline continuous.
        const RectF outline{r.left, r.top, r.right, body.bottom};
        auto panel = [&](const RectF &part) {
            p.PushClip(part);
            p.FillRound(outline, 5, bg);
            if (previewStroke)
                p.StrokeRound(outline, 5, p.pal->flyoutStroke);
            p.PopClip();
        };
        panel(r);
        DrawRow(p, n, r, false, true);
        if (shown) {
            auto &fade = s->fade;
            if (s->context != p.rt) {
                fade.Reset();
                s->context = p.rt;
            }
            if (!fade && shown < count) {
                D2D1_GRADIENT_STOP stops[] = {{0, Rgb(0)}, {.55f, Rgb(0)}, {1, Rgb(0, 0)}};
                Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> colors;
                if (SUCCEEDED(p.rt->CreateGradientStopCollection(stops, 3, &colors)))
                    p.rt->CreateLinearGradientBrush(
                        D2D1::LinearGradientBrushProperties({body.left, body.top}, {body.left, body.bottom}),
                        colors.Get(), &fade);
            }
            if (fade) {
                fade->SetStartPoint({body.left, body.top});
                fade->SetEndPoint({body.left, body.bottom});
            }
            if (fade)
                p.rt->PushLayer(D2D1::LayerParameters(body, nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                                      D2D1::IdentityMatrix(), 1, fade.Get()),
                                nullptr);
            bg.a = std::clamp(childOpacity, 0.f, 1.f);
            panel(body);
            for (int i = 0; i < shown; ++i)
                DrawRow(p, rows_[n->row_ + 1 + i], Rect(body.left, body.top + i * H(), Width(body), H()), false,
                        true);
            if (fade)
                p.rt->PopLayer();
        }
        if (s->inside && Width(r) > 40) {
            // The elbow connects the parent to its first child at the new indent.
            const float y = viewport.top + Offset() + s->positions[s->gap - 1] + H();
            const float x = std::clamp(r.left + 16 + s->targetDepth * indent, r.left + 18, r.right - 14);
            const auto ink = p.pal->accent;
            p.Line(x - 12, y - 10, x - 12, y, ink, 2);
            p.Line(x - 13, y, x, y, ink, 2);
            p.Line(x - 5, y - 4, x, y, ink, 2);
            p.Line(x - 5, y + 4, x, y, ink, 2);
            p.FillRound(Rect(x + 5, y - 1, r.right - x - 9, 2), 1, ink);

            // Repeat the parent's name at the trailing edge only while obscured.
            const auto &name = Find(s->inside)->text;
            const float mid = y - H() * .5f;
            if (!name.empty() && mid >= r.top && mid < outline.bottom && Width(r) >= 100) {
                const float w = (std::min)(Width(r) * .46f, p.MeasureWidth(name, p.font->caption) + 20);
                const float h = (std::min)(24.f, H() - 4);
                if (h > 0) {
                    auto label = Rect(r.right - w - 6, mid - h * .5f, w, h);
                    p.FillRound(label, 4, p.pal->flyoutBg);
                    p.StrokeRound(label, 4, ink);
                    label.left += 8;
                    label.right -= 8;
                    p.Text(name, label, p.font->caption, p.pal->textPrimary);
                }
            }
        } else if (pos.target && s->targetDepth != n->depth_ && Width(r) > 24) {
            const float x = std::clamp(r.left + 16 + s->targetDepth * indent, r.left, r.right - 16);
            p.FillRound(Rect(x, pos.target->bounds.top - 1, r.right - x - 4, 2), 1, p.pal->accent);
        }
        p.PopClip();
    }

public:
    std::optional<LocalDrop> QueryDrop(const LocalDrag &drag, const DragPosition &pos) override {
        auto *s = Sorting();
        if (!s || !drag.bounds)
            return {};
        auto *source = Find(s->key);
        // Preparing a press must not copy the visible sequence on every click.
        if (!s->initialized) {
            s->initialized = true;
            for (auto *row : rows_) {
                if (row->row_ >= source->row_ && row->row_ < source->end_)
                    continue;
                s->remaining.push_back(row->id);
                s->positions.push_back(row->row_ * H());
            }
        }
        s->inside = 0;
        s->targetDepth = source->depth_;
        auto box = *drag.bounds;
        const auto pt = pos.pointer;
        s->gap = source->row_;
        if ((dragBoundary == TreeDragBoundary::CancelOutside && !Inside(box, pt.x, pt.y)) ||
            (dragBoundary == TreeDragBoundary::CancelHorizontal && (pt.x < box.left || pt.x > box.right)))
            return {};
        const int size = int(s->remaining.size());
        const float center = (pos.preview.top + pos.preview.bottom) * .5f;
        float at = (center - box.top - Offset()) / H();
        if (reorderMode == TreeReorderMode::Hierarchy) {
            at = (std::clamp(pt.y, box.top, box.bottom) - box.top - Offset()) / H();
        } else {
            if (pos.preview.top <= box.top)
                at -= .5f;
            if (pos.preview.bottom >= box.bottom)
                at += .5f;
        }
        int gap = std::clamp(int(std::floor(at)), 0, size);
        TreeNode *container = source->parent_;
        int index = 0;
        int insideTarget = 0;
        if (reorderMode == TreeReorderMode::Siblings) {
            auto &list = Children(container);
            int start = container ? container->row_ + 1 : 0;
            gap = start;
            for (auto *other : list) {
                if (other == source)
                    continue;
                int length = other->end_ - other->row_;
                if (at < gap + 1.f)
                    break;
                gap += length;
                ++index;
            }
        } else if (at >= source->row_ && at < source->row_ + 1) {
            // The source slot is a valid no-op, including a stationary touch pickup.
            gap = source->row_;
            index = source->slot_;
        } else if (size) {
            // Convert from the row under the pointer to the sequence without the source.
            int target = std::clamp(int(std::floor(at)) - (at >= source->row_ + 1), 0, size - 1);
            auto *other = Find(s->remaining[target]);
            float part = at - target - (target >= source->row_);
            if (at >= size + 1)
                part = 1;
            // Crossing the seam from the first child into its parent preserves depth.
            const bool firstChild = other == source->parent_ && source->slot_ == 0;
            const bool inside = part >= .3f && (part < .7f || (firstChild && part < 1));
            if (inside)
                insideTarget = other->id;
            container = inside ? other : other->parent_;
            index = inside ? 0 : other->slot_ + (part >= .7f);
            if (container == source->parent_ && index > source->slot_)
                --index;
            gap = target;
            if (part >= .3f) {
                gap = target + 1;
                while (!inside && gap < size && Find(s->remaining[gap])->depth_ > other->depth_)
                    ++gap;
            }
        }
        if (container && !container->enabled)
            return {};
        if (canMove && !canMove(*source, container, index))
            return {};
        if (s->revision != revision_)
            return {};
        s->gap = gap;
        s->inside = insideTarget;
        s->targetDepth = container ? container->depth_ + 1 : 0;
        auto slot = Rect(box.left, box.top + Offset() + gap * H(), Width(box), H());
        return LocalDrop{(std::uint64_t(insideTarget) << 32) | std::uint64_t(gap),
                         slot,
                         {slot.left, slot.top},
                         [this, source, container, index](const auto &, const auto &) {
                             if (container)
                                 container->open_ = true;
                             int key = source->id;
                             if (Move(source, container, index) && placed && Animations()) {
                                 auto *moved = Find(key);
                                 if (moved && moved->Expanded()) {
                                     Rebuild();
                                     branch_ = key;
                                     progress_ = 0;
                                     InvalidateLayout();
                                 }
                             }
                         }};
    }
};

inline TreeNode *TreeNode::Add(std::wstring newText, Icon newIcon, std::any newData) {
    return owner_->Insert(this, -1, std::move(newText), std::move(newIcon), std::move(newData));
}
inline void TreeNode::Expand(bool open) {
    owner_->SetExpanded(this, open);
}
inline void TreeNode::SetText(std::wstring value) {
    text = std::move(value);
    owner_->Invalidate();
}

} // namespace micula
