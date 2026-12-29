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

struct Region {};
std::wstring FormatArgument(Region, const Language &language) {
    return {language.locale.begin(), language.locale.end()};
}

struct Observer : View {
    int calls = 0;
    std::wstring title;
    std::function<void()> action;
    void OnLanguageChanged() override {
        ++calls;
        auto language = LanguageContext();
        title = language ? Text("ui.title"_tr).Resolve(*language) : L"";
        if (action) action();
    }
};

static int CheckTree() {
    View first;
    Language english{en, {}, en};
    Language chinese{zh, {}, en, "zh-CN"};
    Widget::Item item{};
    auto *tree = first.Add(new TreeView);
    tree->rect = Rect(0, 0, 300, 200);
    auto *root = tree->Add("ui.title"_tr);
    root->SetTips("ui.count"_tr(3));
    auto *leaf = root->Add("ui.options"_tr[1]);
    auto *other = tree->Insert(nullptr, 1, L"Fixed");
    tree->checkMode = TreeCheckMode::Independent;
    root->SetChecked(true);
    auto *custom = first.Add(new Label(root->TextSource()));
    first.SetLanguage(english);
    CHECK(root->GetText() == L"Settings" && custom->GetText() == L"Settings");
    CHECK(leaf->GetText() == L"Two" && tree->TipAt(40, 16).text == L"Selected 3");
    tree->Select(root);
    const int treeVersion = tree->AccessibleStructureVersion();
    CHECK(tree->VisibleCount() == 2 && !root->Expanded());

    first.SetLanguage(chinese);
    CHECK(tree->AccessibleStructureVersion() != treeVersion);
    CHECK(tree->Selected() == root && root->Checked() == TreeCheck::On && !root->Expanded());
    CHECK(tree->TipAt(40, 16).text == L"已选择 3 项" && custom->GetText() == L"设置");
    CHECK(tree->AccessibleItem(root->id, item) && std::wstring(item.name) == L"设置");
    Widget::HierarchySnapshot snapshot;
    tree->AccessibleSnapshot(snapshot);
    CHECK(snapshot.entries.size() == 2 && std::wstring(snapshot.names.c_str() + snapshot.entries[0].name) == L"设置");
    root->Expand();
    CHECK(tree->VisibleCount() == 3 && leaf->GetText() == L"二");
    other->SetText("ui.options"_tr[0]);
    CHECK(other->GetText() == L"一");
    tree->SetLanguage(english);
    CHECK(other->GetText() == L"One" && root->GetTips() == L"Selected 3");
    tree->InheritLanguage();
    CHECK(other->GetText() == L"一" && root->Expanded());
    other->SetText(L"Fixed");
    CHECK(other->GetText() == L"Fixed");
    return 0;
}

int main() {
    CHECK(CheckTree() == 0);
    struct TestWindow : Window {
        const wchar_t *ClassName() const override { return L"LocalizationTest"; }
        const wchar_t *Title() const override { return L"Localization"; }
        int changes = 0;
        void OnLanguageChanged() override { ++changes; }
    } first, second;
    {
        App config;
        TestWindow page;
        auto *region = page.Add(new Label("ui.count"_tr(Region{})));
        config.Add(page);
        config.SetBaseLanguage("en");
        config.AddLanguage("zh-CN", zh, lang::zh_CN);
        config.AddLanguage("fr", TranslationCatalog{});
        CHECK(config.SetLanguage("ZH_cn") && config.LanguageTag() == "zh-CN");
        CHECK(region->GetText() == L"已选择 zh-CN 项");
        config.SetFormatLocale("de-DE");
        CHECK(region->GetText() == L"已选择 de-DE 项");
        CHECK(config.LanguageTag() == "zh-CN");
        CHECK(config.SetLanguage("fr") && region->GetText() == L"ui.count");
        config.AddLanguage("en", en);
        CHECK(region->GetText() == L"Selected de-DE");
        config.SetFormatLocale({});
        CHECK(region->GetText() == L"Selected fr");
        config.SetBaseLanguage("zh-CN");
        CHECK(region->GetText() == L"已选择 fr 项");
        config.SetBaseLanguage("en");
        CHECK(config.UsePreferredLanguage("zh-Hant-TW") && config.LanguageTag() == "en");
        config.AddLanguage("zh-Hant", TranslationCatalog{});
        CHECK(config.UsePreferredLanguage("zh_hant_TW") && config.LanguageTag() == "zh-Hant");
        CHECK(!config.SetLanguage("fr-CA"));
        CHECK(config.UsePreferredLanguage("fr-CA") && config.LanguageTag() == "fr");
        CHECK(!config.UsePreferredLanguage("es", "missing") && config.LanguageTag() == "fr");
        CHECK(config.UsePreferredLanguage("es", "zh-CN") && config.LanguageTag() == "zh-CN");
        config.AddLanguage("zh-CN", en);
        CHECK(region->GetText() == L"Selected zh-CN");
        config.AddLanguage("custom", Language{{}, {}, zh, "ja-JP"});
        CHECK(config.SetLanguage("custom") && region->GetText() == L"已选择 ja-JP 项");
        config.SetLanguage(Language{en, {}, {}, "it-IT"});
        config.SetFormatLocale("fr-FR");
        CHECK(config.LanguageTag().empty() && region->GetText() == L"Selected it-IT");
        CHECK(config.UseSystemLanguage() && !config.LanguageTag().empty());
    }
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
    drop->SetOptions(std::vector<std::wstring>{L"fixed"});
    CHECK(drop->Options()[0] == L"fixed");
    drop->SetOptions(TextOptions("ui.options"_tr, 2), 1);
    seg->SetOptions({L"fixed", "ui.count"_tr(4)}, 1);
    CHECK(drop->AccessibleValue(display) && display == L"Two");
    CHECK(seg->Options()[1] == L"Selected 4");
    CHECK(app.SetLanguage("zh-CN"));
    CHECK(drop->selected == 1 && drop->AccessibleValue(display) && display == L"二");
    CHECK(seg->selected == 1 && seg->Options()[0] == L"fixed" && seg->Options()[1] == L"已选择 4 项");
    CHECK(app.SetLanguage("en-US"));
    auto *watch = panel->Add(new Observer);
    watch->visible = false;
    const int changes = first.changes;
    first.SetTitle(L"Fixed title");
    CHECK(app.SetLanguage("en-US") && !watch->calls && first.changes == changes);
    CHECK(app.SetLanguage("zh-CN") && watch->calls == 1 && watch->title == L"设置");
    CHECK(first.changes == changes + 1);
    panel->SetLanguage(english);
    CHECK(watch->calls == 2 && watch->title == L"Settings");
    CHECK(app.SetLanguage("en-US") && app.SetLanguage("zh-CN") && watch->calls == 2);
    panel->InheritLanguage();
    CHECK(watch->calls == 3 && watch->title == L"设置");
    auto *gone = panel->Add(new Observer);
    int unexpected = 0;
    gone->action = [&] { ++unexpected; };
    watch->action = [&] { panel->Remove(gone); };
    CHECK(app.SetLanguage("en-US") && !unexpected);
    watch->action = [&] { if (watch->title == L"设置") app.SetLanguage("en-US"); };
    auto *later = panel->Add(new Observer);
    CHECK(app.SetLanguage("zh-CN"));
    CHECK(later->calls == 1 && later->title == L"Settings" && watch->title == L"Settings");
    View detached;
    auto *killer = detached.Add(new Observer);
    auto *victim = detached.Add(new Observer);
    victim->action = [&] { ++unexpected; };
    killer->action = [&] { detached.Remove(victim); };
    detached.SetLanguage(english);
    CHECK(!unexpected && killer->calls == 1);
}
