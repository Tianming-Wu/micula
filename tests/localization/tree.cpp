#include <micula/micula.h>
#include <cstdio>

using namespace micula;
using namespace micula::literals;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d %s\n", __LINE__, #expr); return 1; } } while (0)

constexpr TranslationEntry en[] = {
    {"ui.options", L"One\0Two"}, {"ui.title", L"Settings"}, {"ui.count", L"Selected {0}"}
};
constexpr TranslationEntry zh[] = {
    {"ui.options", L"一\0二"}, {"ui.title", L"设置"}, {"ui.count", L"已选择 {0} 项"}
};

int main() {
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
}
