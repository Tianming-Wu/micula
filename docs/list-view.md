# ListView

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/list-view-dark.png">
  <img src="img/list-view-light.png" width="348" alt="Folder rows with paths and counts, with Pictures selected">
</picture>

Include `<micula/list_view.h>` or `<micula/micula.h>`. Give the list a finite height.
It owns its scrolling viewport. The [ListView page](../examples/collections/list.cpp)
in `micula-collections` shows an editable
order of 10,000 simulated actions. It sends no input.

## Owned items

```cpp
auto *list = page->Add(new ListView);
list->Add(L"Downloads", glyph::kFolder);
auto *photos = list->Add(L"Pictures", glyph::kFolder);
photos->subtitle = L"Camera roll";
photos->trailing = L"284";
photos->height = 52;
list->NotifyChanged(1);
list->Select(0);
```

Use zero-based indices for `At`, `Insert`, `Remove`, `Move`, `Select`, `SetChecked`
and `EnsureVisible`. Each owned item has a stable integer ID and an optional
`std::any data`. Pointers survive a move. Removing an item invalidates its
pointer. Use `KeyAt(index)` and `IndexOf(key)` to cross between positions and
identities. A missing key or index is -1. Call `NotifyChanged(i)` after editing
an item's fields, or `Refresh()` after bulk edits. Text bindings follow the active
language. The default height is 36 DIPs. Set `rowHeight` to 28 for compact rows
or increase it to fit a subtitle. Set `separators` to draw dividers.

At runtime, use `SetRowHeight(28)` and `SetRowHeight(36)` to switch density.
A fully visible primary selection keeps its vertical center. Otherwise the
first visible row anchors the transition, even when partly clipped. The anchor
uses the center of the whole row and respects the scroll limits. Explicit row
heights stay fixed while rows using the default grow or shrink. The height
index tracks their counts, so animation frames do not query the source again.
Pass `false` as the second argument for an immediate change.

## External records

```cpp
list->itemText = [&](int i) { return Describe(actions[i]); };
list->keyAt = [&](int i) { return actions[i].id; };
list->indexOf = [&](int key) { return LookupIndexOrMinusOne(key); };
list->onDrawItem = [&](const Painter &p, const ListRow &row) {
    p.Text(actions[row.index].name, row.contentRect, p.font->body, p.pal->textPrimary);
};
list->SetItemCount(int(actions.size()));
```

Set callbacks before supplying the count. Keep the source alive and make
changes on the UI thread. Provide `itemText` for prefix search, accessibility
and default drawing. The custom painter is clipped to `contentRect`, which
excludes the check box and touch handle. It also draws the drag preview.

Keys must be unique and nonnegative. If only `keyAt` is supplied, reverse lookup
scans the records. Supply both functions for large sources. Without either
callback the list uses indices as keys. Incremental edits remap positional
selection, focus and check state. Replacing the count preserves surviving
stable keys and resets positional selection. `Clear()` returns to owned items.

Update the source and its reverse lookup first, then notify the view.

| Change | Call |
| --- | --- |
| Insert or remove a range | `NotifyInserted(first, count)` or `NotifyRemoved(first, count)` |
| Change a field or a height | `NotifyChanged(index)` |
| Move rows | `NotifyMoved(from, to)` |
| Replace, sort or filter | `SetItemCount(count)` |

Once the list is laid out, inserting rows slides the visible rows below them aside
and brings the new rows into view. Removing rows lets the remaining rows slide into
the gap. This applies to owned edits and incremental external insert or remove
notifications. The application animation setting controls the transition.

For moves, `from` is one index or a sorted vector of distinct source indices.
`to` is the insertion index after removing those rows. For example, moving
indices 0 and 2 of A B C D to index 1 yields B A C D.

## Virtualization

Fixed-height lists use a count and stride. The optional external `itemHeight(i)`
callback supplies a height in DIPs. A nonpositive height uses the default.
Variable heights require a pass over the records when geometry changes.
The prefix index supports binary search for the first visible row. Scrolling
does not remeasure the source.

* `onVisibleRange(first, end)` receives a half-open interval.
* `onPrepareRow(index)` covers the viewport, the scroll destination and the
  surrounding buffer. `preloadAhead` and `preloadBehind` are measured in viewport
  heights. Schedule expensive work asynchronously and validate the key again
  before using the result.
* `onReleaseRow(key)` receives the old key even after removal. Treat positional
  keys as belonging to the previous revision after a structural edit.
* For interactive rows, set `createRow` to allocate a widget and `bindRow` to
  update all its content and callbacks on reuse. The list owns the widget.
  Child controls handle their own input. Keep the row margins available for
  selection or dragging. Widget rows use the painter or text fallback while
  dragging. Keep a fixed or explicitly supplied row height.

```cpp
list->createRow = [] { return new Label(L""); };
list->bindRow = [&](Widget &widget, int i) {
    static_cast<Label &>(widget).SetText(Describe(actions[i]));
};
```

## Interaction and accessibility

`SetSelectionMode` accepts `None`, `Single` (default), `Multiple` (toggle)
and `Extended` (Ctrl and Shift). `Selection()` returns sorted indices.
`onSelectionChanged` reports previous and current **keys**, relative order
and reason. Query the full selection when membership matters. Check boxes
are independent of selection. Enable them with `SetCheckBoxes(true)`.
Showing or hiding the check boxes slides the content with them, leaving
12 DIPs between the check box and the content. Use `contentRect` in custom
painters to follow this transition. Hiding the boxes preserves checked keys.

Arrow keys, Home, End, Page Up and Page Down move through enabled items.
Space selects or toggles a check. Ctrl+A selects all in multi-select modes.
Typing searches names unless `prefixSearch` is false. Right click, Shift+F10
and the menu key request a context menu through `onContextRequested(index, point)`.

### Pointer clicks

`onItemClick(index)` runs after an ordinary content click. The first click of
a double click runs it too. The second click calls `onItemDoubleClick(index)`
when supplied, otherwise `onInvoked(index)`. Enter and UIA Invoke always use
`onInvoked`. Clicking a check box toggles it once per release, independently
of selection. A drag handle does not activate a row.

For finer control, register `onPreviewClick`. It runs before list actions on
a completed click. It also opts the list into handling right clicks. The
event supplies the index, key, point in row drawing coordinates, button,
hit part, selection mode, double-click flag and pre-click selected and checked
states. Press and release must hit the same row and part. Child widgets that
take their own input handle their own clicks.

```cpp
list->onPreviewClick = [](const ListClick &e) {
    if (e.button == MouseButton::Right && e.part == ListHitPart::CheckBox)
        return ListClickResult::Handled; // Suppress the row menu here.
    if (e.button == MouseButton::Left && e.mode == ListSelectionMode::Multiple)
        return ListClickResult::StateOnly;
    return ListClickResult::Default;
};
list->onContextRequested = [](int index, PointF at) { ShowRowMenu(index, at); };
list->onItemDoubleClick = [](int index) { EditAction(index); };
```

* `Default` continues normal processing.
* `StateOnly` retains built-in selection, focus and check behavior including
  state-change notifications. It skips item click, double click, invocation
  and context menu callbacks for this pointer click.
* `Handled` skips all remaining list actions for this click.

The policy applies to pointer clicks only. Keyboard, touch hold and UIA
requests keep their own callbacks. Hit parts are `Content`, `CheckBox` and
`DragHandle`. A custom painter can use `point` to distinguish its own regions.

Set `reorder = true` to enable vertical drag with edge scrolling. Selected
rows move together in source order and stay selected. Their drag preview carries the
accent selection bar. When the list fits inside its viewport, the preview stays between
the first and last insertion slots. `canMove` can reject a destination.
Owned lists report completed moves through `onMoved`. To take over a move,
supply `onMoveRequested`. External lists require this callback to reorder.
Apply the change and call `NotifyMoved` as in the demo. A move request alone
does not change the data. `dragBoundary` defaults to `Clamp` and also supports
`CancelOutside` and `CancelHorizontal`. Touch uses hold by default or a
selected-row handle when a context menu is present. Override `touchReorder`
to choose a handle, hold or disabled touch reordering explicitly.

For very long lists, set `list->autoScroll->accelerateOutside = true` before
starting a drag. This shared `DragAutoScroll` option defaults to false. The
usual quadratic ramp inside the viewport is unchanged. Beyond the top or
bottom, speed stays at `maxSpeed` for 16 DIPs, then rises continuously to
4×, 16× and 64× at 48, 80 and 112 DIPs respectively. High speeds make it
difficult to follow rows and stop accurately. Move back toward the edge for
fine control. A rejected drop, including `CancelOutside`, stops scrolling.

UI Automation exposes List and ListItem, scroll, selection and optional
invoke and toggle patterns. External names are queried on demand. External
record changes invalidate the child collection. Selection and check changes
are reported separately without enumerating the source.
