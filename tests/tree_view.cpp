#include <micula/micula.h>
#include <cstdio>
#include <cstdlib>

using namespace micula;
using Hand = Surface::Hand;
#define CHECK(expr)                                                                                                \
    do {                                                                                                           \
        if (!(expr)) {                                                                                             \
            std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr);                                                \
            std::exit(1);                                                                                          \
        }                                                                                                          \
    } while (0)

struct Scene : Surface {
    TreeView *tree;
    Scene() {
        content = std::make_unique<View>();
        content->host = this;
        content->rect = Rect(0, 0, 320, 240);
        tree = content->Add(new TreeView);
        tree->rect = Rect(0, 0, 280, 180);
    }
    void Arrange() {
        Room room{};
        room.width = 280;
        room.height = 180;
        room.spec = &tree->layout->spec;
        tree->layout->Arrange(room, tree->rect);
        tree->layout->Glide(0);
    }
};

void Model() {
    Scene host;
    auto &t = *host.tree;
    auto *a = t.Add(L"A"), *b = t.Add(L"B");
    auto *x = a->Add(L"x"), *y = a->Add(L"y");
    auto *z = x->Add(L"z", {}, 42);
    CHECK(t.AccessibleItems() == 2 && std::any_cast<int>(z->data) == 42);
    TreeSelectionChanged e{};
    t.onSelectionChanged = [&](auto change) { e = change; };
    t.Select(z);
    CHECK(a->Expanded() && x->Expanded() && t.AccessibleItems() == 5);
    CHECK(t.CompareOrder(z->id, y->id) == TreeOrder::Before);
    t.OnKey(VK_DOWN);
    CHECK(t.Selected() == y && e.order == TreeOrder::After && e.reason == TreeSelectionReason::Keyboard);
    t.OnKey(VK_LEFT);
    CHECK(t.Selected() == a && e.order == TreeOrder::Before);
    t.Select(z);
    x->Collapse();
    CHECK(t.FocusedNode() == x && t.Selected() == x && e.reason == TreeSelectionReason::Collapse);
    CHECK(!t.Move(a, z, 0));
    CHECK(t.Move(x, b, 0) && b->Expanded() && t.Selected() == x);
    CHECK(t.AccessibleRelative(x->id, NavigateDirection_Parent) == b->id);
    int old = x->id;
    t.Remove(x);
    CHECK(t.Selected() == b && e.previous == old && e.order == TreeOrder::Before &&
          e.reason == TreeSelectionReason::Removal);
    CHECK(!t.Find(old) && b->Leaf() && !b->Expanded());
    t.Clear();
    CHECK(t.Add(L"new")->id > old && !t.Selected());
}

void Automation() {
    Scene host;
    auto &t = *host.tree;
    UiaElement root(&host, t.uid);
    IUnknown *pattern = nullptr;
    CHECK(root.GetPatternProvider(UIA_SelectionPatternId, &pattern) == S_OK && pattern);
    pattern->Release();
    auto *a = t.Add(L"A"), *b = t.Add(L"B"), *x = a->Add(L"x");
    UiaElement parent(&host, t.uid, a->id), child(&host, t.uid, x->id);
    CHECK(parent.Expand() == S_OK);
    IRawElementProviderFragment *f = nullptr;
    CHECK(root.Navigate(NavigateDirection_FirstChild, &f) == S_OK && f);
    IRawElementProviderFragment *g = nullptr;
    CHECK(f->Navigate(NavigateDirection_FirstChild, &g) == S_OK && g);
    f->Release();
    g->Release();
    ExpandCollapseState state{};
    CHECK(child.get_ExpandCollapseState(&state) == S_OK && state == ExpandCollapseState_LeafNode);
    CHECK(child.Select() == S_OK && t.Selected() == x);
    CHECK(t.Move(x, b, 0));
    CHECK(child.Select() == S_OK && t.Selected() == x);
    CHECK(child.Navigate(NavigateDirection_Parent, &g) == S_OK && g);
    SAFEARRAY *id = nullptr;
    CHECK(g->GetRuntimeId(&id) == S_OK);
    LONG i = 2;
    int key = 0;
    SafeArrayGetElement(id, &i, &key);
    SafeArrayDestroy(id);
    g->Release();
    CHECK(key == b->id);
    CHECK(child.RemoveFromSelection() == S_OK && !t.Selected());
    t.Remove(x);
    CHECK(child.Select() == UIA_E_ELEMENTNOTAVAILABLE);
}

void Drag() {
    Scene h;
    auto &t = *h.tree;
    t.reorderMode = TreeReorderMode::Siblings;
    auto *a = t.Add(L"A"), *b = t.Add(L"B"), *c = t.Add(L"C");
    h.Arrange();
    h.PressAt(70, 18, Hand::Mouse);
    h.MoveTo(70, 300, Hand::Mouse, true);
    CHECK(h.DragState() && h.DragState()->target && Height(h.DragState()->origin) == 36);
    h.ReleaseAt(Hand::Mouse);
    CHECK(t.AccessibleKey(0) == b->id && t.AccessibleKey(2) == a->id);
    t.dragBoundary = TreeDragBoundary::CancelHorizontal;
    h.PressAt(70, 18, Hand::Mouse);
    h.MoveTo(320, 170, Hand::Mouse, true);
    CHECK(h.DragState() && !h.DragState()->target);
    h.ReleaseAt(Hand::Mouse);
    CHECK(t.AccessibleKey(0) == b->id);
    for (int i = 0; i < 100; ++i)
        b->Add(L"child");
    b->Expand();
    h.Arrange();
    h.PressAt(70, 18, Hand::Mouse);
    h.MoveTo(70, 170, Hand::Mouse, true);
    h.Arrange();
    CHECK(t.extent == 108 && b->Expanded());
    h.CancelCapture();
    h.Arrange();
    CHECK(t.extent == 103 * 36 && t.AccessibleKey(102) == a->id);
    t.reorderMode = TreeReorderMode::Hierarchy;
    h.PressAt(70, 54, Hand::Mouse);
    h.MoveTo(70, 178, Hand::Mouse, true);
    h.Tick(.016f);
    h.Arrange();
    float y = t.scroll;
    h.Tick(.016f);
    CHECK(y > 0 && t.scroll > y);
    h.CancelCapture();
    CHECK(c->Parent() == nullptr);
}

void Hierarchy() {
    Scene h;
    auto &t = *h.tree;
    auto *a = t.Add(L"A"), *b = t.Add(L"B"), *c = t.Add(L"C");
    t.reorderMode = TreeReorderMode::Hierarchy;
    h.Arrange();
    auto drag = [&](float y) {
        h.PressAt(80, 18, Hand::Mouse);
        h.MoveTo(80, y, Hand::Mouse, true);
        h.ReleaseAt(Hand::Mouse);
    };
    t.canMove = [](auto &, auto *, int) { return false; };
    drag(54);
    CHECK(t.At(0) == a && !a->Parent());
    t.canMove = {};
    drag(54);
    CHECK(t.At(0) == b && t.At(1) == c && a->Parent() == b && b->Expanded());
    CHECK(a->SiblingIndex() == 0 && c->SiblingIndex() == 1);
    CHECK(t.Move(a, nullptr, 0));
    drag(69);
    CHECK(t.At(0) == b && t.At(1) == a && !a->Parent());
    CHECK(a->SiblingIndex() == 1 && c->SiblingIndex() == 2);
}

void InsideDrop() {
    Scene h;
    auto &t = *h.tree;
    t.reorderMode = TreeReorderMode::Hierarchy;
    auto *root = t.Add(L"Root");
    auto *folder = root->Add(L"2026");
    auto *first = folder->Add(L"First");
    auto *second = folder->Add(L"Second");
    auto *other = t.Add(L"Other");
    t.ExpandAll();
    h.Arrange();
    h.PressAt(80, 90, Hand::Mouse);
    for (float y : {80.f, 72.f, 71.f, 65.f, 54.f}) {
        h.MoveTo(80, y, Hand::Mouse, true);
        CHECK(h.DragState()->target && h.DragState()->target->bounds.top == 72);
    }
    h.ReleaseAt(Hand::Mouse);
    CHECK(first->Parent() == folder && t.At(0, folder) == first);
    h.PressAt(80, 162, Hand::Mouse);
    h.MoveTo(80, 54, Hand::Mouse, true);
    CHECK(h.DragState()->target && h.DragState()->target->bounds.top == 72);
    h.ReleaseAt(Hand::Mouse);
    CHECK(t.At(0, folder) == other && t.At(1, folder) == first && t.At(2, folder) == second);
}

void DragSources() {
    Scene h;
    auto &t = *h.tree;
    auto *action = t.Add(L"Action"), *branch = t.Add(L"Otherwise");
    branch->Add(L"Existing");
    t.reorderMode = TreeReorderMode::Hierarchy;
    t.canDrag = [branch](const TreeNode &n) { return &n != branch; };
    h.Arrange();
    h.PressAt(80, 54, Hand::Mouse);
    CHECK(!h.DragSource());
    h.MoveTo(80, 18, Hand::Mouse, true);
    CHECK(!h.DragState());
    h.CancelCapture();
    h.PressAt(80, 54, Hand::Mouse);
    h.ReleaseAt(Hand::Mouse);
    CHECK(t.Selected() == branch);
    h.PressAt(18, 54, Hand::Mouse);
    h.ReleaseAt(Hand::Mouse);
    CHECK(branch->Expanded());
    branch->Collapse();
    h.Arrange();
    h.NoteInput(InputSource::Touch);
    for (auto mode : {TreeTouchReorder::Hold, TreeTouchReorder::SelectedHandle, TreeTouchReorder::AlwaysHandle}) {
        t.touchReorder = mode;
        h.PressAt(mode == TreeTouchReorder::Hold ? 80.f : 245.f, 54, Hand::Finger);
        CHECK(!h.DragSource());
        h.CancelCapture();
    }
    t.touchReorder = TreeTouchReorder::Hold;
    h.PressAt(80, 18, Hand::Finger);
    CHECK(h.DragSource() && h.DragSource()->touch == TouchDrag::Hold);
    h.CancelCapture();
    h.PressAt(80, 18, Hand::Mouse);
    h.MoveTo(80, 54, Hand::Mouse, true);
    h.ReleaseAt(Hand::Mouse);
    CHECK(action->Parent() == branch && branch->Expanded());
}

void Touch() {
    Scene h;
    auto &t = *h.tree;
    t.reorderMode = TreeReorderMode::Siblings;
    auto *a = t.Add(L"A");
    t.Add(L"B");
    h.Arrange();
    int changes = 0;
    h.onInputSourceChanged = [&](InputSource) { ++changes; };
    h.NoteInput(InputSource::Touch);
    h.NoteInput(InputSource::Touch);
    h.NoteInput(InputSource::Keyboard);
    CHECK(h.UsingTouch() && changes == 2);
    CHECK(t.TouchMode() == TreeTouchReorder::Hold);
    t.onContextRequested = [](auto &, PointF) {};
    CHECK(t.TouchMode() == TreeTouchReorder::SelectedHandle);
    t.Select(a);
    h.PressAt(245, 18, Hand::Finger);
    CHECK(h.DragSource() && h.DragSource()->touch == TouchDrag::Handle);
    h.CancelCapture();
    h.PressAt(80, 18, Hand::Finger);
    CHECK(!h.DragSource());
    h.CancelCapture();
}

void SnapshotChanges(Window &window) {
    if (!uiaapi::Get().Ready())
        return;
    struct CountingNav : SideNav {
        mutable int queries = 0;
        bool AccessibleItem(int i, Item &item) const override {
            ++queries;
            return SideNav::AccessibleItem(i, item);
        }
    };
    auto *nav = window.EnsureContent()->Add(new CountingNav);
    nav->items = {NavItem::Heading(L"Group"), {glyph::kHome, L"First"}};
    nav->footer = {NavItem::Heading(L"Footer"), {glyph::kSettings, L"Settings"}};
    nav->selected = 1;
    window.UiaAnnounce();
    CHECK(nav->AccessibleItems() == 4 && window.uiaSeen.at(nav->uid).selection == std::vector<int>{3});
    nav->selected = 0;
    window.UiaAnnounce();
    CHECK(window.uiaSeen.at(nav->uid).selection == std::vector<int>{1});
    // A listener may query the changed row in response to its notification.
    nav->queries = 0;
    window.UiaAnnounce();
    CHECK(nav->queries == 0);
    auto &tree = *window.EnsureContent()->Add(new TreeView);
    tree.checkMode = TreeCheckMode::Independent;
    auto *parent = tree.Add(L"Root");
    auto *a = parent->Add(L"A"), *b = parent->Add(L"B");
    auto *last = tree.Add(L"Last");
    parent->Expand();
    auto verify = [&](bool reused) {
        window.UiaAnnounce();
        const auto &seen = window.uiaSeen.at(tree.uid);
        CHECK(seen.reused == reused);
        CHECK(int(seen.hierarchy.entries.size()) == tree.VisibleCount());
        for (int i = 0; i < tree.VisibleCount(); ++i) {
            auto *node = tree.VisibleAt(i);
            const auto &entry = seen.hierarchy.entries[i];
            Widget::Item item;
            CHECK(tree.AccessibleItem(node->id, item));
            CHECK(entry.key == node->id && entry.parent == (node->Parent() ? node->Parent()->id : -1));
            CHECK(entry.toggle == item.toggle && entry.expanded == item.expanded);
            CHECK(node->GetText() == seen.hierarchy.names.c_str() + entry.name);
        }
    };
    verify(false);
    a->SetHeight(48);
    verify(true);
    a->SetText(L"Intermediate");
    a->SetText(L"Longer title");
    a->SetChecked(true);
    verify(true);
    a->SetChecked(false);
    verify(true);
    tree.checkMode = TreeCheckMode::Cascade;
    verify(false);
    b->SetChecked(true);
    verify(true);
    CHECK(parent->Checked() == TreeCheck::Mixed);
    a->SetChecked(true);
    verify(true);
    CHECK(parent->Checked() == TreeCheck::On);
    tree.checkMode = TreeCheckMode::Independent;
    verify(false);
    auto *added = tree.Insert(parent, 1, L"Inserted");
    last->SetText(L"Renamed");
    verify(false);
    tree.Remove(added);
    b->SetChecked(true);
    verify(false);
    CHECK(tree.Move(b, parent, 0));
    verify(false);
    parent->Collapse();
    verify(false);
    parent->Expand();
    verify(false);
    tree.Select(a);
    verify(true);
    for (int i = 0; i < 20; ++i) {
        a->SetText(std::wstring(100, wchar_t(L'a' + i)));
        window.UiaAnnounce();
        auto &snapshot = window.uiaSeen.at(tree.uid).hierarchy;
        CHECK(snapshot.names.size() < 600);
        CHECK(a->GetText() == snapshot.names.c_str() + snapshot.entries[2].name);
    }
    tree.Clear();
    verify(false);
    tree.checkMode = TreeCheckMode::Cascade;
    auto *bulk = tree.Add(L"Bulk");
    for (int i = 0; i < 1100; ++i) bulk->Add(L"Child");
    bulk->Expand();
    verify(false);
    bulk->SetChecked(true);
    verify(false);
}

void Rendering() {
    struct TestWindow : Window {
        const wchar_t *ClassName() const override { return L"Micula.TreeTest"; }
        const wchar_t *Title() const override { return L"Tree"; }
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
    auto &t = *h.tree;
    h.NoteInput(InputSource::Touch);
    t.reorderMode = TreeReorderMode::Siblings;
    t.touchReorder = TreeTouchReorder::SelectedHandle;
    auto *a = t.Add(std::wstring(256, L'M'), glyph::kFolder);
    for (int i = 0; i < 12; ++i)
        a->Add(L"child");
    a->Expand();
    t.Select(a);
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
    paint(false);
    t.onDrawContent = [](const Painter &p, const TreeRowContext &row) { p.Fill(row.rowRect, Rgb(0xff0000)); };
    paint(false);
    D2D1_MAPPED_RECT pixels{};
    CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &pixels)));
    auto red = [&](int x, int y) { return pixels.bits[y * pixels.pitch + x * 4 + 2]; };
    CHECK(red(200, 6) == 255 && red(242, 6) < 250 && red(242, 46) == 255);
    read->Unmap();
    t.canDrag = [a](const TreeNode &n) { return &n != a; };
    paint(false);
    CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &pixels)));
    CHECK(red(242, 6) == 255);
    read->Unmap();
    t.canDrag = {};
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
    paint(true);
    CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &pixels)));
    CHECK(red(120, 60) > red(120, 174) && red(120, 174) > 0);
    read->Unmap();
    // A contrasting outline makes an unintended divider visible at the root/body seam.
    t.previewStroke = true;
    const auto stroke = window.pal.flyoutStroke;
    window.pal.flyoutStroke = Rgb(0xff0000);
    paint(true);
    CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &pixels)));
    CHECK(red(12, 43) < 245 && red(12, 44) < 245 && red(12, 8) > 245);
    read->Unmap();
    window.pal.flyoutStroke = stroke;
    h.CancelCapture();

    h.NoteInput(InputSource::Mouse);
    t.reorderMode = TreeReorderMode::Hierarchy;
    h.PressAt(80, 90, Hand::Mouse);
    h.MoveTo(80, 18, Hand::Mouse, true);
    CHECK(h.DragState()->target && h.DragState()->target->bounds.top == 36);
    paint(true);
    CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ, &pixels)));
    CHECK(red(120, 18) == 255 && red(120, 54) == 0);
    read->Unmap();
    RectF drawn{};
    int depth = -1;
    t.onDrawContent = [&](const Painter &, const TreeRowContext &row) {
        if (row.preview) {
            drawn = row.rowRect;
            depth = row.depth;
        }
    };
    // Cross inside, before and after zones in both directions without snapping.
    for (int y = 18; y <= 162; ++y) {
        h.MoveTo(80, float(y), Hand::Mouse, true);
        h.Tick(.016f);
        paint(true);
        CHECK(drawn.top == y - 18 && depth == 1);
    }
    for (int y = 162; y >= 18; --y) {
        h.MoveTo(80, float(y), Hand::Mouse, true);
        paint(true);
        CHECK(drawn.top == y - 18 && depth == 1);
    }
    h.CancelCapture();
    SnapshotChanges(window);
    DestroyWindow(window.hwnd);
}

void Motion() {
    Scene h;
    auto &t = *h.tree;
    auto *a = t.Add(L"A");
    a->Add(L"1");
    a->Add(L"2");
    auto *b = t.Add(L"B");
    h.Arrange();
    t.placed = true;
    t.drawn = t.rect;
    Animations(true);
    a->Expand();
    t.Tick(.02f);
    Widget::Item item;
    CHECK(t.AccessibleItem(b->id, item));
    float y = item.box.top;
    CHECK(y > 36 && y < 108);
    a->Collapse();
    CHECK(t.AccessibleItem(b->id, item) && std::fabs(y - item.box.top) < .01f);
    t.Tick(.01f);
    CHECK(t.AccessibleItem(b->id, item) && item.box.top < y);
    a->Expand();
    for (int i = 0; i < 60; ++i)
        t.Tick(.016f);
    CHECK(t.AccessibleItem(b->id, item) && item.box.top == 108);
    Animations(false);
}

void Virtualization() {
    VirtualRows gallery;
    gallery.Reset(1700, 100);
    CHECK(gallery.Extent() == 170000 && gallery.At(170000) == 1700);
    std::vector<int> visited;
    gallery.Predict(500, 150000, 200, false, 2, .5f, [&](int i) { visited.push_back(i); });
    CHECK((visited == std::vector<int>{5, 6, 1500, 1501, 4, 3, 2, 1, 7}));
    visited.clear();
    gallery.Predict(500, 600, 200, true, 1, 0, [&](int i) { visited.push_back(i); });
    CHECK((visited == std::vector<int>{5, 6, 7, 8}));
    Scene h;
    auto &t = *h.tree;
    int prepared = 0, released = 0;
    std::unordered_set<int> live;
    t.onPrepareRow = [&](TreeNode &n) {
        CHECK(live.insert(n.id).second);
        ++prepared;
    };
    t.onReleaseRow = [&](int key) {
        CHECK(live.erase(key) == 1);
        ++released;
    };
    t.createRow = [](TreeNode &) { return new View; };
    t.rowHeight = 30;
    auto *group = t.Add(L"Gallery");
    for (int i = 0; i < 10000; ++i) {
        auto *n = group->Add(std::to_wstring(i));
        if (i % 2)
            n->SetHeight(50);
    }
    CHECK(t.ContentHeight() == 30 && t.VisibleCount() == 1);
    group->Expand();
    CHECK(t.ContentHeight() == 400030 && t.VisibleCount() == 10001);
    h.Arrange();
    h.Tick(.016f);
    CHECK(prepared > 5 && prepared < 20 && t.RealizedCount() == prepared);
    CHECK(t.AccessibleKeyAt(80, 61) == t.At(1, group)->id);
    t.ScrollTo(300000, true);
    h.Tick(.016f);
    CHECK(t.IsRealized(t.At(7500, group)->id) && !t.IsRealized(t.At(4500, group)->id));
    CHECK(prepared < 35);
    h.Arrange();
    h.Tick(.016f);
    CHECK(released > 0 && t.RealizedCount() < 22);
    CHECK(t.children.size() == live.size() + 2);
    t.At(0, group)->SetHeight(60);
    t.At(1, group)->SetHeight(70);
    CHECK(t.scroll == 300050 && t.ContentHeight() == 400080);
    t.ScrollTo(0, false);
    h.Arrange();
    h.Tick(.016f);
    group->Collapse();
    h.Arrange();
    h.Tick(.016f);
    CHECK(t.RealizedCount() == 1 && t.extent == 30);
    t.Clear();
    h.Tick(.016f);
    CHECK(released == prepared && live.empty());
}

void HoverExpand() {
    for (int mode = 0; mode < 3; ++mode) {
        const bool enabled = mode != 0;
        Scene h;
        auto &t = *h.tree;
        t.expandOnHover = enabled;
        t.hoverExpandDelay = .15f;
        t.reorderMode = TreeReorderMode::Hierarchy;
        auto *source = t.Add(L"source");
        auto *folder = t.Add(L"folder");
        folder->SetHasUnrealizedChildren();
        int requests = 0;
        t.onExpanding = [&](TreeNode &n) {
            ++requests;
            if (mode == 2)
                return;
            n.Add(L"child");
            n.SetHasUnrealizedChildren(false);
        };
        h.Arrange();
        h.PressAt(80, 18, Hand::Mouse);
        h.MoveTo(80, 54, Hand::Mouse, true);
        h.Tick(.08f);
        CHECK(!folder->Expanded());
        h.Tick(.08f);
        CHECK(folder->Expanded() == enabled && requests == int(enabled) && h.DragState());
        if (enabled) {
            if (mode == 2) {
                folder->Add(L"late child");
                folder->SetHasUnrealizedChildren(false);
                h.Arrange();
                h.Tick(.016f);
                CHECK(h.DragState());
            }
            h.MoveTo(80, 90, Hand::Mouse, true);
            h.ReleaseAt(Hand::Mouse);
            CHECK(source->Parent() == t.At(0, folder));
        } else
            h.CancelCapture();
    }
}

void SelectionEvents() {
    Scene h;
    auto &t = *h.tree;
    auto *folder = t.Add(L"Folder"), *other = t.Add(L"Other"), *primary = t.Add(L"Primary");
    auto *a = folder->Add(L"A"), *b = folder->Add(L"B");
    t.SetMultiSelect(true);
    t.Select(a);
    t.Select(primary, TreeSelectionReason::Keyboard, true);
    int events = 0;
    TreeSelectionReason reason{};
    t.onSelectionChanged = [&](const TreeSelectionChanged &e) {
        CHECK(e.previous == primary->id && e.current == primary->id && e.order == TreeOrder::Unknown);
        CHECK(t.Selected() == primary);
        ++events;
        reason = e.reason;
    };
    t.Select(primary, TreeSelectionReason::Keyboard, true);
    CHECK(events == 0);
    t.Remove(b);
    CHECK(events == 1 && reason == TreeSelectionReason::Removal && t.Selection().size() == 3);
    folder->Collapse();
    CHECK(events == 2 && reason == TreeSelectionReason::Collapse && t.Selection().size() == 2);
    folder->Expand();
    t.CollapseAll();
    CHECK(events == 2 && t.IsSelected(other));
    t.SetMultiSelect(false);
    CHECK(events == 3 && reason == TreeSelectionReason::Programmatic && !t.IsSelected(other));
    t.SetMultiSelect(true);
    t.Select(primary);
    CHECK(events == 3);
    t.onSelectionChanged = {};
    t.Select(a);
    t.Select(primary, TreeSelectionReason::Keyboard, true);
    t.onSelectionChanged = [&](const TreeSelectionChanged &e) {
        CHECK(e.reason == TreeSelectionReason::Collapse && e.current == primary->id);
        ++events;
    };
    t.CollapseAll();
    CHECK(events == 4 && t.Selection().size() == 2 && t.IsSelected(other));
}

void CheckModes() {
    Scene h;
    auto &t = *h.tree;
    auto *parent = t.Add(L"Rule");
    auto *a = parent->Add(L"A");
    parent->Expand();
    Widget::Item item;
    CHECK(t.checkMode == TreeCheckMode::None);
    CHECK(t.AccessibleItem(a->id, item) && item.toggle == -1 && !t.AccessibleToggleKey(a->id));
    t.checkMode = TreeCheckMode::Independent;
    parent->SetChecked(true);
    auto *b = parent->Add(L"B");
    CHECK(a->Checked() == TreeCheck::Off && b->Checked() == TreeCheck::Off);
    CHECK(t.AccessibleToggleKey(a->id));
    CHECK(parent->Checked() == TreeCheck::On);
    parent->SetChecked(false);
    CHECK(a->Checked() == TreeCheck::On && b->Checked() == TreeCheck::Off);
    t.checkMode = TreeCheckMode::Cascade;
    CHECK(parent->Checked() == TreeCheck::Mixed);
    CHECK(t.AccessibleItem(parent->id, item) && item.toggle == 2);
    t.checkMode = TreeCheckMode::Independent;
    CHECK(parent->Checked() == TreeCheck::Off);
    t.checkMode = TreeCheckMode::Cascade;
    parent->SetChecked(true);
    CHECK(b->Checked() == TreeCheck::On && parent->Add(L"C")->Checked() == TreeCheck::On);
}

void Options() {
    Scene h;
    auto &t = *h.tree;
    auto *group = t.Add(L"Animals");
    group->selectable = false;
    auto *a = group->Add(L"Alpha"), *b = group->Add(L"Beta"), *c = group->Add(L"Bravo");
    b->SetTips(L"Second");
    group->Expand();
    t.checkMode = TreeCheckMode::Cascade;
    t.SetMultiSelect(true);
    CHECK(!t.Select(group));
    t.Select(a);
    CHECK(t.OnChar(L'b') && t.Selected() == b);
    CHECK(t.OnChar(L'r') && t.Selected() == c);
    t.Select(a);
    t.Select(c, TreeSelectionReason::Keyboard, true);
    CHECK(t.Selection().size() == 3);
    UiaElement item(&h, t.uid, b->id);
    CHECK(item.RemoveFromSelection() == S_OK && !t.IsSelected(b) && t.IsSelected(c));
    CHECK(item.AddToSelection() == S_OK && t.IsSelected(b));
    CHECK(item.Toggle() == S_OK && b->Checked() == TreeCheck::On && group->Checked() == TreeCheck::Mixed);
    group->SetChecked(true);
    CHECK(a->Checked() == TreeCheck::On && c->Checked() == TreeCheck::On);
    h.Arrange();
    CHECK(t.TipAt(120, 90).text == L"Second");
    int invoked = 0;
    t.onInvoked = [&](TreeNode &n) { invoked = n.id; };
    CHECK(item.Invoke() == S_OK && invoked == b->id);
    CHECK(item.ScrollIntoView() == S_OK);
    BOOL multiple = FALSE;
    UiaElement root(&h, t.uid);
    CHECK(root.get_CanSelectMultiple(&multiple) == S_OK && multiple);
    group->Collapse();
    CHECK(!t.Selected() && t.Selection().empty());
}

void LargeReveal() {
    Scene h;
    auto &t = *h.tree;
    auto *group = t.Add(L"Gallery");
    for (int i = 0; i < 10000; ++i)
        group->Add(L"Record", {}, i);
    t.onPrepareRow = [&](TreeNode &n) {
        if (&n != group)
            CHECK(std::any_cast<int>(n.data) < 24);
    };
    h.Arrange();
    t.placed = true;
    t.drawn = t.rect;
    Animations(true);
    for (bool open : {true, false}) {
        group->Expand(open);
        for (int frame = 0; frame < 60; ++frame) {
            h.Arrange();
            h.Tick(.016f);
        }
        CHECK(t.VisibleCount() == (open ? 10001 : 1));
    }
    Animations(false);
}

void TwoBranches() {
    Scene h;
    auto &t = *h.tree;
    auto *a = t.Add(L"First"), *b = t.Add(L"Second"), *c = t.Add(L"Third");
    a->Add(L"one")->SetHeight(22);
    b->Add(L"two")->SetHeight(40);
    h.Arrange();
    t.placed = true;
    t.drawn = t.rect;
    Animations(true);
    a->Expand();
    b->Expand();
    t.Tick(.02f);
    Widget::Item it;
    CHECK(t.AccessibleItem(c->id, it) && it.box.top > 72 && it.box.top < 94);
    a->Collapse();
    for (int i = 0; i < 60; ++i)
        t.Tick(.016f);
    CHECK(t.AccessibleItem(c->id, it) && it.box.top == 112);
    Animations(false);
}

int main() {
    platform::InputScope input({});
    Animations(false);
    Model();
    Automation();
    Drag();
    DragSources();
    Hierarchy();
    InsideDrop();
    Touch();
    Motion();
    Rendering();
    Virtualization();
    HoverExpand();
    SelectionEvents();
    CheckModes();
    Options();
    LargeReveal();
    TwoBranches();
}
