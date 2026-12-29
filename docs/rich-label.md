# RichLabel

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/rich-label-dark.png">
  <img src="img/rich-label-light.png" width="406" alt="Inline bold, code and italic text in a label">
</picture>

Include `micula/rich_label.h`. A `RichLabel` has the same text, role, wrapping,
secondary color, and pointer behavior as a `Label`. Use `SetRichText` or
`SetMarkup` to replace text and spans together. Both clear old inline objects.
Use `SetSpans` for UTF-16 ranges in existing text. See [text styling](text-styling.md)
for the markup subset, theme colors and syntax rules.

```cpp
auto *label = Add(new micula::RichLabel(L""));
label->SetMarkup(L"Status: <b><span color='success'>Ready</span></b>");
```

[All controls](controls.md)
