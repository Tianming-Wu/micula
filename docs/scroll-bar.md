# ScrollBar

```cpp
explicit ScrollBar(std::function<void(float to, bool glide)> onScroll);
```

A vertical scroll bar that follows WinUI: hidden, a thin indicator while the page is
scrolled or the pointer is over it, and expanded with arrows when the pointer rests on
it. When Windows' "Always show scrollbars" setting is on, it stays expanded.

A custom scrolling container sets the geometry during arrangement and updates
`value` and `drawn` as the content scrolls.

| Member | Description |
|---|---|
| `D2D1_RECT_F rect` | Its position. `ScrollBar::kSize` (12) DIPs wide. |
| `D2D1_RECT_F area` | The scrolling area. Pointer movement over it shows the indicator. |
| `float viewport` | Visible height of the scrolling area. |
| `float extent` | Full height of the content. |
| `float value` | Current scroll position, 0 to `extent - viewport`. |
| `float drawn` | The position the content is drawn at. Equal to `value` unless the page glides. |
| `bool visible` | Set false when there is nothing to scroll. |
| `float alpha` | What the bar is drawn at, for a bar on a surface that fades: a navigation pane, whose bar has to go with it. 1 by default. |

| Member | Description |
|---|---|
| `onScroll(float to, bool glide)` | The bar asks the page to scroll to `to`. `glide` is false while the thumb is dragged, when the content must follow the pointer exactly. |
| `void Wake()` | Shows the indicator and restarts its 2-second timeout. Call it when the page scrolls. |
| `void Poll()` | Updates the bar's state and timers. Call it after `Wake()`. |

For a scrolling page, [ScrollView](layout.md#scrolling-belongs-to-the-container) manages the bar for you.

[All controls](controls.md)
