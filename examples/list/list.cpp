#include <micula/micula.h>
using namespace micula;

struct Demo : Window {
    const wchar_t *ClassName() const override { return L"Micula.ListDemo"; }
    const wchar_t *Title() const override { return L"Micula ListView"; }
    struct Action {
        int key;
        std::wstring name, position;
        int delay;
    };
    std::vector<Action> actions;
    std::vector<int> positions;
    void Index() {
        for (int i = 0; i < int(actions.size()); ++i)
            positions[actions[i].key] = i;
    }
    void Build() {
        auto *root = EnsureContent();
        root->SetLayout(new StackLayout);
        root->Add(new PageTitle(L"Action sequence"));
        auto *list = new ListView;
        root->Add(new ToggleSwitch(L"Compact rows", false, [list](bool on) {
            list->SetRowHeight(on ? 28.f : 36.f);
        }));
        root->Add(new ToggleSwitch(L"Show check boxes", false, [list](bool on) { list->SetCheckBoxes(on); }));
        root->Add(new ToggleSwitch(L"Accelerate scrolling outside the list", false, [list](bool on) {
            list->autoScroll->accelerateOutside = on;
        }));
        auto *status = root->Add(new Label(L""));
        root->Add(list);
        for (int i = 0; i < 10000; ++i) {
            const wchar_t *names[] = {L"Click", L"Move", L"Key down", L"Wait", L"Key up"};
            actions.push_back({i, names[i % 5],
                               i % 5 < 2    ? L"(1250, 650)"
                               : i % 5 == 3 ? L""
                                            : L"Ctrl + A",
                               50 + (i % 9) * 50});
        }
        positions.resize(actions.size());
        Index();
        list->keyAt = [this](int i) { return actions[i].key; };
        list->indexOf = [this](int key) { return key >= 0 && key < int(positions.size()) ? positions[key] : -1; };
        list->itemText = [this](int i) {
            auto &a = actions[i];
            return a.name + L" " + a.position + L" " + std::to_wstring(a.delay) + L" ms";
        };
        list->onDrawItem = [this](const Painter &p, const ListRow &row) {
            const auto &a = actions[row.index];
            auto r = row.contentRect;
            auto field = [&](float w, const std::wstring &text, bool muted) {
                auto b = Rect(r.left, r.top, w, Height(r));
                r.left += w;
                p.Text(text, b, p.font->body, muted ? p.pal->textSecondary : p.pal->textPrimary);
            };
            float available = Width(r);
            field(55, std::to_wstring(row.index + 1), true);
            field((std::max)(80.f, (available - 135) * .46f), a.name, false);
            field((std::max)(0.f, Width(r) - 80), a.position, true);
            field(80, std::to_wstring(a.delay) + L" ms", false);
        };
        list->onMoveRequested = [this, list](const auto &from, int to) {
            std::vector<Action> next;
            next.reserve(actions.size());
            auto source = from.begin();
            auto insert = [&] {
                for (int i : from)
                    next.push_back(std::move(actions[i]));
            };
            for (int i = 0; i < int(actions.size()); ++i) {
                if (source != from.end() && *source == i) {
                    ++source;
                    continue;
                }
                if (int(next.size()) == to)
                    insert();
                next.push_back(std::move(actions[i]));
            }
            if (int(next.size()) == to)
                insert();
            actions.swap(next);
            Index();
            list->NotifyMoved(from, to);
        };
        list->onSelectionChanged = [status, list](auto &) {
            status->SetText(std::to_wstring(list->Selection().size()) + L" selected   /   10,000 actions");
        };
        list->reorder = true;
        list->SetSelectionMode(ListSelectionMode::Extended);
        list->SetItemCount(int(actions.size()));
        list->Select(0);
    }
};
int wmain() {
    Demo demo;
    demo.Build();
    return demo.Create(560, 720, true, nullptr) ? demo.Run() : 1;
}
