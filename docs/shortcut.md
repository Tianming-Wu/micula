# ShortcutButton and ShortcutDialog

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/shortcut-dark.png">
  <img src="img/shortcut-light.png" width="260" alt="Editable Ctrl Shift P shortcut">
</picture>

Use `ShortcutButton` to show a `KeyCombination` as keycaps. Supply a click
handler to edit it. Add the dialog to the window so it stays in place when
the settings page scrolls.

```cpp
using namespace micula;
const KeyCombination defaults{MOD_CONTROL | MOD_SHIFT, 'P'};
auto *edit = page->Add(new ShortcutButton(defaults));
edit->onClick = [edit, defaults, &window] {
    ShortcutRules rules;
    rules.requireAnyModifier = MOD_CONTROL | MOD_ALT | MOD_WIN;
    window.Add(new ShortcutDialog(edit->value, defaults, [edit](KeyCombination keys) {
        edit->value = keys;
        edit->SetWarning({});
        edit->InvalidateLayout();
    }, rules));
};
```

Reset selects the supplied default. Clear selects an empty combination.
Save passes the validated candidate to the callback. The application stores
and registers it. Cancel leaves the original value alone.

`requireAnyModifier` accepts any one of the specified modifiers. Use
`rules.validate` to return a diagnostic for a conflicting combination or
empty `micula::Text` to accept it. Empty combinations skip these checks.
`ProbeGlobalShortcutText` tests availability at that moment. Exclude the
action's existing registration and handle failure when registering the new
shortcut. See the [gallery](../examples/gallery/actions.cpp) for a conflict
check and a read-only shortcut.

[All controls](controls.md)
