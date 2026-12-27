# Time-sampled path icons

Opt in with `<micula/vector_icon.h>` on Windows with C++17. The regular build and umbrella header do not import either optional vector header. The main build exposes the micula-vector-icons example and two icon tests. This directory is also a standalone CMake project. Run from the worktree root.

```powershell
cmake -S examples/vector_icon -B build-probe/msvc -G "Visual Studio 17 2022" -A x64
cmake --build build-probe/msvc --config Release --parallel 4
ctest --test-dir build-probe/msvc -C Release --output-on-failure
./build-probe/msvc/Release/demo.exe

cmake -S examples/vector_icon -B build-probe/mingw -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++
cmake --build build-probe/mingw
ctest --test-dir build-probe/mingw --output-on-failure
```

## Navigation demo

Switch between Home, Favorites and Settings to try the single-play hop, pulse and tilt.
Activity retracts and redraws the step path on selection and shows two continuous strokes. The caption heart jumps to Favorites, which
also uses custom tab icons and a path for the clear button. Run `demo.exe --check`
to switch between all five pages in a hidden window and verify idle behavior.
Files animates the paper and front cover of a folder independently. Its card shares the
same artwork with the sidebar and stays at rest.

## Layered artwork

```cpp
namespace vi = micula::vector_icon;
inline constexpr auto outline = vi::CompilePath("M12 2 A10 10 0 0 1 12 22 A10 10 0 0 1 12 2 Z");
inline constexpr auto check = vi::CompilePath("M6 12 L10 16 L18 8");

auto done = vi::Layers(24, {
    vi::Layer<outline>(),
    vi::Layer<check>({}, [](vi::LayerFrame &layer, float t) {
        layer.style.duty = std::abs(2*t - 1);
    })
});
nav->AddPage(micula::NavItem::Animated(done, L"Done", micula::IconMotion::Play(.6f)),
             new micula::View);
```

Declare path constants at namespace scope. `Layers(view, layers, size)` builds a square
icon with a default width of 16 DIPs. Layer order goes from back to front. Each layer
has its own cached path, initial `PathStyle` and optional sampler. The sampler edits a
fresh `LayerFrame` for each draw. `ink` starts as the control foreground. `opacity`
multiplies both gradient stops or the solid ink alpha. Scale X and Y around `pivot`
(default center), then rotate clockwise in degrees and apply `offset` in path units.
Drawing is clipped to the view box.

The host supplies progress through `Icon::PaintProgress(p, box, ink, format, t)`.
This also lets a custom widget use a slider, a reversible track or another state value
as the playhead. Ordinary Paint samples zero. Callers control invalidation and timing.
A one-shot navigation effect returns to the ordinary icon at completion. Choose
matching endpoints for a smooth return. `IconMotion::Play(seconds)` only advances
the artwork. Hop, Pulse and Tilt combine internal motion with a whole-icon transform.

## Path and time model

The icon adapter emits [Painter path commands](../../docs/drawing.md#reusable-paths).
`vector_icon::Frame` aliases `micula::PathStyle`. Direct2D resource ownership and
stroke conversion live in the Windows backend. A custom control can call DrawPath
directly without any path literal or icon headers.

See [icons.h](icons.h) for a stepped polyline and two animated styles sharing one circle. In [demo.cpp](demo.cpp) the same icons are displayed at control size and enlarged.

- Declare an inline constexpr path at namespace scope. Each absolute command M L H V Q C A Z must be written explicitly. Use ordinary decimal numbers, positive arc radii and separate arc flags. After Z start with M. Relative commands, implicit repetitions, exponents, XML and SVG document semantics are outside this subset. A malformed constant expression fails compilation.
- Source retains the used command prefix. Each Shape lazily builds Direct2D geometry and measures its length once per factory. The square view is centered and scaled to fit the requested DIP size and available box. Fill uses the default alternate rule.
- Animated takes a function of monotonic seconds and foreground color. Its result describes the paint at that instant. Disabled animations sample time zero and stop requesting frames. Copies share the shape and absolute clock. Built-in icon hosts request frames automatically. ListView and TreeView check visible rows with default content. Custom hosts can call Icon::AnimatingIn with a lazy slot rectangle as in demo.cpp.
- For one contour, start is a fraction of total length, duty is the on fraction within each repeated interval. A clockwise circle starting at twelve uses start = degrees / 360. Dash lengths use path length divided by stroke width and repeat count. Caps extend past both geometric endpoints. Very short gaps can disappear. Multi-figure dash timing, arbitrary trim across subpaths and path morphs are unimplemented.
- The gradient runs horizontally across the view, independent of the dash. Fill and stroke are separate choices. Gradient brushes and stops are created during paint. The last compatible stroke style is retained per shape. Measure cost with many icons before production use. Keep shapes on a single UI thread.

## Partial presentation and idle

[damage.cpp](damage.cpp) runs a hidden Windows surface. The normal animation walk requests frames only while the icon intersects the visible area. During the bounds probe, the same walk combines declared icon bounds with other bounded animations. The first frame, a changed region, invalidation, unbounded custom shapes or concurrent hover animation can require full presentation. Several distant icons still share one enclosing rectangle. A visible looping sampler keeps the frame clock active even when consecutive samples happen to be identical.

The vector renderer clips strokes to the same square used in the probe. A custom IconShape may override AnimationBounds if it can guarantee a stable envelope. Legacy shapes default to full presentation. The test checks three Button placements, Card, concurrent icons, clipping during scroll, disabled animations, fallback and unchanged measure counts. A separate target reruns the original scroll and progress regression.

## Measurements

[verify.cpp](verify.cpp) reads back 120 x 120 Direct2D pixels. It checks fill, lines, arc coverage over time, direction, round cap, gradient, periodicity, dash count, transform restoration, animation policy and distinct consecutive samples at 60, 144 and 240 Hz. Fixed-time sampling does not measure actual monitor presentation or sustainable throughput.

[size.cpp](size.cpp) builds the same Button program with a glyph, a glyph plus unused definitions, or the animated ring. Local Release results in bytes on x64 with layered artwork on base 9c2bf82.

| Toolchain | baseline | unused | used |
|---|---:|---:|---:|
| MSVC 19.44 /Gy /Gw /OPT:REF /OPT:ICF | 60928 | 60928 | 70144 |
| MinGW GCC 13.2 default Release | 597835 | 598118 | 618844 |

Both baselines already include the common icon scheduling code. Unused definitions add zero file bytes on MSVC and 283 bytes on MinGW. GNU size reports 40 extra text bytes on MinGW, with no change to data or BSS. The unused executable has no vector_icon symbols in nm -C. Executable sizes include linker metadata. These results cover this prototype only.

For future SVG import, test real documents against SCL2 XML2 before integration. Its standalone marker describes independence. Namespace URI resolution and custom entities are among its declared limitations. Fix missing XML syntax support upstream in SCL2 before relying on it here.

An optional editor or asset compiler could emit path literals or command tables, leaving XML parsing outside the deployed program. ImageDB's PixelSteps motivated the static example. Keep IconShape available for bitmap, composite and external-state icons.
