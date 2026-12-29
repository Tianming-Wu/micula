# Label

```cpp
auto *label = page->Add(new micula::Label(L"Ready"));
label->SetAlign(micula::TextAlign::Center);
```

`Label` and `RichLabel` support `TextAlign::Left` (the default),
`TextAlign::Center`, and `TextAlign::Right`. Call `SetAlign` to align the text
within the widget's assigned rectangle. Give a single-line label extra width
in the layout to make the alignment visible. For a wrapped label, each line
is aligned within the rectangle.

[RichLabel](rich-label.md) adds formatting to individual ranges.

[All controls](controls.md)
