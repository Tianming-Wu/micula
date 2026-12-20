# TreeView

Include `<micula/tree_view.h>` or `<micula/micula.h>`. The Windows control has its own
scrolling viewport. Use a layout that gives it a finite height. Build the interactive
example with `cmake --build build --target micula-tree-demo`.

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
apply the change in bulk. Visible rows are rebuilt lazily.

`CompareOrder(a, b)` compares a with b in depth-first preorder, including hidden
descendants. Equal or missing keys yield `Unknown`. Selection events carry
`previous`, `current`, `order` (current relative to previous) and `reason`.
Reasons are `Programmatic`, `Pointer`, `Keyboard`, `Collapse`, `Removal` and
`Automation`. Removal computes order before erasing the old selection.
The application chooses any resulting page animation.

## Rows and input

Rows default to 36 DIPs with a 20 DIP indent. Configure `rowHeight` and `indent`
before layout. Each row reserves the chevron slot, including leaves.
Use `onDrawContent` to draw inside `TreeRowContext::contentRect`. The control clips
the callback to that area and handles the arrow, selection, focus and touch grip.
Keep `node.text` meaningful for assistive technology. Use `SetText` for live updates.
Avoid changing the tree from drawing or drop validation callbacks.

Arrows expand and collapse independently of selection. Up and Down move through visible
rows. Left collapses or moves to the parent. Right expands or enters the first child.
Home, End, Page Up and Page Down navigate the viewport. Space selects, Enter invokes.
Double-click a branch to toggle it or a leaf to invoke it. Right click, the menu key
and Shift+F10 call `onContextRequested` with the node and a point in the widget's
arranged coordinate space. Collapsing a selected descendant moves selection to its parent
at the collapse boundary.

UI Automation exposes Tree and TreeItem fragments with stable node keys, sibling and
parent navigation, Selection, SelectionItem and ExpandCollapse. Collapsed descendants
leave the navigable sequence immediately while their exit animation finishes.

## Reordering

Set `reorderMode` to `Siblings` or `Hierarchy` to enable dragging. The default is
`None`. In hierarchy mode aim above, inside or below a row to move before, into or
after it. An inside drop inserts the first child. The preview retains the original
grab point and indentation. A bent arrow marks the first-child slot. If the preview
covers the parent, a label repeats its name at the trailing edge. The root occupies one slot and descendants
appear in the preview. Adjust
`rootOpacity`, `childOpacity` and `previewStroke` to tune the backgrounds and outline.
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

Escape cancels. See [Local drag](local-drag.md) for edge scrolling.
A window-level context menu is opaque to the control. Choose a grip policy explicitly
if the application handles long presses outside the tree.

## Input source

`LastInputSource()` and `onInputSourceChanged` report changes between keyboard,
mouse, touch and pen. `LastPointerSource()` retains the pointing device across
keyboard events. `UsingTouch()` tests that pointer source. Touch and pen events
promoted to mouse messages are filtered when updating the source.
`InputSource::Gamepad` is reserved for future input integration.
