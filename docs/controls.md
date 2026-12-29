# Controls

Add controls once to a [widget tree](widget.md). The parent's [layout](layout.md)
uses each child's preferred size to arrange it. Heights below are in DIPs.
See [Localization](localization.md) for translatable labels and options.

## Text and images

| Control | Height | Value | Callback |
|---|---|---|---|
| [Label](label.md) | Fits text | `GetText()` | |
| [RichLabel](rich-label.md) (Windows) | Fits formatted text | `GetText()` | |
| [MarkdownView](markdown-view.md) (Windows) | Fits document | Markdown source | |
| [CodeBlock](markdown-view.md#code-layout-and-line-height) (Windows) | Fits code and optional scrollbar | Literal text | |
| [ImageView](image-view.md) (Windows) | Set by the caller | Image source | |

## Actions and input

| Control | Height | Value | Callback |
|---|---|---|---|
| [Button](button.md) | 32 | | `onClick()` |
| [CheckBox](check-box.md) | 32, or 44 with `detail` | `checked` | `onChange(bool)` |
| [ToggleSwitch](toggle-switch.md) | 32, or 44 with `detail` | `on` | `onChange(bool)` |
| [Segmented](segmented.md) | 32 | `selected` | `onChange(int)` |
| [Slider](slider.md) | 32 | `value` | `onChange(float)`, `onCommit(float)` |
| [DropDown](drop-down.md) | 32 | `selected` | `onChange(int)` |
| [TextBox](text-box.md) | 32, or `lines` of them | `text` | `onChange(text)`, `onCommit(text)` |
| [ColorPicker](color-picker.md) | 180 by default (compact) | `Color()` | `onChange(ColorF)`, `onCommit(ColorF)` |
| [ColorPickerButton](color-picker.md#swatch-button) | Fits swatch | `Color()` | `onChange(ColorF)`, `onCommit(ColorF)` |
| [ColorPreview](color-picker.md#inline-editor-and-preview) | Fits preview | `SetColor(ColorF)` | |
| [ShortcutButton](shortcut.md) | Fits keycaps | `value` | `onClick()` |
| [ShortcutDialog](shortcut.md) | Fits content | `candidate` | `onSave(KeyCombination)` |
| [Dialog](dialog.md) | Fits content | Result | `onResult(int)` |

## Navigation and containers

| Control | Height | Value | Callback |
|---|---|---|---|
| [TabStrip](tab-strip.md) (Windows) | 32 | `Selected()` | `onSelectionChanged(int)` |
| [SideNav](side-nav.md) | Available height | `selected` | `onSelect(int)` |
| [PageHost](page-host.md) | Available height | Active page | |
| [ScrollBar](scroll-bar.md) | 12 wide | `value` | `onScroll(to, glide)` |

[ListView](list-view.md) and [TreeView](tree-view.md) support selection and reordering.
Use [cards](cards.md) to group settings or expand a section.

See [Title bar layout](window.md#title-bar-layout) for caption controls and
[Viewports](viewports.md) for interactive 2D and 3D scenes.

## Progress and charts

| Control | Height | Value | Callback |
|---|---|---|---|
| [ProgressBar](progress-bar.md) | any | `value` | |
| [ProgressRing](progress-ring.md) | any, square | `value` | |

[Chart](chart.md) plots lines, areas, bars and scatter points. [Radial charts](radial-charts.md) covers
`PieChart`, `SunburstChart`, `RoseChart` and `MultiRingChart`.
