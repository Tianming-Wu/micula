#include "pages.h"

using namespace micula;

void AddActions(ScrollView *page, Window &window) {
    page->Add(new PageTitle(L"操作"));
    auto *root = window.EnsureContent();
    const KeyCombination defaults{MOD_CONTROL | MOD_SHIFT, 'T'};
    const KeyCombination reserved{MOD_WIN | MOD_SHIFT, 'V'};
    auto *binding = page->Add(new Card(L"快捷键", L"选择组合键。"));
    auto *edit = binding->Set(new ShortcutButton(reserved));
    ShortcutRules rules;
    rules.requireAnyModifier = MOD_WIN | MOD_CONTROL | MOD_ALT;
    rules.validate = [reserved](KeyCombination keys) -> micula::Text {
        if (keys.Encode() == reserved.Encode()) return L"已分配给「查看记录」。";
        return ProbeGlobalShortcutText(keys);
    };
    edit->SetWarning(rules.validate(edit->value));
    edit->onClick = [root, edit, defaults, rules] {
        root->Add(new ShortcutDialog(edit->value, defaults, [edit](KeyCombination keys) {
            edit->value = keys;
            edit->SetWarning({});
            edit->InvalidateLayout();
        }, rules));
    };

    auto *fixed = page->Add(new Card(L"查看记录", L"此快捷键为只读。"));
    fixed->Set(new ShortcutButton(reserved));

    page->Add(new Card(L"退出示例"))->Set(new Button(L"关闭", ButtonStyle::Accent, [root, &window] {
        auto *dialog = root->Add(new Dialog(L"关闭 Gallery？", L"此窗口中的设置不会保存。"));
        dialog->AddButton(L"取消", 0);
        dialog->AddButton(L"关闭", 1, ButtonStyle::Accent);
        dialog->onResult = [&window](int result) {
            if (result == 1) window.Close();
        };
    }));
}
