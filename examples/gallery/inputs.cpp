#include "pages.h"

using namespace micula;

void AddInputs(ScrollView *page) {
    page->Add(new PageTitle(L"输入"));
    auto *name = page->Add(new Card(L"设备名称"))->Set(new TextBox);
    name->SetText(L"Living room");

    auto *sound = page->Add(new Card(L"音量"));
    auto *volume = sound->Set(new Slider(50, 0, 100, 1, nullptr));
    sound->value = [volume] { return std::to_wstring(int(volume->value)) + L"%"; };

    page->Add(new Card(L"画质"))->Set(new Segmented({L"流畅", L"标准", L"清晰"}, 1, nullptr));
    page->Add(new Card(L"帧率"))->Set(new DropDown({L"30 fps", L"60 fps", L"120 fps"}, 1, nullptr));
    page->Add(new Card(L"录制"))->Set(new CheckBox(L"包含设备音频", true, nullptr));
}
