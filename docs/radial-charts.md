# Radial charts

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/radial-charts-dark.png">
  <img src="img/radial-charts-light.png" width="386" alt="Donut chart showing storage by category">
</picture>

Include `<micula/radial_chart.h>` or `<micula/micula.h>`. Build
`micula-chart-demo` and choose **径向图表** for the [interactive gallery](../examples/chart/radial.cpp).

```cpp
using namespace micula;
auto *disk = page->Add(new PieChart);
disk->innerRadius = .58f;
disk->gap = 3;
disk->cornerRadius = 2;
disk->centerText = L"Storage";
disk->labels = RadialLabel::NamePercent;
auto &images = disk->AddSlice(L"Photos", 42);
disk->AddSlice(L"Video", 26);
disk->AddSlice(L"Other", 12);
disk->animation.change = true;
images.SetValue(51);
```

## Shape and labels

| Flat pie | Tilted donut with depth |
|---|---|
| <picture><source media="(prefers-color-scheme: dark)" srcset="img/pie-dark.png"><img src="img/pie-light.png" width="202" alt="Flat pie"></picture> | <picture><source media="(prefers-color-scheme: dark)" srcset="img/projected-dark.png"><img src="img/projected-light.png" width="222" alt="Tilted donut with depth"></picture> |

- `PieChart` assigns angles by value. Set `innerRadius` to a fraction of the
  outer radius for a donut. `startAngle` is in degrees clockwise from the
  positive X axis. The default starts at twelve o'clock.
- `gap` sets the distance in DIPs between parallel cuts on the top face,
  including after tilt. Narrow wedges stop where the cuts meet. A wedge
  too narrow to survive the gap disappears. `minimumAngle` hides small
  slices in degrees without redistributing their share.
- `tilt` scales Y from 0.1 to 1. `depth` extrudes the visible edges downward
  in DIPs. The 2D painter draws shaded walls first, then the top faces.
  This is an illustration with a fixed viewing direction. Large offsets
  and deep intersections can show overlap artifacts.
- Set a node's `color` to override its palette color. Set `labels` to
  `Name`, `Percent`, `Value` or `NamePercent` for outside labels. They
  are omitted on charts narrower than 300 DIPs and when a column is full.
  `drawCenter(const Painter &, RectF)` replaces the center text.
- The preferred height is 260 DIPs. Set `height = 0` to fill available space.
  Call `Invalidate()` after editing style fields and `InvalidateLayout()`
  after changing height.

## Hierarchies and other encodings

| Sunburst | Rose | Independent rings |
|---|---|---|
| <picture><source media="(prefers-color-scheme: dark)" srcset="img/sunburst-dark.png"><img src="img/sunburst-light.png" width="184" alt="Nested branches"></picture> | <picture><source media="(prefers-color-scheme: dark)" srcset="img/rose-dark.png"><img src="img/rose-light.png" width="186" alt="Equal angles with different radii"></picture> | <picture><source media="(prefers-color-scheme: dark)" srcset="img/multi-ring-dark.png"><img src="img/multi-ring-light.png" width="202" alt="Two rings with independent totals"></picture> |

```cpp
auto *tree = page->Add(new SunburstChart);
auto &photos = tree->Root().Add(L"Photos");
photos.Add(L"Travel", 35);
photos.Add(L"Family", 20);
tree->Root().Add(L"Music", 30);
tree->animation.drill = true;
```

Sunburst parents sum their leaves. A child's angle stays within its parent.
Percentages refer to the current focus total. Click a branch to focus it
and click the center to go back, or call `DrillTo(node)` and `Back()`.
`maxLevels = 0` displays every level. The center needs a nonzero hole
for pointer navigation.

`RoseChart::AddSlice` gives categories equal angles and scales radial
length linearly to the largest value. `MultiRingChart::AddRing(name)`
returns a node to populate with `Add(name, value)`. Rings run from the
inside out, each with its own total. Outside labels describe the outer ring.

## Interaction and lifetime

A chart owns its nodes. Adding siblings preserves references. Discard all
references to a removed subtree after `Remove(node)` and all references
to children after `Clear()`. Supply finite nonnegative leaf values.
Invalid initial values become zero. `SetValue` rejects invalid updates
and assignments to branches. Perform mutations on the UI thread.

`HitTest(point)` uses the displayed polygons in reverse paint order, including
side walls. `Select(node)` moves a slice outward by `selectionOffset`.
Clicking again clears selection. `onSelect` reports user selections and
receives null on deselection. `tooltip` and `selectable` default to true.

Animations are opt-in and honor global `Animations()`. Enable
`animation.appear` before adding data or call `Replay()` with it enabled.
Enable `change` for data edits, `selection` for outward motion, `highlight`
for hover and `drill` for hierarchy transitions. `duration` is in seconds.
`FinishAnimations()` immediately settles the chart.
