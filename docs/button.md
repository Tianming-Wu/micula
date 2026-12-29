# Button

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/button-dark.png">
  <img src="img/button-light.png" width="376" alt="Accent, standard and link buttons">
</picture>

```cpp
Button(Text label, ButtonStyle style, std::function<void()> onClick);
```

| Member | Description |
|---|---|
| `GetLabel()`, `SetLabel(Text)` | Text. |
| `ButtonStyle style` | `Accent` (the page's main action), `Standard`, `Subtle` (no box until hovered), `Link` (accent-colored text, hand cursor). |
| `Icon icon` | Optional icon, `glyph::kFolder` or an `Icon` of the page's own, drawn at the left -- or centred on the button when there is no label, so that an icon-only button is as wide as it looks. |
| `bool leftAlign` | Left-align the label instead of centering it. For navigation lists. |
| `std::function<void()> onClick` | Called on click, Space or Enter while enabled. |
| `float PreferredWidth(const Fonts *f, float controlH = metric::kControlH) const` | Label width plus padding, at least 100 DIPs. |

```cpp
Add(new micula::Button(L"Save", micula::ButtonStyle::Accent, [this] { Save(); }));
```

[All controls](controls.md)
