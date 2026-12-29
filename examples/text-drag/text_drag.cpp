#include <micula/micula.h>

#include <cstdio>

using namespace micula;

namespace {

struct Demo : Window {
    std::wstring title;

    explicit Demo(const std::wstring &name) : title(L"Micula Text Drag - " + name) {
        auto *root = EnsureContent();
        auto *stack = new StackLayout();
        stack->padX = 18.0f;
        stack->padY = 12.0f;
        root->SetLayout(stack);
        root->Add(new Label(L"Select text, then drag from inside the selection."));

        auto *field = root->Add(new TextBox());
        field->SetAccessibleName(L"Text for dragging");
        field->mode = TextMode::Multiline;
        field->lines = 5;
        field->textDragDrop = TextDragDrop::Ole;
        field->SetText(name + L": Micula — \u62d6\u653e\u6d4b\u8bd5 \U0001f642\r\n"
                       L"Drop text at any position in this field.");
    }

    const wchar_t *ClassName() const override { return L"MiculaTextDragExample"; }
    const wchar_t *Title() const override { return title.c_str(); }
};

}  // namespace

int wmain(int argc, wchar_t **argv) {
    micula::App app;
    Demo demo(argc > 1 ? argv[1] : L"Demo");
    app.Add(demo);
    if (!demo.Create(480, 230, true, nullptr)) return 1;
    const HRESULT status = demo.EnableDropTarget();
    if (FAILED(status)) {
        std::fprintf(stderr, "Could not enable OLE drop target (HRESULT 0x%08lx).\n",
                     static_cast<unsigned long>(status));
        return 1;
    }
    return app.Run();
}
