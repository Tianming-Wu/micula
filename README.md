# Micula

Fluent-style controls for Win32 programs. Header-only C++17, with no dependencies
outside the Windows SDK.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/img/screenshot-dark.png">
  <img src="docs/img/screenshot-light.png" width="780" alt="The Folder Cleanup settings example with navigation, cards and theme controls">
</picture>

Micula renders with Direct2D into a DirectComposition swap chain, so Windows 11 can draw
Mica behind the window. It draws its own title bar and keeps snap layouts working. On
Windows 10, and on Windows 11 before 22H2, the window gets a solid background instead.

It is meant for small tools: settings windows, installers, configuration dialogs. The
library adds about 85 KB to an x64 executable, and a program built with `/MT` runs on a
machine with nothing installed.

## Controls

Browse the [control index](docs/controls.md) for examples and API details,
including [buttons](docs/button.md), [color pickers](docs/color-picker.md),
[lists](docs/list-view.md), [cards](docs/cards.md) and [charts](docs/chart.md).

Colors, sizes and animation timings come from WinUI's control templates and the Fluent
design tokens. The accent color and the light or dark theme are read from the system.

## Example

```cpp
#include <micula/micula.h>

struct Hello : micula::Window {
    bool on = false;

    const wchar_t *ClassName() const override { return L"Hello"; }
    const wchar_t *Title() const override { return L"Hello"; }

    Hello() {
        auto *stack = new micula::StackLayout();
        stack->padY = 24;
        SetLayout(stack);
        Add(new micula::ToggleSwitch(L"Enabled", on, [this](bool v) { on = v; }));
        Add(new micula::Button(L"Close", micula::ButtonStyle::Accent, [this] { Close(); }));
    }
};

int WINAPI wWinMain(HINSTANCE, HINSTANCE, wchar_t *, int) {
    // If a system file dialog comes before the first Micula window, call this
    // before opening the dialog. Repeated calls are safe.
    // micula::EnablePerMonitorDpi();
    micula::App app;
    Hello window;
    app.Add(window);
    if (!window.Create(340, 170, false, nullptr)) return 1;
    return app.Run();
}
```

The screenshot shows [Settings](examples/settings/settings.cpp). Start with
[Gallery](examples/gallery/main.cpp) for small examples of [inputs](examples/gallery/inputs.cpp),
[cards](examples/gallery/cards.cpp), [colors](examples/gallery/colors.cpp) and
[actions](examples/gallery/actions.cpp). See the [example index](examples/README.md)
for larger programs and the [testing guide](tests/README.md) for Windows and Linux builds.

`tools/glyphpicker.ps1` is a window for choosing the icons in `glyphs.h`: it draws a
range of code points in a Segoe font, dims the ones the font does not have, marks the
ones that only one of the two icon fonts has, and copies the literal of the cell you
click. Hover a cell and it says what the icon is -- `U+E734 FavoriteStar`,
`U+E713 Settings/Setting` where the two tables disagree about the name, `U+E733 Blocked
(仅 Fluent)`, or `U+F106 PageList 无字形` where this machine's font has no glyph for a name
Microsoft still lists -- out of `tools/glyph-names.csv`.

`tools/glyphaudit.ps1` checks that header against Microsoft's two published icon tables,
which are the only place the names live: every trailing name is compared with the name
Microsoft gives that code point, and every family the header groups (the battery ramps,
the alignments, the speeds) is checked for members it might have missed -- `SettingsBattery`
is an empty battery whose name is nowhere near the rest of its ramp. It is also what writes
`glyph-names.csv`, and it fails when that copy no longer matches the tables.

## Building

The headers link the libraries they need through `#pragma comment`, so with MSVC this is
enough:

```bat
cl /std:c++17 /EHsc /O1 /MT /DUNICODE /D_UNICODE /I include app.cpp /link /SUBSYSTEM:WINDOWS
```

With CMake, add this directory and link `micula::micula`. The target defines
`UNICODE` and `_UNICODE` for you.

`Window::Create` handles COM initialization for Micula on the UI thread and
sets per-monitor DPI awareness if the process has no policy yet. It respects
your manifest. If your application uses COM directly, initialize it as usual.

## How it works

Build the widget tree once. In the example, `StackLayout` arranges the switch
and button below the title bar. A callback can update a control in place.
Call `InvalidateLayout()` when a change affects geometry. For a longer page,
use [ScrollView](docs/layout.md#scrolling-belongs-to-the-container) to handle
clipping, scrolling and the scroll bar. All layout coordinates are in DIPs.

Register each window with `App::Add` and call `App::Run` once on the UI thread.
The windows share a message loop.

## Documentation

- [Overview](docs/README.md): headers and core concepts
- [Window](docs/window.md): creating a window, page callbacks, input, scrolling
- [Title bar](docs/window.md#title-bar-layout) covers back buttons, custom actions and caption tabs
- [Controls](docs/controls.md)
- [Radial charts](docs/radial-charts.md) covers pies, donuts, sunbursts, roses and independent rings.
- [Chart](docs/chart.md) covers lines, areas, bars, scatter plots and rolling windows
- [Localization](docs/localization.md) and the [bilingual example](examples/localization/localization.cpp)
- [ImageView](docs/image-view.md) covers image display, embedded resources, and caching
- [Custom controls](docs/widget.md): writing a control of your own
- [Drawing](docs/drawing.md): painter, palette, fonts, icons, animation
- [Layout](docs/layout.md): the retained object tree a page is arranged by, and the migration that
  brought it here

## License

[MIT License](LICENSE). Micula is not affiliated with Microsoft.
