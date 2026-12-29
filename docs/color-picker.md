# ColorPicker

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/color-picker-dark.png">
  <img src="img/color-picker-light.png" width="460" alt="Triangular color wheel with opacity, HEX and RGBA inputs">
</picture>

Use `ColorPickerButton` for a swatch that opens an editor, or place a `ColorPicker`
directly on the page. Both are in `micula/color_picker.h`.

## Swatch button

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/swatches-dark.png">
  <img src="img/swatches-light.png" width="260" alt="Four color swatches, two with partial opacity">
</picture>

The gallery uses a framed swatch that opens an HSV picker in a flyout. Click outside
or press Escape to dismiss it and keep the current color. The second constructor
argument enables the opacity bar. It defaults to false, which forces opaque colors.

```cpp
auto *swatch = page->Add(new ColorPickerButton(Rgb(0x0078D4, 0.8f), true));
swatch->SetAccessibleName(L"Color");
auto *exact = page->Add(new ColorPickerButton(Rgb(0x9055D6, .75f), true, ColorPickerVariant::WithInputs));
exact->SetPresentation(ColorPickerHost::Popup);
```

The button's fifth constructor argument selects the host. The default
`ColorPickerHost::Layer` opens inside the page. `ColorPickerHost::Popup` uses
an owned Windows popup that can extend beyond the page, positioned within the
anchor monitor's work area. Changing the host closes the current editor.
Both hosts use the same field measurements. The HEX field reserves room for
eight digits at the current font size. The component fields use two columns
and reserve space for three digits. On narrow pages the fields move below
the picker in one row. The panel then fits the wheel and any opacity bar.
Use `Measure(room)` for the preferred size at a particular width.

## Layouts

`HueSaturation` (left) and `SaturationValue` (right) use rectangular planes.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/color-planes-dark.png">
  <img src="img/color-planes-light.png" width="532" alt="Hue and saturation on the left, saturation and value on the right">
</picture>

`WheelSquare` (left) and `WheelTriangle` (right) put hue on the outer ring.
Both rows show the same color.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/color-wheels-dark.png">
  <img src="img/color-wheels-light.png" width="364" alt="Square and triangular selectors inside hue rings">
</picture>

Both the button and the inline editor accept `ColorPickerVariant::WithInputs` as
their third argument. The default is `Compact`. The optional fourth argument
selects the layout independently of the input panel and opacity bar.

| `ColorPickerLayout` | Main selection | Hue or brightness control |
|---|---|---|
| `HueSaturation` (default) | Hue across, saturation up | Brightness bar |
| `SaturationValue` | Saturation across, brightness up | Hue bar |
| `WheelSquare` | Saturation across, brightness up | Hue ring |
| `WheelTriangle` | Pure hue, white and black at the vertices | Hue ring |

```cpp
auto *wheel = page->Add(new ColorPickerButton(Rgb(0x2D91C4), true,
    ColorPickerVariant::WithInputs, ColorPickerLayout::WheelTriangle));
wheel->SetTriangleFollowsHue(true);
```

The pure vertex points up by default. With `SetTriangleFollowsHue(true)` it
tracks the hue marker clockwise around the ring. The selected point turns
with the triangle, preserving saturation and brightness. Both `ColorPicker`
and `ColorPickerButton` support changing this setting without changing the color.

Here the triangle follows the hue. The HSV fields show the same color as the
RGB example at the top of this page.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/color-hsv-dark.png">
  <img src="img/color-hsv-light.png" width="460" alt="Rotated triangle with hue, saturation, value and opacity fields">
</picture>

## Color values and clipboard

The input panel accepts HEX with an optional `#` and switches between RGB (0–255) and HSV (0–360°, 0–100%,
0–100%). With opacity enabled, A uses 0–255 and HEX uses `#RRGGBBAA`.
The copy button beside HEX puts the current color on the clipboard as `#RRGGBB`
or `#RRGGBBAA` when opacity is enabled. The HEX field keeps the same width in both modes.
Six hex digits keep the current alpha. Enter or leaving the field applies an
edit. Invalid input reverts to the previous value. Tab cycles within the flyout.
Disabling opacity reduces the flyout width by 36 DIPs and keeps the color plane
and brightness bar the same size.

On a narrow surface the fields move below the wheel. This example disables opacity.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/color-narrow-dark.png">
  <img src="img/color-narrow-light.png" width="236" alt="Compact-width square wheel with RGB inputs below">
</picture>

## Inline editor and preview

For an inline editor, pair a `ColorPicker` with a separate `ColorPreview`.

```cpp
auto *picker = page->Add(new ColorPicker(Rgb(0x0078D4, 0.8f), true));
auto *preview = page->Add(new ColorPreview(picker->Color()));
picker->onChange = [preview](ColorF color) { preview->SetColor(color); };
```

## Events and sizing

Use `onChange` for live updates and `onCommit` to save after a changed drag or key step.
`SetColor` and `SetAlphaEnabled` are silent. Disabling opacity resets alpha to 1.
Rectangular color planes are 240 DIPs wide unless the available space is narrower.
Wheels fit a circle inside the available space.
The compact inline editor defaults to 180 DIPs high (`preferredHeight`).
Both editors reserve 12 DIPs around the gradients so the selection ring stays visible.

## Keyboard controls

With the color plane or a bar focused, Space or Enter moves the accent outline
to the next region. Arrow keys adjust the selected region. Home and End set saturation or the selected bar to its minimum or maximum.

[All controls](controls.md)
