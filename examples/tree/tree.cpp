#include <micula/micula.h>

using namespace micula;

struct Demo : Window {
    const wchar_t *ClassName() const override { return L"Micula.TreeDemo"; }
    const wchar_t *Title() const override { return L"Micula TreeView"; }

    TreeView *view = nullptr;
    Label *stats = nullptr;
    void OnTick(float) override {
        if (stats)
            stats->SetText(std::to_wstring(view->VisibleCount()) + L" visible rows   /   " +
                           std::to_wstring(view->RealizedCount()) + L" prepared   /   " +
                           std::to_wstring(int(view->ContentHeight())) + L" DIP");
    }

    void Build() {
        auto *root = EnsureContent();
        root->SetLayout(new StackLayout);
        root->Add(new PageTitle(L"TreeView"));
        auto *tree = view = new TreeView;
        root->Add(new ToggleSwitch(L"Allow moving between folders", false, [tree](bool on) {
            tree->reorderMode = on ? TreeReorderMode::Hierarchy : TreeReorderMode::Siblings;
        }));
        root->Add(new ToggleSwitch(L"Touch handle instead of hold", false, [tree](bool on) {
            tree->touchReorder = on ? TreeTouchReorder::SelectedHandle : TreeTouchReorder::Auto;
            tree->Invalidate();
        }));
        root->Add(new ToggleSwitch(L"Preview border", false, [tree](bool on) { tree->previewStroke = on; }));
        root->Add(new Label(L"Root and child background opacity"));
        root->Add(new Slider(tree->rootOpacity, .5f, 1.f, .05f, [tree](float v) { tree->rootOpacity = v; }));
        root->Add(new Slider(tree->childOpacity, .4f, 1.f, .05f, [tree](float v) { tree->childOpacity = v; }));
        root->Add(new ToggleSwitch(L"Expand on drag hover", true, [tree](bool on) { tree->expandOnHover = on; }));
        root->Add(new ToggleSwitch(L"Multiple selection", false, [tree](bool on) { tree->SetMultiSelect(on); }));
        root->Add(new DropDown({L"No check boxes", L"Independent checks", L"Cascading checks"}, 0, [tree](int mode) {
            tree->checkMode = static_cast<TreeCheckMode>(mode);
            tree->Invalidate();
        }));
        stats = root->Add(new Label(L""));
        root->Add(tree);
        tree->guides = TreeGuide::OnHover;
        auto *large = tree->Add(L"10,000 rows of varying heights", glyph::kFolder);
        large->SetHasUnrealizedChildren();
        tree->onExpanding = [](TreeNode &node) {
            if (!node.HasUnrealizedChildren())
                return;
            for (int i = 1; i <= 10000; ++i) {
                auto *item = node.Add(L"Record " + std::to_wstring(i), {}, true);
                item->SetHeight(i % 2 ? 32.f : 48.f);
                item->SetTips(item->TextSource());
            }
            node.SetHasUnrealizedChildren(false);
        };
        tree->createRow = [](TreeNode &node) -> Widget * {
            return std::any_cast<bool>(&node.data) ? new Label(node.TextSource()) : nullptr;
        };
        tree->reorderMode = TreeReorderMode::Siblings;
        for (auto name : {L"Documents", L"Pictures", L"Projects", L"Archive"}) {
            auto *folder = tree->Add(name, glyph::kFolder);
            auto *sub = folder->Add(L"2026", glyph::kFolder);
            sub->Add(L"A long title to check clipping when a touch handle occupies the end of the row");
            sub->Expand();
            for (int i = 1; i <= 32; ++i)
                folder->Add(L"Item " + std::to_wstring(i), {}, i);
            folder->Expand();
        }
        tree->Select(tree->At(0));
    }
};

int wmain() {
    Demo demo;
    demo.Build();
    return demo.Create(620, 850, true, nullptr) ? demo.Run() : 1;
}
