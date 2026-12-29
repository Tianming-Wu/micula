#include "pages.h"

using namespace micula;

struct Collections : Window {
    const wchar_t *ClassName() const override { return L"Micula.Collections"; }
    const wchar_t *Title() const override { return L"Lists and trees"; }

    Collections() {
        auto *layout = new StackLayout;
        layout->padX = 0;
        layout->padY = 16;
        SetLayout(layout);
        auto *pages = new PageHost;
        auto *list = pages->AddPage(MakeListPage());
        auto *tree = pages->AddPage(MakeTreePage());
        Add(new Segmented({L"ListView", L"TreeView"}, 0, [pages, list, tree](int index) {
            pages->Show(index == 0 ? list : tree, PageTransition::None);
        }));
        Add(pages);
        pages->Show(list, PageTransition::None);
    }
};

int WINAPI wWinMain(HINSTANCE, HINSTANCE, wchar_t *, int) {
    micula::App app;
    Collections window;
    app.Add(window);
    if (!window.Create(660, 860, true, nullptr)) return 1;
    return app.Run();
}
