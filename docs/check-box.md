# CheckBox

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/check-box-dark.png">
  <img src="img/check-box-light.png" width="266" alt="Include subfolders checked and Show hidden files unchecked">
</picture>

```cpp
CheckBox(Text label, bool checked, std::function<void(bool)> onChange);
```

| Member | Description |
|---|---|
| `GetLabel()`, `SetLabel(Text)` | Text beside the box. |
| `GetDetail()`, `SetDetail(Text)` | Optional second line in the secondary text color. Needs a 44-DIP `rect`. |
| `bool checked` | Current value. |
| `bool readOnly` | Shows the state rather than taking one: a click, Space and Enter do nothing, and a client asking to toggle it is refused. The box is drawn in the disabled accent colour while the label keeps its own -- which is the difference from `enabled = false`, where the label goes pale as well. |
| `std::function<void(bool)> onChange` | Called with the new value on click, Space or Enter. |

The box is at the left of `rect`, vertically centered. Use a checkbox for a choice that
is applied later, such as by an OK button. A read-only box shows a state somebody else
owns: it takes no click and no key, and its label stays at full strength.

[All controls](controls.md)
