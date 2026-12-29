# TreeView

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/tree-view-dark.png">
  <img src="img/tree-view-light.png" width="320" alt="Expanded project folders with examples selected">
</picture>

Include `<micula/tree_view.h>` or `<micula/micula.h>`. The Windows control has its own
scrolling viewport. Use a layout that gives it a finite height. Build the interactive
[TreeView page](../examples/collections/tree.cpp) with `cmake --build build --target micula-collections`.

```cpp
auto *tree = page->Add(new TreeView);
auto *group = tree->Add(L"Documents", glyph::kFolder);
auto *file = group->Add(L"Notes", {}, 42);
group->Expand();
tree->Select(file);
tree->onSelectionChanged = [tree](const TreeSelectionChanged &change) {
    if (auto *node = tree->Find(change.current)) {
        if (auto *id = std::any_cast<int>(&node->data)) ShowDocument(*id);
    }
};
```

## Ownership and order

The tree owns nodes. Pointers and positive IDs survive moves. Removal destroys the
entire subtree. Keep an ID across callbacks and use `Find` to resolve it. Zero
represents no selection. IDs are unique within a single tree and survive neither
destruction nor recreation of the control.

Use `Count(parent)`, `At(index, parent)` and `Insert(parent, index, text, icon, data)`.
A null parent designates the roots. `Move(node, parent, index)` accepts the final
zero-based sibling index after removing the source. Cycles and foreign nodes are rejected.
`Remove(node)` and `Clear()` invalidate the removed IDs. `ExpandTo` opens the ancestor
path, `EnsureVisible` also scrolls, and `Select` does both. `ExpandAll` and `CollapseAll`
apply the change in bulk. ExpandAll skips unloaded branches.

## Virtualization and loading

The demo's first folder creates 10,000 records on first expansion. Alternate heights
of 32 and 48 DIPs add 400,000 DIPs to the scroll range. The counters show the
expanded sequence length, prepared row count and logical height. Use End and Home
to exercise long jumps.

The model retains node data. The index stores one reference per row reachable
through expanded ancestors. A structural edit invalidates the index, and rebuilding
it visits only those rows. Scrolling reuses the index. Uniform heights use direct
arithmetic. Mixed heights use cumulative offsets and binary search. No measurement
of offscreen widgets is required. Set an estimated height with `node.SetHeight(dip)`
and correct it when known. Zero restores the default. Batch corrections above
the viewport preserve the scroll anchor. `VisibleCount()` includes offscreen rows,
`VisibleAt(i)` indexes them and `ContentHeight()` gives their total height. During
a reveal the animated extent can differ from the logical height. The slide covers
at most one viewport rounded up to whole rows.

For deferred children, mark the parent with `SetHasUnrealizedChildren()`. Keep
the flag set until the results arrive, including when a request returns no rows.

```cpp
tree->onExpanding = [](TreeNode &parent) {
    if (!parent.HasUnrealizedChildren()) return;
    parent.Add(L"First entry");
    parent.SetHasUnrealizedChildren(false);
};
```

For asynchronous work, deduplicate requests in the application. Return promptly,
post results to the UI thread and resolve the parent ID again with `Find`.
A collapse during the request should leave the parent closed.

Use the following hooks independently. Install them before the first layout.

- `onPrepareRow(TreeNode&)` schedules resources for a newly prepared row.
  Keep disk reads and decoding on application workers. Check `IsRealized(id)`
  and the request generation before applying results.
- `createRow(TreeNode&)` returns a new tree-owned widget for the content area,
  or null for ordinary drawing. Keep persistent state in the model. During drag
  and partial reveals the control can fall back to `onDrawContent` or the node text.
- `onReleaseRow(TreeNodeId)` lets the application cancel pending work and release
  resources when a row leaves the preparation set. Its node may already be gone.
  Clean up outstanding requests separately when destroying the tree.
- Keep these callbacks free of structural edits. `RealizedCount()` counts prepared
  entries, including those without a widget. Plain painted rows need no entries.

The current viewport has priority, followed by the scroll destination. A distant
destination does not enqueue the intervening range. The default buffers cover two
viewports ahead and half a viewport behind. Tune `preloadAhead` and `preloadBehind`
in viewport units. A short reversal filter reduces churn on small direction changes.

The geometry helper is also available independently in `<micula/virtual_rows.h>`.
For example, a four-column gallery with 6,800 images can use the following index.

```cpp
VirtualRows rows;
rows.Reset((6800 + 3) / 4, 160.f);
rows.Predict(top, destination, viewportHeight, scrollingDown, 2.f, .5f,
             [](int row) { PrepareGalleryRow(row); });
```

For mixed heights use `Clear()` and `Append(height)`. Valid boundaries for
`Top(i)` run from zero through `Count()`. `At(y)` returns -1 above the list
and `Count()` at or beyond the bottom.

`CompareOrder(a, b)` compares a with b in depth-first preorder, including hidden
descendants. Equal or missing keys yield `Unknown`. Selection events carry
`previous`, `current`, `order` (current relative to previous) and `reason`.
Reasons are `Programmatic`, `Pointer`, `Keyboard`, `Collapse`, `Removal` and
`Automation`. Removal computes order before erasing the old selection.
The application chooses any resulting page animation.

A change to the selected set triggers one `onSelectionChanged` notification even
when the primary node stays selected. In that case `previous == current` and
`order == TreeOrder::Unknown`. Read `Selection()` in the callback for the resulting
set. Removing a secondary selection reports `Removal`, collapsing its ancestor
reports `Collapse`, and disabling multiple selection reports `Programmatic`.
Repeated selection of an unchanged set is silent. `CollapseAll()` preserves
selections on roots that remain visible.

## Rows and input

Rows default to 36 DIPs with a 20 DIP indent. Configure `rowHeight` and `indent`
before layout. Each row reserves the chevron slot, including leaves.
Use `onDrawContent` to draw inside `TreeRowContext::contentRect`. The control clips
the callback to that area and handles the arrow, selection, focus and touch grip.
Use `node.GetText()` for the current label and `node.SetText(value)` for live updates.
Keep the label meaningful for assistive technology even with a custom row renderer.
Avoid changing the tree from drawing or drop validation callbacks.

Node labels and tips accept [translatable text](localization.md). A language change
clears the search prefix and refreshes accessible names. Node keys, selection, checks
and expansion state stay intact. Use `TextSource()` to copy a binding into a custom row.

```cpp
using namespace micula::literals;
auto *settings = tree->Add("ui.settings"_tr);
settings->SetTips("ui.settings.hint"_tr);
tree->createRow = [](TreeNode &node) { return new Label(node.TextSource()); };
```

A copied binding follows language changes. If you later replace the node's binding
with `SetText`, update any existing custom label separately.

Arrows expand and collapse independently of selection. Up and Down move through visible
rows. Left collapses or moves to the parent. Right expands or enters the first child.
Home, End, Page Up and Page Down navigate the viewport. Space selects, Enter invokes.
Double-click a branch to toggle it or a leaf to invoke it. Right click, the menu key
and Shift+F10 call `onContextRequested` with the node and a point in the widget's
arranged coordinate space. Collapsing a selected descendant moves selection to its parent
at the collapse boundary. A nonselectable parent can retain focus without selection.

Configure `enabled`, `selectable` and `SetTips(value)` on individual nodes. `TreeGuide::OnHover`
highlights the current ancestor path. Other guide options are `Always` and `None`.
`iconSlot` accepts `TreeIconSlot::Auto`, `Always` or `Never`. Typing searches visible,
enabled, selectable labels by case-insensitive prefix. Repeat a single character
to cycle matches. The prefix resets after 900 ms. Set `prefixSearch = false` to opt out.

Single selection is the default. `SetMultiSelect(true)` enables Ctrl toggles and
Shift ranges without adding any controls to the page. The mode switch in the
example belongs to the application. A plain click or touch tap replaces the
selection. For a touch command that toggles a node, enable multiple selection
and call `Select(node, TreeSelectionReason::Pointer, false, true)` from the command.
`Selection()` returns
IDs in tree order and `Selected()` is the primary node. Dragging moves the grabbed
subtree. Check states are independent of selection. Set `tree->checkMode` to one of
the following values.

| Mode | Behavior |
| --- | --- |
| `TreeCheckMode::None` (default) | Hide check boxes and disable UI Automation Toggle |
| `TreeCheckMode::Independent` | Each node retains its own value regardless of its ancestors |
| `TreeCheckMode::Cascade` | Changes apply to the subtree and parents summarize their children using `Off`, `On` or `Mixed` |

Use Space, a click or `SetChecked(bool)` to toggle a visible check box.
`onChecked` reports the initiating node. Switching modes preserves individual values.
Returning to Cascade displays the current subtree summaries. Call `Invalidate()`
after changing the mode on a displayed tree.

UI Automation exposes Tree and TreeItem fragments with stable node keys, sibling and
parent navigation, Selection, SelectionItem, ExpandCollapse, ScrollItem, optional Invoke and Toggle. Collapsed descendants
leave the navigable sequence immediately while their exit animation finishes.

## Reordering

Set `reorderMode` to `Siblings` or `Hierarchy` to enable dragging. The default is
`None`. In hierarchy mode aim above, inside or below a row to move before, into or
after it. An inside drop inserts the first child. The preview retains the original
grab point and indentation. A bent arrow marks the first-child slot. If the preview
covers the parent, a label repeats its name at the trailing edge. The root occupies one slot and descendants
appear in the preview. Adjust
`rootOpacity`, `childOpacity` and `previewStroke` to tune the backgrounds and outline.
`canDrag(const TreeNode &)` optionally restricts which nodes can start a drag.
Returning false suppresses mouse pickup, touch hold and the handle. The node
remains selectable, expandable and eligible to receive drops. Keep this predicate
side-effect free because rendering and drag validation also consult it.
`canMove` validates a proposed drag destination and `onNodeMoved` reports a committed move.
Programmatic moves perform structural validation independently of drag policy.

| Setting | Behavior |
| --- | --- |
| `TreeDragBoundary::Clamp` | Keep the preview inside the viewport and allow release outside |
| `CancelHorizontal` | Cancel if released beyond the left or right edge |
| `CancelOutside` | Cancel if released beyond any edge |
| `TreeTouchReorder::Auto` | Hold to lift, or use a selected-row grip when the tree has a context callback |
| `Hold` | Reserve the long press for sorting |
| `SelectedHandle` | Show a grip on the selected row in touch mode |
| `AlwaysHandle` | Show grips on every row in touch mode |
| `Disabled` | Leave touch gestures to taps, menus and scrolling |

In hierarchy mode, dwelling on a valid inside target expands a closed branch
after `hoverExpandDelay` seconds (default 0.65). Set `expandOnHover = false` to
disable it. Leaving the target resets the timer. Canceling the drag leaves opened
branches expanded.

Escape cancels. See [Local drag](local-drag.md) for edge scrolling.
A window-level context menu is opaque to the control. Choose a grip policy explicitly
if the application handles long presses outside the tree.

## Input source

`LastInputSource()` and `onInputSourceChanged` report changes between keyboard,
mouse, touch and pen. `LastPointerSource()` retains the pointing device across
keyboard events. `UsingTouch()` tests that pointer source. Touch and pen events
promoted to mouse messages are filtered when updating the source.
`InputSource::Gamepad` is reserved for future input integration.

## Measuring large trees

Configure a Windows Release build with `MICULA_BUILD_BENCHMARKS=ON`. Timings run separately from CTest.

```powershell
cmake --build build --config Release --target micula-tree-benchmark
.\build\Release\micula-tree-benchmark.exe 100
```

For multi-configuration generators, run the executable in the Release subdirectory.
The optional argument is the group count. Each group contains 1,000 records of
alternating height and uses temporary Label widgets. Compare 10 and 100 groups
under the same load and UI Automation listener state.

The benchmark times 96-DIP scroll steps, jumps between opposite ends, and
individual edits with a layout, UI Automation update and offscreen Direct2D draw
per sample. Structural edits run with animations disabled. A hidden window and
an 800 by 720 target exclude presentation and display synchronization. Times
through EndDraw measure CPU submission and any driver waits, not GPU completion.
The toggle case measures a single independent check. The final UI Automation
measurement adds a 1,000-row navigation pane and averages 100 unchanged passes
without drawing. Compare runs with the same listener state. The private memory
delta includes allocator and graphics overhead. Peak counts
refer to prepared rows. Creation counts are cumulative within each scenario.
