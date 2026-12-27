#include <micula/micula.h>
#include "icons.h"
using namespace micula;

struct Preview : Widget {
    Icon arc=vector_icon::Animated<icons::ring>(24,icons::sweep,100);
    Icon dots=vector_icon::Animated<icons::ring>(24,icons::dots,100);
    micula::Want Measure(const Room &) const override { return {240,124}; }
    bool Animating() const override {
        const float mid=(rect.left+rect.right)*.5f;
        return Widget::Animating() ||
               arc.AnimatingIn(*this,[&]{ return RectF{rect.left,rect.top,mid,rect.bottom}; }) ||
               dots.AnimatingIn(*this,[&]{ return RectF{mid,rect.top,rect.right,rect.bottom}; });
    }
    void Paint(const Painter &p) override {
        float mid=(rect.left+rect.right)*.5f;
        arc.Paint(p,{rect.left,rect.top,mid,rect.bottom},Rgb(0),nullptr);
        dots.Paint(p,{mid,rect.top,rect.right,rect.bottom},Rgb(0),nullptr);
    }
};

inline constexpr auto heart = vector_icon::CompilePath(
    "M12 21 C9 18 2 13 2 7 C2 1 9 1 12 6 C15 1 22 1 22 7 C22 13 15 18 12 21 Z");
inline constexpr auto cross = vector_icon::CompilePath("M5 5 L19 19 M19 5 L5 19");

inline constexpr auto folderBack = vector_icon::CompilePath(
    "M2 19 V5 Q2 4 3 4 H9 L12 7 H20 Q21 7 21 8 V19 Z");
inline constexpr auto paper = vector_icon::CompilePath("M6 17 V8 H17 V17 Z");
inline constexpr auto folderFront = vector_icon::CompilePath("M2 19 L4 10 H22 L20 19 Z");

static Icon MakeFolderIcon(float size = 16) {
    using namespace vector_icon;
    PathStyle solid;
    solid.fill = true;
    return Layers(24, {
        vector_icon::Layer<folderBack>(solid, [](LayerFrame &f, float) { f.opacity = .38f; }),
        vector_icon::Layer<paper>(solid, [](LayerFrame &f, float t) {
            f.ink = Rgb(0x38a9ed, f.ink.a);
            f.offset.y = -5 * std::sin(3.14159265f*t);
        }),
        vector_icon::Layer<folderFront>(solid, [](LayerFrame &f, float t) {
            f.pivot = Point(12,19);
            f.scaleY = 1 - .45f*std::sin(3.14159265f*t);
        })
    }, size);
}

struct Demo : Window {
    const wchar_t *ClassName() const override { return L"Micula.VectorIcons"; }
    const wchar_t *Title() const override { return L"Micula vector icons"; }

    NavigationView *Build() {
        auto *stack = new StackLayout;
        stack->padX = 0;
        auto *root = EnsureContent();
        root->SetLayout(stack);
        auto *nav = root->Add(new NavigationView);
        nav->pane->style = PaneStyle::Fixed;
        nav->pane->openW = 180;
        vector_icon::Frame fill;
        fill.fill = true;
        const auto favorite = vector_icon::Static<heart>(24,fill);
        const auto clear = vector_icon::Static<cross>(24);
        auto *home = nav->AddPage(NavItem::Animated(glyph::kHome,L"Home",IconMotion::Hop()),new ScrollView);
        home->Add(new PageTitle(L"Selection motion"));
        home->Add(new Label(L"Switch pages to play each icon once."));
        home->Add(new Card(glyph::kHome,L"Home",L"Lift and settle"));
        home->Add(new Card(favorite,L"Favorites",L"Pulse a filled vector path"));
        home->Add(new Card(glyph::kSettings,L"Settings",L"Tilt and return"));

        auto *liked = nav->AddPage(NavItem::Animated(favorite,L"Favorites",IconMotion::Pulse()),new ScrollView);
        liked->Add(new PageTitle(L"Favorites"));
        auto *tabs = liked->Add(new TabStrip);
        tabs->AddTab(L"Liked",favorite);
        tabs->AddTab(L"Steps",vector_icon::Static<icons::steps>(16));
        auto *field = liked->Add(new TextBox);
        field->showClearButton = true;
        field->clearButtonRequiresFocus = false;
        field->clearIcon = clear;
        field->SetText(L"Clear with a path icon");
        liked->Add(new Card(favorite,L"Vector icons",L"These tabs and the clear button use custom paths."));

        auto trace = vector_icon::Layers(16, {
            vector_icon::Layer<icons::steps>({}, [](vector_icon::LayerFrame &f, float t) {
                f.style.duty = std::abs(2*t-1);
            })
        });
        auto *loops = nav->AddPage(NavItem::Animated(trace, L"Activity", IconMotion::Play(.64f)),new ScrollView);
        loops->Add(new PageTitle(L"Continuous motion"));
        loops->Add(new Preview);
        loops->Add(new Card(vector_icon::Animated<icons::ring>(24,icons::sweep),L"Continuous sweep"));
        loops->Add(new Card(vector_icon::Animated<icons::ring>(24,icons::dots),L"Moving dashes"));

        const auto folder = MakeFolderIcon();
        auto *files = nav->AddPage(NavItem::Animated(folder, L"Files", IconMotion::Play(.72f)),new ScrollView);
        files->Add(new PageTitle(L"Files"));
        files->Add(new Card(folder, L"Shared artwork", L"The page icon stays still while the sidebar opens."));
        auto *settings = nav->AddFooter(NavItem::Animated(glyph::kSettings,L"Settings",IconMotion::Tilt()),
                                        new ScrollView);
        settings->Add(new PageTitle(L"Settings"));
        settings->Add(new ToggleSwitch(L"Enable animations",Animations(),[this](bool on) {
            Animations(on);
            Invalidate();
        }));
        auto buttons = DefaultCaptionButtons();
        buttons.insert(buttons.begin(), CaptionButton{CaptionButtonRole::Custom,true,favorite,
            [nav]{ nav->Select(1); }});
        SetCaptionButtons(std::move(buttons));
        return nav;
    }
};
int main(int argc, char **argv) {
    const bool check = argc == 2 && std::string(argv[1]) == "--check";
    Demo demo;
    if (check) {
        demo.showCommand = SW_HIDE;
        Animations(true);
    }
    auto *nav = demo.Build();
    if (!demo.Create(760,500,true,nullptr)) return 1;
    if (!check) return demo.Run();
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
