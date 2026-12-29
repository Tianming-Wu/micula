#include "pages.h"

using namespace micula;

void AddColors(ScrollView *page) {
    page->Add(new PageTitle(L"颜色"));
    auto *swatch = page->Add(new Card(L"颜色", L"点击色块选色，空格切换区域，方向键微调。"));
    swatch->Set(new ColorPickerButton(Rgb(0x0078D4, 0.8f), true))->SetAccessibleName(L"颜色");
    auto *exact = page->Add(new Card(L"精确选色", L"输入 HEX 或切换 RGB / HSV，按 Enter 应用。"));
    auto *exactRow = exact->Set(new View());
    exactRow->SetLayout(new RowLayout());
    auto *separate = exactRow->Add(new CheckBox(L"独立弹窗", true, {}));
    auto *exactButton = exactRow->Add(new ColorPickerButton(Rgb(0x9055D6, .75f), true,
        ColorPickerVariant::WithInputs, ColorPickerLayout::HueSaturation, ColorPickerHost::Popup));
    exactButton->SetAccessibleName(L"精确选色");
    separate->onChange = [exactButton](bool on) {
        exactButton->SetPresentation(on ? ColorPickerHost::Popup : ColorPickerHost::Layer);
    };
    auto addPicker = [page](const wchar_t *name, ColorPickerLayout kind) {
        auto *row = page->Add(new Card(name));
        row->Set(new ColorPickerButton(Rgb(0x2D91C4, .8f), true, ColorPickerVariant::WithInputs, kind))
            ->SetAccessibleName(name);
    };
    addPicker(L"饱和度与明度色板", ColorPickerLayout::SaturationValue);
    auto *triangleRow = page->Add(new Card(L"色相环 · 三角形"))->Set(new View());
    triangleRow->SetLayout(new RowLayout());
    auto *follow = triangleRow->Add(new CheckBox(L"跟随色相旋转", true, {}));
    auto *triangle = triangleRow->Add(new ColorPickerButton(Rgb(0x2D91C4, .8f), true,
        ColorPickerVariant::WithInputs, ColorPickerLayout::WheelTriangle));
    triangle->SetAccessibleName(L"色相环 · 三角形");
    triangle->SetTriangleFollowsHue(follow->checked);
    follow->onChange = [triangle](bool on) { triangle->SetTriangleFollowsHue(on); };
    addPicker(L"色相环 · 正方形", ColorPickerLayout::WheelSquare);
}
