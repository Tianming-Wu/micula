#pragma once

#include "window.h"
#include "scroll_view.h"
#include "icon.h"
#include "virtual_rows.h"
#include <unordered_map>
#include <unordered_set>

namespace micula {

using TreeNodeId = int;
enum class TreeOrder { Unknown, Before, After };
enum class TreeSelectionReason { Programmatic, Pointer, Keyboard, Collapse, Removal, Automation };
enum class TreeReorderMode { None, Siblings, Hierarchy };
enum class TreeTouchReorder { Auto, Disabled, Hold, SelectedHandle, AlwaysHandle };
enum class TreeDragBoundary { Clamp, CancelOutside, CancelHorizontal };

enum class TreeGuide { None, Always, OnHover };
enum class TreeIconSlot { Auto, Always, Never };
enum class TreeCheckMode { None, Independent, Cascade };
enum class TreeCheck { Off, On, Mixed };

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
    const std::wstring &GetText() const;
    Text TextSource() const { return text_.Source(); }
    Icon icon, expandedIcon;
    std::any data;
    bool enabled = true, selectable = true;
    const std::wstring &GetTips() const;
    void SetTips(Text value);
    void SetHeight(float dip);
    void SetHasUnrealizedChildren(bool value = true);
    bool HasUnrealizedChildren() const { return unrealized_; }
    TreeCheck Checked() const;
    void SetChecked(bool checked);
    TreeNode *Add(Text text, Icon icon = {}, std::any data = {});
    TreeNode *Parent() const { return parent_; }
    bool Expanded() const { return open_; }
    bool Leaf() const { return children_.empty() && !unrealized_; }
    void Expand(bool open = true);
    void Collapse() { Expand(false); }
    void SetText(Text value);

private:
    friend struct TreeView;
    TreeNode(TreeView *owner, int key, TreeNode *container) : id(key), owner_(owner), parent_(container) {}
    detail::ControlText text_, tips_;
    TreeView *owner_;
    TreeNode *parent_;
    std::vector<TreeNode *> children_;
    bool open_ = false, unrealized_ = false, requesting_ = false;
    // Keep the node's own value separate from the summary of its children.
    bool checked_ = false;
    TreeCheck check_ = TreeCheck::Off;
    float height_ = 0;
    int depth_ = 0, slot_ = 0, order_ = 0, row_ = -1, end_ = 0;
};

struct TreeRowContext {
    const TreeNode &node;
    RectF rowRect, contentRect;
    int depth;
    bool selected, hovered, focused, preview;
};

struct TreeView : ScrollView {
    friend struct TreeNode;
    float rowHeight = 36, indent = 20;
    bool expandOnHover = true;
    float hoverExpandDelay = .65f;
    bool prefixSearch = true;
    TreeCheckMode checkMode = TreeCheckMode::None;
    TreeGuide guides = TreeGuide::None;
    TreeIconSlot iconSlot = TreeIconSlot::Auto;
    float preloadAhead = 2, preloadBehind = .5f;
    std::function<void(TreeNode &)> onExpanding, onChecked;
    std::function<void(TreeNode &)> onPrepareRow;
    std::function<void(TreeNodeId)> onReleaseRow;
    std::function<Widget *(TreeNode &)> createRow;
    int RealizedCount() const { return int(realized_.size()); }
    int VisibleCount() const {
        Rebuild();
        return int(rows_.size());
    }
    float ContentHeight() const {
        Rebuild();
        return offsets_.Extent();
    }
    TreeNode *VisibleAt(int i) const {
        Rebuild();
        return Row(i);
    }
    bool IsRealized(int id) const { return realized_.count(id) != 0; }
    bool IsSelected(const TreeNode *n) const {
        return n && n->owner_ == this && (n == Selected() || extra_.count(n->id));
    }
    bool MultiSelect() const { return multiple_; }
    void SetMultiSelect(bool value) {
        if (multiple_ == value)
            return;
        multiple_ = value;
        Invalidate();
        if (!multiple_ && !extra_.empty()) {
            extra_.clear();
            NotifyMembership(TreeSelectionReason::Programmatic);
        }
    }
    std::vector<int> Selection() const {
        std::vector<int> keys(extra_.begin(), extra_.end());
        if (selected_)
            keys.push_back(selected_);
        std::sort(keys.begin(), keys.end(), [&](int a, int b) { return CompareOrder(a, b) == TreeOrder::Before; });
        return keys;
    }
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
    void OnLanguageChanged() override {
        // The row model survives a switch. Only the search prefix and UIA names expire.
        query_.clear();
        ++accessVersion_;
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
    TreeNode *Add(Text text, Icon icon = {}, std::any data = {}) {
        return Insert(nullptr, -1, std::move(text), std::move(icon), std::move(data));
    }
    TreeNode *Insert(TreeNode *container, int at, Text text, Icon icon = {}, std::any data = {}) {
        if (container && container->owner_ != this)
            return nullptr;
        auto &list = Children(container);
        if (at < 0 || at > int(list.size()))
            at = int(list.size());
        auto *n = new TreeNode(this, ++next_, container);
        nodes_[n->id].reset(n);
        n->text_.Set(std::move(text));
        n->icon = std::move(icon);
        n->data = std::move(data);
        list.insert(list.begin() + at, n);
        IndexSiblings(list, at);
        if (container && checkMode == TreeCheckMode::Cascade && container->check_ == TreeCheck::On) {
            n->checked_ = true;
            n->check_ = TreeCheck::On;
        }
        if (container && container->check_ != TreeCheck::Mixed && container->check_ != n->check_)
            Aggregate(container);
        Changed();
        return n;
    }
    TreeOrder CompareOrder(int a, int b) const {
        auto *x = Find(a), *y = Find(b);
        if (!x || !y || x == y)
            return TreeOrder::Unknown;
        auto chain = [](TreeNode *n) {
            std::vector<int> path;
            for (; n; n = n->parent_)
                path.push_back(n->slot_);
            return path;
        };
        auto left = chain(x), right = chain(y);
        return std::lexicographical_compare(left.rbegin(), left.rend(), right.rbegin(), right.rend())
                   ? TreeOrder::Before
                   : TreeOrder::After;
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
        IndexSiblings(from, node->slot_);
        if (old && old->Leaf() && old != container)
            old->open_ = false;
        to.insert(to.begin() + index, node);
        node->parent_ = container;
        IndexSiblings(to, index);
        Aggregate(old);
        Aggregate(container);
        if (Under(Selected(), node) || Under(FocusedNode(), node) ||
            std::any_of(extra_.begin(), extra_.end(), [&](int key) { return Under(Find(key), node); }))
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
        const auto count = extra_.size();
        const bool selected = Under(Selected(), node);
        const int old = selected_;
        TreeNode *next = nullptr;
        if (node->row_ >= 0) {
            auto eligible = [](TreeNode *n) { return n && n->enabled && n->selectable; };
            for (int i = node->end_; i < int(rows_.size()) && !next; ++i)
                if (eligible(Row(i)))
                    next = Row(i);
            for (int i = node->row_ - 1; i >= 0 && !next; --i)
                if (eligible(Row(i)))
                    next = Row(i);
        }
        auto order = CompareOrder(next ? next->id : 0, old);
        if (Under(FocusedNode(), node))
            focus_ = next ? next->id : 0;
        if (selected) {
            selected_ = next ? next->id : 0;
            extra_.erase(selected_);
        }
        auto &list = Children(node->parent_);
        list.erase(list.begin() + node->slot_);
        IndexSiblings(list, node->slot_);
        Aggregate(node->parent_);
        if (node->parent_ && node->parent_->Leaf())
            node->parent_->open_ = false;
        Changed();
        std::vector<TreeNode *> pending{node};
        while (!pending.empty()) {
            auto *n = pending.back();
            pending.pop_back();
            pending.insert(pending.end(), n->children_.begin(), n->children_.end());
            extra_.erase(n->id);
            nodes_.erase(n->id);
        }
        if (selected && onSelectionChanged)
            onSelectionChanged({old, selected_, order, TreeSelectionReason::Removal});
        else if (count != extra_.size())
            NotifyMembership(TreeSelectionReason::Removal);
    }
    void Clear() {
        int old = selected_;
        selected_ = focus_ = 0;
        extra_.clear();
        roots_.clear();
        dirty_ = true;
        heightAnchor_ = -1;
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
        const float y = offsets_.Top(n->row_);
        extent = offsets_.Extent();
        if (Height(rect) <= 0)
            return;
        if (y < scroll)
            ScrollTo(y, true);
        else if (y + H(n) > scroll + Height(rect))
            ScrollTo(y + H(n) - Height(rect), true);
    }
    bool Select(TreeNode *n, TreeSelectionReason reason = TreeSelectionReason::Programmatic, bool extend = false,
                bool toggle = false) {
        if (n && (n->owner_ != this || !n->enabled || !n->selectable))
            return false;
        int old = selected_, key = n ? n->id : 0;
        EnsureVisible(n);
        Rebuild();
        focus_ = key;
        bool membershipChanged = true;
        if (multiple_ && n && toggle) {
            anchor_ = key;
            if (key == old) {
                key = extra_.empty() ? 0 : *extra_.begin();
                n = Find(key);
                extra_.erase(key);
            } else if (!extra_.erase(key)) {
                if (old)
                    extra_.insert(old);
            } else {
                key = old;
                n = Selected();
            }
        } else {
            auto *start = Find(anchor_);
            const bool range = multiple_ && n && extend && start && start->row_ >= 0;
            std::unordered_set<int> previous;
            const bool compare = old == key && onSelectionChanged;
            membershipChanged = !extra_.empty();
            if (compare && range)
                previous.swap(extra_);
            else
                extra_.clear();
            if (range) {
                auto bounds = std::minmax(start->row_, n->row_);
                for (int i = bounds.first; i <= bounds.second; ++i)
                    if (Row(i) != n && Row(i)->enabled && Row(i)->selectable)
                        extra_.insert(Row(i)->id);
                if (compare)
                    membershipChanged = previous != extra_;
            } else
                anchor_ = key;
        }
        Invalidate();
        if (old == key) {
            if (membershipChanged)
                NotifyMembership(reason);
            return true;
        }
        auto *before = Selected();
        // Only the selection delta is animated. Scrolling and row motion apply once in Top().
        marker_ = before && before->row_ >= 0 && n && placed
                      ? Top(before) - Top(n) + (H(before) - H(n)) * .5f + marker_
                      : 0;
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
        if (open && onExpanding && !n->requesting_) {
            n->requesting_ = true;
            onExpanding(*n);
            n = Find(key);
            if (!n)
                return;
            n->requesting_ = false;
            if (n->Leaf() || n->open_)
                return;
            Rebuild();
        }
        displacement_.clear();
        const auto count = extra_.size();
        if (!open)
            for (auto it = extra_.begin(); it != extra_.end();) {
                auto *other = Find(*it);
                if (other != n && Under(other, n))
                    it = extra_.erase(it);
                else
                    ++it;
            }
        Reveal reveal;
        reveal.node = n;
        reveal.value = open ? 0.f : 1.f;
        for (auto it = reveals_.begin(); it != reveals_.end();) {
            if (it->node == n)
                reveal.value = it->value;
            if (Under(it->node, n) || Under(n, it->node))
                it = reveals_.erase(it);
            else
                ++it;
        }
        if (!open && n->row_ >= 0) {
            if (Under(FocusedNode(), n))
                focus_ = key;
            if (placed && Animations()) {
                for (int i = n->row_ + 1, end = RevealEnd(n); i < end; ++i) {
                    reveal.leaving.push_back(rows_[i]);
                    reveal.sizes.Append(H(rows_[i]));
                }
            }
        }
        for (auto *row : rows_)
            row->row_ = -1;
        n->open_ = open;
        ++revision_;
        ++accessVersion_;
        dirty_ = true;
        Rebuild();
        if (placed && Animations() && n->row_ >= 0 && !Sorting()) {
            reveals_.push_back(std::move(reveal));
            std::sort(reveals_.begin(), reveals_.end(),
                      [](auto &a, auto &b) { return a.node->row_ < b.node->row_; });
        }
        InvalidateLayout();
        Invalidate();
        if (!open)
            CollapseSelection(n, count);
        auto notify = open ? onExpanded : onCollapsed;
        if (notify && Find(key))
            notify(*Find(key));
    }
    void ExpandAll(bool open = true) {
        for (auto &entry : nodes_)
            entry.second->open_ = open && !entry.second->children_.empty();
        Changed();
        if (open)
            return;
        const auto count = extra_.size();
        for (auto it = extra_.begin(); it != extra_.end();) {
            if (Find(*it)->parent_)
                it = extra_.erase(it);
            else
                ++it;
        }
        if (FocusedNode()) {
            auto *f = FocusedNode();
            while (f->parent_)
                f = f->parent_;
            focus_ = f->id;
        }
        auto *n = Selected();
        while (n && n->parent_)
            n = n->parent_;
        CollapseSelection(n, count);
    }
    void CollapseAll() { ExpandAll(false); }

private:
    void NotifyMembership(TreeSelectionReason reason) {
        if (onSelectionChanged)
            onSelectionChanged({selected_, selected_, TreeOrder::Unknown, reason});
    }
    void CollapseSelection(TreeNode *n, size_t count) {
        if (!n || Selected() == n || !Under(Selected(), n)) {
            if (count != extra_.size())
                NotifyMembership(TreeSelectionReason::Collapse);
            return;
        }
        const auto old = selected_;
        focus_ = n->enabled ? n->id : 0;
        selected_ = n->enabled && n->selectable ? n->id : 0;
        if (!selected_ && !extra_.empty())
            selected_ = *extra_.begin();
        extra_.erase(selected_);
        anchor_ = selected_;
        marker_ = 0;
        if (old != selected_ && onSelectionChanged)
            onSelectionChanged({old, selected_, CompareOrder(selected_, old), TreeSelectionReason::Collapse});
    }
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
    std::vector<TreeNode *> roots_;
    struct Reveal {
        TreeNode *node = nullptr;
        float value = 0;
        std::vector<TreeNode *> leaving;
        VirtualRows sizes;
    };
    std::vector<Reveal> reveals_;
    mutable std::vector<TreeNode *> rows_;
    mutable bool dirty_ = true, icons_ = false;
    mutable VirtualRows offsets_;
    mutable float measuredHeight_ = 0;
    std::unordered_map<int, Widget *> realized_;
    std::unordered_set<int> extra_;
    bool multiple_ = false;
    int anchor_ = 0;
    float previousTop_ = 0, reverseFor_ = 0;
    bool downwards_ = true;
    std::wstring query_;
    double typedAt_ = 0;
    int hot_ = 0;
    float hoverAmount_ = 0, knock_ = 0;
    static void IndexSiblings(std::vector<TreeNode *> &list, int start) {
        for (int i = start; i < int(list.size()); ++i)
            list[i]->slot_ = i;
    }
    // Bound the change list during bulk edits. A new structure version replaces the snapshot.
    void AccessChanged(TreeNode *n) {
        if (n->row_ < 0 || !trackingAccess_)
            return;
        if (accessRows_.size() >= 1024) {
            ++accessVersion_;
            trackingAccess_ = false;
            accessRows_.clear();
        } else {
            accessRows_.insert(n->row_);
        }
    }
    void Aggregate(TreeNode *n, bool notify = false) {
        for (; n; n = n->parent_) {
            auto state = n->children_.empty() ? (n->checked_ ? TreeCheck::On : TreeCheck::Off)
                                              : n->children_.front()->check_;
            for (auto *c : n->children_)
                if (c->check_ != state) {
                    state = TreeCheck::Mixed;
                    break;
                }
            if (state == n->check_)
                break;
            n->check_ = state;
            if (notify) AccessChanged(n);
        }
    }
    void Check(TreeNode *n, bool checked) {
        std::vector<TreeNode *> work{n};
        while (!work.empty()) {
            auto *row = work.back();
            work.pop_back();
            if (checkMode != TreeCheckMode::None)
                AccessChanged(row);
            row->checked_ = checked;
            if (checkMode == TreeCheckMode::Cascade || row->children_.empty())
                row->check_ = checked ? TreeCheck::On : TreeCheck::Off;
            if (checkMode == TreeCheckMode::Cascade)
                work.insert(work.end(), row->children_.begin(), row->children_.end());
        }
        if (checkMode == TreeCheckMode::Cascade || n->children_.empty())
            Aggregate(n->parent_, checkMode == TreeCheckMode::Cascade);
        Invalidate();
        if (onChecked)
            onChecked(*n);
    }
    bool trackingAccess_ = false;
    std::unordered_set<int> accessRows_;
    mutable TreeCheckMode accessMode_ = TreeCheckMode::None;
    mutable int accessVersion_ = 1;
    // Capture only rows near the viewport. Model edits never retain deleted nodes.
    std::unordered_map<int, float> previousY_, displacement_;
    int lastRevision_ = 0;
    bool wasSorting_ = false;
    float MotionY(const TreeNode *n) const {
        auto it = displacement_.find(n->id);
        return it == displacement_.end() ? 0.f : it->second;
    }
    void Reflow(float dt) {
        if (!Animations() || !placed) {
            previousY_.clear();
            displacement_.clear();
            lastRevision_ = 0;
            return;
        }
        auto *sort = Sorting();
        if (sort || !reveals_.empty())
            displacement_.clear();
        else if (lastRevision_ && (wasSorting_ || lastRevision_ != revision_)) {
            displacement_.clear();
            VisitViewport([&](TreeNode *n, RectF r, float) {
                auto old = previousY_.find(n->id);
                const float delta =
                    old == previousY_.end() ? -H(n) * .4f : old->second - (r.top - rect.top - Offset());
                if (std::fabs(delta) > .5f)
                    displacement_[n->id] = delta;
            });
        }
        for (auto it = displacement_.begin(); it != displacement_.end();) {
            if (!motion::Follow(it->second, 0, dt, layout->glideLag, layout->glideSnap))
                it = displacement_.erase(it);
            else
                ++it;
        }
        wasSorting_ = bool(sort);
        lastRevision_ = revision_;
        previousY_.clear();
        if (sort) {
            int first = (std::max)(0, sort->sizes.At(-Offset() - H(Find(sort->key))) - 1);
            for (int i = first;
                 i < sort->sizes.Count() && sort->sizes.Top(i) < Height(rect) - Offset() + H(Find(sort->key)); ++i)
                previousY_[sort->remaining[i]] = SortPosition(*sort, i);
            previousY_[sort->key] = surface()->DragState()->preview.top - surface()->DrawnBox(this).top - Offset();
        } else
            VisitViewport([&](TreeNode *n, RectF r, float) { previousY_[n->id] = r.top - rect.top - Offset(); });
    }
    int next_ = 0, selected_ = 0, focus_ = 0;
    float marker_ = 0;
    int revision_ = 1;
    float H(const TreeNode *n = nullptr) const {
        return (std::max)(1.f, n && n->height_ > 0 ? n->height_ : rowHeight);
    }
    std::vector<TreeNode *> &Children(TreeNode *p) { return p ? p->children_ : roots_; }
    static bool Under(TreeNode *n, TreeNode *p) {
        for (; n; n = n->parent_)
            if (n == p)
                return true;
        return false;
    }
    void HeightChanged(TreeNode *n, float height) {
        // Preserve the visible anchor when a late measurement changes a row above it.
        if (!dirty_)
            heightAnchor_ = (std::max)(0, offsets_.At(-Offset()));
        if (n->row_ >= 0 && n->row_ < heightAnchor_) {
            const float delta = (height > 0 ? (std::max)(height, 1.f) : H()) - H(n);
            scroll += delta;
            if (content->placed) {
                content->drawn.top -= delta;
                content->drawn.bottom -= delta;
            }
            previousY_.clear();
            lastRevision_ = 0;
        }
        n->height_ = height;
        Changed(true);
    }
    mutable int heightAnchor_ = -1;
    void Changed(bool resize = false) {
        if (!resize) {
            if (!dirty_ || heightAnchor_ >= 0)
                for (auto *row : rows_)
                    row->row_ = -1;
            heightAnchor_ = -1;
        }
        ++revision_;
        dirty_ = true;
        if (!resize)
            ++accessVersion_;
        reveals_.clear();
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
    // Rebuild only the expanded paths. Height metadata stays independent of realized widgets.
    void Rebuild() const {
        if (!dirty_ && measuredHeight_ == H())
            return;
        if (!dirty_)
            for (auto *n : rows_)
                n->row_ = -1;
        rows_.clear();
        offsets_.Clear();
        measuredHeight_ = H();
        icons_ = false;
        struct Level {
            const std::vector<TreeNode *> *list;
            int i;
            TreeNode *owner;
        };
        std::vector<Level> stack{{&roots_, 0, nullptr}};
        while (!stack.empty()) {
            auto &level = stack.back();
            if (level.i == int(level.list->size())) {
                if (level.owner)
                    level.owner->end_ = int(rows_.size());
                stack.pop_back();
                continue;
            }
            auto *n = (*level.list)[level.i++];
            n->depth_ = int(stack.size()) - 1;
            n->row_ = int(rows_.size());
            rows_.push_back(n);
            icons_ = icons_ || n->icon || n->expandedIcon;
            offsets_.Append(H(n));
            n->end_ = int(rows_.size());
            if (n->open_ && !n->children_.empty())
                stack.push_back({&n->children_, 0, n});
        }
        heightAnchor_ = -1;
        dirty_ = false;
    }
    TreeNode *Row(int i) const { return i >= 0 && i < int(rows_.size()) ? rows_[i] : nullptr; }
    float Offset() const { return content->placed ? content->drawn.top : -scroll; }
    // Limit the slide to whole rows covering one viewport. A large branch must not sweep
    // thousands of unrelated records through the preparation callbacks during expansion.
    int RevealEnd(const TreeNode *n) const {
        const int first = n->row_ + 1;
        const float limit = offsets_.Top(first) + (std::max)(1.f, Height(rect));
        int end = offsets_.At(limit);
        if (end < offsets_.Count() && offsets_.Top(end) < limit)
            ++end;
        return (std::min)(end, n->end_);
    }
    float Shift(const Reveal &a) const {
        auto *b = a.node;
        return b->open_ ? (a.value - 1) * (offsets_.Top(RevealEnd(b)) - offsets_.Top(b->row_ + 1))
                        : a.value * a.sizes.Extent();
    }
    float DisplayHeight() const {
        if (auto *s = Sorting(); s && s->initialized)
            return s->sizes.Extent() + H(Find(s->key));
        float height = offsets_.Extent();
        for (auto &a : reveals_)
            height += Shift(a);
        return height;
    }
    float Top(const TreeNode *n) const {
        float y = rect.top + Offset() + offsets_.Top(n->row_);
        for (auto &a : reveals_)
            if (n->row_ > a.node->row_)
                y += Shift(a);
        return y + MotionY(n);
    }
    float ClipTop(const TreeNode *n) const {
        for (auto &a : reveals_)
            if (n->row_ > a.node->row_ && n->row_ < a.node->end_)
                return (std::max)(rect.top, Top(a.node) + H(a.node));
        return rect.top;
    }
    RectF Box(const TreeNode *n) const {
        auto r = Rect(rect.left + 4, Top(n), Width(rect) - 8, H(n));
        r.top = (std::max)(r.top, ClipTop(n));
        r.bottom = (std::min)(r.bottom, rect.bottom);
        return r;
    }
    TreeNode *Hit(float x, float y) const {
        Rebuild();
        if (!Inside(rect, x, y))
            return nullptr;
        if (!displacement_.empty()) {
            TreeNode *hit = nullptr;
            VisitViewport([&](TreeNode *n, RectF r, float clip) {
                if (y >= clip && y >= r.top && y < r.bottom && n->row_ >= 0)
                    hit = n;
            });
            return hit;
        }
        float at = y - rect.top - Offset();
        for (auto &a : reveals_) {
            const float split = offsets_.Top(a.node->row_ + 1);
            if (at < split)
                break;
            at -= Shift(a);
            if (at < split)
                return nullptr;
        }
        return Row(offsets_.At(at));
    }
    template <class F> void VisitViewport(F visit) const {
        float base = rect.top + Offset(), clip = rect.top;
        int first = 0;
        auto draw = [&](const auto &list, const VirtualRows &sizes, int start, int end, float origin) {
            if (clip >= rect.bottom)
                return;
            for (int i = (std::max)(start, sizes.At(clip - origin)); i < end && origin + sizes.Top(i) < rect.bottom;
                 ++i)
                visit(
                    list[i],
                    Rect(rect.left + 4, origin + sizes.Top(i) + MotionY(list[i]), Width(rect) - 8, sizes.Height(i)),
                    clip);
        };
        for (auto &a : reveals_) {
            int split = a.node->row_ + 1;
            draw(rows_, offsets_, first, split, base);
            float edge = base + offsets_.Top(split);
            clip = (std::max)(clip, edge);
            base += Shift(a);
            draw(a.leaving, a.sizes, 0, a.sizes.Count(), edge + Shift(a) - a.sizes.Extent());
            first = split;
        }
        draw(rows_, offsets_, first, int(rows_.size()), base);
    }
    void Realize(float dt) {
        if (!onPrepareRow && !createRow && !onReleaseRow && realized_.empty())
            return;
        const float top = -Offset(), view = Height(rect);
        if (std::fabs(previousTop_ - top) > 0.1f) {
            bool down = top > previousTop_;
            if (down != downwards_) {
                reverseFor_ += dt;
                if (reverseFor_ >= .09f || std::fabs(top - previousTop_) > view) {
                    downwards_ = down;
                    reverseFor_ = 0;
                }
            } else
                reverseFor_ = 0;
            previousTop_ = top;
        }
        std::unordered_set<int> wanted;
        std::vector<int> order;
        auto add = [&](int key) {
            if (wanted.insert(key).second)
                order.push_back(key);
        };
        if (onPrepareRow || createRow) {
            if (!reveals_.empty())
                VisitViewport([&](TreeNode *n, RectF, float) { add(n->id); });
            if (auto *s = Sorting()) {
                add(s->key);
                s->sizes.Predict(top, scroll, view, downwards_, preloadAhead, preloadBehind,
                                 [&](int i) { add(s->remaining[i]); });
            } else
                offsets_.Predict(top, scroll, view, downwards_, preloadAhead, preloadBehind,
                                 [&](int i) { add(rows_[i]->id); });
        }
        auto *w = surface();
        std::vector<int> retired;
        for (auto &entry : realized_)
            if (!wanted.count(entry.first)) {
                auto *row = entry.second;
                if (row && w && row->Holds(w->capture) && Find(entry.first))
                    continue;
                if (row && w && row->Holds(w->focused))
                    w->SetFocusTo(this);
                if (row)
                    Widget::Remove(row);
                retired.push_back(entry.first);
            }
        for (int key : retired) {
            realized_.erase(key);
            if (onReleaseRow)
                onReleaseRow(key);
        }
        for (int key : order) {
            auto *n = Find(key);
            if (!n)
                continue;
            auto entry = realized_.try_emplace(key, nullptr);
            if (entry.second) {
                if (onPrepareRow)
                    onPrepareRow(*n);
                n = Find(key);
                if (!n)
                    continue;
                if (createRow)
                    if (auto *widget = createRow(*n))
                        entry.first->second = Widget::Add(widget);
            }
            auto *widget = entry.first->second;
            if (!widget)
                continue;
            widget->visible = false;
            if (n->row_ < 0 || Sorting() || dirty_)
                continue;
            auto bounds = Box(n);
            const float left = ArrowX(n) + 24 + (checkMode != TreeCheckMode::None ? 24 : 0);
            const float right = rect.right - 16 - (Handle(n) ? 36 : 0);
            if (Height(bounds) <= 0 || right <= left || (Top(n) < ClipTop(n) && ClipTop(n) > rect.top))
                continue;
            auto box = Rect(left - rect.left, Top(n) - rect.top, right - left, H(n));
            widget->visible = true;
            widget->enabled = n->enabled;
            const bool resize =
                !widget->placed || Width(widget->rect) != Width(box) || Height(widget->rect) != Height(box);
            widget->rect = widget->drawn = box;
            widget->placed = true;
            if (resize && w)
                ArrangeSubtree(widget, w->fonts);
        }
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
    bool arrow_ = false, handle_ = false, checkHit_ = false;
    double contextAt_ = 0;
    void DrawRow(const Painter &p, const TreeNode *n, RectF r, bool hot, bool preview = false) const {
        const auto &c = *p.pal;
        const bool sel = IsSelected(n), focusedRow = n == FocusedNode() && ShowFocusRing();
        const auto fg = enabled && n->enabled ? c.textPrimary : c.textDisabled;
        if (!preview && (sel || hot)) {
            auto color = hot && pressed ? c.subtlePressed : c.subtleHover;
            if (hot && !sel)
                color.a *= hoverAmount_;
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
        auto *path = Find(hot_);
        if (!preview && guides != TreeGuide::None) {
            for (auto *ancestor = n->parent_; ancestor; ancestor = ancestor->parent_) {
                if (guides == TreeGuide::OnHover && !Under(path, ancestor))
                    continue;
                float at = r.left + 16 + ancestor->depth_ * indent;
                p.Line(at, r.top, at, r.bottom, c.controlStroke);
            }
        }
        p.PushClip({x, r.top, right, r.bottom});
        if (!n->Leaf()) {
            if (hot && Cursor().x >= x && Cursor().x < x + 24)
                p.FillRound(Rect(x + 2, (r.top + r.bottom) * .5f - 10, 20, 20), 4, c.subtleHover);
            float t = n->open_ ? 1.f : 0.f;
            for (auto &a : reveals_)
                if (a.node == n)
                    t = a.value;
            auto mid = D2D1::Point2F(x + 12, (r.top + r.bottom) * .5f);
            D2D1::Matrix3x2F old;
            p.rt->GetTransform(&old);
            p.rt->SetTransform(D2D1::Matrix3x2F::Rotation(90 * t, mid) * old);
            p.Text(glyph::kChevronRight, Rect(mid.x - 6, mid.y - 9, 12, 18), p.font->iconSmall, fg);
            p.rt->SetTransform(old);
        }
        RectF area{x + 24, r.top, right, r.bottom};
        if (checkMode != TreeCheckMode::None) {
            auto b = Rect(area.left + 2, (r.top + r.bottom) * .5f - 9, 18, 18);
            if (n->Checked() == TreeCheck::Off)
                p.StrokeRound(b, 4, fg);
            else {
                p.FillRound(b, 4, c.accent);
                if (n->Checked() == TreeCheck::Mixed)
                    p.FillRound(Rect(b.left + 4, b.top + 8, 10, 2), 1, c.accentText);
                else
                    p.Text(glyph::kCheck, b, p.font->iconSmall, c.accentText);
            }
            area.left += 24;
        }
        if (Width(area) > 0) {
            p.PushClip(area);
            auto entry = realized_.find(n->id);
            if (!preview && entry != realized_.end() && entry->second && entry->second->visible) {
                p.PopClip();
                p.PopClip();
                return;
            }
            if (onDrawContent)
                onDrawContent(p, {*n, r, area, depth, sel, hot, focusedRow, preview});
            else {
                auto &icon = n->open_ && n->expandedIcon ? n->expandedIcon : n->icon;
                if (iconSlot != TreeIconSlot::Never && (icons_ || iconSlot == TreeIconSlot::Always)) {
                    icon.Paint(p, Rect(area.left, (r.top + r.bottom) * .5f - 8, 16, 16), fg, p.font->icon);
                    area.left += 24;
                }
                if (Width(area) > 0)
                    p.Text(n->GetText(), area, p.font->body, fg);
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
        checkHit_ = checkMode != TreeCheckMode::None && !handle_ && x >= ArrowX(n) + 24 && x < ArrowX(n) + 48;
        if (arrow_ || checkHit_)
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
        else if (checkHit_ && checkMode != TreeCheckMode::None)
            n->SetChecked(n->Checked() != TreeCheck::On);
        else if (!handle_) {
            if (!n->selectable) {
                focus_ = n->id;
                Invalidate();
            } else
                Select(n, TreeSelectionReason::Pointer, GetKeyState(VK_SHIFT) < 0, GetKeyState(VK_CONTROL) < 0);
        }
    }
    void OnDoubleClick() override {
        auto *n = Find(down_);
        if (!n || arrow_ || handle_ || checkHit_)
            return;
        if (!n->Leaf())
            SetExpanded(n, !n->open_);
        else if (onInvoked)
            onInvoked(*n);
    }
    void OnActivate() override { OnKey(VK_SPACE); }
    Tip TipAt(float x, float y) const override {
        auto *n = Hit(x, y);
        if (n) {
            const auto &tip = n->GetTips();
            if (!tip.empty()) return {tip, Box(n), false};
        }
        return Widget::TipAt(x, y);
    }
    bool OnChar(wchar_t c) override {
        if (!prefixSearch || c <= 32 || GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_MENU) < 0)
            return false;
        Rebuild();
        if (rows_.empty())
            return false;
        double now = MonotonicSeconds();
        if (now - typedAt_ > .9)
            query_.clear();
        typedAt_ = now;
        if (query_.size() != 1 || query_[0] != c)
            query_ += c;
        int start = FocusedNode() ? FocusedNode()->row_ + (query_.size() == 1) : 0;
        for (int k = 0; k < int(rows_.size()); ++k) {
            auto *n = Row((start + k) % int(rows_.size()));
            if (!n || !n->enabled || !n->selectable) continue;
            const auto &name = n->GetText();
            if (name.size() >= query_.size() &&
                CompareStringOrdinal(name.data(), int(query_.size()), query_.data(), int(query_.size()), TRUE) ==
                    CSTR_EQUAL)
                return Select(n, TreeSelectionReason::Keyboard);
        }
        return true;
    }
    bool OnKey(WPARAM key) override {
        Rebuild();
        auto *n = FocusedNode();
        int i = n ? n->row_ : -1;
        const float page = (std::max)(1.f, Height(rect));
        auto navigate = [&](TreeNode *to) {
            if (!to || !to->enabled)
                return;
            if (!to->selectable || (multiple_ && key != VK_SPACE && GetKeyState(VK_CONTROL) < 0)) {
                focus_ = to->id;
                EnsureVisible(to);
                Invalidate();
            } else
                Select(to, TreeSelectionReason::Keyboard, GetKeyState(VK_SHIFT) < 0,
                       key == VK_SPACE && GetKeyState(VK_CONTROL) < 0);
        };
        int dir = 1;
        switch (key) {
        case VK_F10:
            if (!(GetKeyState(VK_SHIFT) & 0x8000))
                return false;
            [[fallthrough]];
        case VK_APPS:
            if (!n || !onContextRequested)
                return false;
            onContextRequested(*n, {ArrowX(n) + 24, Top(n) + H(n)});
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
            i = (std::max)(0, offsets_.At((n ? offsets_.Top(i) : 0) - page));
            dir = -1;
            break;
        case VK_NEXT:
            i = (std::min)(int(rows_.size()) - 1, offsets_.At((n ? offsets_.Top(i) : 0) + page));
            break;
        case VK_LEFT:
            if (n && n->open_)
                SetExpanded(n, false);
            else if (n && n->parent_)
                navigate(n->parent_);
            return true;
        case VK_RIGHT:
            if (n && !n->open_)
                SetExpanded(n, true);
            else if (n && !n->Leaf())
                navigate(n->children_.empty() ? nullptr : n->children_.front());
            return true;
        case VK_RETURN:
            if (n && n->enabled && onInvoked)
                onInvoked(*n);
            return true;
        case VK_SPACE:
            if (n && checkMode != TreeCheckMode::None && n->enabled) {
                n->SetChecked(n->Checked() != TreeCheck::On);
                return true;
            }
            break;
        default:
            return false;
        }
        while (Row(i) && !Row(i)->enabled)
            i += dir;
        if (Row(i))
            navigate(Row(i));
        else if (Animations())
            knock_ = 3.f * dir;
        return true;
    }
    bool Animating() const override {
        if (!reveals_.empty() || !displacement_.empty() || hoverAmount_ != (hot_ ? 1.f : 0.f) || knock_ ||
            marker_ || contextAt_ || Sorting() || ScrollView::Animating()) return true;
        if (dirty_ || onDrawContent || iconSlot == TreeIconSlot::Never || !icons_ ||
            Width(rect) <= 8 || Height(rect) <= 0) return false;
        bool moving = false;
        VisitViewport([&](TreeNode *n, RectF row, float) {
            if (moving) return;
            const auto &icon = n->open_ && n->expandedIcon ? n->expandedIcon : n->icon;
            if (!icon.AnimationWanted()) return;
            const auto entry = realized_.find(n->id);
            if (entry != realized_.end() && entry->second && entry->second->visible) return;
            RectF area{ArrowX(n)+24+(checkMode != TreeCheckMode::None ? 24.f : 0.f), row.top,
                       row.right-12-(Handle(n) ? 36.f : 0.f), row.bottom};
            if (Width(area) <= 0) return;
            moving = icon.AnimatingIn(*this, [&] {
                return Rect(area.left, (row.top+row.bottom)*.5f-8, 16, 16);
            }, &area);
        });
        return moving;
    }
    void Tick(float dt) override {
        ScrollView::Tick(dt);
        Rebuild();
        motion::Follow(marker_, 0, dt, layout->glideLag, layout->glideSnap);
        for (auto it = reveals_.begin(); it != reveals_.end();) {
            if (!motion::Follow(it->value, it->node->open_ ? 1.f : 0.f, dt, layout->glideLag, .001f))
                it = reveals_.erase(it);
            else
                ++it;
            InvalidateLayout();
        }
        auto pt = Cursor();
        auto *hot = hover && enabled && !Sorting() ? Hit(pt.x, pt.y) : nullptr;
        if (hot_ != (hot ? hot->id : 0)) {
            hot_ = hot ? hot->id : 0;
            hoverAmount_ = 0;
        }
        motion::Follow(hoverAmount_, hot_ ? 1.f : 0.f, dt, .045f, .01f);
        motion::Follow(knock_, 0.f, dt, .06f, .05f);
        if (Sorting())
            TickSort(dt);
        Rebuild();
        Reflow(dt);
        Realize(dt);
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
            VisitViewport([&](auto *n, RectF r, float clip) {
                p.PushClip({rect.left, clip, rect.right, rect.bottom});
                DrawRow(p, n, r, hot == n);
                p.PopClip();
            });
            if (auto *n = Selected(); n && n->row_ >= 0) {
                float y = Top(n) + H(n) * .5f + marker_ + knock_;
                float clip = ClipTop(n);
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
    int AccessibleStructureVersion() const override {
        if (accessMode_ != checkMode) {
            accessMode_ = checkMode;
            ++accessVersion_;
        }
        return accessVersion_;
    }
    std::vector<int> AccessibleSelection() const override {
        std::vector<int> ids(extra_.begin(), extra_.end());
        if (selected_)
            ids.push_back(selected_);
        return ids;
    }
    Widget *AccessibleItemContent(int key) const override {
        auto it = realized_.find(key);
        return it != realized_.end() && it->second && it->second->AccessibleVisible() ? it->second : nullptr;
    }
    int AccessibleContentKey(const Widget *w) const override {
        for (const auto &entry : realized_)
            if (entry.second == w)
                return entry.first;
        return -1;
    }
    bool AccessibleMultiple() const override { return multiple_; }
    bool AccessibleChangeSelection(int key, bool add) override {
        auto *n = Find(key);
        if (!n || !n->selectable || !n->enabled)
            return false;
        if (IsSelected(n) == add)
            return true;
        if (!multiple_ && add && selected_)
            return false;
        return Select(multiple_ || add ? n : nullptr, TreeSelectionReason::Automation, false, multiple_);
    }
    bool AccessibleScrollKey(int key) override {
        auto *n = Find(key);
        if (!n)
            return false;
        EnsureVisible(n);
        return true;
    }
    bool AccessibleInvokeKey(int key) override {
        auto *n = Find(key);
        if (!n || !onInvoked || !n->enabled)
            return false;
        onInvoked(*n);
        return true;
    }
    bool AccessibleToggleKey(int key) override {
        auto *n = Find(key);
        if (!n || checkMode == TreeCheckMode::None || !n->enabled)
            return false;
        n->SetChecked(n->Checked() != TreeCheck::On);
        return true;
    }
    static int ExpansionState(const TreeNode *n) {
        return n->Leaf() ? ExpandCollapseState_LeafNode
                         : n->open_ ? ExpandCollapseState_Expanded : ExpandCollapseState_Collapsed;
    }
    std::vector<int> TakeAccessibleChanges() override {
        trackingAccess_ = true;
        std::vector<int> indices(accessRows_.begin(), accessRows_.end());
        accessRows_.clear();
        return indices;
    }
    void AccessibleSnapshot(HierarchySnapshot &out) const override {
        Rebuild();
        for (auto *n : rows_)
            out.Add(n->id, n->parent_ ? n->parent_->id : -1, ExpansionState(n),
                    checkMode == TreeCheckMode::None ? -1 : int(n->Checked()), n->GetText().c_str());
    }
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
        it.name = n->GetText().c_str();
        it.index = n->selectable ? key : -1;
        it.selected = IsSelected(n);
        it.enabled = n->enabled;
        it.invokable = bool(onInvoked);
        it.toggle = checkMode != TreeCheckMode::None ? int(n->Checked()) : -1;
        it.level = n->depth_ + 1;
        it.position = n->slot_ + 1;
        it.siblings = int((n->parent_ ? n->parent_->children_ : roots_).size());
        it.expanded = ExpansionState(n);
        it.box = n->row_ < 0 ? RectF{} : Box(n);
        it.onscreen = Height(it.box) > 0;
        return true;
    }

private:
    struct Pickup {
        int key, revision;
        std::vector<int> remaining;
        VirtualRows sizes;
        std::unordered_map<int, float> positions;
        int hovering = 0;
        float dwell = 0;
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
        drag.origin = Rect(b.left, b.top + Top(n) - rect.top, Width(b), H(n));
        drag.valid = [this, state] {
            auto *n = Find(state->key);
            if (!n || !n->enabled || reorderMode == TreeReorderMode::None)
                return false;
            if (state->revision != revision_) {
                Rebuild();
                if (n->row_ < 0)
                    return false;
                ResetPickup(*state);
            }
            return true;
        };
        drag.feedback = [this](const Painter &p, const DragPosition &pos) { PaintPickup(p, pos); };
        ArmDrag(std::move(drag));
    }
    // Only the root occupies a slot. Descendants are composited in PaintPickup.
    void ResetPickup(Pickup &state) {
        state.revision = revision_;
        state.initialized = false;
        state.dwell = 0;
        state.inside = state.hovering = 0;
        state.remaining.clear();
        state.sizes.Clear();
        state.positions.clear();
        reveals_.clear();
    }
    float SortTop(const Pickup &s, int i) const { return s.sizes.Top(i) + (i >= s.gap ? H(Find(s.key)) : 0); }
    float SortPosition(const Pickup &s, int i) const {
        auto it = s.positions.find(i);
        return it == s.positions.end() ? SortTop(s, i) : it->second;
    }
    void TickSort(float dt) {
        auto *s = Sorting();
        if (!s->initialized)
            return;
        const int first = (std::max)(0, s->sizes.At(-Offset() - H(Find(s->key))) - 1);
        const int end = (std::min)(s->sizes.Count(), s->sizes.At(Height(rect) - Offset()) + 2);
        for (auto it = s->positions.begin(); it != s->positions.end();)
            if (it->first < first || it->first >= end)
                it = s->positions.erase(it);
            else
                ++it;
        for (int i = first; i < end; ++i) {
            auto &y = s->positions.try_emplace(i, offsets_.Top(Find(s->remaining[i])->row_)).first->second;
            motion::Follow(y, SortTop(*s, i), dt, layout->glideLag, layout->glideSnap);
        }
        auto *n = Find(s->inside);
        if (!expandOnHover || !n || n->open_ || n->Leaf()) {
            s->hovering = 0;
            s->dwell = 0;
            return;
        }
        if (s->hovering != n->id) {
            s->hovering = n->id;
            s->dwell = 0;
        }
        s->dwell += dt;
        if (s->dwell < hoverExpandDelay)
            return;
        auto *w = surface();
        auto state = std::any_cast<std::shared_ptr<Pickup>>(w->DragSource()->data);
        SetExpanded(n, true);
        if (!w->DragSource() || w->DragSource()->visual != this || !Find(state->key))
            return;
        Rebuild();
        if (Find(state->key)->row_ < 0)
            return;
        ResetPickup(*state);
        w->UpdateLocalDrag(w->pointerX, w->pointerY, true);
    }
    void PaintSort(const Painter &p) const {
        auto *s = Sorting();
        const float top = rect.top + Offset();
        const int first = (std::max)(0, s->sizes.At(-Offset() - H(Find(s->key))) - 1);
        for (int i = first; i < s->sizes.Count() && top + s->sizes.Top(i) < rect.bottom + H(Find(s->key)); ++i) {
            float y = top + SortPosition(*s, i);
            auto *n = Find(s->remaining[i]);
            if (y + H(n) < rect.top || y >= rect.bottom)
                continue;
            auto r = Rect(rect.left + 4, y, Width(rect) - 8, H(n));
            if (n->id == s->inside)
                p.FillRound(r, 4, p.pal->subtleHover);
            DrawRow(p, n, r, false);
            if (n == Selected())
                p.FillRound(Rect(rect.left + 4, y + H(n) / 2 - 8, 3, 16), 1.5f, p.pal->accent);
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
        float start = offsets_.Top(n->row_ + 1);
        auto body = Rect(r.left, r.bottom, Width(r), offsets_.Top(n->row_ + 1 + shown) - start);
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
                DrawRow(p, rows_[n->row_ + 1 + i],
                        Rect(body.left, body.top + offsets_.Top(n->row_ + 1 + i) - start, Width(body),
                             H(rows_[n->row_ + 1 + i])),
                        false, true);
            if (fade)
                p.rt->PopLayer();
        }
        if (s->inside && Width(r) > 40) {
            // The elbow connects the parent to its first child at the new indent.
            const float y = viewport.top + Offset() + SortPosition(*s, s->gap - 1) + H(Find(s->inside));
            const float x = std::clamp(r.left + 16 + s->targetDepth * indent, r.left + 18, r.right - 14);
            const auto ink = p.pal->accent;
            p.Line(x - 12, y - 10, x - 12, y, ink, 2);
            p.Line(x - 13, y, x, y, ink, 2);
            p.Line(x - 5, y - 4, x, y, ink, 2);
            p.Line(x - 5, y + 4, x, y, ink, 2);
            p.FillRound(Rect(x + 5, y - 1, r.right - x - 9, 2), 1, ink);

            // Repeat the parent's name at the trailing edge only while obscured.
            const auto &name = Find(s->inside)->GetText();
            const float mid = y - H(Find(s->inside)) * .5f;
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
            reveals_.clear();
            s->initialized = true;
            for (auto *row : rows_) {
                if (row->row_ >= source->row_ && row->row_ < source->end_)
                    continue;
                s->remaining.push_back(row->id);
                s->sizes.Append(H(row));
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
        const float point =
            (reorderMode == TreeReorderMode::Hierarchy ? std::clamp(pt.y, box.top, box.bottom) : center) - box.top -
            Offset();
        const float pickup = s->sizes.Top(source->row_);
        float at;
        if (point >= pickup && point < pickup + H(source))
            at = source->row_ + (point - pickup) / H(source);
        else {
            const bool later = point >= pickup;
            float local = point - (later ? H(source) : 0);
            int hit = s->sizes.At(local);
            at = hit < 0       ? 0.f
                 : hit >= size ? float(size + 1)
                               : hit + (later ? 1 : 0) + (local - s->sizes.Top(hit)) / s->sizes.Height(hit);
        }
        if (reorderMode == TreeReorderMode::Siblings) {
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
            // Search sibling starts in the compact sequence without the lifted subtree.
            int last = int(list.size()) - 1;
            const int removed = source->end_ - source->row_;
            auto start = [&](int slot) {
                if (slot == int(list.size()) - 1)
                    return (container ? container->end_ : int(rows_.size())) - removed;
                const bool after = slot >= source->slot_;
                return list[slot + after]->row_ - (after ? removed : 0);
            };
            while (index < last) {
                int mid = index + (last - index) / 2;
                if (at < start(mid) + 1.f)
                    last = mid;
                else
                    index = mid + 1;
            }
            gap = start(index);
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
                if (!inside)
                    gap = target + other->end_ - other->row_ -
                          (Under(source, other) ? source->end_ - source->row_ : 0);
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
        auto slot = Rect(box.left, box.top + Offset() + s->sizes.Top(gap), Width(box), H(source));
        return LocalDrop{(std::uint64_t(insideTarget) << 32) | std::uint64_t(gap),
                         slot,
                         {slot.left, slot.top},
                         [this, source, container, index](const auto &, const auto &) {
                             if (container && !container->open_ && !container->Leaf()) {
                                 const int parentKey = container->id, sourceKey = source->id;
                                 SetExpanded(container, true);
                                 if (!Find(sourceKey) || !Find(parentKey))
                                     return;
                             }
                             if (container)
                                 container->open_ = true;
                             int key = source->id;
                             if (Move(source, container, index) && placed && Animations()) {
                                 auto *moved = Find(key);
                                 if (moved && moved->Expanded()) {
                                     Rebuild();
                                     reveals_.clear();
                                     Reveal a;
                                     a.node = moved;
                                     reveals_.push_back(std::move(a));
                                     InvalidateLayout();
                                 }
                             }
                         }};
    }
};

inline TreeNode *TreeNode::Add(Text newText, Icon newIcon, std::any newData) {
    return owner_->Insert(this, -1, std::move(newText), std::move(newIcon), std::move(newData));
}
inline void TreeNode::SetHeight(float dip) {
    if (std::isfinite(dip) && dip >= 0 && height_ != dip) {
        owner_->HeightChanged(this, dip);
    }
}
inline void TreeNode::SetHasUnrealizedChildren(bool value) {
    unrealized_ = value;
    if (Leaf())
        open_ = false;
    owner_->Changed();
}
inline TreeCheck TreeNode::Checked() const {
    return owner_->checkMode == TreeCheckMode::Cascade ? check_ : (checked_ ? TreeCheck::On : TreeCheck::Off);
}
inline void TreeNode::SetChecked(bool checked) {
    owner_->Check(this, checked);
}
inline void TreeNode::Expand(bool open) {
    owner_->SetExpanded(this, open);
}
inline const std::wstring &TreeNode::GetText() const {
    return text_.Get(owner_->LanguageContext());
}
inline const std::wstring &TreeNode::GetTips() const {
    return tips_.Get(owner_->LanguageContext());
}
inline void TreeNode::SetTips(Text value) {
    tips_.Set(std::move(value));
    owner_->Invalidate();
}
inline void TreeNode::SetText(Text value) {
    text_.Set(std::move(value));
    owner_->AccessChanged(this);
    owner_->Invalidate();
}

} // namespace micula
