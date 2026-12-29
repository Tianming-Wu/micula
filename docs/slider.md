# Slider

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/slider-dark.png">
  <img src="img/slider-light.png" width="348" alt="Slider set to 65 percent">
</picture>

```cpp
Slider(float value, float lo, float hi, float step, std::function<void(float)> onChange);
```

| Member | Description |
|---|---|
| `float value`, `lo`, `hi`, `step` | Value and range. A dragged value is rounded to a multiple of `step`. |
| `std::function<void(float)> onChange` | Called every time the value changes: during a drag, each time the pointer reaches another step, and on each key. |
| `std::function<void(float)> onCommit` | Called once when a drag ends, and after each key -- and only when that gesture changed the value: a press on the knob that leaves it exactly where it was has nothing to save. Save settings here, not in `onChange`. Not a constructor argument. |

Keys: Left and Down subtract `step`, Right and Up add it, Home and End go to `lo` and
`hi`.

The knob eases to each new step over `motion::kFaster` rather than jumping to it, so a
stepped slider shows where it has moved to; the value itself is exact the moment it
changes, and it is the value that `onChange` is handed.

Use `onChange` for live feedback during a drag and `onCommit` for expensive work.

The drag belongs to the slider and not to its rectangle: dragged past either end of the
track, or off the window altogether, the knob still follows the pointer, and `onCommit`
fires when the gesture ends -- including when the window loses the capture or the
activation, which ends it there rather than leaving it hanging.

[All controls](controls.md)
