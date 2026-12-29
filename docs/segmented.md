# Segmented

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/segmented-dark.png">
  <img src="img/segmented-light.png" width="348" alt="Week selected between Day and Month">
</picture>

```cpp
Segmented(TextOptions options, int selected, std::function<void(int)> onChange);
```

`SetOptions(items)` keeps the selected index. Pass `SetOptions(items, index)` to choose
a new one. The index is clamped to the new range, or set to -1 for an empty list.
Replacing options does not call `onChange`. The indicator moves into place immediately.

| Member | Description |
|---|---|
| `Options()` | A few short labels. `rect` is divided equally between them. |
| `int selected` | Index of the selected option. |
| `std::function<void(int)> onChange` | Called whenever the selection changes: on a press, on each option the pointer crosses while the button is held, and on Left and Right (which wrap around). |

The selection follows the button rather than waiting for the release: a press takes the option
under the pointer, a drag carries the selection along -- out of the control and out of the
window -- and the release only ends the gesture. The indicator slides to the new option and is
longer than one cell while it is on its way; a label the indicator is crossing is cut by its
edge and drawn in the colour of whatever is behind it. Left and Right wrap, which is the one
move that crosses the whole control.

Keep the control in the tree during a drag so it retains pointer capture.

[All controls](controls.md)
