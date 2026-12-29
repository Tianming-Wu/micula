#include <micula/micula.h>
#include "icons.h"

using namespace micula;

struct Host : Window {
    const wchar_t *ClassName() const override { return L"Micula.IconNavigation"; }
};

int main() {
    Host demo;
    demo.showCommand = SW_HIDE;
    Animations(true);
    demo.SetLayout(new StackLayout);
    auto *nav = demo.Add(new NavigationView);
    nav->pane->style = PaneStyle::Fixed;
    const auto icon = vector_icon::Static<icons::steps>(16);
    nav->AddPage(NavItem::Animated(glyph::kHome, L"Home", IconMotion::Hop()), new View);
    nav->AddPage(NavItem::Animated(icon, L"Path", IconMotion::Pulse()), new View);
    auto *loop = nav->AddPage(NavItem::Animated(icon, L"Loop", IconMotion::Pulse()), new ScrollView);
    loop->Add(new Card(vector_icon::Animated<icons::ring>(24, icons::sweep), L"Continuous"));
    auto animated = vector_icon::Layers(16, {
        vector_icon::Layer<icons::steps>({}, [](vector_icon::LayerFrame &f, float t) {
            f.style.duty = t;
        })
    });
    nav->AddPage(NavItem::Animated(animated, L"Layers", IconMotion::Play(.72f)), new View);
    nav->AddFooter(NavItem::Animated(glyph::kSettings, L"Settings", IconMotion::Tilt()), new View);
    if (!demo.Create(760, 500, true, nullptr)) return 1;
    demo.animOn = true;
    for (int index : {1,2,3,4,0}) {
        if (!nav->Select(index) || !nav->pane->IconPlaying()) return 2;
        for (int frame=0; frame<120; ++frame) {
            demo.AdvanceFrame(1.f/60);
            if (frame==8 || frame==119) demo.Paint();
        }
        if (nav->pane->IconPlaying() || demo.Animating() != (index==2)) return 3+index;
    }
    DestroyWindow(demo.hwnd);
    return 0;
}
