#include <micula/micula.h>
#include <micula/lang/zh_CN.h>
#include <cstdio>

using namespace micula;
using namespace micula::literals;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d %s\n", __LINE__, #expr); return 1; } } while (0)

constexpr TranslationEntry en[] = {
    {"ui.options", L"One\0Two"}, {"ui.title", L"Settings"}, {"ui.count", L"Selected {0}"}
};
constexpr TranslationEntry zh[] = {
    {"ui.options", L"一\0二"}, {"ui.title", L"设置"}, {"ui.count", L"已选择 {0} 项"}, {"micula.common.save", L"确定"}
};

int main() {
    struct TestWindow : Window {
        const wchar_t *ClassName() const override { return L"LocalizationTest"; }
        const wchar_t *Title() const override { return L"Localization"; }
    } first, second;
    App app;
    Language english{en, {}, en};
    Language chinese{zh, lang::zh_CN, en, "zh-CN"};
    app.AddLanguage("en-US", english);
    app.AddLanguage("zh-CN", chinese);
    auto *panel = first.Add(new View);
    auto *label = panel->Add(new Label("ui.count"_tr(7)));
    auto *title = second.Add(new PageTitle("ui.title"_tr));
    first.SetTitle("ui.title"_tr);
    auto *box = panel->Add(new TextBox);
    box->SetPlaceholder("ui.title"_tr);
    box->SetText(L"untranslated");
    auto *card = panel->Add(new Card("ui.title"_tr, "ui.count"_tr(2)));
    card->value = [] { return "ui.options"_tr[1]; };
    auto *toggle = card->Set(new ToggleSwitch(L"", true, nullptr));
    auto *check = panel->Add(new CheckBox("ui.title"_tr, true, nullptr));
    check->SetTips("ui.count"_tr(3));
    auto *drop = panel->Add(new DropDown(TextOptions("ui.options"_tr, 2), 1, nullptr));
    auto *seg = panel->Add(new Segmented({"ui.options"_tr[0], "ui.options"_tr[1]}, 0, nullptr));
    auto *tabs = panel->Add(new TabStrip);
    tabs->AddTab("ui.title"_tr);
    auto *nav = panel->Add(new NavigationView);
    nav->AddPage({glyph::kSettings, "ui.title"_tr}, new View);
    Menu menu;
    menu.languageHost = &first;
    menu.openerUid = box->uid;
    menu.Item("ui.title"_tr);
    Widget::Item item{};
    std::wstring display;
    ShortcutRules rules;
    rules.requireAnyModifier = MOD_CONTROL;
    auto *dialog = first.Add(new ShortcutDialog({MOD_SHIFT, 'X'}, {}, nullptr, rules));
    auto *empty = first.Add(new ShortcutButton({}));
    CHECK(dialog->GetTitle() == L"Shortcut");
    CHECK(dialog->buttons.back()->GetLabel() == L"Save");
    CHECK(label->GetText() == L"ui.count");
    app.Add(first);
    app.Add(second);
    CHECK(app.SetLanguage("en-US"));
    CHECK(label->GetText() == L"Selected 7");
    CHECK(drop->AccessibleValue(display) && display == L"Two");
    CHECK(std::wstring(first.DisplayTitle()) == L"Settings");
    CHECK(menu.panel->AccessibleItem(0, item) && std::wstring(item.name) == L"Settings");
    CHECK(dialog->Diagnostic() == dialog->GetBody() && !dialog->buttons.back()->enabled);
    const auto key = dialog->candidate.Encode();
    second.SetLanguage(english);
    first.layoutDirty = false;
    CHECK(app.SetLanguage("zh-CN"));
    CHECK(std::wstring(first.DisplayTitle()) == L"设置");
    CHECK(drop->AccessibleValue(display) && display == L"二" && drop->selected == 1);
    CHECK(seg->AccessibleItem(0, item) && item.selected && std::wstring(item.name) == L"一");
    CHECK(box->GetPlaceholder() == L"设置" && box->text == L"untranslated" && box->GetClearLabel() == L"清空");
    CHECK(card->value().Resolve(*card->LanguageContext()) == L"二");
    CHECK(card->GetDetail() == L"已选择 2 项" && toggle->on && std::wstring(toggle->AccessibleLabel()) == L"设置");
    CHECK(check->GetLabel() == L"设置" && check->checked && check->TipAt(0, 0).text == L"已选择 3 项");
    CHECK(tabs->TitleAt(0) == L"设置" && tabs->Selected() == 0);
    CHECK(nav->pane->AccessibleItem(0, item) && std::wstring(item.name) == L"设置");
    CHECK(menu.panel->AccessibleItem(0, item) && std::wstring(item.name) == L"设置");
    CHECK(first.layoutDirty && label->GetText() == L"已选择 7 项");
    CHECK(std::wstring(label->AccessibleName()) == label->GetText());
    CHECK(dialog->GetTitle() == L"快捷键" && dialog->GetBody().find(L"修饰键") != std::wstring::npos);
    CHECK(dialog->Diagnostic() == dialog->GetBody() && dialog->candidate.Encode() == key);
    CHECK(dialog->buttons.back()->GetLabel() == L"确定" && dialog->clear->GetLabel() == L"清空");
    CHECK(std::wstring(empty->AccessibleName()) == L"未设置快捷键");
    CHECK(title->GetText() == L"Settings");
    second.InheritLanguage();
    CHECK(title->GetText() == L"设置");
    panel->SetLanguage(english);
    CHECK(label->GetText() == L"Selected 7");
    CHECK(menu.panel->AccessibleItem(0, item) && std::wstring(item.name) == L"Settings");
    CHECK(drop->Options()[1] == L"Two" && box->text == L"untranslated");
    panel->InheritLanguage();
    CHECK(label->GetText() == L"已选择 7 项");
    CHECK(drop->Options()[1] == L"二" && drop->AccessibleSetValue(L"一") && drop->selected == 0);
    label->SetText(L"fixed");
    CHECK(!app.SetLanguage("unknown") && title->GetText() == L"设置");
    CHECK(app.SetLanguage("en-US"));
    CHECK(label->GetText() == L"fixed" && title->GetText() == L"Settings");
    CHECK(dialog->candidate.Encode() == key && dialog->GetTitle() == L"Shortcut");
}
