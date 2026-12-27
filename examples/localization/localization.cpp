#include <micula/micula.h>
#include <micula/lang/zh_CN.h>

namespace {
using namespace micula;
using namespace micula::literals;

constexpr TranslationEntry english[] = {
#include "en-US.lang"
};
constexpr TranslationEntry chinese[] = {
#include "zh-CN.lang"
};
static_assert(TranslationCatalog(english).Unique() && TranslationCatalog(chinese).Unique());

struct Demo : Window {
    const wchar_t *ClassName() const override { return L"MiculaLocalization"; }

    void Build(App &loop) {
        SetTitle("demo.title"_tr);
        auto *layout = new StackLayout();
        layout->padY = 20;
        SetLayout(layout);
        Add(new PageTitle("demo.title"_tr));
        Add(new DropDown({L"English", L"简体中文"}, loop.LanguageTag() == "zh-CN" ? 1 : 0, [&loop](int i) {
            loop.SetLanguage(i ? "zh-CN" : "en-US");
        }));
        Add(new Label("demo.hint"_tr))->wrap = true;
        auto *draft = Add(new TextBox);
        draft->SetPlaceholder("demo.placeholder"_tr);
        auto *count = Add(new Label("demo.length"_tr(0), TextRole::Caption));
        draft->onChange = [count](const std::wstring &value) {
            count->SetText("demo.length"_tr(value.size()));
        };
        Add(new Heading("demo.shortcut"_tr));
        auto *edit = Add(new ShortcutButton({}));
        edit->onClick = [this, edit] {
            Add(new ShortcutDialog(edit->value, {MOD_CONTROL, VK_F9}, [edit](KeyCombination keys) {
                edit->value = keys;
                edit->InvalidateLayout();
                edit->Invalidate();
            }));
        };
    }
};
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, wchar_t *, int) {
    micula::App app;
    app.AddLanguage("en-US", english);
    app.AddLanguage("zh-CN", chinese, micula::lang::zh_CN);
    app.UseSystemLanguage();
    Demo window;
    window.Build(app);
    app.Add(window);
    if (!window.Create(640, 500, true, nullptr)) return 1;
    return app.Run();
}
