#include "pages.h"

using namespace micula;

struct Gallery : Window {
    const wchar_t *ClassName() const override { return L"Micula.Gallery"; }
    const wchar_t *Title() const override { return L"Micula Gallery"; }
    void MinSize(int *w, int *h) const override { *w = 720; *h = 480; }

    Gallery() {
        auto *layout = new StackLayout;
        layout->padX = 0;
        SetLayout(layout);

        auto *nav = Add(new NavigationView);
        nav->pane->style = PaneStyle::Fixed;
        nav->pane->ownToggle = false;
        nav->pane->openW = 176;
        AddInputs(nav->AddPage({glyph::kEdit, L"输入"}, new ScrollView));
        AddCards(nav->AddPage({glyph::kSettings, L"卡片"}, new ScrollView));
        AddColors(nav->AddPage({glyph::kColor, L"颜色"}, new ScrollView));
        AddActions(nav->AddPage({glyph::kHome, L"操作"}, new ScrollView), *this);
        nav->Select(0);
    }
};

int WINAPI wWinMain(HINSTANCE, HINSTANCE, wchar_t *, int) {
    micula::App app;
    Gallery window;
    app.Add(window);
    if (!window.Create(840, 580, true, nullptr)) return 1;
    return app.Run();
}
