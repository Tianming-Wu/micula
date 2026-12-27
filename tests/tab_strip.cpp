#include <micula/tab_strip.h>
#include <micula/button.h>
#include <micula/navigation_view.h>
#include <cstdio>
#include <cstdlib>

using namespace micula;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#expr); std::exit(1); } } while (0)

struct TestWindow : Window {
    const wchar_t *ClassName() const override { return L"Micula.TabsTest"; }
    const wchar_t *Title() const override { return L"Micula Tabs"; }
};

// Paint over a red page. The area above the toggle should match the window
// backdrop, while the caption and page outside the overlay stay untouched.
static void CheckPeekBackdrop(Window &w, NavigationView &nav, TabStrip &bar) {
    auto &pane = *nav.pane;
    using Microsoft::WRL::ComPtr;
    ComPtr<ID2D1DeviceContext> dc;
    CHECK(SUCCEEDED(Device().d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,&dc)));
    ComPtr<ID2D1SolidColorBrush> brush;
    CHECK(SUCCEEDED(dc->CreateSolidColorBrush(Rgb(0),&brush)));
    Painter p{dc.Get(),brush.Get(),&w.fonts,&w.pal};
    const auto size = D2D1::SizeU(256,96);
    auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
    ComPtr<ID2D1Bitmap1> target, read;
    CHECK(SUCCEEDED(dc->CreateBitmap(size,nullptr,0,&props,&target)));
    props.bitmapOptions = D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    CHECK(SUCCEEDED(dc->CreateBitmap(size,nullptr,0,&props,&read)));
    const bool original = w.micaActive;
    pane.useWindowBackdrop = true;
    TabStrip probe;
    probe.flushLeft = true;
    probe.tabWidth = 80;
    probe.rect = probe.drawn = Rect(0,0,256,32);
    probe.placed = true;
    for (int i=0; i<3; ++i) probe.AddTab(L"");
    CHECK(probe.Motion() == TabMotion::None);
    CHECK(probe.Select(1) && !probe.Animating());
    probe.SetMotion(TabMotion::Rise);
    CHECK(probe.Select(0) && probe.Animating());
    probe.Tick(0.04f);
    probe.SetMotion(TabMotion::None);
    CHECK(!probe.Animating() && probe.Selected() == 0);
    probe.SetMotion(TabMotion::Slide);
    CHECK(!probe.Animating());
    auto paint = [&](bool scene, auto check, TabStrip *nested = nullptr) {
        dc->SetTarget(target.Get());
        dc->BeginDraw();
        dc->SetTransform(D2D1::Matrix3x2F::Identity());
        if (probe.Motion() != TabMotion::None) {
            dc->Clear(D2D1::ColorF(0,0,0,0));
            probe.PaintPagePanel(p,Rect(0,32,256,64),0);
            probe.Paint(p);
        } else if (nested) {
            dc->Clear(w.Backdrop());
            dc->SetTransform(D2D1::Matrix3x2F::Translation(0,48));
            nav.PaintPageSurface(p,nested);
        } else if (scene) {
            dc->Clear(w.Backdrop());
            CHECK(PaintTreeWithSmoke(p,w.content.get(),0,0,nullptr) == 0.f); // Peek only dims the page.
        } else {
            dc->Clear(Rgb(0xFF0000));
            dc->SetTransform(D2D1::Matrix3x2F::Translation(0,32));
            pane.Paint(p);
        }
        CHECK(SUCCEEDED(dc->EndDraw()));
        dc->SetTarget(nullptr);
        CHECK(SUCCEEDED(read->CopyFromBitmap(nullptr,target.Get(),nullptr)));
        D2D1_MAPPED_RECT pixels{};
        CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ,&pixels)));
        check([&](int x,int y) { return pixels.bits + y*pixels.pitch + x*4; });
        read->Unmap();
    };
    for (auto mode : {TabMotion::Slide,TabMotion::Stretch,TabMotion::Rise}) {
        probe.SetMotion(mode);
        CHECK(probe.Select(2) && probe.Animating());
        probe.Tick(probe.transitionSeconds/2);
        paint(false,[&](auto pixel) {
            const int x = mode == TabMotion::Rise ? 200 : 120;
            CHECK(pixel(x,16)[3] > 0 && pixel(x,31)[3] == pixel(x,32)[3]);
            CHECK(pixel(20,16)[3] == 0);
            if (mode == TabMotion::Rise) {
                CHECK(pixel(30,28)[3] > 0 && pixel(30,31)[3] == pixel(30,32)[3]);
                CHECK(pixel(120,28)[3] == 0);
            }
            CHECK((pixel(194,16)[3] > 0) == (mode != TabMotion::Slide));
            CHECK((pixel(200,2)[3] > 0) == (mode == TabMotion::Stretch));
        });
        CHECK(probe.Select(0)); // reverse before the previous motion settles
        if (mode == TabMotion::Rise) {
            paint(false,[&](auto pixel) {
                CHECK(pixel(30,16)[3] == 0 && pixel(30,28)[3] > 0);
                CHECK(pixel(200,16)[3] > 0);
            });
            probe.Tick(probe.transitionSeconds/4);
            CHECK(probe.Select(1));
            probe.Tick(probe.transitionSeconds/4);
            paint(false,[&](auto pixel) {
                for (int x : {30,120,200})
                    CHECK(pixel(x,30)[3] > 0 && pixel(x,31)[3] == pixel(x,32)[3]);
            });
            CHECK(probe.Select(0));
        }
        probe.Tick(probe.transitionSeconds);
        CHECK(!probe.Animating());
        paint(false,[&](auto pixel) {
            CHECK(pixel(30,16)[3] > 0 && pixel(120,16)[3] == 0);
        });
    }
    // Neighbouring contours meet at x=80 without shrinking horizontally.
    probe.Select(1);
    probe.Tick(probe.transitionSeconds*0.4f);
    paint(false,[&](auto pixel) {
        for (int x : {2,78,80,82,158}) CHECK(pixel(x,26)[3] > 0);
        CHECK(pixel(80,26)[3] == pixel(40,26)[3]);
    });
    probe.Select(0);
    probe.Tick(probe.transitionSeconds);
    probe.AddTab(L"");
    probe.rect.right = probe.drawn.right = 256;
    probe.tabWidth = 76.8f; // 192 DIP viewport, 2.5 cells
    for (auto mode : {TabMotion::Slide,TabMotion::Stretch,TabMotion::Rise}) {
        probe.SetMotion(mode);
        Widget::Item edge;
        CHECK(probe.AccessibleItem(2,edge) && std::fabs(Width(edge.box)-38.4f)<0.01f);
        CHECK(probe.Select(2));
        probe.Tick(0.04f);
        paint(false,[&](auto pixel) {
            CHECK(pixel(223,29)[3] == 0); // scroll button
            const int x = mode == TabMotion::Rise ? 215 : 65;
            CHECK(pixel(x,29)[3] > 0 && pixel(x,31)[3] == pixel(x,32)[3]);
        });
        CHECK(probe.AccessibleItem(2,edge) && Width(edge.box)>38.4f && Width(edge.box)<76.f);
        probe.Tick(probe.transitionSeconds);
        CHECK(probe.AccessibleItem(2,edge) && std::fabs(Width(edge.box)-76.8f)<0.01f);
        CHECK(probe.AccessibleItem(0,edge) && std::fabs(Width(edge.box)-38.4f)<0.01f);
        CHECK(probe.Select(0));
        probe.Tick(probe.transitionSeconds);
        CHECK(probe.AccessibleItem(0,edge) && std::fabs(Width(edge.box)-76.8f)<0.01f);
    }
    Animations(false);
    CHECK(probe.Select(1) && !probe.Animating());
    Animations(true);
    probe.SetMotion(TabMotion::None);
    for (bool mica : {false,true}) {
        w.micaActive = mica;
        paint(false,[&](auto pixel) {
            CHECK(pixel(100,40)[3] == (mica ? 0 : 255));
            CHECK(pixel(100,40)[1] == std::lround(w.Backdrop().g*255));
            CHECK(pixel(100,31)[2] == 255 && pixel(220,40)[2] == 255);
        });
    }
    int unshaded = 0;
    for (bool dim : {false,true}) {
        pane.scrim = dim;
        pane.hover = true;
        w.Tick(motion::kNormal);
        CHECK(pane.Width() == pane.openW);
        paint(true,[&](auto pixel) {
            CHECK(pixel(196,32)[3] == 0); // outside the rounded corner
            CHECK(pixel(100,40)[3] == 0); // pane
            CHECK(pixel(220,31)[3] == 0); // caption
            if (!dim) unshaded = pixel(220,40)[3];
            else CHECK(unshaded > 0 && pixel(220,40)[3] > unshaded);
        });
    }
    CHECK(nav.Select(0));
    bar.Select(0);
    w.Tick(motion::kNormal); // caption resize refreshes hover from the real cursor
    pane.hover = true;
    w.Tick(motion::kNormal);
    CHECK(pane.Width() == pane.openW);
    const RectF page = w.DrawnBox(nav.content), strip = w.DrawnBox(&bar);
    CHECK(w.HitTest(100,32) == &bar && w.HitTest(215,32) == &bar);
    paint(true,[&](auto pixel) {
        // Only the portion above the pane has a bottom stroke.
        CHECK(pixel(100,47)[3] > pixel(215,47)[3]);
        CHECK(pixel(215,47)[3] == pixel(215,46)[3]);
    });
    bar.fixedPrefix = 1;
    bar.fixedIconOnly = true;
    w.ArrangeTree();
    paint(true,[&](auto pixel) {
        CHECK(pixel(90,47)[3] > pixel(90,46)[3]);
        CHECK(pixel(196,48)[3] == 0);
    });
    pane.hover = false;
    for (int frame=0; frame<16; ++frame) {
        w.Tick(0.016f);
        CHECK(SameRect(page,w.DrawnBox(nav.content)) && SameRect(strip,w.DrawnBox(&bar)));
    }
    CHECK(pane.dim.value == 0.f);
    paint(true,[&](auto pixel) { CHECK(pixel(90,47)[3] == pixel(90,46)[3]); });
    // A custom caption can place its strip in a child next to a back button.
    // Only the selected cell should open the page's top border.
    View caption;
    caption.host = &w;
    caption.rect = caption.drawn = Rect(60,8,400,40);
    auto *nested = caption.Add(new TabStrip);
    nested->rect = nested->drawn = Rect(40,8,320,32);
    nested->tabWidth = 80;
    nested->AddTab(L"Images");
    nested->AddTab(L"Stickers");
    for (int index : {0,1}) {
        nested->Select(index);
        paint(true,[&](auto pixel) {
            const int selected = 150 + index*80, other = 230 - index*80;
            CHECK(pixel(selected,48)[3] == pixel(selected,50)[3]);
            CHECK(pixel(other,48)[3] > pixel(other,50)[3]);
        },nested);
    }
    bar.fixedPrefix = 0;
    bar.fixedIconOnly = false;
    bar.Select(1);
    CHECK(nav.Select(1));
    w.Tick(motion::kNormal);
    pane.hover = true;
    pane.scrim = false;
    w.Tick(motion::kNormal);
    pane.useWindowBackdrop = false;
    w.micaActive = original;
}

int main() {
    Animations(true);
    TabStrip strip;
    strip.rect = {0,0,380,32};
    int selected = -2, closed = -1;
    strip.onSelectionChanged = [&](int i){ selected = i; };
    strip.onCloseRequested = [&](int i){ closed = i; };
    strip.AddTab(L"Fixed");
    strip.AddTab(L"B",{},true);
    strip.AddTab(L"C",{},true);
    CHECK(strip.Selected() == 0);
    strip.OnKey(VK_DELETE);
    CHECK(closed == -1);
    strip.OnKey(VK_END);
    CHECK(selected == 2);
    Widget::Item item;
    CHECK(strip.AccessibleItem(2,item) && item.onscreen && item.selected);
    CHECK(strip.AccessibleItem(1,item));
    const float initial = item.box.right;
    CHECK(strip.OnWheel(0,0,1) && strip.Animating());
    CHECK(strip.AccessibleItem(1,item) && item.box.right == initial);
    strip.Tick(motion::kFast * 0.15f);
    CHECK(strip.AccessibleItem(1,item) && item.box.right > initial && item.box.right < 344);
    strip.Tick(motion::kFast);
    CHECK(strip.AccessibleItem(2,item) && !item.onscreen);
    strip.PanMove(-45,0);
    CHECK(strip.AccessibleItem(2,item) && item.onscreen);
    const float beforeFling = item.box.left;
    strip.PanRelease(-900,0);
    strip.Tick(0.016f);
    CHECK(strip.AccessibleItem(2,item) && item.box.left < beforeFling);
    strip.PanMove(1000,0);
    CHECK(strip.AccessibleItem(0,item) && item.box.left == 36);
    Animations(false);
    CHECK(strip.OnHorizontalWheel(0,0,0.25f));
    CHECK(strip.AccessibleItem(0,item) && Width(item.box) == 135);
    Animations(true);
    strip.OnKey(VK_DELETE);
    CHECK(closed == 2 && strip.Count() == 3);
    strip.shrinkToFit = true;
    CHECK(strip.AccessibleItem(0,item) && item.onscreen && Width(item.box)<180);
    const float boundary = item.box.right;
    CHECK(strip.AccessibleItem(1,item) && item.box.left == boundary);
    CHECK(strip.TipAt(boundary-0.01f,16).text == L"Fixed");
    CHECK(strip.TipAt(boundary,16).text == L"B");
    CHECK(strip.AccessibleItem(2,item) && item.onscreen);
    strip.RemoveTab(1);
    CHECK(selected == 1 && strip.TitleAt(1) == L"C");
    strip.RemoveTab(1);
    strip.RemoveTab(0);
    CHECK(selected == -1 && !strip.Select(0));

    TestWindow w;
    CHECK(w.CaptionPadding() == 8);
    w.showCommand = SW_HIDE;
    auto *body = w.EnsureContent();
    auto *tabs = new TabStrip;
    tabs->AddTab(L"A");
    tabs->AddTab(L"B",{},true);
    w.SetCaptionContent(tabs);
    w.SetCaptionHeight(48);
    CHECK(w.Create(800,300,true,nullptr));
    CHECK(w.CaptionTitleAlign() == TextAlign::Left && tabs->titleAlign == TextAlign::Left);
    w.SetCaptionTitleAlign(TextAlign::Right);
    CHECK(w.CaptionTitleAlign() == TextAlign::Right);
    Painter painter;
    painter.font = &w.fonts;
    RectF center{10,0,190,32}, right = center, narrow{10,0,34,32};
    painter.AlignTitle(center,TextAlign::Center,L"Home",w.fonts.body,24);
    painter.AlignTitle(right,TextAlign::Right,L"Home",w.fonts.body,24);
    painter.AlignTitle(narrow,TextAlign::Right,L"Home",w.fonts.body,24);
    CHECK(center.left > 10 && std::fabs(2*center.left-10-right.left) < 0.001f);
    CHECK(narrow.left == 10 && right.right == 190);
    w.ArrangeTree();
    CHECK(w.EnsureContent() == body && body->rect.top == 48 && tabs->rect.top == 16);
    auto hit = [&](float x, float y) {
        POINT pt{LONG(x*w.scale()),LONG(y*w.scale())};
        ClientToScreen(w.hwnd,&pt);
        return w.CaptionHitTest(pt);
    };
    CHECK(hit(80,10) == HTCAPTION);
    CHECK(hit(80,25) == HTCLIENT && w.HitTest(80,25) == tabs);
    CHECK(hit(450,25) == HTCAPTION);
    CHECK(hit(w.ClientW()-20,20) == HTCLOSE);
    CHECK(hit(w.ClientW()-20,40) == HTCAPTION);
    CHECK(hit(w.ClientW()-69,20) == HTMAXBUTTON);
    int requested = -1, added = 0;
    tabs->onCloseRequested = [&](int i){ requested = i; };
    tabs->onAddRequested = [&]{ ++added; };
    auto click = [&](float x, MouseButton button = MouseButton::Left) {
        CHECK(w.PressAt(x,32,Surface::Hand::Mouse,button));
        w.ReleaseAt(Surface::Hand::Mouse,button);
    };
    click(240);
    CHECK(tabs->Selected() == 1);
    click(60,MouseButton::Middle);
    CHECK(requested == -1);
    click(240,MouseButton::Middle);
    CHECK(requested == 1);
    requested = -1;
    click(350);
    CHECK(requested == 1 && tabs->Count() == 2);
    click(382);
    CHECK(added == 1);
    using Hand = Surface::Hand;
    tabs->AddTab(L"C",{},true);
    int moves = 0;
    tabs->fixedPrefix = 1;
    tabs->onReordered = [&](int from, int to) {
        CHECK((from == 1 && to == 2) || (from == 2 && to == 1));
        ++moves;
    };
    CHECK(w.PressAt(70,32,Hand::Mouse));
    CHECK(!w.DragSource());
    w.CancelCapture();
    CHECK(w.PressAt(240,32,Hand::Mouse));
    w.MoveTo(430,32,Hand::Mouse,true);
    CHECK(w.DragState() && w.DragState()->target && moves == 0);
    w.ReleaseAt(Hand::Mouse);
    CHECK(moves == 1 && tabs->Selected() == 2 && tabs->TitleAt(2) == L"B");
    CHECK(w.PressAt(430,32,Hand::Mouse));
    w.MoveTo(240,32,Hand::Mouse,true);
    w.CancelCapture();
    CHECK(moves == 1 && tabs->Selected() == 2);
    CHECK(w.PressAt(430,32,Hand::Finger));
    CHECK(w.localDrag && w.localDrag->source.touch == TouchDrag::Hold);
    w.localDrag->started -= 1;
    w.Tick(0.016f);
    w.MoveTo(240,32,Hand::Finger,true);
    w.ReleaseAt(Hand::Finger);
    CHECK(moves == 2 && tabs->Selected() == 1 && tabs->TitleAt(1) == L"B");
    tabs->AddTab(L"D");
    tabs->AddTab(L"E");
    CHECK(w.PressAt(240,32,Hand::Finger));
    w.MoveTo(215,32,Hand::Finger,true);
    w.MoveTo(170,32,Hand::Finger,true);
    CHECK(w.panning == tabs && !w.DragState());
    CHECK(tabs->AccessibleItem(0,item) && Width(item.box) < tabs->tabWidth);
    w.ReleaseAt(Hand::Finger);
    CHECK(moves == 2 && tabs->Selected() == 1);
    tabs->PanMove(1000,0);
    CHECK(w.PressAt(240,32,Hand::Mouse));
    w.MoveTo(550,32,Hand::Mouse,true);
    w.Tick(0.05f);
    CHECK(tabs->AccessibleItem(0,item) && Width(item.box) < tabs->tabWidth);
    w.CancelCapture();
    CHECK(moves == 2 && tabs->Selected() == 1);
    tabs->PanMove(1000,0);
    CHECK(w.PressAt(240,32,Hand::Mouse));
    w.MoveTo(440,32,Hand::Mouse,true);
    tabs->SetTab(2,{L"Changed",{},true});
    w.ReleaseAt(Hand::Mouse);
    CHECK(moves == 2 && tabs->TitleAt(2) == L"Changed");
    tabs->fixedSuffix = 1;
    tabs->fixedTabWidth = 52;
    tabs->fixedIconOnly = tabs->keepFixedVisible = true;
    tabs->SetTab(0,{L"Home",glyph::kHome});
    tabs->SetTab(4,{L"Settings",glyph::kSettings});
    CHECK(tabs->AccessibleItem(0,item) && item.box.left == 8);
    CHECK(tabs->AddTab(L"New") == 4 && tabs->TitleAt(5) == L"Settings");
    CHECK(tabs->AccessibleItem(0,item) && Width(item.box) == 52);
    const auto home = item.box;
    CHECK(home.left == 8);
    CHECK(tabs->AccessibleItem(5,item) && Width(item.box) == 52);
    const auto settings = item.box;
    tabs->PanMove(-1000,0);
    CHECK(tabs->AccessibleItem(0,item) && SameRect(item.box,home));
    CHECK(tabs->AccessibleItem(5,item) && SameRect(item.box,settings));
    CHECK(tabs->AccessibleItem(4,item) && item.box.right == settings.left-28);
    CHECK(tabs->TipAt(settings.left-14,32).text.empty());
    CHECK(tabs->TipAt(settings.left+10,32).text == L"Settings");
    CHECK(w.PressAt(settings.left+10,32,Hand::Mouse) && !w.DragSource());
    w.CancelCapture();
    tabs->keepFixedVisible = false;
    tabs->PanMove(-1000,0);
    CHECK(tabs->AccessibleItem(0,item) && !item.onscreen);
    tabs->keepFixedVisible = true;
    tabs->PanMove(1000,0);
    for (float x : {home.left+10, settings.left+10}) {
        CHECK(w.PressAt(200,32,Hand::Mouse));
        w.MoveTo(x,32,Hand::Mouse,true);
        CHECK(w.DragState() && !w.DragState()->target);
        w.ReleaseAt(Hand::Mouse);
        CHECK(moves == 2);
    }
    int detached = -1;
    auto outside = [&] {
        CHECK(w.PressAt(200,32,Hand::Mouse));
        w.MoveTo(200,130,Hand::Mouse,true);
    };
    outside();
    CHECK(!w.DragSource()->onUnhandledDrop);
    CHECK(!w.DragSource()->desktopFeedbackBounds);
    w.MoveTo(-80,130,Hand::Mouse,true);
    CHECK(w.DragState() && w.DragState()->phase == DragPhase::Dragging);
    w.MoveTo(200,32,Hand::Mouse,true);
    CHECK(w.DragState()->target);
    w.MoveTo(200,130,Hand::Mouse,true);
    w.ReleaseAt(Hand::Mouse);
    CHECK(moves == 2 && tabs->TitleAt(1) == L"B");
    tabs->onDetachRequested = [&](int i, POINT pt) {
        detached = i;
        ScreenToClient(w.hwnd,&pt);
        CHECK(std::fabs(pt.x/w.scale()-200) < 1 && std::fabs(pt.y/w.scale()-130) < 1);
    };
    outside();
    auto previewWidth = [&] { return Width(w.DragSource()->desktopFeedbackBounds(*w.DragState())); };
    CHECK(previewWidth() > 0);
    w.MoveTo(200,tabs->rect.bottom+10,Hand::Mouse,true);
    CHECK(previewWidth() == 0);
    w.MoveTo(200,tabs->rect.bottom+17,Hand::Mouse,true);
    CHECK(previewWidth() > 0);
    w.CancelCapture();
    CHECK(detached == -1);
    outside();
    w.ReleaseAt(Hand::Mouse);
    CHECK(detached == 1 && tabs->Count() == 6);
    tabs->RemoveTab(5);
    CHECK(tabs->fixedSuffix == 0);
    tabs->fixedTabWidth = 0;
    tabs->fixedIconOnly = tabs->keepFixedVisible = false;
    tabs->RemoveTab(4);
    tabs->RemoveTab(3);
    tabs->RemoveTab(2);
    tabs->flushLeft = true;
    CHECK(tabs->AccessibleItem(0,item) && item.box.left == tabs->rect.left);
    w.SetCaptionHeight(38);
    w.SetCompactCaptionButtons(true);
    auto *leading = w.SetBackButton([] {});
    w.ArrangeTree();
    CHECK(tabs->rect.left == 48 && leading->rect.top == 5);
    CHECK(body->rect.top == 38 && tabs->rect.top == 6);
    CHECK(tabs->rect.right == w.ClientW()-3*32-32);
    w.animateCaptionWhenHidden = true;
    Animations(true);
    w.SetCaptionHeight(48);
    CHECK(w.CaptionHeight() == 38 && w.Animating());
    w.Tick(motion::kFaster / 4);
    const float midway = w.CaptionHeight();
    CHECK(midway > 38 && midway < 48);
    CHECK(w.CaptionPadding() == (midway-16)*0.5f);
    CHECK(leading->rect.top == (midway-28)*0.5f && tabs->rect.left == 48);
    CHECK(body->rect.top == midway && tabs->drawn.bottom == midway);
    CHECK(hit(80,midway-34) == HTCAPTION);
    CHECK(hit(80,midway-28) == HTCLIENT && w.HitTest(80,midway-28) == tabs);
    w.SetCaptionHeight(38);
    CHECK(w.CaptionHeight() == midway);
    w.Tick(motion::kFaster);
    CHECK(body->drawn.top == 38 && tabs->drawn.top == 6);
    Animations(false);
    w.SetCaptionHeight(48);
    w.ArrangeTree();
    CHECK(w.CaptionHeight() == 48 && tabs->drawn.top == 16);
    w.animateCaptionWhenHidden = false;
    w.SetCaptionContent(nullptr);
    w.ArrangeTree();
    CHECK(!w.CaptionContent() && hit(80,25) == HTCAPTION);
    CHECK(w.CaptionLeading() == leading && hit(24,24) == HTCLIENT);
    w.SetBackButton(nullptr);
    w.ArrangeTree();
    CHECK(!w.CaptionLeading() && hit(24,24) == HTCAPTION);
    auto *column = new StackLayout;
    column->padX = 0;
    w.SetLayout(column);
    auto *nav = w.Add(new NavigationView);
    auto *bar = new TabStrip;
    bar->AddTab(L"Home");
    CHECK(!nav->BindCaptionTabs(*bar));
    w.SetCaptionContent(bar);
    CHECK(nav->BindCaptionTabs(*bar) && bar->flushLeft);
    auto *pane = nav->pane;
    pane->style = PaneStyle::Peek;
    pane->openW = 196;
    pane->open = true;
    auto *homePage = nav->AddPage({glyph::kHome,L"Home"},new View);
    nav->AddPage({glyph::kEdit,L"Edit"},new View);
    Animations(true);
    w.ArrangeTree();
    w.Tick(0.016f);
    CHECK(bar->rect.left == pane->openW);
    const float barRight = bar->rect.right;
    pane->SetOpen(false);
    for (int i = 0; i < 16; ++i) {
        w.Tick(0.016f);
        CHECK(bar->drawn.left == nav->content->drawn.left && bar->rect.right == barRight);
        CHECK(hit(bar->rect.left-10,32) == HTCAPTION);
        CHECK(hit(bar->rect.left+10,32) == HTCLIENT);
    }
    CHECK(bar->rect.left == pane->compactW);
    w.SetCaptionTitleVisible(true);
    w.ArrangeTree();
    CHECK(w.CaptionPadding() == 16);
    CHECK(bar->rect.left == w.CaptionTitleEnd(16) && bar->rect.left > pane->compactW);
    w.appIcon = LoadIconW(nullptr,IDI_APPLICATION);
    w.ArrangeTree();
    CHECK(bar->rect.left == w.CaptionTitleEnd(40));
    w.SetCaptionPadding(12);
    w.ArrangeTree();
    CHECK(bar->rect.left == w.CaptionTitleEnd(36));
    w.appIcon = nullptr;
    w.SetCaptionPadding();
    w.ArrangeTree();
    CHECK(hit(24,32) == HTCAPTION && hit(bar->rect.left+12,32) == HTCLIENT);
    int backs = 0;
    auto *back = w.SetBackButton([&] { ++backs; });
    w.ArrangeTree();
    CHECK(w.CaptionLeading() == back && w.CaptionContent() == bar);
    CHECK(SameRect(back->rect,Rect(6,10,36,28)));
    CHECK(bar->rect.left == w.CaptionTitleEnd(48));
    CHECK(hit(24,24) == HTCLIENT && w.HitTest(24,24) == back);
    CHECK(w.PressAt(24,24,Hand::Mouse));
    w.ReleaseAt(Hand::Mouse);
    CHECK(backs == 1);
    w.SetBackButtonEnabled(false);
    CHECK(w.HitTest(24,24) != back && !back->enabled);
    w.SetBackButtonEnabled(true);
    CHECK(w.PressAt(24,24,Hand::Mouse));
    w.SetBackButtonVisible(false);
    w.ArrangeTree();
    CHECK(!w.capture && !w.focused && backs == 1);
    CHECK(hit(24,24) == HTCAPTION && bar->rect.left == w.CaptionTitleEnd(16));
    w.SetBackButtonVisible(true);
    w.appIcon = LoadIconW(nullptr,IDI_APPLICATION);
    w.ArrangeTree();
    CHECK(bar->rect.left == w.CaptionTitleEnd(72));
    w.appIcon = nullptr;
    auto *custom = new View;
    w.SetCaptionLeading(custom,56,26);
    w.ArrangeTree();
    CHECK(SameRect(custom->rect,Rect(6,11,56,26)));
    CHECK(bar->rect.left == w.CaptionTitleEnd(68));
    w.SetCaptionLeading(nullptr);
    w.ArrangeTree();
    CHECK(!w.CaptionLeading() && w.CaptionContent() == bar);
    pane->SetOpen(true);
    w.Tick(motion::kNormal);
    CHECK(bar->rect.left == pane->openW);
    pane->SetOpen(false);
    w.Tick(motion::kNormal);
    CHECK(bar->rect.left == w.CaptionTitleEnd(16));
    w.SetCaptionTitleVisible(false);
    w.ArrangeTree();
    CHECK(bar->rect.left == pane->compactW);
    pane->peekIn = 0;
    pane->hover = true;
    w.Tick(motion::kFast);
    CHECK(pane->Width() == pane->openW && bar->rect.left == pane->compactW);
    bar->flushLeft = false;
    w.ArrangeTree();
    CHECK(bar->rect.left == pane->compactW + metric::kRadiusCard);
    CHECK(nav->Select(1) && bar->visible && bar->Selected() == 0);
    CHECK(!nav->BindCaptionTabs(*bar,pane));
    CHECK(nav->BindCaptionTabs(*bar,homePage) && !bar->visible);
    CHECK(hit(100,32) == HTCAPTION);
    CHECK(nav->Select(0) && bar->visible);
    bar->AddTab(L"Document");
    bar->Select(1);
    w.ArrangeTree();
    CHECK(hit(100,32) == HTCLIENT && w.HitTest(100,32) == bar);
    CHECK(w.PressAt(100,32,Hand::Mouse) && w.capture == bar);
    CHECK(nav->Select(1) && !bar->visible);
    CHECK(!w.capture && w.focused != bar && w.hovered != bar);
    CHECK(hit(100,32) == HTCAPTION && w.HitTest(100,32) != bar);
    CHECK(nav->Select(0) && bar->visible && bar->Selected() == 1 && bar->Count() == 2);
    CHECK(nav->BindCaptionTabs(*bar,homePage,false) && !bar->flushLeft);
    pane->hover = false;
    w.Tick(motion::kFast);
    nav->SetTabLayout(CaptionTabLayout::Dynamic,48);
    w.ArrangeTree();
    w.animateCaptionWhenHidden = true;
    const auto rail = w.DrawnBox(pane);
    CHECK(rail.top == 48);
    for (int page : {1,0,1,0}) {
        CHECK(nav->Select(page));
        for (int frame=0; frame<8; ++frame) {
            w.Tick(0.016f);
            CHECK(SameRect(w.DrawnBox(pane),rail));
            CHECK(w.DrawnBox(nav->content).top == w.CaptionHeight());
            CHECK(w.HitTest(20,60) == pane);
        }
        CHECK(w.CaptionHeight() == (page ? 32.f : 48.f));
    }
    CHECK(nav->Select(1));
    w.Tick(motion::kFast);
    CHECK(w.HitTest(100,40) != pane);
    pane->hover = true;
    w.Tick(motion::kFast);
    CHECK(w.HitTest(100,40) == pane);
    CheckPeekBackdrop(w,*nav,*bar);
    CHECK(w.HitTest(100,31) != pane);
    CHECK(w.HitTest(pane->openW + 1,40) != pane);
    CHECK(nav->Select(0));
    for (int frame=0; frame<8; ++frame) {
        w.Tick(0.016f);
        CHECK(SameRect(w.DrawnBox(pane),rail));
        CHECK(w.HitTest(100,w.CaptionHeight()+1) == pane);
        CHECK(w.HitTest(100,w.CaptionHeight()-1) != pane);
    }
    pane->hover = false;
    w.Tick(motion::kFast);
    nav->SetTabLayout(CaptionTabLayout::Fixed);
    w.Tick(motion::kFast);
    CHECK(nav->Select(1));
    w.Tick(0.016f);
    CHECK(w.CaptionHeight() == 32 && w.DrawnBox(pane).top == 32);
    CHECK(nav->Select(0));
    nav->SetTabLayout(CaptionTabLayout::Page);
    w.ArrangeTree();
    CHECK(w.CaptionContentBelow() && bar->rect.top == 32 && bar->rect.right == w.ClientW());
    CHECK(w.DrawnBox(nav->content).top == 64 && w.DrawnBox(pane).top == 32);
    CHECK(hit(100,20) == HTCAPTION && w.HitTest(100,48) == bar);
    pane->hover = true;
    w.Tick(motion::kFast);
    CHECK(w.HitTest(100,48) == pane);
    CHECK(nav->Select(1));
    w.ArrangeTree();
    CHECK(w.DrawnBox(nav->content).top == 32 && w.DrawnBox(pane).top == 32);
    w.animateCaptionWhenHidden = false;
    w.SetCaptionContent(new View,17);
    w.ArrangeTree();
    w.Tick(0.016f);
    CHECK(!w.CaptionContentBelow() && w.CaptionContent()->rect.left == 17);
    DestroyWindow(w.hwnd);
}
