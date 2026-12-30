#include "pages.h"

using namespace micula;

void AddCards(ScrollView *page) {
    page->Add(new PageTitle(L"卡片"));
    auto *group = page->Add(new CardGroup);
    auto *notifications = group->Add(new Card(L"接收通知"));
    auto *sound = group->Add(new Card(L"提示音"));
    sound->Set(new DropDown({L"无", L"默认", L"铃声"}, 1, nullptr));
    group->Add(new Card(L"应用图标角标"))->Set(new ToggleSwitch(L"", true, nullptr));

    // Hiding a row keeps its selection and lets the group update the joined corners.
    notifications->Set(new ToggleSwitch(L"", true, [group, sound](bool on) {
        group->SetVisible(sound, on);
    }));

    auto *quiet = page->Add(new CardExpander(L"免打扰时段"));
    quiet->header->Set(new ToggleSwitch(L"启用", false, nullptr));
    quiet->Add(new Card(L"开始"))->Set(new DropDown({L"21:00", L"22:00", L"23:00"}, 1, nullptr));
    quiet->Add(new Card(L"结束"))->Set(new DropDown({L"07:00", L"08:00", L"09:00"}, 0, nullptr));

    auto *preview = page->Add(new CardExpander(L"通知预览", L"滑动展开和收起"));
    preview->animation = CardExpanderAnimation::Slide;
    preview->Add(new Card(L"显示发件人"))->Set(new ToggleSwitch(L"", true, nullptr));
    preview->Add(new Card(L"显示消息正文"))->Set(new ToggleSwitch(L"", false, nullptr));
    page->Add(new Card(L"保留通知历史"))->Set(new ToggleSwitch(L"", true, nullptr));
}
