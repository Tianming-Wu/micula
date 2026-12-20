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
    CHECK(t.Move(a, nullptr, 0));
    drag(69);
    CHECK(t.At(0) == b && t.At(1) == a && !a->Parent());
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

int main() {
    Animations(false);
    Model();
    Automation();
    Drag();
    Hierarchy();
    InsideDrop();
    Touch();
    Motion();
    Rendering();
}
