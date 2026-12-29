#include <micula/platform.h>
#include <micula/text_layout.h>
#include <micula/custom_layout.h>
#include <micula/flyout.h>
#include <micula/button.h>
#include <micula/side_nav.h>
#include <micula/text_box.h>
#include <micula/scroll_view.h>
#include <micula/view.h>
#include <type_traits>
#include <cstdio>
#include <cstdlib>
using namespace micula;
static_assert(std::is_same_v<decltype(Button::icon), Icon>);
static_assert(std::is_same_v<decltype(NavItem::icon), Icon>);
static_assert(std::is_same_v<decltype(TextBox::clearIcon), Icon>);
static void Check(bool ok,const char *message){if(!ok){std::fprintf(stderr,"FAIL: %s\n",message);std::exit(1);}}
static_assert(std::is_same_v<RectF,D2D1_RECT_F> && std::is_same_v<PointF,D2D1_POINT_2F>);
static_assert(std::is_same_v<SizeF,D2D1_SIZE_F> && std::is_same_v<ColorF,D2D1_COLOR_F>);
static_assert(std::is_same_v<TextFormat,IDWriteTextFormat> && std::is_same_v<KeyCode,WPARAM>);
static_assert(std::is_same_v<decltype(std::declval<const Painter>().Save()),D2D1::Matrix3x2F>);
static_assert(Key::Backspace == VK_BACK);
static_assert(Key::Tab == VK_TAB);
static_assert(Key::Enter == VK_RETURN);
static_assert(Key::Shift == VK_SHIFT);
static_assert(Key::Control == VK_CONTROL);
static_assert(Key::Alt == VK_MENU);
static_assert(Key::Escape == VK_ESCAPE);
static_assert(Key::Space == VK_SPACE);
static_assert(Key::PageUp == VK_PRIOR);
static_assert(Key::PageDown == VK_NEXT);
static_assert(Key::End == VK_END);
static_assert(Key::Home == VK_HOME);
static_assert(Key::Left == VK_LEFT);
static_assert(Key::Up == VK_UP);
static_assert(Key::Right == VK_RIGHT);
static_assert(Key::Down == VK_DOWN);
static_assert(Key::Insert == VK_INSERT);
static_assert(Key::Delete == VK_DELETE);
static_assert(Key::ContextMenu == VK_APPS);
static_assert(Key::F10 == VK_F10);
struct Panel:Widget {
    micula::Want Measure(const Room &)const override{return {Axis::Fixed(100),Axis::Fixed(100)};}
    void Paint(const Painter &)override{}
};
struct LegacyPanel : Panel {
    int AccessibleType() const override { return UIA_EditControlTypeId; }
    int AccessibleRelative(int key, int direction) const override {
        return direction == NavigateDirection_Parent ? key - 1 : -1;
    }
};
int main(){
    LegacyPanel legacy;
    Check(legacy.GetAccessibleRole() == AccessibleRole::Edit &&
          legacy.AccessibleNeighbor(4, AccessibleDirection::Parent) == 3, "legacy overrides");
    ScrollView scrollView;
    Check(scrollView.GetAccessibleRole() == AccessibleRole::ScrollView &&
          scrollView.AccessibleType() == UIA_PaneControlTypeId, "scroll view role");
    Widget::Item item;
    item.SetRole(AccessibleRole::Switch);
    Check(item.type == UIA_ButtonControlTypeId && item.GetAccessibleRole() == AccessibleRole::Switch,
          "switch role");
    item.type = UIA_RadioButtonControlTypeId;
    Check(item.GetAccessibleRole() == AccessibleRole::RadioButton, "legacy item type");
    auto &fonts = CurrentFonts();
    TextLayout wide(fonts, fonts.body, L"A\U0001f600B", 400);
    TextLayout lines(fonts, fonts.body, L"A\nB", 400);
    TextLayoutOptions options;
    options.wrap = false;
    options.lineHeight = 1.6f;
    TextLayout unwrapped(fonts, fonts.body, L"one two three  ", 18, options, {TextSpan::Code(0,3)});
    const auto single = unwrapped.Lines();
    Check(single.size()==1 && single.front().baseline>0 && single.front().height>=single.front().baseline,
          "unwrapped uniform line");
    Check(unwrapped.Extent(true).width > unwrapped.Extent().width && unwrapped.Extent().width>18,
          "unwrapped trailing whitespace");
    const auto split = lines.Lines();
    Check(split.size()==2 && split[0].newlineLength==1 && split[1].start==2, "line offsets");
    Check(lines.Caret(2).y > lines.Caret(0).y && lines.RangeBoxes(0,3).size()>=2 &&
          lines.RangeBoxes(0,4).empty(), "caret and multiline range bounds");
    Check(wide && wide.Extent().width > 0 && lines.Extent().height > wide.Extent().height,
          "layout measures line breaks");
    Check(!wide.Hit(Point(500, 2)).inside && wide.Hit(Point(500, 2)).caret == 4,
          "outside hit at UTF-16 end");
    Check(wide.Hit(Point(1, 5)).inside && wide.Hit(Point(1, 5)).character == 0,
          "first character hit");
    const RectF box=Rect(1,2,3,4);const PointF point=Point(5,6);
    const SizeF size=Size(7,8);const ColorF color=Rgba(.1f,.2f,.3f);
    Check(box.right==4&&box.bottom==6&&point.x==5&&size.height==8&&color.a==1,"public value helpers");
    for (float width : {100.f, 320.f, 720.f}) {
        const auto button = Rect(11, 8, width, 32);
        const auto icon = detail::ButtonIconBox(button, 16, 48);
        const float labelRight = icon.right + detail::kButtonIconGap + 48;
        Check(icon.left - button.left == button.right - labelRight, "button must centre its icon and text together");
        Check(Width(icon) == 16 && detail::kButtonIconGap == 6, "button icon width and spacing");
    }
    const auto narrow = detail::ButtonIconBox(Rect(11, 8, 12, 32), 16, 48);
    Check(narrow.left == 11 && narrow.right == 23, "a narrow button constrains its icon to the button");
    // Compile the public drawing sequence without changing the native Painter fields.
    auto paint=[](const Painter &p){auto state=p.Save();p.PushClip(Rect(0,0,8,8));p.PopClip();p.Restore(state);};
    (void)paint;
    Animations(true);
    {
        struct Probe : Surface {
            std::vector<float> steps;
            void OnTick(float dt) override { steps.push_back(dt); }
        } host;
        host.scrollPending = true;
        host.AdvanceFrame(-1);
        Check(!host.scrollPending, "frame consumes pending scroll");
        host.AdvanceFrame(.02f);
        host.AdvanceFrame(.5f);
        Check(host.steps == std::vector<float>{0, .02f, .1f}, "frame timing and clamp");
    }
    {
        // A status row disappears in a small window, then returns after a resize.
        Surface window;
        window.content = std::make_unique<View>();
        auto *root = window.content.get();
        root->host = &window;
        root->SetLayout(new CustomLayout([](auto *host, const auto &, const auto &box) {
            for (auto &child : host->children)
                if (child->visible) child->rect = Rect(0, box.bottom - 32, box.right, 32);
        }));
        auto *row = root->Add(new View());
        row->SetLayout(new CustomLayout([](auto *host, const auto &, const auto &box) {
            host->children.front()->rect = Rect(box.right - 80, 0, 80, 32);
        }));
        auto *button = row->Add(new Panel());
        auto *retained = root->Add(new Panel());
        root->rect = Rect(0, 0, 200, 100);
        ArrangeSubtree(root, window.fonts);
        row->visible = false;
        root->rect = Rect(0, 0, 800, 600);
        ArrangeSubtree(root, window.fonts);
        row->visible = true;
        ArrangeSubtree(root, window.fonts);
        Check(row->placed && row->drawn.top == 568, "returning row must start at its current position");
        Check(button->placed && button->drawn.left == 720, "returning descendants must use the new width");
        Check(retained->drawn.top == 68 && retained->rect.top == 568, "visible siblings must still glide");
    }
    Surface host;host.content=std::make_unique<View>();auto *root=host.content.get();
    root->host=&host;root->rect=Rect(0,0,400,300);
    auto *layer=root->Add(new Flyout(Rect(30,30,100,32)));layer->Add(new Panel());
    ArrangeSubtree(root,host.fonts);PlaceSubtree(root);
    Check(!layer->Seen()&&layer->Seen(false),"empty reveal must hide children but not the layer transition");
    Check(root->Animating(),"empty reveal must keep the frame loop active");
    layer->OnPress(-10,-10);Check(!layer->Leaving(),"backdrop must wait for arrival");
    int frames=0;
    while(root->Animating()&&frames++<200)root->Tick(.016f);
    Check(layer->BackdropReady()&&frames>1&&frames<200,"entrance must settle through requested frames");
    layer->OnPress(-10,-10);Check(layer->Leaving(),"arrived backdrop must dismiss");
    frames=0;while(root->Animating()&&frames++<200)root->Tick(.016f);
    Check(layer->HasLeft()&&frames<200,"exit must settle");
    host.hovered=layer;host.DropGoneLayers();Check(root->children.empty()&&!host.hovered,"removed layer must clear hover");
    Animations(false);layer=root->Add(new Flyout(Rect(30,30,100,32)));layer->Add(new Panel());
    layer->Close();Check(host.layerCleanupPending,"closing without animation must request cleanup");
    host.DropGoneLayers();Check(root->children.empty()&&!host.layerCleanupPending,"cleanup must clear pending state");
    root->SetLayout(new CustomLayout([](auto*, const auto&, const auto&) {}));
    root->layout->occludeMovingChildren = true;
    root->layout->occlusionGap = 3;
    auto *first = root->Add(new Panel());
    auto *second = root->Add(new Panel());
    auto *third = root->Add(new Panel());
    auto *tail = root->Add(new Panel());
    first->rect = first->drawn = Rect(0, 10, 100, 30);
    second->rect = second->drawn = Rect(0, 40, 100, 30);
    third->rect = third->drawn = Rect(0, 70, 100, 30);
    tail->rect = tail->drawn = Rect(0, 40, 100, 30);
    first->placed = tail->placed = true;
    second->visible = third->visible = false;
    root->layout->TrackOccludingChildren();
    second->visible = third->visible = true;
    root->layout->TrackOccludingChildren();
    tail->rect = Rect(0, 104, 100, 30);
    tail->drawn = Rect(0, 55, 100, 30);
    tail->opacity = .5f;
    Check(MovingChild(*tail) && host.HitTest(10, 60) == tail, "retained row must occlude while it also moves");
    Check(host.HitTest(10, 45) == second, "the open gap must reveal the entering row");
    Check(!host.HitTest(10, 53), "the reveal must leave three DIPs before the moving retained row");
    Check(!host.HitTest(10, 90), "entering rows must not appear below the retained row");
    tail->drawn = tail->rect;
    Check(host.HitTest(10, 90) == third, "the whole gap must be available at the destination");
    std::vector<RectF> regions{Rect(0, 0, 100, 100)};
    SubtractChildRect(regions, Rect(25, 25, 50, 50));
    float area = 0;
    for (const auto &part : regions) area += Width(part) * Height(part);
    Check(regions.size() == 4 && area == 7500, "an interior occluder must leave all four exposed sides");

    Surface listWindow;
    listWindow.content = std::make_unique<View>();
    auto *listRoot = listWindow.content.get();
    listRoot->host = &listWindow;
    listRoot->rect = Rect(0, 0, 300, 200);
    auto *list = listRoot->Add(new ScrollView());
    list->rect = Rect(20, 30, 260, 120);
    auto *rows = static_cast<StackLayout *>(list->content->layout.get());
    rows->padX = 7;
    rows->padY = 0;
    auto *firstRow = list->Add(new Button(L"First", ButtonStyle::Subtle, {}));
    auto *secondRow = list->Add(new Button(L"Second", ButtonStyle::Subtle, {}));
    ArrangeSubtree(listRoot, listWindow.fonts);
    Check(SameRect(firstRow->FocusRingBox(firstRow->rect), firstRow->rect),
          "focus ring at the top of a viewport must fit inside the first row");
    using Dir = AccessibleDirection;
    auto next = AccessibilityTree::Navigate({firstRow}, Dir::NextSibling);
    Check(next.widget == secondRow && next.item == -1, "accessible next sibling");
    auto bounds = AccessibilityTree::Bounds(listWindow, *firstRow);
    Check(AccessibilityTree::Hit(listWindow, Point(bounds.left+5, bounds.top+5)).widget == firstRow,
          "accessible bounds and hit agree");
    secondRow->visible = false;
    Check(!AccessibilityTree::Visible(secondRow) &&
          !AccessibilityTree::Navigate({firstRow}, Dir::NextSibling).widget, "hidden sibling skipped");
    secondRow->visible = true;
    const auto secondRing = secondRow->FocusRingBox(secondRow->rect);
    Check(secondRing.top == secondRow->rect.top - 2 && secondRing.bottom == secondRow->rect.bottom + 2,
          "focus ring should extend outside a row when the viewport has room");
    std::puts("PASS: drawing interfaces, layer transitions and sibling occlusion");
}
