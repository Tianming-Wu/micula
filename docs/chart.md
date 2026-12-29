# Chart

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/chart-dark.png">
  <img src="img/chart-light.png" width="486" alt="Smoothed area series with grid lines">
</picture>

Include `<micula/chart.h>` or `<micula/micula.h>`. A chart fills the available width.
Its preferred height is 160 DIPs. Set `height = 0` to share the spare height of a stack.
By default the plot occupies the whole widget. Enable decorations individually.
`PlotArea()` and `Transform().plot` return the same inset rectangle, even before painting.

```cpp
using namespace micula;
auto *chart = page->Add(new Chart);
chart->SetAccessibleName(L"Network traffic");
chart->xAxis.gridVisible = false;
chart->yAxis.range = {0, 100};

auto &line = chart->AddLine();
line.color = Rgb(0x0094ff);
line.thickness = 3;
line.interpolation = ChartInterpolation::Monotone;
line.SetData({{0, 42}, {1, 60}, {2.5, 30}, {3, 55}});
```

## Series and ranges

| Lines with point markers | Scatter points |
|---|---|
| <picture><source media="(prefers-color-scheme: dark)" srcset="img/chart-line-dark.png"><img src="img/chart-line-light.png" width="340" alt="Lines with point markers"></picture> | <picture><source media="(prefers-color-scheme: dark)" srcset="img/chart-scatter-dark.png"><img src="img/chart-scatter-light.png" width="340" alt="Scatter points"></picture> |

- `AddLine()`, `AddArea()`, `AddBar()` and `AddScatter()` return references owned by the chart. Adding another series
  keeps existing references valid. `ClearSeries()` invalidates them all. Series paint in
  insertion order. Add filled series first to keep other lines on top.
- Linear segments are the default. Monotone cubic segments flatten at local extrema and
  stay within each pair of endpoint values. This choice is independent of animation.
- The stroke defaults to the current accent. An area fills to `baseline` (default zero)
  using `fill` or the stroke at 18% opacity. Its closing edges have no outline.
- Both axes fit all samples of visible series by default, including area baselines on Y.
  Give an axis a finite increasing `range` to fix it. Assign `{}` to restore automatic
  fitting. A fixed X window still includes retained offscreen values in automatic Y.
  Fixed axes avoid scanning history for bounds on each frame.
- Each axis has `gridVisible` and `divisions`. Ten divisions place nine interior lines.
  `background`, `gridColor`, `borderVisible` and `borderColor` belong to the chart.
- After layout, `chart->Transform()` gives the displayed ranges and plot rectangle.
  Call `ToPoint({x, y})` and `ToValue(point)` on that transform in widget coordinates.

## Categories, bars, bands and stacks

| Category bars | Stacked bars |
|---|---|
| <picture><source media="(prefers-color-scheme: dark)" srcset="img/chart-bars-dark.png"><img src="img/chart-bars-light.png" width="340" alt="Category bars"></picture> | <picture><source media="(prefers-color-scheme: dark)" srcset="img/chart-stack-dark.png"><img src="img/chart-stack-light.png" width="340" alt="Stacked bars"></picture> |

```cpp
chart->xAxis.SetCategories({L"Mon", L"Tue", L"Wed"});
auto &a = chart->AddBar();
auto &b = chart->AddBar();
b.color = Rgb(0x64c7c0);
b.StackOn(a);
a.SetData({{0, 10}, {1, 30}, {2, 24}});
b.SetData({{0, 12}, {1, 16}, {2, 10}});
```

Category centers are integers starting at zero. The range includes a half category at
either end. Bar widths are measured in X units (`barWidth`, default 0.7).
Scatter accepts finite points in any order, including repeated X coordinates.
Markers default to a 3 DIP radius. Drawing, hit tests and capacity eviction follow
insertion order. Selecting a scatter point tracks that sample across appends and
front evictions. Replacing the entire scatter dataset clears its selection.

| Stacked areas | Band between two series |
|---|---|
| <picture><source media="(prefers-color-scheme: dark)" srcset="img/chart-areas-dark.png"><img src="img/chart-areas-light.png" width="340" alt="Stacked areas"></picture> | <picture><source media="(prefers-color-scheme: dark)" srcset="img/chart-band-dark.png"><img src="img/chart-band-light.png" width="340" alt="Band between two series"></picture> |

`StackOn` adds a bar or area to an earlier series of the same type. `FillTo` uses an
earlier line or area as the lower edge of an area without adding the values. Both
return false across charts or Y axes and reject forward references. Use matching X
coordinates and linear boundaries. The lower edge connects matching samples with
straight segments. A missing X uses the baseline. Hiding a lower series hides its
drawing but keeps its values. Call `Unbind()` to return to a constant baseline.
`Plotted(i)` includes the stack below, while `Displayed(i)` is this layer's value.
Stacking adds signed values in order, with no separate positive and negative totals.

For logarithmic spacing set a positive fixed range such as `{1, 1000, true}`.
Use positive samples on that axis. `ScrollTo` requires a linear X axis. For numeric
Unix seconds set `axis.time` to `ChartTime::UtcTime`, `UtcDate` or `UtcDateTime`.
These format ticks in UTC between 1970 and 2999 with up to one-second precision.
Supply `format` for a local time zone or other units.

Set `axis.autoTicks = true` to adapt spacing to plot size and zoom. Numeric ticks
use multiples of 1, 2 and 5, logarithmic ticks use exponent space, and time ticks
align to UTC intervals including calendar months and years. Categories take
precedence. `axis.Ticks(range, spanInDIPs, spacingInDIPs)` returns tick values
before text collision filtering. Leave automatic spacing off for fixed divisions.

## Titles, ticks and markers

```cpp
chart->title = L"Utilization";
line.name = L"GPU";
chart->legendVisible = true;
chart->yAxis.labelsVisible = chart->yAxis.ticksVisible = true;
chart->yAxis.title = L"Load";
chart->yAxis.format = [](double value) {
    return std::to_wstring(int(value)) + L"%";
};
line.markerRadius = 3;
line.labelsVisible = true;
```

The legend shares one row with the title and fits named visible series from the right.
Labels, ticks and grid lines use the same divisions. Axis labels which would overlap
are skipped. Vertical labels reserve `labelWidth` DIPs so the plot stays still when a
value changes width. Increase it for long labels. Series labels use the Y formatter.
Use them for sparse points. A `drawPoint(const Painter &, const ChartMarker &)` callback
replaces the default marker. It receives the series, original index, displayed value,
position and color. Keep drawing callbacks read-only.

## Updating data

Call series methods on the UI thread. `Push(y)` starts at X = 0 and advances by one.
`Push(x, y)` uses an explicit coordinate. `SetData(points)` replaces the whole series.
All three reject non-finite values without changing the data. Lines, bars and areas
also require strictly increasing X coordinates. `Data()` exposes the current samples, `Displayed(i)` the
value being drawn at a valid index. `Clear()` empties the series.

`SetCapacity(n)` retains the latest n samples, dropping old ones from the front.
Zero means unlimited. Data changes invalidate the chart. After direct style changes,
call `Invalidate()`, or `InvalidateLayout()` for a height change.

For dense linear traces, set `series.downsample = true`. Above four samples per DIP
the renderer keeps each column's first, minimum, maximum and last in sample order.
It caches their indices until a data, width or X range change. This optimization
skips smooth paths, bound areas and active value morphs. Hit testing, markers and
labels still see every sample. Leave per-point decoration off on large traces.

Line and area paths use a single-entry Direct2D geometry cache per series. Changing
a brush or opacity reuses the path. Data, bound layers, ranges, plot geometry,
interpolation and factory changes invalidate it. Morph and grow frames rebuild the
path. Bars and scatter markers use direct primitives. Set `cacheGeometry = false`
to opt out or inspect `GeometryBuilds()` to count path builds.

With tests enabled, build the optional `micula-chart-benchmark` target in Release.
It measures 100,000 retained points at 960 by 320 pixels, including synchronous
pixel readback, after five warm-up frames. The stream case appends 1,000 samples
and advances the window per frame. Compare p50 and p95 on the same machine.

## Interaction and a second scale

```cpp
chart->interaction = {true, true, true, true, ChartDrag::Pan};
chart->animation.range = true;
chart->guides.push_back({80, Rgb(0xe08b16), L"Limit"});
chart->onSelect = [](const ChartMarker &m) { /* read m.value here */ };

auto &temperature = chart->AddLine();
temperature.useRightAxis = true;
chart->rightAxis.range = {20, 90};
chart->rightAxis.labelsVisible = true;
chart->rightAxis.title = L"C";
```

All interaction options default to off. In order, they are `tooltip`, `crosshair`,
`selectable`, `wheelZoom` and `drag` (None, Pan or BoxZoom). The wheel passes through
to a parent outside the plot. Zoom is anchored at the pointer. Drag a rectangle in
either direction to frame a region in BoxZoom mode. Double-click or call `ResetZoom()`
to return to the configured ranges. While zoomed, the inspected window stays fixed
even as the live ranges advance. Only the X scale is shared. `Transform(true)` maps
the right scale. A guide can be vertical or use the right scale.

`Nearest(point)` returns the closest visible sample in plot DIPs. Hover and selection
use displayed positions and report original data values, including during a morph.
Outside scatter plots, selection follows a series and X coordinate through rolling updates. `Selection()`
returns an empty optional if that point is absent or outside the viewport.
`ClearSelection()` drops the association. A marker borrows its series until
`ClearSeries()` or chart destruction.

## Animation

All chart transitions default to off and respect Micula's global `Animations()` setting.
The shared `animation.duration` is in seconds and defaults to `motion::kNormal`.
`animation.easing` accepts a function mapping [0, 1] to [0, 1], defaulting to `motion::Decel`.

| Operation | Opt in | Behaviour |
|---|---|---|
| First data or `Replay()` | `animation.appear = ChartAppear::Reveal` or `Fade` | Wipe from the left or fade all series together. The grid stays still. |
| Grow from baseline | `animation.appear = ChartAppear::Grow` | Expand the geometry in screen space. Use the same baseline for all stack layers. |
| Series visibility | `animation.visibility = true` | `series.SetVisible(show)` fades a series. Pass a second boolean to override once. |
| Hover | `animation.highlight = true` | Grow the highlight on pointer entry when tooltip or crosshair is active. |
| New sample | `series.pulseOnPush = true` | A short ring marks the latest append, then stops. |
| Replace data | `animation.morph = true` | Interpolate Y only when every X still matches. Retarget from the displayed values. |
| Wheel, box zoom or reset | `animation.range = true` | Transition both Y ranges and X together. Drag panning tracks the hand directly. |
| Shift a fixed X range | `animation.scroll = true` | Move all series together without changing any sample. |

Set `line.morph` to override the chart default for that series. Pass a final boolean
to `SetData(points, false)` or `ScrollTo(right, false)` for a single operation.
An append finishes that series' pending morph. `FinishAnimations()` settles the entire
chart immediately. No timer is needed to advance a transition.

### Continuous scrolling

`chart->StartScrolling(1.0)` moves a fixed linear X window by one unit per real
second, using the monotonic clock independently of sample cadence. Negative rates
reverse direction. The call returns false for an invalid range or rate and when
global motion is disabled. `StopScrolling()` freezes the latest window.
`ScrollTo()` and `FinishAnimations()` also stop continuous scrolling. Zoom holds
the inspected window while the underlying time range advances. Reset to rejoin it.
A hidden chart catches up when it next ticks. Stop it explicitly to pause elapsed
time. The monitor demo pauses its clock on page changes.

### Rolling monitor

```cpp
chart->xAxis = {{0, 59}, 15};
chart->yAxis = {{0, 100}, 10};
chart->borderVisible = true;
chart->animation.scroll = true;
auto &gpu = chart->AddArea();
gpu.SetCapacity(60);
gpu.color = Rgb(0x8200ff);
gpu.thickness = 1;

// On each sample, starting at second zero:
gpu.Push(second, percent);
if (second >= 60) chart->ScrollTo(second);
```

Append to every feed before scrolling once. Specify the number of samples to retain.
The library keeps the boundary points for a single-step line or area scroll internally.
A fixed Y range keeps the scale stable during scrolling.

## Shared and external data

The model in `<micula/chart_data.h>` can be used independently of the widget.

```cpp
auto dc = std::make_shared<ChartDataContainer>(60);
auto *chart = page->Add(new Chart(dc)); // creates one line
chart->Series().downsample = true;
dc->Push(0, 42);
dc->Append({{1, 51}, {2, 48}});
```

Use `series.SetSource(dc)` to share the same history across views. Configure capacity
on the container. Its `Data()` contains only retained samples. Writes must be finite
and strictly increasing in X. A bound series rejects direct pushes and replacements.
Its `Data()`, marker indices and hit tests refer to the latest query snapshot, which
can include neighbors for boundary interpolation. Hover can only inspect returned
samples. `SetSource(nullptr)` detaches and empties the series.

Implement `ChartDataSource` for a file, database or remote service.

- Keep `Domain()` cheap. Automatic X uses this full range even when the snapshot
  covers only the zoomed window. Automatic Y uses the returned samples.
- `Query(ChartQuery q, Reply reply)` receives the target X range and plot width
  in DIPs (`q.columns`). Return ordered points once, using an empty vector for
  an empty result. The chart refreshes on tick after layout, reuses unchanged
  requests and ignores obsolete replies. Call `Changed()` when source data changes.
- Run queries, notifications and replies on the UI thread. Dispatch slow work to a
  worker and post the result back. `series.Pending()` tracks the current request.
  Ignoring a late reply does not cancel the underlying work.
- `q.reduce` allows aggregation for eligible linear traces with downsampling enabled.
  For large histories, aggregate near storage before transfer. Keeping first, minimum,
  maximum and last per column in time order preserves narrow peaks.
  For a range provider that returns raw points, bind
  `series.SetSource(std::make_shared<ChartDataSampler>(source))`. This adapter
  reduces the reply locally, so the raw interval still has to fit in memory.

Build `micula-chart-demo` for [the interactive example](../examples/chart/chart.cpp).
The five pages cover live monitoring, hourly inspection, stacked plots with a
second scale, a 100,000-point waveform and a simulated 48-hour server query.
The simulated server generates samples at the requested resolution.
Build `micula-chart-test` with `MICULA_BUILD_TESTS=ON` for
the data, transition and Direct2D rendering checks.
