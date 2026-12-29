# TabStrip

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/tab-strip-dark.png">
  <img src="img/tab-strip-light.png" width="520" alt="Schedule selected between Folders and Settings">
</picture>

Use a strip in a page layout or in the window caption. The strip owns its items.
The application maps indices to pages and decides when a close request can proceed.
See [the tabs demo](../examples/tabs/tabs.cpp) for both placements in one window.

```cpp
auto *tabs = new TabStrip;
tabs->AddTab(L"Pending");
tabs->AddTab(L"Reviewed");
window.SetCaptionHeight(38);
window.SetCaptionContent(tabs);
tabs->onSelectionChanged = [host](int i) {
    host->Show(i < 0 ? nullptr : host->children[i].get(), PageTransition::None);
};
tabs->onSelectionChanged(tabs->Selected());
```

## Page border and close buttons

The first tab is selected in each crop. Follow the left edge down to the page.
With `flushLeft = true` the two edges form a single line. For an inset strip,
leave `metric::kRadiusCard` between the page edge and the strip's rectangle.

| First tab | No close button | Closable |
|---|---|---|
| Flush | <picture><source media="(prefers-color-scheme: dark)" srcset="img/tabs-flush-dark.png"><img src="img/tabs-flush-light.png" width="169" alt="Flush tab with no close button"></picture> | <picture><source media="(prefers-color-scheme: dark)" srcset="img/tabs-flush-edit-dark.png"><img src="img/tabs-flush-edit-light.png" width="169" alt="Flush tab with a close button"></picture> |
| Inset | <picture><source media="(prefers-color-scheme: dark)" srcset="img/tabs-inset-dark.png"><img src="img/tabs-inset-light.png" width="185" alt="Inset tab with no close button"></picture> | <picture><source media="(prefers-color-scheme: dark)" srcset="img/tabs-inset-edit-dark.png"><img src="img/tabs-inset-edit-light.png" width="185" alt="Inset tab with a close button"></picture> |

```cpp
tabs->flushLeft = true;
tabs->AddTab(L"Folders", micula::glyph::kFolder, false);
tabs->AddTab(L"Schedule", micula::glyph::kCalendar, true);
```

The third argument, `closable`, controls the close glyph. Handle
`onCloseRequested` to act on a click. The application decides whether to
close the page and remove the tab. Pinning with `fixedPrefix` or
`fixedSuffix` controls position independently.

Place the panel directly below the strip with no gap. When they share a
parent, call `strip.PaintPagePanel(p, rect, strip.rect.left)` in the panel's
`Paint` method. This leaves the top stroke open under the active tab.
See `ReviewSheet` in the [tabs demo](../examples/tabs/tabs.cpp).

## Tab behavior

The caption example above assumes a populated PageHost with matching children. The first item is selected
silently. Select(i) reveals the item. Removing the active item selects its successor
or the previous last item. The callback also runs when removal shifts the selected
index, and receives -1 when the last tab goes away. Update the page mapping first.

Choose a selection effect per strip with `tabs->SetMotion(TabMotion::Slide)`.
Read it with `tabs->Motion()`. The setting applies to caption and page strips alike.

| TabMotion | Selection feedback |
|---|---|
| `None` (default) | Switch immediately, with no hover fade. |
| `Slide` | Move the outline as a unit. |
| `Stretch` | Move the leading edge first, then bring the trailing edge across. |
| `Rise` | Lower the previous outline and raise the new one at fixed widths. |

Selection, callbacks and hit targets update immediately. The three animated modes
also fade hover feedback. Set `transitionSeconds` to adjust the selection duration
(default 0.25 seconds). Global `Animations(false)` disables these effects.
Selecting a partly visible tab scrolls it into view. Across pinned boundaries or
offscreen destinations the outline rises locally to avoid crossing scroll buttons.
`TabMotion::None` preserves the existing smooth scrolling and touch inertia.

* AddTab(title, icon, true) allows closing. Set onCloseRequested to handle the close
  button, middle click and Delete. Call RemoveTab(i) to accept. Set onAddRequested
  to expose the plus button and Insert. Arrow keys, Home and End move selection.
* tabWidth defaults to 180 DIP. shrinkToFit lets cells contract to minTabWidth
  (92 DIP by default). Arrows and wheel input animate the horizontal offset,
  including fractional wheel deltas. Touch follows the finger and coasts on
  release. Press again to stop. The add button stays outside the scrolling area.
* Set onReordered(from, to) to enable same-strip reordering. A mouse drag or
  a 400 ms touch hold starts a preview. Drag near either edge to scroll.
  Escape cancels. Releasing outside the tab viewport cancels by default. On drop, the strip
  moves the item and preserves the selected page. Mirror the move in your page
  list by removing at from and inserting at to. The callback sees the new
  Selected() index. Reordering alone does not fire onSelectionChanged.
* fixedPrefix and fixedSuffix lock consecutive items at the two ends, independently
  of closability. Set the counts after building the initial list. AddTab inserts
  before the suffix and returns the insertion index. Use that index in the page
  list too. Removing a fixed tab decreases the corresponding count.
* fixedTabWidth sets the width of fixed items (minimum 36 DIP). Zero follows
  tabWidth, or uses 44 DIP with fixedIconOnly. Icon-only tabs retain their title
  for tooltips and accessibility. A missing icon falls back to text. Compact
  fixed tabs hide the close button below 64 DIP. keepFixedVisible reserves the
  two ends while the middle scrolls. If the fixed groups leave less than 64 DIP
  for the middle, all groups scroll together so pages remain reachable.
* Assign onDetachRequested(index, screenPoint) to allow dragging an ordinary
  tab out. Releasing more than 16 DIP outside the strip with no other drop target
  requests a tear-off. The application creates the destination and removes the
  source only after success. The demo's settings tab enables this for draft text.
* Set titleAlign to TextAlign::Left (default), Center or Right to position the
  icon and label together within each tab, excluding the close button.
  Window::SetCaptionTitleAlign controls the ordinary window title independently.
* See [Title bar layout](window.md#title-bar-layout) for title visibility,
  back buttons, padding and the draggable area beside a strip.
* For a custom caption with a back button, `window.CaptionTitleEnd(textLeft)`
  returns the end of the measured title plus padding. If the strip is nested
  in that caption, call `PaintPageSurface(painter, activeStrip)` from the
  navigation view's paint override. Pass null when no strip is visible.

## Caption tabs with NavigationView

Attach the navigation view at the top of the window body and bind the window's
current caption strip. The window owns the strip. Replacing the caption ends
the binding. A pushing pane moves the tabs with the page on every frame.
A hover peek covers the page without moving its tabs.

```cpp
auto *column = new StackLayout;
column->padX = 0;
window.SetLayout(column);
auto *nav = window.Add(new NavigationView);
auto *home = nav->AddPage({glyph::kHome, L"Home"}, new PageHost);
nav->AddPage({glyph::kEdit, L"Edit"}, new View);
auto *tabs = new TabStrip;
window.SetCaptionContent(tabs);
nav->BindCaptionTabs(*tabs, home);
nav->SetTabLayout(CaptionTabLayout::Fixed, 38);
```

Passing a direct navigation page scopes the strip to that page. Other pages
show the ordinary window title. The strip stays alive with its selection and
order intact. Omit the page to share tabs across all rows.

Use SetTabLayout to change placement at runtime without replacing the strip.
The height argument is in DIPs. If SetTabLayout is never called, the window
keeps control of its own caption height.

| Layout | Default height | When switching between navigation pages |
|---|---:|---|
| `CaptionTabLayout::Fixed` | 32 | Tabs and title use the same height. The pane and page stay in place. |
| `CaptionTabLayout::Dynamic` | 48 | Pages without tabs return to 32. The pane stays below the taller height throughout the animation. |
| `CaptionTabLayout::Page` | 32 | The ordinary title stays visible. The strip occupies a separate row above the active page, beside the pane. |

For example, `nav->SetTabLayout(CaptionTabLayout::Dynamic, 38)` animates
between 38 and 32 while the pane stays at 38. Page mode uses the strip's
measured height in addition to the title and spans the page width.

Binding defaults to flushLeft. The first selected tab at the edge continues
its left border into the page. Pass false as the third argument for an inset
strip, or change flushLeft and call InvalidateLayout(). Standalone strips
still default to an inset.

[All controls](controls.md)
