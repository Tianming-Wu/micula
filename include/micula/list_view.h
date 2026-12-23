#pragma once

#include "icon.h"
#include "scroll_view.h"
#include "virtual_rows.h"
#include "window.h"
#include "check_box.h"
#include <unordered_map>
#include <unordered_set>

namespace micula {

enum class ListSelectionMode { None, Single, Multiple, Extended };
enum class ListSelectionReason { Programmatic, Pointer, Keyboard, Removal, Automation };
enum class ListOrder { Unknown, Before, After };
enum class ListTouchReorder { Auto, Disabled, Hold, SelectedHandle, AlwaysHandle };
enum class ListDragBoundary { Clamp, CancelOutside, CancelHorizontal };

enum class ListHitPart { Content, CheckBox, DragHandle };
enum class ListClickResult { Default, StateOnly, Handled };

struct ListClick {
    int index, key;
    PointF point; // Same coordinates as the row rectangles passed to onDrawItem.
    MouseButton button;
    ListHitPart part;
    ListSelectionMode mode;
    bool doubleClick, selected, checked;
};

struct ListSelectionChanged {
    int previous, current; // Stable keys, or -1.
    ListOrder order;
    ListSelectionReason reason;
};
struct ListRow {
    int index, key;
    RectF rowRect, contentRect;
    bool selected, hovered, focused, preview;
};
struct ListItem {
    const int id;
    detail::ControlText text, subtitle, trailing;
    Icon icon;
    std::any data;
    float height = 0;
    bool enabled = true;
    ListItem(int key, Text name, Icon image, std::any value)
        : id(key), text(std::move(name)), icon(std::move(image)), data(std::move(value)) {}
};

struct ListView : ScrollView {
    float rowHeight = 36, preloadAhead = 2, preloadBehind = .5f;
    bool separators = false, prefixSearch = true, reorder = false;
    ListTouchReorder touchReorder = ListTouchReorder::Auto;
    ListDragBoundary dragBoundary = ListDragBoundary::Clamp;
    std::optional<DragAutoScroll> autoScroll = DragAutoScroll{};
    // External keys must be unique and nonnegative. Supply the inverse
    // mapping for constant-time UIA navigation and selection restoration.
    std::function<int(int)> keyAt, indexOf;
    std::function<std::wstring(int)> itemText;
    std::function<float(int)> itemHeight;
    std::function<bool(int)> itemEnabled;
    std::function<void(int, int)> onVisibleRange;
    std::function<void(int)> onPrepareRow; // Current index.
    std::function<void(int)> onReleaseRow; // Key, even if the record has been removed.
    // StateOnly keeps selection and check changes but suppresses item actions.
    // Handled leaves all processing of this click to the caller.
    std::function<ListClickResult(const ListClick &)> onPreviewClick;
    std::function<void(int)> onItemClick, onItemDoubleClick, onInvoked, onChecked;
    std::function<void(int, PointF)> onContextRequested;
    std::function<void(const ListSelectionChanged &)> onSelectionChanged;
    std::function<void(const Painter &, const ListRow &)> onDrawItem;
    std::function<Widget *()> createRow;
    std::function<void(Widget &, int)> bindRow;
    using Indices = std::vector<int>;
    std::function<bool(const Indices &, int)> canMove;
    std::function<void(const Indices &, int)> onMoveRequested, onMoved;

    ListView() {
        content->enabled = false;
        content->SetLayout(new Column(this));
    }
    int Count() const { return count_; }
    ListItem *At(int i) const { return Valid(i) && !external_ ? items_[i].get() : nullptr; }
    int KeyAt(int i) const { return !Valid(i) ? -1 : !external_ ? items_[i]->id : keyAt ? keyAt(i) : i; }
    int IndexOf(int key) const {
        if (key < 0)
            return -1;
        if (!external_) {
            auto it = positions_.find(key);
            return it == positions_.end() ? -1 : it->second;
        }
        if (!keyAt)
            return Valid(key) ? key : -1;
        if (indexOf) {
            int i = indexOf(key);
            return KeyAt(i) == key ? i : -1;
        }
        for (int i = 0; i < count_; ++i)
            if (keyAt(i) == key)
                return i;
        return -1;
    }
    ListItem *Add(Text name, Icon image = {}, std::any data = {}) {
        return Insert(count_, std::move(name), std::move(image), std::move(data));
    }
    ListItem *Insert(int i, Text name, Icon image = {}, std::any data = {}) {
        if (external_ || i < 0 || i > count_)
            return nullptr;
        auto motion = CaptureRowEdit(i, 0, 1);
        auto p = std::make_unique<ListItem>(++next_, std::move(name), std::move(image), std::move(data));
        auto *item = p.get();
        items_.insert(items_.begin() + i, std::move(p));
        ++count_;
        Reindex(i);
        Changed();
        BeginRowEdit(std::move(motion), i, 1);
        return item;
    }
    using Widget::Remove;
    bool Remove(int i) {
        if (!At(i))
            return false;
        auto motion = CaptureRowEdit(i, 1, 0);
        const int rev = revision_;
        positions_.erase(KeyAt(i));
        items_.erase(items_.begin() + i);
        --count_;
        Reindex(i);
        Reconcile([](int key) { return key; });
        if (revision_ == rev + 1)
            BeginRowEdit(std::move(motion), i, 0);
        return true;
    }
    void Clear() {
        items_.clear();
        variable_ = false;
        positions_.clear();
        external_ = false;
        count_ = 0;
        Reconcile([](int) { return -1; });
    }
    void SetItemCount(int n) {
        bool preserve = external_ && keyAt;
        items_.clear();
        variable_ = false;
        positions_.clear();
        external_ = true;
        count_ = (std::max)(0, n);
        Reconcile([&](int key) { return preserve ? key : -1; });
    }
    bool NotifyInserted(int i, int n = 1) {
        if (!external_ || i < 0 || i > count_ || n < 1 || n > INT_MAX - count_)
            return false;
        auto motion = CaptureRowEdit(i, 0, n);
        const int rev = revision_;
        count_ += n;
        Reconcile([&](int k) { return !keyAt && k >= i ? k + n : k; });
        if (revision_ == rev + 1)
            BeginRowEdit(std::move(motion), i, n);
        return true;
    }
    bool NotifyRemoved(int i, int n = 1) {
        if (!external_ || i < 0 || n < 1 || i > count_ - n)
            return false;
        auto motion = CaptureRowEdit(i, n, 0);
        const int rev = revision_;
        count_ -= n;
        Reconcile([&](int k) { return keyAt || k < i ? k : k < i + n ? -1 : k - n; });
        if (revision_ == rev + 1)
            BeginRowEdit(std::move(motion), i, 0);
        return true;
    }
    bool NotifyMoved(int from, int to) { return NotifyMoved(Indices{from}, to); }
    // Source indices are sorted and unique. The destination is the insertion
    // index after all source rows have been removed.
    bool NotifyMoved(const Indices &from, int to) {
        if (!external_ || !ValidMove(from, to))
            return false;
        Reconcile([&](int k) {
            if (keyAt)
                return k;
            auto it = std::lower_bound(from.begin(), from.end(), k);
            int before = int(it - from.begin());
            if (it != from.end() && *it == k)
                return to + before;
            int slot = k - before;
            return slot >= to ? slot + int(from.size()) : slot;
        });
        return true;
    }
    bool Move(int from, int to) { return Move(Indices{from}, to); }
    bool Move(const Indices &from, int to) {
        int rev = revision_;
        if (!ValidMove(from, to) || (canMove && !canMove(from, to)) || revision_ != rev)
            return false;
        if (onMoveRequested) {
            onMoveRequested(from, to);
            return true;
        }
        if (external_)
            return false;
        std::vector<std::unique_ptr<ListItem>> moving;
        for (int i : from)
            moving.push_back(std::move(items_[i]));
        items_.erase(std::remove(items_.begin(), items_.end(), nullptr), items_.end());
        items_.insert(items_.begin() + to, std::make_move_iterator(moving.begin()),
                      std::make_move_iterator(moving.end()));
        Reindex((std::min)(from.front(), to));
        Changed();
        if (onMoved)
            onMoved(from, to);
        return true;
    }
    void NotifyChanged(int i) {
        if (!Valid(i))
            return;
        // A fixed height equal to the current default still behaves differently
        // on the next density change.
        if (auto p = At(i); p && p->height > 0 && !variable_) {
            variable_ = true;
            dirty_ = true;
        }
        if (!dirty_ && (external_ ? bool(itemHeight) : variable_)) {
            const float h = external_ ? itemHeight(i) : At(i)->height;
            dirty_ = (h <= 0) != rows_.UsesDefault(i) || (h > 0 && rows_.Height(i) != (std::max)(1.f, h));
        }
        if (auto it = active_.find(i); it != active_.end())
            it->second.bind = true;
        if (external_)
            ++version_;
        else
            edits_.insert(i);
        if (dirty_)
            InvalidateLayout();
        else
            Invalidate();
    }
    // Keep the center of the full row fixed, even if its top is clipped.
    void SetRowHeight(float height, bool animate = true) {
        height = (std::max)(1.f, height);
        if (height == rowHeight && (animate || !density_.Moving()))
            return;
        Build();
        const float view = Height(rect);
        if (!count_ || !content->placed || view <= 0) {
            density_.Set(height);
            rowHeight = height;
            InvalidateLayout();
            return;
        }
        const float top = -Offset();
        anchorRow_ = std::clamp(rows_.At(top), 0, count_ - 1);
        if (current_ >= 0) {
            // A keyed source need not implement reverse lookup. Search only
            // the visible interval and use the primary selection in multi-select.
            for (int i = anchorRow_; i < count_ && rows_.Top(i + 1) <= top + view; ++i) {
                if (rows_.Top(i) >= top && KeyAt(i) == current_) {
                    anchorRow_ = i;
                    break;
                }
            }
        }
        density_.Set(stride_);
        density_.To(height);
        rowHeight = height;
        // Start at the position the user sees, including a wheel glide in progress.
        scroll = top;
        flingFor = 0;
        if (!animate || !Animations())
            StepDensity(motion::kFast);
        Invalidate();
    }
    void Refresh() {
        variable_ = std::any_of(items_.begin(), items_.end(), [](const auto &item) { return item->height > 0; });
        Changed();
    }
    void OnLanguageChanged() override {
        query_.clear();
        Changed();
    }
    float ContentHeight() const {
        Build();
        return rows_.Extent();
    }
    int RealizedCount() const { return int(active_.size()); }
    void EnsureVisible(int i, bool glide = true) {
        if (!Valid(i))
            return;
        extent = ContentHeight();
        float h = Height(rect), y = rows_.Top(i);
        if (h <= 0)
            return;
        if (y < scroll || rows_.Height(i) > h)
            ScrollTo(y, glide);
        else if (rows_.Top(i + 1) > scroll + h)
            ScrollTo(rows_.Top(i + 1) - h, glide);
    }
    int SelectedIndex() const { return IndexOf(current_); }
    int FocusedIndex() const { return IndexOf(focus_); }
    bool IsSelected(int i) const { return selected_.count(KeyAt(i)) != 0; }
    Indices Selection() const {
        Indices result;
        for (int k : selected_)
            result.push_back(IndexOf(k));
        std::sort(result.begin(), result.end());
        return result;
    }
    ListSelectionMode SelectionMode() const { return mode_; }
    void SetSelectionMode(ListSelectionMode mode) {
        if (mode_ == mode)
            return;
        mode_ = mode;
        ++version_;
        if (mode == ListSelectionMode::None)
            ClearSelection();
        else if (mode == ListSelectionMode::Single && selected_.size() > 1)
            Select(SelectedIndex());
        Invalidate();
    }
    void ClearSelection() {
        anchor_ = -1;
        if (selected_.empty())
            return;
        selected_.clear();
        Report(-1, ListSelectionReason::Programmatic);
    }
    bool Select(int i, ListSelectionReason reason = ListSelectionReason::Programmatic, bool extend = false,
                bool toggle = false) {
        if (!Enabled(i) || mode_ == ListSelectionMode::None)
            return false;
        int k = KeyAt(i);
        focus_ = k;
        EnsureVisible(i);
        bool multi = AccessibleMultiple();
        if (multi && extend && anchor_ >= 0) {
            int a = IndexOf(anchor_);
            if (!toggle)
                selected_.clear();
            for (int j = (std::min)(a, i); j <= (std::max)(a, i); ++j)
                if (Enabled(j))
                    selected_.insert(KeyAt(j));
        } else {
            anchor_ = k;
            if (!multi || !toggle) {
                if (current_ == k && selected_.size() == 1) {
                    Invalidate();
                    return true;
                }
                selected_.clear();
            }
            if (!selected_.erase(k))
                selected_.insert(k);
        }
        Report(selected_.count(k) ? k : selected_.empty() ? -1 : *selected_.begin(), reason);
        return true;
    }
    void SetCheckBoxes(bool value) {
        if (checks_ == value)
            return;
        toggleEdits_.clear();
        checks_ = value;
        if (Animations() && content->placed)
            checkSpace_.To(value ? 1.f : 0.f);
        else
            checkSpace_.Set(value ? 1.f : 0.f);
        ++version_;
        Invalidate();
    }
    bool Checked(int i) const { return checked_.count(KeyAt(i)) != 0; }
    void SetChecked(int i, bool value) {
        const int key = KeyAt(i);
        if (key < 0 || (checked_.count(key) != 0) == value)
            return;
        // Only visible transitions need a track. Retarget the current value
        // when a second click arrives before the first transition finishes.
        if (checks_ && Animations() && content->placed && !dirty_ &&
            rows_.Top(i + 1) + Offset() > 0 && rows_.Top(i) + Offset() < Height(rect)) {
            auto &track = checkMotion_.try_emplace(key, value ? 0.f : 1.f).first->second;
            track.To(value ? 1.f : 0.f);
        } else
            checkMotion_.erase(key);
        if (value)
            checked_.insert(key);
        else
            checked_.erase(key);
        if (external_ && checks_) {
            // Multiple toggles between two frames cancel in pairs.
            if (!toggleEdits_.erase(key))
                toggleEdits_[key] = value;
        } else if (!external_)
            edits_.insert(i);
        Invalidate();
        if (onChecked)
            onChecked(i);
    }

  private:
    struct Column : Layout {
        ListView *owner;
        explicit Column(ListView *v) : owner(v) {}
        micula::Want Measure(const Room &) const override {
            return {Axis::Fill(), Axis::Content(owner->ContentHeight())};
        }
        void Arrange(const Room &, const RectF &) override {}
    };
    std::vector<std::unique_ptr<ListItem>> items_;
    std::unordered_map<int, int> positions_;
    std::unordered_set<int> selected_, checked_, edits_;
    ListSelectionMode mode_ = ListSelectionMode::Single;
    int count_ = 0, next_ = 0, current_ = -1, focus_ = -1, anchor_ = -1, version_ = 1, revision_ = 1;
    bool external_ = false, checks_ = false, variable_ = false;
    mutable VirtualRows rows_;
    mutable bool dirty_ = true;
    mutable float stride_ = 0;
    motion::Track density_{36}, checkSpace_{0};
    std::unordered_map<int, motion::Track> checkMotion_;
    static constexpr float checkSide_ = 20, checkGap_ = 12;
    float ContentInset() const { return 8 + (2 + checkSide_ + checkGap_) * checkSpace_.value; }
    int anchorRow_ = -1;

    float AnchorPosition() const {
        return rows_.Top(anchorRow_) + rows_.Height(anchorRow_) * .5f;
    }
    void StepDensity(float dt) {
        const float before = AnchorPosition();
        density_.Step(dt, motion::kFast);
        Build();
        const float shift = AnchorPosition() - before;
        extent = rows_.Extent();
        scroll = std::clamp(scroll + shift, 0.f, ScrollMax());
        // Keep the viewport, hit testing and scrollbar on the same frame. Only
        // the column changes geometry, so avoid arranging unrelated siblings.
        instant = true;
        Room room{};
        room.width = Width(rect);
        room.height = Height(rect);
        room.spec = &layout->spec;
        layout->Arrange(room, Rect(0, 0, room.width, room.height));
        if (shrink) InvalidateLayout();
    }
    float marker_ = 0;
    int markerTarget_ = -1;
    bool Valid(int i) const { return i >= 0 && i < count_; }
    bool Enabled(int i) const { return Valid(i) && (external_ ? !itemEnabled || itemEnabled(i) : At(i)->enabled); }
    std::wstring Name(int i) const {
        return external_ ? (itemText ? itemText(i) : std::wstring{}) : At(i)->text.Get(LanguageContext());
    }
    void Build() const {
        const float height = density_.Moving() ? density_.value : rowHeight;
        if (!dirty_ && stride_ == height)
            return;
        stride_ = height;
        if (external_ ? !itemHeight : !variable_)
            rows_.Reset(count_, height);
        else {
            if (dirty_) {
                rows_.Clear();
                for (int i = 0; i < count_; ++i) {
                    float h = external_ ? itemHeight(i) : At(i)->height;
                    if (h > 0)
                        rows_.Append(h);
                    else
                        rows_.AppendDefault();
                }
            }
            rows_.SetDefaultHeight(height);
        }
        dirty_ = false;
    }
    void Reindex(int first) {
        for (int i = first; i < count_; ++i)
            positions_[items_[i]->id] = i;
    }
    bool ValidMove(const Indices &from, int to) const {
        return !from.empty() && from.front() >= 0 && from.back() < count_ && to >= 0 &&
               to <= count_ - int(from.size()) &&
               std::adjacent_find(from.begin(), from.end(), std::greater_equal<int>()) == from.end();
    }
    void Changed() {
        density_.Set(rowHeight);
        ++revision_;
        visual_.clear();
        appearing_.clear();
        editingRows_ = false;
        checkMotion_.clear();
        shifting_ = false;
        first_ = last_ = -1;
        contextAt_ = 0;
        toggleEdits_.clear();
        ++version_;
        dirty_ = true;
        edits_.clear();
        marker_ = 0;
        down_ = lastKey_ = -1;
        InvalidateLayout();
    }
    template <class Map> void Reconcile(Map map) {
        auto convert = [&](int k) {
            int v = k < 0 ? -1 : map(k);
            return IndexOf(v) < 0 ? -1 : v;
        };
        auto update = [&](auto &keys) {
            std::unordered_set<int> result;
            for (int k : keys)
                if (int n = convert(k); n >= 0)
                    result.insert(n);
            keys.swap(result);
        };
        auto size = selected_.size();
        update(selected_);
        update(checked_);
        anchor_ = convert(anchor_);
        focus_ = convert(focus_);
        Changed();
        int target = convert(current_);
        if (size != selected_.size())
            Report(target >= 0 || selected_.empty() ? target : *selected_.begin(), ListSelectionReason::Removal);
        else
            current_ = target;
    }
    void Report(int key, ListSelectionReason reason) {
        int old = current_, a = IndexOf(old), b = IndexOf(key);
        current_ = key;
        markerTarget_ = b;
        float residual = marker_;
        marker_ = 0;
        ListOrder order = ListOrder::Unknown;
        if (a >= 0 && b >= 0 && a != b && reason != ListSelectionReason::Removal) {
            order = b < a ? ListOrder::Before : ListOrder::After;
            Build();
            if (placed && Animations() && !AccessibleMultiple())
                marker_ = residual + rows_.Top(a) - rows_.Top(b) + (rows_.Height(a) - rows_.Height(b)) * .5f;
        }
        Invalidate();
        if (onSelectionChanged)
            onSelectionChanged({old, key, order, reason});
    }

    float Offset() const { return content->placed ? content->drawn.top : -scroll; }
    int Hit(float x, float y) const {
        Build();
        if (!Inside(rect, x, y))
            return -1;
        if (editingRows_) {
            const float local = y - rect.top - Offset();
            auto order = VisibleEditRows();
            for (auto it = order.rbegin(); it != order.rend(); ++it) {
                const float top = VisualTop(*it);
                if (local >= top && local < top + rows_.Height(*it) && RowOpacity(*it) >= .5f)
                    return *it;
            }
            return -1;
        }
        int i = rows_.At(y - rect.top - Offset());
        return Valid(i) ? i : -1;
    }
    int down_ = -1;
    ListHitPart pressedPart_ = ListHitPart::Content, lastPart_ = ListHitPart::Content;
    int lastKey_ = -1;
    ListHitPart PartAt(int i, float x) const {
        if (Handle(i) && x >= rect.right - 52)
            return ListHitPart::DragHandle;
        if (checks_ && x >= rect.left + 12 && x < rect.left + 4 + ContentInset() - checkGap_ * .5f)
            return ListHitPart::CheckBox;
        return ListHitPart::Content;
    }

    void DispatchClick(MouseButton button, bool twice) {
        const auto pt = Cursor();
        const int i = down_, rev = revision_;
        const int previous = lastKey_;
        lastKey_ = -1;
        if (!Enabled(i) || Hit(pt.x, pt.y) != i || PartAt(i, pt.x) != pressedPart_)
            return;
        const int key = KeyAt(i);
        const auto part = pressedPart_;
        // Surface matches the widget. Within a list the two clicks must also
        // belong to the same item and the same part of that item.
        twice = twice && previous == key && lastPart_ == part;
        if (!twice && button == MouseButton::Left) {
            lastKey_ = key;
            lastPart_ = part;
        }
        auto result = ListClickResult::Default;
        if (onPreviewClick) {
            result = onPreviewClick({i, key, pt, button, part, mode_, twice, IsSelected(i), Checked(i)});
            if (result == ListClickResult::Handled || revision_ != rev || !Enabled(i) || KeyAt(i) != key)
                return;
        }
        const bool actions = result == ListClickResult::Default;
        if (button == MouseButton::Right) {
            if (actions && onContextRequested)
                onContextRequested(i, pt);
        } else if (part == ListHitPart::CheckBox) {
            // A double click on a check box is two toggles, never an invocation.
            if (checks_)
                SetChecked(i, !Checked(i));
        } else if (part == ListHitPart::Content) {
            if (!twice) {
                Choose(i, false);
                if (actions && rev == revision_ && onItemClick)
                    onItemClick(i);
            } else if (actions) {
                if (onItemDoubleClick)
                    onItemDoubleClick(i);
                else if (onInvoked)
                    onInvoked(i);
            }
        }
    }
    double contextAt_ = 0, typedAt_ = 0;
    std::wstring query_;
    ListTouchReorder TouchMode() const {
        if (touchReorder != ListTouchReorder::Auto)
            return touchReorder;
        return onContextRequested ? ListTouchReorder::SelectedHandle : ListTouchReorder::Hold;
    }
    bool Handle(int i) const {
        auto *w = surface();
        if (!w || !reorder || !(w->capture == this ? w->capturing == Surface::Hand::Finger : w->UsingTouch()))
            return false;
        return TouchMode() == ListTouchReorder::AlwaysHandle ||
               (TouchMode() == ListTouchReorder::SelectedHandle && IsSelected(i));
    }
    void Choose(int i, bool keyboard, bool spaceKey = false) {
        if (!Enabled(i))
            return;
        bool ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
        focus_ = KeyAt(i);
        if (mode_ == ListSelectionMode::None ||
            (keyboard && !spaceKey &&
             (mode_ == ListSelectionMode::Multiple || (AccessibleMultiple() && ctrl && !shift)))) {
            EnsureVisible(i);
            Invalidate();
            return;
        }
        Select(i, keyboard ? ListSelectionReason::Keyboard : ListSelectionReason::Pointer,
               shift && mode_ == ListSelectionMode::Extended, ctrl || mode_ == ListSelectionMode::Multiple);
    }

  public:
    bool Focusable() const override { return true; }
    bool TracksPointer() const override { return hover; }
    void OnFocus() override {
        if (focus_ < 0)
            for (int i = 0; i < count_; ++i)
                if (Enabled(i)) {
                    focus_ = KeyAt(i);
                    break;
                }
        if (ShowFocusRing())
            EnsureVisible(FocusedIndex());
    }
    bool AcceptsMouseButton(MouseButton b) const override {
        return b == MouseButton::Left || (b == MouseButton::Right && (onContextRequested || onPreviewClick));
    }
    void OnPress(float x, float y, MouseButton button) override {
        int i = Hit(x, y);
        contextAt_ = 0;
        down_ = Enabled(i) ? i : -1;
        if (down_ < 0)
            return;
        pressedPart_ = PartAt(i, x);
        if (button == MouseButton::Right || pressedPart_ == ListHitPart::CheckBox)
            return;
        const bool touch = surface() && surface()->capturing == Surface::Hand::Finger;
        const bool handle = pressedPart_ == ListHitPart::DragHandle;
        if (touch && onContextRequested && !handle && (!reorder || TouchMode() != ListTouchReorder::Hold))
            contextAt_ = MonotonicSeconds() + .5;
        if (reorder && !editingRows_ && (!external_ || onMoveRequested) &&
            (!touch || handle || TouchMode() == ListTouchReorder::Hold))
            ArmRow(i);
    }
    void OnPressCanceled() override {
        contextAt_ = 0;
        down_ = -1;
    }
    void OnRelease() override { contextAt_ = 0; }
    void OnClick(MouseButton button) override { DispatchClick(button, false); }
    void OnDoubleClick() override { DispatchClick(MouseButton::Left, true); }
    void OnActivate() override { OnKey(VK_SPACE); }
    bool OnChar(wchar_t c) override {
        if (!prefixSearch || c <= 32 || !count_ || GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_MENU) < 0)
            return false;
        double now = MonotonicSeconds();
        if (now - typedAt_ > .9)
            query_.clear();
        typedAt_ = now;
        if (query_.size() != 1 || query_[0] != c)
            query_ += c;
        int i = (std::max)(0, FocusedIndex() + int(query_.size() == 1)) % count_;
        for (int n = 0; n < count_; ++n, i = (i + 1) % count_) {
            if (!Enabled(i))
                continue;
            auto name = Name(i);
            if (name.size() >= query_.size() &&
                CompareStringOrdinal(name.data(), int(query_.size()), query_.data(), int(query_.size()), TRUE) ==
                    CSTR_EQUAL) {
                Choose(i, true);
                break;
            }
        }
        return true;
    }
    bool OnKey(WPARAM key) override {
        if (!count_)
            return false;
        Build();
        int i = FocusedIndex(), dir = 1;
        switch (key) {
        case VK_HOME:
            i = 0;
            break;
        case VK_END:
            i = count_ - 1;
            dir = -1;
            break;
        case VK_UP:
            dir = -1;
            i = i < 0 ? count_ - 1 : i - 1;
            break;
        case VK_DOWN:
            ++i;
            break;
        case VK_PRIOR:
        case VK_NEXT: {
            dir = key == VK_PRIOR ? -1 : 1;
            int page = rows_.At(rows_.Top((std::max)(0, i)) + dir * Height(rect));
            i = std::clamp(page == i ? i + dir : page, 0, count_ - 1);
            break;
        }
        case VK_RETURN:
            if (!onInvoked || !Enabled(i))
                return false;
            onInvoked(i);
            return true;
        case VK_SPACE:
            if (!Enabled(i))
                return false;
            if (checks_)
                SetChecked(i, !Checked(i));
            else
                Choose(i, true, true);
            return true;
        case VK_F10:
            if (GetKeyState(VK_SHIFT) >= 0)
                return false;
            [[fallthrough]];
        case VK_APPS:
            if (!onContextRequested || !Enabled(i))
                return false;
            onContextRequested(i, {rect.left + 12, rect.top + Offset() + rows_.Top(i + 1)});
            return true;
        case 'A': {
            if (GetKeyState(VK_CONTROL) >= 0 || !AccessibleMultiple())
                return false;
            int first = -1;
            for (int j = 0; j < count_; ++j)
                if (Enabled(j)) {
                    if (first < 0)
                        first = KeyAt(j);
                    selected_.insert(KeyAt(j));
                }
            Report(selected_.count(focus_) ? focus_ : first, ListSelectionReason::Keyboard);
            return true;
        }
        default:
            return false;
        }
        for (; Valid(i); i += dir)
            if (Enabled(i)) {
                Choose(i, true);
                break;
            }
        return true;
    }

  private:
    // A drag occupies a single slot, even for a disjoint selection. Only the
    // selected rows need an index. The remaining rows keep their relative order.
    struct Pickup {
        int source, revision, gap = -1;
        Indices from;
        std::vector<float> removed{0};
        int Original(int rank) const {
            int lo = 0, hi = int(from.size());
            while (lo < hi) {
                int mid = lo + (hi - lo) / 2;
                if (from[mid] - mid <= rank)
                    lo = mid + 1;
                else
                    hi = mid;
            }
            return rank + lo;
        }
    };
    Pickup *Sorting() const {
        auto *w = surface();
        auto *d = w ? w->DragSource() : nullptr;
        if (!d || d->visual != this || w->DragState()->phase != DragPhase::Dragging)
            return nullptr;
        auto *p = std::any_cast<std::shared_ptr<Pickup>>(&d->data);
        return p && (*p)->revision == revision_ ? p->get() : nullptr;
    }
    float CompactTop(const Pickup &s, int rank) const {
        int i = s.Original(rank);
        return rows_.Top(i) - s.removed[i - rank];
    }
    void ArmRow(int i) {
        auto s = std::make_shared<Pickup>();
        s->source = i;
        s->revision = revision_;
        LocalDrag d;
        d.data = s;
        d.axis = DragAxis::Vertical;
        d.touch = pressedPart_ == ListHitPart::DragHandle ? TouchDrag::Handle : TouchDrag::Hold;
        d.sourceOnly = true;
        d.relayout = true;
        d.autoScroll = autoScroll;
        d.currentBounds = [this, s] {
            Build();
            if (s->from.empty()) {
                s->from = IsSelected(s->source) ? Selection() : Indices{s->source};
                for (int i : s->from)
                    s->removed.push_back(s->removed.back() + rows_.Height(i));
            }
            auto box = surface()->DrawnBox(this);
            const float extent = rows_.Extent();
            if (extent <= Height(box)) {
                // The final insertion slot starts after the remaining rows.
                box.top += Offset();
                box.bottom = box.top + (extent - s->removed.back()) + rows_.Height(s->source);
            }
            return box;
        };
        auto box = surface()->DrawnBox(this);
        d.origin = Rect(box.left, box.top + Offset() + rows_.Top(i), Width(box), rows_.Height(i));
        d.valid = [this, s] { return reorder && revision_ == s->revision && Enabled(s->source); };
        d.feedback = [this, s](const Painter &p, const DragPosition &pos) {
            if (revision_ != s->revision)
                return;
            auto r = pos.preview;
            r.left += 4;
            r.right -= 4;
            auto bg = p.pal->flyoutBg;
            bg.a = .92f;
            p.PushClip(surface()->DrawnBox(this));
            p.FillRound(r, 5, bg);
            if (s->from.size() > 1) {
                auto badge = Rect(r.right - 44, r.top + 2, 40, Height(r) - 4);
                p.Text(std::to_wstring(s->from.size()), badge, p.font->body, p.pal->accent);
                r.right -= 44;
            }
            Draw(p, s->source, r, true);
            if (IsSelected(s->source))
                PaintSelectionMarker(p, r.left, (r.top + r.bottom) * .5f);
            p.PopClip();
        };
        ArmDrag(std::move(d));
    }

  public:
    std::optional<LocalDrop> QueryDrop(const LocalDrag &d, const DragPosition &pos) override {
        auto *s = Sorting();
        if (!s || !d.bounds)
            return {};
        Build();
        // Cancellation and rank use the viewport. The smaller drag bounds only
        // constrain the preview; blank space inside the list remains a valid drop.
        const auto box = surface()->DrawnBox(this);
        s->gap = -1;
        if ((dragBoundary == ListDragBoundary::CancelOutside && !Inside(box, pos.pointer.x, pos.pointer.y)) ||
            (dragBoundary == ListDragBoundary::CancelHorizontal &&
             (pos.pointer.x < box.left || pos.pointer.x > box.right)))
            return {};
        // Compare the preview's leading edge with the midpoint of each remaining row.
        // The gap is not part of this coordinate system, so it cannot move its own target.
        float point = pos.preview.top - box.top - Offset();
        int gap = 0, end = count_ - int(s->from.size());
        while (gap < end) {
            int mid = gap + (end - gap) / 2;
            if (point >= CompactTop(*s, mid) + rows_.Height(s->Original(mid)) * .5f)
                gap = mid + 1;
            else
                end = mid;
        }
        if ((canMove && !canMove(s->from, gap)) || revision_ != s->revision)
            return {};
        s->gap = gap;
        auto slot = Rect(box.left, box.top + Offset() + CompactTop(*s, gap), Width(box), rows_.Height(s->source));
        return LocalDrop{std::uint64_t(gap),
                         slot,
                         {slot.left, slot.top},
                         [this, from = s->from, gap, rev = revision_](const auto &, const auto &) {
                             const bool sameOrder = gap == from.front() &&
                                 from.back() - from.front() + 1 == static_cast<int>(from.size());
                             if (rev == revision_ && !sameOrder)
                                 Move(from, gap);
                         }};
    }

  private:
    struct Binding {
        Widget *widget = nullptr;
        bool bind = true;
        int key = -1;
    };
    std::unordered_map<int, Binding> active_;
    std::vector<Widget *> pool_;
    float previousTop_ = 0;
    bool downwards_ = true;
    int first_ = -1, last_ = -1, prepared_ = 0;
    std::unordered_map<int, float> visual_;
    std::unordered_map<int, motion::Track> appearing_;
    bool editingRows_ = false;
    bool shifting_ = false;

    struct RowEdit {
        std::unordered_map<int, float> tops;
        std::unordered_map<int, motion::Track> appearing;
    };

    float VisualTop(int i) const {
        auto it = visual_.find(i);
        return it == visual_.end() ? rows_.Top(i) : it->second;
    }

    float RowOpacity(int i) const {
        auto it = appearing_.find(i);
        return it == appearing_.end() ? 1.0f : it->second.value;
    }

    std::optional<RowEdit> CaptureRowEdit(int first, int removed, int inserted) const {
        if (!Animations() || !surface() || !content->placed || Height(rect) <= 0 || Sorting())
            return {};
        // The external model has already changed. Only the existing row geometry
        // is safe to read until its new item count has been installed.
        if (external_ && (dirty_ || rows_.Count() != count_)) return {};
        if (!external_) Build();
        if (!editingRows_ && rows_.Top(first) >= -Offset() + Height(rect)) return {};
        RowEdit snapshot;
        const auto save = [&](int old) {
            if (old >= first && old < first + removed) return;
            const int index = old < first ? old : old - removed + inserted;
            snapshot.tops.emplace(index, VisualTop(old));
            auto entry = appearing_.find(old);
            if (entry != appearing_.end()) snapshot.appearing.emplace(index, entry->second);
        };
        const auto visitBand = [&](float top) {
            for (int i = (std::max)(0, rows_.At(top)); i < count_ && rows_.Top(i) < top + Height(rect); ++i)
                save(i);
        };
        visitBand(-Offset());
        if (removed) visitBand(-Offset() + rows_.Top(first + removed) - rows_.Top(first));
        if (editingRows_)
            for (const auto &entry : visual_) save(entry.first);
        return snapshot;
    }

    void BeginRowEdit(std::optional<RowEdit> snapshot, int first, int inserted) {
        if (!snapshot) return;
        Build();
        const float top = -Offset();
        const float bottom = top + Height(rect);
        for (const auto &[i, y] : snapshot->tops) {
            const float goal = rows_.Top(i), height = rows_.Height(i);
            if (y != goal && (std::min)(y, goal) < bottom &&
                (std::max)(y, goal) + height > top)
                visual_.emplace(i, y);
        }
        appearing_ = std::move(snapshot->appearing);
        for (int i = (std::max)(first, rows_.At(top)); i < first + inserted && rows_.Top(i) < bottom; ++i) {
            const float y = rows_.Top(i);
            visual_[i] = y - (std::min)(8.0f, rows_.Height(i) * 0.25f);
            appearing_.try_emplace(i, 0.0f).first->second.To(1.0f);
        }
        editingRows_ = !visual_.empty() || !appearing_.empty();
    }

    Indices VisibleEditRows() const {
        Indices order;
        const float top = -Offset(), bottom = top + Height(rect);
        const int first = (std::max)(0, rows_.At(top));
        int end = first;
        while (end < count_ && rows_.Top(end) < bottom) order.push_back(end++);
        for (const auto &[i, y] : visual_)
            if ((i < first || i >= end) && y < bottom && y + rows_.Height(i) > top)
                order.push_back(i);
        std::sort(order.begin(), order.end());
        return order;
    }

    void StepRowEdit(float dt) {
        for (auto it = visual_.begin(); it != visual_.end();) {
            if (motion::Follow(it->second, rows_.Top(it->first), dt, layout->glideLag, layout->glideSnap))
                ++it;
            else
                it = visual_.erase(it);
        }
        for (auto it = appearing_.begin(); it != appearing_.end();) {
            if (it->second.Step(dt, motion::kFast))
                ++it;
            else
                it = appearing_.erase(it);
        }
        editingRows_ = !visual_.empty() || !appearing_.empty();
    }

    template <class F> void Visit(F visit) const {
        if (editingRows_) {
            for (int i : VisibleEditRows()) visit(i, VisualTop(i));
            return;
        }
        float top = -Offset();
        auto *s = Sorting();
        if (s && s->gap >= 0) {
            int n = count_ - int(s->from.size());
            auto y = [&](int rank) {
                return CompactTop(*s, rank) + (rank >= s->gap ? rows_.Height(s->source) : 0);
            };
            int lo = 0, hi = n;
            while (lo < hi) {
                int m = lo + (hi - lo) / 2;
                if (y(m) + rows_.Height(s->Original(m)) <= top)
                    lo = m + 1;
                else
                    hi = m;
            }
            for (int rank = lo; rank < n && y(rank) < top + Height(rect); ++rank)
                visit(s->Original(rank), y(rank));
        } else {
            for (int i = (std::max)(0, rows_.At(top)); i < count_ && rows_.Top(i) < top + Height(rect); ++i)
                if (!s || !std::binary_search(s->from.begin(), s->from.end(), i))
                    visit(i, rows_.Top(i));
        }
    }
    RectF Area(int i, RectF r, bool preview) const {
        return {r.left + ContentInset(), r.top, r.right - 12 - (!preview && Handle(i) ? 36.f : 0.f),
                r.bottom};
    }
    void Realize() {
        float top = -Offset(), h = Height(rect);
        int first = (std::max)(0, rows_.At(top)), last = (std::max)(0, rows_.At(top + h));
        if (last < count_ && rows_.Top(last) < top + h)
            ++last;
        if (h <= 0)
            last = first;
        if (first_ != first || last_ != last) {
            first_ = first;
            last_ = last;
            if (onVisibleRange)
                onVisibleRange(first, last);
            Build();
        }
        if (!createRow && !onPrepareRow && active_.empty())
            return;
        if (top != previousTop_)
            downwards_ = top > previousTop_;
        previousTop_ = top;
        int rev = revision_;
        Indices order;
        std::unordered_set<int> wanted;
        if (createRow || onPrepareRow)
            rows_.Predict(top, scroll, h, downwards_, preloadAhead, preloadBehind, [&](int i) {
                order.push_back(i);
                wanted.insert(i);
            });
        if (editingRows_ && (createRow || onPrepareRow))
            for (int i : VisibleEditRows())
                if (wanted.insert(i).second) order.push_back(i);
        auto *w = surface();
        for (auto it = active_.begin(); it != active_.end();) {
            auto *row = it->second.widget;
            if (prepared_ == rev && (wanted.count(it->first) || (row && w && row->Holds(w->capture)))) {
                ++it;
                continue;
            }
            if (row) {
                if (w && row->Holds(w->focused))
                    w->SetFocusTo(this);
                row->visible = false;
                if (w && row->Holds(w->capture))
                    Widget::Remove(row);
                else
                    pool_.push_back(row);
            }
            int key = it->second.key;
            it = active_.erase(it);
            if (onReleaseRow)
                onReleaseRow(key);
            if (rev != revision_)
                return;
        }
        prepared_ = rev;
        for (int i : order) {
            auto [it, fresh] = active_.try_emplace(i);
            auto &b = it->second;
            if (fresh) {
                b.key = KeyAt(i);
                if (onPrepareRow)
                    onPrepareRow(i);
                if (rev != revision_)
                    return;
                if (createRow) {
                    if (!pool_.empty()) {
                        b.widget = pool_.back();
                        pool_.pop_back();
                    } else if (auto *widget = createRow())
                        b.widget = Widget::Add(widget);
                }
            }
            auto *row = b.widget;
            if (!row)
                continue;
            bool bind = b.bind;
            if (bind) {
                b.bind = false;
                if (bindRow)
                    bindRow(*row, i);
                if (rev != revision_)
                    return;
            }
            Build();
            const float y = editingRows_ ? VisualTop(i) : rows_.Top(i);
            auto box = Area(i, Rect(4, y - top, Width(rect) - 8, rows_.Height(i)), false);
            row->visible = !Sorting() && Width(box) > 0;
            row->enabled = Enabled(i);
            bool resize =
                bind || !row->placed || Width(row->rect) != Width(box) || Height(row->rect) != Height(box);
            row->rect = row->drawn = box;
            row->placed = true;
            if (resize && w)
                ArrangeSubtree(row, w->fonts);
        }
        while (!pool_.empty() && pool_.size() > active_.size()) {
            Widget::Remove(pool_.back());
            pool_.pop_back();
        }
    }
    static void PaintSelectionMarker(const Painter &p, float left, float mid) {
        p.FillRound(Rect(left, mid - 8, 3, 16), 1.5f, p.pal->accent);
    }

    void Draw(const Painter &p, int i, RectF r, bool preview, bool hot = false) const {
        auto &c = *p.pal;
        bool sel = IsSelected(i),
             focusedRow = !preview && focus_ == KeyAt(i) && ShowFocusRing();
        auto fg = enabled && Enabled(i) ? c.textPrimary : c.textDisabled;
        float mid = (r.top + r.bottom) * .5f;
        if (!preview) {
            if (sel || hot) {
                auto bg = hot && pressed ? c.subtlePressed : c.subtleHover;
                if (hot)
                    bg.a *= sel ? 1.6f : hoverT;
                p.FillRound(r, 4, bg);
            }
            if (focusedRow)
                p.StrokeRound(r, 4, fg, 1.5f);
            if (separators)
                p.FillRound(Rect(r.left + 8, r.bottom - 1, Width(r) - 20, 1), 0, c.subtleHover);
            if (sel && AccessibleMultiple())
                PaintSelectionMarker(p, r.left, mid);
        }
        auto area = Area(i, r, preview);
        p.PushClip(r);
        if (!preview && Handle(i))
            for (int j = -1; j <= 1; ++j)
                p.FillRound(Rect(area.right + 11, mid + 4 * j - 1, 14, 2), 1, c.textSecondary);
        const float reveal = checkSpace_.value;
        if (reveal > 0 && Width(r) > 8) {
            // The check and the content share one moving edge, including
            // during reversal. Clip the leading side clear of the selection mark.
            const auto b = Rect(area.left - checkGap_ - checkSide_, mid - checkSide_ * .5f, checkSide_, checkSide_);
            const int key = KeyAt(i);
            const auto track = checkMotion_.find(key);
            const float k = track == checkMotion_.end() ? float(checked_.count(key)) : track->second.value;
            const bool live = enabled && Enabled(i);
            if (reveal < 1)
                p.PushClip({r.left + 8, r.top, r.right, r.bottom});
            detail::PaintCheckMark(p, b, k, live, c.controlBg, c.accent,
                                   live ? c.accentText : c.textDisabled, reveal);
            if (reveal < 1)
                p.PopClip();
        }
        auto it = active_.find(i);
        if (Width(area) > 0 &&
            (preview || it == active_.end() || !it->second.widget || !it->second.widget->visible)) {
            p.PushClip(area);
            if (onDrawItem)
                onDrawItem(p, {i, KeyAt(i), r, area, sel, hot, focusedRow, preview});
            else {
                if (auto *a = At(i)) {
                    if (a->icon) {
                        a->icon.Paint(p, Rect(area.left, mid - 8, 16, 16), fg, p.font->icon);
                        area.left += 24;
                    }
                    auto &tail = a->trailing.Get(LanguageContext());
                    if (!tail.empty() && Width(area) > 0) {
                        float width =
                            (std::min)(Width(area) * .5f, std::ceil(p.font->Measure(p.font->body, tail)) + 1.f);
                        p.Text(tail, Rect(area.right - width, r.top, width, Height(r)), p.font->body,
                               c.textSecondary);
                        area.right -= width + 8;
                    }
                    auto &sub = a->subtitle.Get(LanguageContext());
                    if (!sub.empty() && Width(area) > 0) {
                        p.Text(sub, {area.left, mid, area.right, r.bottom}, p.font->caption, c.textSecondary);
                        area.bottom = mid;
                    }
                }
                if (Width(area) > 0)
                    p.Text(Name(i), area, p.font->body, fg);
            }
            p.PopClip();
        }
        p.PopClip();
    }

  public:
    bool Animating() const override {
        if (density_.Moving() || checkSpace_.Moving() || !checkMotion_.empty() || marker_ || shifting_ ||
            editingRows_ || Sorting() || contextAt_ || ScrollView::Animating()) return true;
        if (external_ || dirty_ || onDrawItem || Width(rect) <= 8 || Height(rect) <= 0) return false;
        bool moving = false;
        Visit([&](int i, float y) {
            if (moving) return;
            const auto *item = At(i);
            if (!item || !item->icon.AnimationWanted()) return;
            const auto entry = active_.find(i);
            if (entry != active_.end() && entry->second.widget && entry->second.widget->visible) return;
            const auto row = Rect(rect.left+4, rect.top+Offset()+y, Width(rect)-8, rows_.Height(i));
            const auto area = Area(i,row,false);
            if (Width(area) <= 0) return;
            moving = item->icon.AnimatingIn(*this, [&] {
                return Rect(area.left, (row.top+row.bottom)*.5f-8, 16, 16);
            }, &area);
        });
        return moving;
    }
    void Tick(float dt) override {
        checkSpace_.Step(dt, motion::kFast);
        for (auto it = checkMotion_.begin(); it != checkMotion_.end();) {
            if (it->second.Step(dt, motion::kFast))
                ++it;
            else
                it = checkMotion_.erase(it);
        }
        if (density_.Moving())
            StepDensity(dt);
        ScrollView::Tick(dt);
        Build();
        motion::Follow(marker_, 0, dt, layout->glideLag, layout->glideSnap);
        auto pt = Cursor();
        if (editingRows_) {
            StepRowEdit(dt);
        } else if (Sorting() || !visual_.empty()) {
            std::unordered_map<int, float> next;
            shifting_ = false;
            Visit([&](int i, float y) {
                auto prev = visual_.find(i);
                float pos = prev == visual_.end() ? rows_.Top(i) : prev->second;
                if (motion::Follow(pos, y, dt, layout->glideLag, layout->glideSnap))
                    shifting_ = true;
                next[i] = pos;
            });
            if (Sorting() || shifting_)
                visual_.swap(next);
            else
                visual_.clear();
        }
        Realize();
        if (contextAt_ && (!pressed || MonotonicSeconds() >= contextAt_)) {
            contextAt_ = 0;
            int i = down_;
            down_ = -1;
            if (pressed && Enabled(i) && onContextRequested)
                onContextRequested(i, pt);
        }
    }
    void Paint(const Painter &p) override {
        if (Height(rect) <= 0 || Width(rect) <= 8)
            return;
        Build();
        p.PushClip(rect);
        // An idle window can repaint between ticks. Resolve the row against
        // this paint's column offset, even when the pointer has not moved.
        const auto pt = Cursor();
        const int hot = hover && enabled && !Sorting() ? Hit(pt.x, pt.y) : -1;
        int selectedRow = -1;
        Visit([&](int i, float y) {
            if (KeyAt(i) == current_)
                selectedRow = i;
            auto it = visual_.find(i);
            if (it != visual_.end())
                y = it->second;
            const auto row = Rect(rect.left + 4, rect.top + Offset() + y, Width(rect) - 8, rows_.Height(i));
            const float opacity = RowOpacity(i);
            if (opacity <= 0) return;
            if (opacity < 1)
                p.rt->PushLayer(D2D1::LayerParameters(row, nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                                     D2D1::IdentityMatrix(), opacity), nullptr);
            Draw(p, i, row, false, i == hot && Enabled(i));
            if (opacity < 1) p.rt->PopLayer();
        });
        if (!Sorting() && !AccessibleMultiple() && current_ >= 0) {
            // Never search the backing collection on a paint. A selected item
            // outside the viewport only needs a position while the mark moves.
            if (marker_ && selectedRow < 0)
                selectedRow = markerTarget_;
            if (Valid(selectedRow)) {
                float mid =
                    rect.top + Offset() + VisualTop(selectedRow) + rows_.Height(selectedRow) * .5f + marker_;
                PaintSelectionMarker(p, rect.left + 4, mid);
            }
        }
        p.PopClip();
    }

  private:
    std::unordered_map<int, bool> toggleEdits_;
    mutable std::wstring accessibleName_;

  public:
    int AccessibleType() const override { return UIA_ListControlTypeId; }
    bool AccessibleHierarchy() const override { return true; }
    int AccessibleStructureVersion() const override { return version_; }
    int AccessibleItems() const override { return count_; }
    int AccessibleKey(int i) const override { return KeyAt(i); }
    int AccessibleKeyAt(float x, float y) const override { return KeyAt(Hit(x, y)); }
    int AccessibleFocusedKey() const override { return focus_; }
    bool AccessibleMultiple() const override {
        return mode_ == ListSelectionMode::Multiple || mode_ == ListSelectionMode::Extended;
    }
    Indices AccessibleSelection() const override { return {selected_.begin(), selected_.end()}; }
    bool AccessibleFocusKey(int key) override {
        int i = IndexOf(key);
        if (!Enabled(i))
            return false;
        focus_ = key;
        EnsureVisible(i);
        Invalidate();
        return true;
    }
    bool AccessibleChangeSelection(int key, bool add) override {
        int i = IndexOf(key);
        if (!Enabled(i) || mode_ == ListSelectionMode::None)
            return false;
        if (IsSelected(i) == add)
            return true;
        if (!AccessibleMultiple()) {
            if (add && current_ >= 0)
                return false;
            if (!add) {
                selected_.clear();
                Report(-1, ListSelectionReason::Automation);
                return true;
            }
        }
        return Select(i, ListSelectionReason::Automation, false, true);
    }
    bool AccessibleSelect(int key) override { return Select(IndexOf(key), ListSelectionReason::Automation); }
    bool AccessibleScrollKey(int key) override {
        int i = IndexOf(key);
        if (i < 0)
            return false;
        EnsureVisible(i);
        return true;
    }
    bool AccessibleInvokeKey(int key) override {
        int i = IndexOf(key);
        if (!Enabled(i) || !onInvoked)
            return false;
        onInvoked(i);
        return true;
    }
    bool AccessibleToggleKey(int key) override {
        int i = IndexOf(key);
        if (!checks_ || !Enabled(i))
            return false;
        SetChecked(i, !Checked(i));
        return true;
    }
    void AccessibleSnapshot(HierarchySnapshot &out) const override {
        // External records may require I/O. Read their names only on explicit queries.
        if (external_)
            return;
        for (int i = 0; i < count_; ++i)
            out.Add(KeyAt(i), -1, -1, checks_ ? int(Checked(i)) : -1, Name(i).c_str());
    }
    bool AccessibleVirtualSource() const override { return external_; }
    std::vector<std::pair<int, bool>> TakeAccessibleToggles() override {
        std::vector<std::pair<int, bool>> result(toggleEdits_.begin(), toggleEdits_.end());
        toggleEdits_.clear();
        return result;
    }
    Indices TakeAccessibleChanges() override {
        Indices out(edits_.begin(), edits_.end());
        edits_.clear();
        return out;
    }
    int AccessibleRelative(int key, int dir) const override {
        if (key < 0) {
            if (dir == NavigateDirection_FirstChild)
                return KeyAt(0);
            if (dir == NavigateDirection_LastChild)
                return KeyAt(count_ - 1);
        }
        int i = IndexOf(key);
        if (i < 0)
            return -1;
        if (dir == NavigateDirection_NextSibling)
            return KeyAt(i + 1);
        if (dir == NavigateDirection_PreviousSibling)
            return KeyAt(i - 1);
        return -1;
    }
    bool AccessibleItem(int key, Item &it) const override {
        int i = IndexOf(key);
        if (i < 0)
            return false;
        Build();
        accessibleName_ = Name(i);
        it.name = accessibleName_.c_str();
        it.type = UIA_ListItemControlTypeId;
        it.enabled = Enabled(i);
        it.selected = IsSelected(i);
        it.index = mode_ == ListSelectionMode::None ? -1 : key;
        it.level = 1;
        it.siblings = count_;
        it.position = i + 1;
        it.invokable = bool(onInvoked);
        it.toggle = checks_ ? int(Checked(i)) : -1;
        float y = rect.top + Offset() + (editingRows_ ? VisualTop(i) : rows_.Top(i));
        it.box = {rect.left + 4, (std::max)(y, rect.top), rect.right - 4,
                  (std::min)(rect.bottom, y + rows_.Height(i))};
        it.onscreen = Height(it.box) > 0;
        if (!it.onscreen)
            it.box = {};
        return true;
    }
    Widget *AccessibleItemContent(int key) const override {
        auto it = active_.find(IndexOf(key));
        if (it == active_.end() || it->second.key != key)
            return nullptr;
        auto *row = it->second.widget;
        return row && row->AccessibleVisible() ? row : nullptr;
    }
    int AccessibleContentKey(const Widget *child) const override {
        for (auto &entry : active_)
            if (entry.second.widget == child)
                return entry.second.key;
        return -1;
    }
};
} // namespace micula
