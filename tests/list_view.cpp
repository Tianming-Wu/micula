#include <cstdio>
#include <cstdlib>
#include <micula/micula.h>

using namespace micula;
using Hand = Surface::Hand;
#define CHECK(expr)                                                                                               \
    do {                                                                                                          \
        if (!(expr)) {                                                                                            \
            std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr);                                               \
            std::exit(1);                                                                                         \
        }                                                                                                         \
    } while (0)

struct Scene : Surface {
    ListView *list;
    Scene() {
        content = std::make_unique<View>();
        content->host = this;
        content->rect = Rect(0, 0, 320, 240);
        list = content->Add(new ListView);
        list->rect = Rect(0, 0, 280, 180);
    }
    void Arrange() {
        Room room{};
        room.width = 280;
        room.height = 180;
        room.spec = &list->layout->spec;
        list->layout->Arrange(room, list->rect);
        list->layout->Glide(0);
    }
};

void Model() {
    Scene s;
    auto &l = *s.list;
    auto *a = l.Add(L"Alpha"), *b = l.Add(L"Bravo"), *c = l.Add(L"Charlie");
    l.Insert(0, L"Zero");
    b->height = 52;
    l.NotifyChanged(2);
    CHECK(l.ContentHeight() == 160);
    s.Arrange();
    CHECK(l.AccessibleKeyAt(20, 123) == b->id && l.AccessibleKeyAt(20, 124) == c->id);
    ListSelectionChanged last{};
    l.onSelectionChanged = [&](auto e) { last = e; };
    CHECK(l.Select(1) && l.OnKey(VK_DOWN) && last.previous == a->id && last.current == b->id &&
          last.order == ListOrder::After);
    CHECK(l.OnChar(L'c') && l.SelectedIndex() == 3);
    l.SetSelectionMode(ListSelectionMode::Extended);
    CHECK(l.Select(1, ListSelectionReason::Keyboard, true));
    CHECK(l.Selection() == ListView::Indices({1, 2, 3}));
    CHECK(l.Move({1, 3}, 0) && l.At(0) == a && l.At(1) == c && l.SelectedIndex() == 0);
    CHECK(!l.Move({2, 1}, 0) && !l.Move({0, 0}, 1));
    l.SetSelectionMode(ListSelectionMode::Single);
    CHECK(l.Selection() == ListView::Indices{0});
    l.Remove(0);
    CHECK(l.SelectedIndex() == -1 && last.reason == ListSelectionReason::Removal);
    l.SetSelectionMode(ListSelectionMode::None);
    CHECK(!l.Select(0) && l.OnKey(VK_HOME) && l.FocusedIndex() == 0);
}
void External() {
    Scene s;
    auto &l = *s.list;
    int reads = 0, prepared = 0, released = 0, first = -1, last = -1;
    l.itemText = [&](int i) {
        ++reads;
        return std::to_wstring(i);
    };
    l.onPrepareRow = [&](int) { ++prepared; };
    l.onReleaseRow = [&](int) { ++released; };
    l.onVisibleRange = [&](int a, int b) {
        first = a;
        last = b;
    };
    l.SetItemCount(1000000);
    s.Arrange();
    l.Tick(.02f);
    CHECK(l.ContentHeight() == 36000000 && prepared <= 16 && first == 0 && last == 5);
    Widget::HierarchySnapshot snap;
    l.AccessibleSnapshot(snap);
    CHECK(snap.entries.empty() && !reads);
    CHECK(l.Select(999999));
    l.Tick(.02f);
    CHECK(l.scroll == 35999820 && prepared < 40 && released > 0 && last == 1000000);
    CHECK(l.NotifyInserted(1, 2) && l.SelectedIndex() == 1000001);
    CHECK(l.NotifyMoved(1000001, 1) && l.SelectedIndex() == 1);
    CHECK(l.NotifyRemoved(0) && l.SelectedIndex() == 0);
    CHECK(l.NotifyRemoved(0) && l.SelectedIndex() == -1);
    std::vector<int> keys{42, 70, 96};
    l.keyAt = [&](int i) { return keys.at(i); };
    l.itemHeight = [](int i) { return i == 1 ? 50.f : 30.f; };
    l.SetItemCount(3);
    CHECK(l.ContentHeight() == 110);
    l.Select(1);
    l.SetChecked(1, true);
    std::swap(keys[0], keys[1]);
    l.SetItemCount(3);
    CHECK(l.SelectedIndex() == 0 && l.Checked(0));
    l.onMoveRequested = [&](auto from, int to) {
        std::swap(keys.at(from[0]), keys.at(to));
        l.NotifyMoved(from, to);
    };
    CHECK(l.Move(0, 2) && l.SelectedIndex() == 2);
}
void Automation() {
    Scene s;
    auto &l = *s.list;
    l.SetItemCount(1000);
    l.SetCheckBoxes(true);
    l.SetSelectionMode(ListSelectionMode::Multiple);
    s.Arrange();
    int called = -1;
    l.onInvoked = [&](int i) { called = i; };
    UiaElement root(&s, l.uid), a(&s, l.uid, 0), b(&s, l.uid, 999);
    CHECK(l.GetAccessibleRole() == AccessibleRole::List && l.AccessibleType() == UIA_ListControlTypeId);
    CHECK(l.AccessibleNeighbor(0, AccessibleDirection::NextSibling) == 1);
    Widget::Item row;
    CHECK(l.AccessibleItem(0, row) && row.GetAccessibleRole() == AccessibleRole::ListItem);
    VARIANT value{};
    CHECK(root.GetPropertyValue(UIA_AutomationIdPropertyId, &value) == S_OK && value.vt == VT_EMPTY);
    l.SetAutomationId(L"files");
    l.SetTips(L"Tip");
    CHECK(l.GetAccessibleDescription() == L"Tip");
    l.SetAccessibleDescription(L"Choose files");
    l.SetAccessibleName(L"Files");
    CHECK(root.GetPropertyValue(UIA_AutomationIdPropertyId, &value) == S_OK &&
          value.vt == VT_BSTR && std::wstring(value.bstrVal) == L"files");
    VariantClear(&value);
    CHECK(a.GetPropertyValue(UIA_AutomationIdPropertyId, &value) == S_OK && value.vt == VT_EMPTY);
    CHECK(root.GetPropertyValue(UIA_HelpTextPropertyId, &value) == S_OK &&
          value.vt == VT_BSTR && std::wstring(value.bstrVal) == L"Choose files");
    VariantClear(&value);
    CHECK(l.GetTips() == L"Tip");
    IUnknown *pattern = nullptr;
    for (auto id :
         {UIA_SelectionItemPatternId, UIA_InvokePatternId, UIA_TogglePatternId, UIA_ScrollItemPatternId}) {
        CHECK(b.GetPatternProvider(id, &pattern) == S_OK && pattern);
        pattern->Release();
        pattern = nullptr;
    }
    CHECK(a.Select() == S_OK && b.AddToSelection() == S_OK && l.Selection().size() == 2);
    CHECK(a.RemoveFromSelection() == S_OK && l.SelectedIndex() == 999);
    CHECK(b.Toggle() == S_OK && l.Checked(999));
    CHECK(b.Invoke() == S_OK && called == 999);
    CHECK(b.ScrollIntoView() == S_OK && l.scroll > 0);
    IRawElementProviderFragment *child = nullptr;
    CHECK(root.Navigate(NavigateDirection_FirstChild, &child) == S_OK && child);
    child->Release();
    CHECK(l.AccessibleRelative(0, NavigateDirection_NextSibling) == 1);
}
void Drag() {
    Scene h;
    auto &l = *h.list;
    l.reorder = true;
    auto *a = l.Add(L"A"), *b = l.Add(L"B"), *c = l.Add(L"C");
    l.Add(L"D");
    l.Add(L"E");
    h.Arrange();
    l.SetSelectionMode(ListSelectionMode::Extended);
    l.Select(0);
    l.Select(2, ListSelectionReason::Pointer, false, true);
    h.PressAt(70, 18, Hand::Mouse);
    h.MoveTo(70, 300, Hand::Mouse, true);
    CHECK(h.DragState() && h.DragState()->target);
    h.ReleaseAt(Hand::Mouse);
    CHECK(l.At(0) == b && l.At(3) == a && l.At(4) == c);
    CHECK(l.Selection() == ListView::Indices({3, 4}));
    l.dragBoundary = ListDragBoundary::CancelHorizontal;
    h.PressAt(70, 18, Hand::Mouse);
    h.MoveTo(320, 170, Hand::Mouse, true);
    CHECK(h.DragState() && !h.DragState()->target);
    h.ReleaseAt(Hand::Mouse);
    CHECK(l.At(0) == b);
    l.canMove = [](auto &, int) { return false; };
    CHECK(!l.Move(0, 2));
    l.onContextRequested = [](int, PointF) {};
    l.Select(0);
    h.NoteInput(InputSource::Touch);
    h.PressAt(245, 18, Hand::Finger);
    CHECK(h.DragSource() && h.DragSource()->touch == TouchDrag::Handle);
    h.CancelCapture();
    h.PressAt(80, 18, Hand::Finger);
    CHECK(!h.DragSource());
    h.CancelCapture();
}
void ShortDragBounds() {
    Scene h;
    auto &l = *h.list;
    l.reorder = true;
    l.dragBoundary = ListDragBoundary::CancelOutside;
    auto *first = l.Add(L"Only row");
    l.Select(0);
    int moves = 0;
    l.onMoved = [&](const auto &, int) { ++moves; };
    h.Arrange();
    h.PressAt(70, 18, Hand::Mouse);
    h.MoveTo(70, 150, Hand::Mouse, true);
    CHECK(h.DragState() && h.DragState()->target &&
          h.DragState()->preview.top == h.DragState()->origin.top);
    h.ReleaseAt(Hand::Mouse);
    CHECK(l.At(0) == first && l.IsSelected(0) && moves == 0);

    auto *second = l.Add(L"Tall row");
    second->height = 54;
    l.NotifyChanged(1);
    h.Arrange();
    const float lastTop = h.DrawnBox(&l).top + second->height;
    h.PressAt(70, 18, Hand::Mouse);
    h.MoveTo(70, 150, Hand::Mouse, true);
    CHECK(h.DragState() && h.DragState()->target &&
          h.DragState()->preview.top == lastTop && h.DragState()->target->bounds.top == lastTop);
    h.ReleaseAt(Hand::Mouse);
    CHECK(l.At(1) == first && l.IsSelected(1) && moves == 1);
}
void RowEditAnimation() {
    Scene h;
    auto &l = *h.list;
    const auto animationMode = AnimationsSetting();
    Animations(true);
    l.Add(L"A");
    const int lowerKey = l.Add(L"B")->id;
    h.Arrange();
    const auto top = [&](int key) {
        Widget::Item row;
        CHECK(l.AccessibleItem(key, row));
        return row.box.top;
    };
    const float initial = top(lowerKey);
    l.Insert(1, L"Inserted");
    CHECK(top(lowerKey) == initial);
    l.Tick(.02f);
    const float duringInsert = top(lowerKey);
    CHECK(duringInsert > initial && duringInsert < initial + l.rowHeight);
    CHECK(l.Remove(1) && top(lowerKey) == duringInsert);
    l.Tick(.02f);
    CHECK(top(lowerKey) > initial && top(lowerKey) < duringInsert);
    for (int frame = 0; frame < 60; ++frame) l.Tick(.016f);
    CHECK(top(lowerKey) == initial && !l.Animating());

    Scene e;
    auto &external = *e.list;
    external.SetItemCount(3);
    e.Arrange();
    CHECK(external.NotifyRemoved(0));
    Widget::Item row;
    CHECK(external.AccessibleItem(0, row) && row.box.top == external.rowHeight);
    external.Tick(.02f);
    CHECK(external.AccessibleItem(0, row) && row.box.top > 0 && row.box.top < external.rowHeight);
    Animations(false);
    external.Tick(.02f);
    CHECK(external.AccessibleItem(0, row) && row.box.top == 0);
    Animations(animationMode);
}
void ClickRouting() {
    Scene h;
    auto &l = *h.list;
    auto *a = l.Add(L"Action");
    l.Add(L"Wait");
    l.SetCheckBoxes(true);
    h.Arrange();
    int singles = 0, doubles = 0, invokes = 0, menus = 0;
    l.onItemClick = [&](int) { ++singles; };
    l.onItemDoubleClick = [&](int) { ++doubles; };
    l.onInvoked = [&](int) { ++invokes; };
    auto click = [&](float x, float y, MouseButton button = MouseButton::Left) {
        CHECK(h.PressAt(x, y, Hand::Mouse, button));
        h.ReleaseAt(Hand::Mouse, button);
    };
    ListClick seen{};
    auto policy = ListClickResult::Default;
    l.onPreviewClick = [&](const ListClick &e) {
        seen = e;
        return policy;
    };
    click(24, 18, MouseButton::Right);
    CHECK(seen.key == a->id && seen.index == 0 && seen.part == ListHitPart::CheckBox &&
          seen.button == MouseButton::Right && !l.Checked(0) && !seen.selected);
    l.onContextRequested = [&](int, PointF) { ++menus; };
    click(90, 18, MouseButton::Right);
    CHECK(seen.part == ListHitPart::Content && seen.point.x == 90 && menus == 1 && !l.IsSelected(0));
    policy = ListClickResult::Handled;
    click(24, 18, MouseButton::Right);
    click(24, 18);
    CHECK(!l.Checked(0) && menus == 1);
    click(90, 18);
    CHECK(!l.IsSelected(0) && !singles);
    policy = ListClickResult::Default;
    click(90, 54);
    click(90, 54);
    CHECK(singles == 1 && doubles == 1 && !invokes && seen.doubleClick && seen.selected);
    CHECK(l.OnKey(VK_RETURN) && invokes == 1 && l.AccessibleInvokeKey(a->id) && invokes == 2);
    policy = ListClickResult::StateOnly;
    l.SetSelectionMode(ListSelectionMode::Multiple);
    click(90, 18);
    click(90, 18);
    CHECK(l.IsSelected(0) && seen.mode == ListSelectionMode::Multiple && singles == 1 && doubles == 1);
    click(24, 18);
    click(24, 18);
    CHECK(seen.checked && !l.Checked(0) && seen.doubleClick && l.IsSelected(0));
    policy = ListClickResult::Default;
    h.PressAt(24, 18, Hand::Mouse);
    h.MoveTo(90, 18, Hand::Mouse, true);
    h.ReleaseAt(Hand::Mouse);
    CHECK(!l.Checked(0) && singles == 1);
    // The surface sees one widget even across a hit-region boundary.
    click(39.5f, 18);
    click(40.5f, 18);
    CHECK(l.Checked(0) && !seen.doubleClick && singles == 2 && doubles == 1);
    l.onPreviewClick = [&](const ListClick &e) {
        l.Remove(e.index);
        return ListClickResult::Default;
    };
    click(90, 18);
    CHECK(l.Count() == 1 && singles == 2);
}

void RapidChecks() {
    Animations(true);
    Scene h;
    auto &list = *h.list;
    list.Add(L"Action");
    list.SetCheckBoxes(true);
    int toggles = 0, invokes = 0, clicks = 0, changes = 0;
    list.onChecked = [&](int) { ++toggles; };
    list.onInvoked = [&](int) { ++invokes; };
    list.onItemClick = [&](int) { ++clicks; };
    auto *box = h.content->Add(new CheckBox(L"Reference", false, [&](bool) { ++changes; }));
    box->rect = box->drawn = Rect(0, 190, 200, 36);
    h.Arrange();
    auto click = [&](int x, int y) {
        h.PressAt(float(x), float(y), Hand::Mouse);
        h.ReleaseAt(Hand::Mouse);
    };
    click(24, 208);
    box->Tick(.03f);
    CHECK(changes == 1 && box->checked && box->checkT.value > 0);
    const float midway = box->checkT.value;
    click(24, 208);
    box->Tick(.03f);
    CHECK(!h.lastClickWidget && changes == 2 && !box->checked && box->checkT.value < midway);

    click(24, 18);
    list.Tick(.03f);
    CHECK(toggles == 1 && list.Checked(0));
    click(24, 18);
    CHECK(!h.lastClickWidget && toggles == 2 && !list.Checked(0));
    click(24, 18);
    click(24, 18);
    CHECK(toggles == 4 && !list.Checked(0) && !clicks && !invokes && list.SelectedIndex() == -1);
    click(90, 18);
    click(90, 18);
    CHECK(toggles == 4 && clicks == 1 && invokes == 1 && list.SelectedIndex() == 0);
    Animations(false);
}

void Density() {
    Scene h;
    auto &l = *h.list;
    l.SetItemCount(10000);
    h.Arrange();
    constexpr int first = 5495;
    const float top = first * 36.f + 5;
    Animations(true);
    auto verify = [&](int selected, int expected) {
        l.ClearSelection();
        if (selected >= 0)
            l.Select(selected);
        l.ScrollTo(top, false);
        // UIA clips partially visible bounds. Use full geometry to check the text center.
        auto center = [&] {
            return (expected + .5f) * (l.ContentHeight() / l.Count()) + l.content->drawn.top;
        };
        const float y = center();
        l.SetRowHeight(28);
        CHECK(l.Animating() && center() == y);
        l.Tick(.02f);
        CHECK(l.ContentHeight() < 360000 && l.ContentHeight() > 280000);
        CHECK(std::fabs(center() - y) < .05f && l.AccessibleKeyAt(80, y) == expected);
        CHECK(l.bar->extent == l.ContentHeight() && l.bar->value == l.scroll);
        for (int i = 0; i < 12; ++i) {
            l.Tick(.016f);
            CHECK(std::fabs(center() - y) < .05f);
        }
        CHECK(l.ContentHeight() == 280000);
        l.SetRowHeight(36, false);
    };
    verify(-1, first);
    verify(first + 3, first + 3);
    verify(first + 5, first); // Clipped at the bottom.
    verify(first + 42, first);
    l.Select(first + 2);
    l.ScrollTo(top, false);
    l.SetRowHeight(28);
    l.Tick(.02f);
    const float halfway = l.ContentHeight();
    l.SetRowHeight(36);
    CHECK(l.ContentHeight() == halfway);
    l.Tick(motion::kFast);
    CHECK(l.ContentHeight() == 360000 && std::fabs(l.scroll - top) < .05f);
    l.ScrollTo(l.ScrollMax(), false);
    l.SetRowHeight(28);
    l.Tick(motion::kFast);
    CHECK(l.scroll == l.ScrollMax());
    l.ScrollTo(0, false);
    l.SetRowHeight(36, false);
    l.SetRowHeight(28);
    l.Tick(motion::kFast);
    CHECK(l.scroll == 0);

    int measurements = 0;
    l.itemHeight = [&](int i) { ++measurements; return i % 2 ? 50.f : 0.f; };
    l.SetItemCount(10000);
    h.Arrange();
    l.Select(5001);
    l.ScrollTo(2500 * 78.f + 4, false);
    measurements = 0;
    l.SetRowHeight(36);
    for (int i = 0; i < 12; ++i) {
        l.Tick(.016f);
        Widget::Item row;
        CHECK(l.AccessibleItem(5001, row) && Height(row.box) == 50);
        CHECK(std::fabs(row.box.top - 24) < .05f && l.AccessibleKeyAt(80, 49) == 5001);
    }
    CHECK(measurements == 0 && l.ContentHeight() == 430000);
    Animations(false);
    l.SetRowHeight(28);
    CHECK(l.ContentHeight() == 390000 && std::fabs(l.scroll - (2500 * 78.f + 4)) < .05f);
}

void EdgeScroll() {
    DragAutoScroll cfg;
    CHECK(cfg.Speed(-200, 40) == 800 && cfg.Speed(20, 40) == 200);
    cfg.accelerateOutside = true;
    CHECK(cfg.Speed(40, 40) == 0 && cfg.Speed(20, 40) == 200 && cfg.Speed(0, 40) == 800);
    CHECK(cfg.Speed(-16, 40) == 800 && cfg.Speed(-48, 40) == 3200);
    CHECK(cfg.Speed(-80, 40) == 12800 && cfg.Speed(-112, 40) == 51200 && cfg.Speed(-999, 40) == 51200);

    Scene h;
    auto &l = *h.list;
    l.SetItemCount(10000);
    l.reorder = true;
    int moved = -1;
    l.onMoveRequested = [&](const auto &from, int to) {
        CHECK(from == ListView::Indices{9999});
        moved = to;
    };
    h.Arrange();
    l.EnsureVisible(9999, false);
    const float bottom = l.scroll;
    h.PressAt(70, 162, Hand::Mouse);
    h.MoveTo(70, -120, Hand::Mouse, true);
    h.Tick(.05f);
    CHECK(l.scroll == bottom - 40);
    h.CancelCapture();
    l.EnsureVisible(9999, false);
    l.autoScroll = cfg;
    h.PressAt(70, 162, Hand::Mouse);
    h.MoveTo(70, -120, Hand::Mouse, true);
    h.Tick(.05f);
    CHECK(l.scroll == bottom - 2560);
    h.MoveTo(70, -8, Hand::Mouse, true);
    h.Tick(.05f);
    CHECK(l.scroll == bottom - 2600);
    h.MoveTo(70, -120, Hand::Mouse, true);
    for (int frame = 0; frame < 145; ++frame) h.Tick(.05f);
    CHECK(l.scroll == 0);
    h.ReleaseAt(Hand::Mouse);
    CHECK(moved == 0);
    l.dragBoundary = ListDragBoundary::CancelOutside;
    h.PressAt(70, 18, Hand::Mouse);
    h.MoveTo(70, 300, Hand::Mouse, true);
    h.Tick(.05f);
    CHECK(l.scroll == 0);
    h.CancelCapture();
}

void Recycle() {
    Scene s;
    auto &l = *s.list;
    int created = 0, bound = 0;
    l.createRow = [&]() -> Widget * {
        ++created;
        return new Label(L"");
    };
    l.bindRow = [&](Widget &w, int i) {
        ++bound;
        static_cast<Label &>(w).SetText(std::to_wstring(i));
    };
    l.SetItemCount(10000);
    s.Arrange();
    l.Tick(.02f);
    CHECK(created > 0 && created == bound && l.AccessibleItemContent(0));
    auto *first = l.AccessibleItemContent(0);
    const int initial = bound;
    Animations(true);
    l.SetCheckBoxes(true);
    l.Tick(.02f);
    CHECK(first->drawn.left > 12 && first->drawn.left < 46);
    l.Tick(motion::kFast);
    CHECK(first->drawn.left == 46 && bound == initial);
    l.SetCheckBoxes(false);
    l.Tick(motion::kFast);
    CHECK(first->drawn.left == 12 && bound == initial);
    Animations(false);
    l.EnsureVisible(9999, false);
    l.Tick(.02f);
    CHECK(bound > created && created <= 20 && !l.AccessibleItemContent(0) && l.AccessibleItemContent(9999));
    l.NotifyChanged(9999);
    int old = bound;
    l.Tick(.02f);
    CHECK(bound == old + 1);
}
void Rendering() {
    struct TestWindow : Window {
        const wchar_t *ClassName() const override { return L"Micula.ListTest"; }
        const wchar_t *Title() const override { return L"List"; }
    } window;
    window.showCommand = SW_HIDE;
    CHECK(window.Create(500, 400, true, nullptr));
    using Microsoft::WRL::ComPtr;
    ComPtr<ID2D1DeviceContext> dc;
    CHECK(SUCCEEDED(Device().d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc)));
    ComPtr<ID2D1SolidColorBrush> brush;
    CHECK(SUCCEEDED(dc->CreateSolidColorBrush(Rgb(0), &brush)));
    Painter p{dc.Get(), brush.Get(), &window.fonts, &window.pal};
    auto size = D2D1::SizeU(280, 180);
    auto props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ComPtr<ID2D1Bitmap1> target, read;
    CHECK(SUCCEEDED(dc->CreateBitmap(size, nullptr, 0, &props, &target)));
    props.bitmapOptions = D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    CHECK(SUCCEEDED(dc->CreateBitmap(size, nullptr, 0, &props, &read)));
    Scene h;
    auto &t = *h.list;
    h.NoteInput(InputSource::Touch);
    t.reorder = true;
    t.touchReorder = ListTouchReorder::SelectedHandle;
    t.Add(std::wstring(256, L'M'), glyph::kFolder);
    for (int i = 0; i < 12; ++i)
        t.Add(L"child");
    t.Select(0);
    h.Arrange();
    auto paint = [&](bool drag) {
        dc->SetTarget(target.Get());
        dc->BeginDraw();
        dc->Clear(Rgb(0x000000));
        if (drag)
            h.DragSource()->feedback(p, *h.DragState());
        else
            t.Paint(p);
        CHECK(SUCCEEDED(dc->EndDraw()));
        dc->SetTarget(nullptr);
        CHECK(SUCCEEDED(read->CopyFromBitmap(nullptr, target.Get(), nullptr)));
    };
    // An idle WM_PAINT can follow a mouse message without an intervening Tick.
    int hot = -1;
    t.onDrawItem = [&](const Painter &, const ListRow &row) {
        if (row.hovered) hot = row.index;
    };
    h.MoveTo(80, 18, Hand::Mouse, false);
    t.Tick(.1f);
    paint(false);
    CHECK(hot == 0);
    h.PressAt(80, 18, Hand::Mouse, MouseButton::Right);
    h.ReleaseAt(Hand::Mouse, MouseButton::Right);
    h.MoveTo(80, 54, Hand::Mouse, false);
    hot = -1;
    paint(false);
    CHECK(hot == 1);
    t.content->drawn.top = -36;
    hot = -1;
    paint(false);
    CHECK(hot == 2);
    t.content->drawn.top = 0;
    t.onDrawItem = {};
    h.NoteInput(InputSource::Touch);
    paint(false);
    t.onDrawItem = [](const Painter &p, const ListRow &row) { p.Fill(row.rowRect, Rgb(0xff0000)); };
    paint(false);
    D2D1_MAPPED_RECT pixels{};
    CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &pixels)));
    auto red = [&](int x, int y) { return pixels.bits[y * pixels.pitch + x * 4 + 2]; };
    CHECK(red(200, 6) == 255 && red(242, 6) < 250 && red(242, 46) == 255);
    read->Unmap();
    // Measure the glyph ink independently of the system accent and theme.
    Animations(true);
    float inset = 0;
    t.onDrawItem = [&](const Painter &p, const ListRow &row) {
        if (row.index == 0) inset = row.contentRect.left;
        p.Fill(row.rowRect, Rgb(0xff0000));
    };
    t.SetCheckBoxes(true);
    t.SetChecked(0, true);
    paint(false);
    CHECK(inset == 12);
    t.Tick(.02f);
    paint(false);
    CHECK(inset > 12 && inset < 46);
    const float partial = inset;
    t.SetCheckBoxes(false);
    paint(false);
    CHECK(inset == partial);
    t.Tick(.02f);
    paint(false);
    CHECK(inset < partial && inset > 12);
    t.SetCheckBoxes(true);
    t.Tick(motion::kFast);
    paint(false);
    CHECK(inset == 46); // The 20 DIP check ends at x=34.

    auto palette = window.pal;
    window.pal.accent = Rgb(0);
    window.pal.accentText = Rgb(0xffffff);
    paint(false);
    CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &pixels)));
    int left = 34, right = 13;
    for (int y = 10; y < 26; ++y)
        for (int x = 15; x < 33; ++x)
            if (red(x, y) > 100) {
                left = (std::min)(left, x);
                right = (std::max)(right, x);
            }
    CHECK(right - left >= 10 && std::abs(left + right - 47) <= 2);
    read->Unmap();
    // The model toggles immediately. The visible fill follows the same
    // track as a standalone CheckBox, including a reversal during the fade.
    window.pal.controlBg = Rgb(0xff0000);
    auto fill = [&] {
        paint(false);
        CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &pixels)));
        int value = red(24, 11); // Sample above the glyph, inside the fill.
        read->Unmap();
        return value;
    };
    CheckBox reference(L"", true, {});
    auto compare = [&](float dt) {
        reference.Tick(dt);
        t.Tick(dt);
        CHECK(std::abs(fill() - (1.f - reference.checkT.value) * 255) <= 2);
    };
    window.pal.accentText = Rgb(0);
    reference.checked = false;
    t.SetChecked(0, false);
    CHECK(!t.Checked(0) && fill() == 0);
    compare(.03f);
    const int midway = fill();
    CHECK(midway > 0 && midway < 255);
    reference.checked = true;
    CHECK(t.AccessibleToggleKey(t.KeyAt(0)));
    CHECK(t.Checked(0) && fill() == midway);
    compare(.02f);
    CHECK(fill() < midway);
    compare(motion::kFast);
    reference.checked = false;
    t.SetChecked(0, false);
    compare(motion::kFast);
    CHECK(fill() == 255);
    reference.checked = true;
    t.SetChecked(0, true);
    compare(.03f);
    compare(motion::kFast);
    CHECK(fill() == 0);
    window.pal = palette;
    t.SetCheckBoxes(false);
    t.Tick(.02f);
    paint(false);
    CHECK(inset > 12 && inset < 46);
    t.Tick(motion::kFast);
    paint(false);
    CHECK(inset == 12 && t.Checked(0));
    Animations(false);
    // Move the drawn column without advancing the follower. The mark must move on this frame.
    const auto savedAccent = window.pal.accent;
    window.pal.accent = Rgb(0xff0000);
    t.content->drawn.top = -8;
    paint(false);
    CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &pixels)));
    CHECK(red(5, 6) > 240 && red(5, 22) < 240);
    read->Unmap();
    window.pal.accent = savedAccent;
    t.content->drawn.top = 0;
    h.PressAt(245, 18, Hand::Finger);
    h.MoveTo(245, 26, Hand::Finger, true);
    CHECK(h.DragSource() && h.DragState()->phase == DragPhase::Dragging);
    window.pal.accent = Rgb(0xff0000);
    paint(true);
    CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &pixels)));
    CHECK(red(120, 20) > 240);
    const auto &preview = h.DragState()->preview;
    const int middle = int((preview.top + preview.bottom) * .5f);
    CHECK(red(5, middle) > 240 && pixels.bits[middle * pixels.pitch + 5 * 4 + 1] < 15);
    read->Unmap();
    window.pal.accent = savedAccent;
    h.CancelCapture();
    if (uiaapi::Get().Ready()) {
        auto *large = window.EnsureContent()->Add(new ListView);
        int reads = 0;
        large->itemText = [&](int) {
            ++reads;
            return std::wstring(L"row");
        };
        large->SetItemCount(1000000);
        large->SetCheckBoxes(true);
        window.UiaAnnounce();
        CHECK(window.uiaSeen.at(large->uid).hierarchy.entries.capacity() == 0);
        large->Select(500000);
        large->SetChecked(2, true);
        window.UiaAnnounce();
        auto &seen = window.uiaSeen.at(large->uid);
        CHECK(seen.reused && seen.selection == std::vector<int>{500000} && seen.toggles.size() == 1);
        CHECK(seen.toggles.front().first == 2 && seen.toggles.front().second);
        large->SetChecked(2, false);
        large->SetChecked(2, true);
        window.UiaAnnounce();
        CHECK(window.uiaSeen.at(large->uid).toggles.empty() && reads < 10);
    }
    DestroyWindow(window.hwnd);
}
int main() {
    platform::InputScope input({});
    Rendering();
    Animations(false);
    Model();
    External();
    Automation();
    Drag();
    ShortDragBounds();
    RowEditAnimation();
    ClickRouting();
    RapidChecks();
    Density();
    EdgeScroll();
    Recycle();
}
