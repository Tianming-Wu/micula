# Time-sampled path icons

Opt in with `<micula/vector_icon.h>` on Windows with C++17. The regular build and umbrella header do not import either optional vector header. Button, Card, Icon, Widget and Surface now support bounded icon redraw. This directory is a separate CMake project. Run from the worktree root.

```powershell
cmake -S examples/vector_icon -B build-probe/msvc -G "Visual Studio 17 2022" -A x64
cmake --build build-probe/msvc --config Release --parallel 4
ctest --test-dir build-probe/msvc -C Release --output-on-failure
./build-probe/msvc/Release/demo.exe

cmake -S examples/vector_icon -B build-probe/mingw -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++
cmake --build build-probe/mingw
ctest --test-dir build-probe/mingw --output-on-failure
```

## Path and time model

See [icons.h](icons.h) for a stepped polyline and two animated styles sharing one circle. In [demo.cpp](demo.cpp) the same icons are displayed at control size and enlarged.

- Declare an inline constexpr path at namespace scope. Each absolute command M L H V Q C A Z must be written explicitly. Use ordinary decimal numbers, positive arc radii and separate arc flags. After Z start with M. Relative commands, implicit repetitions, exponents, XML and SVG document semantics are outside this subset. A malformed constant expression fails compilation.
- Source retains the used command prefix. Each Shape lazily builds Direct2D geometry and measures its length once per factory. The square view is centered and scaled to fit the requested DIP size and available box. Fill uses the default alternate rule.
- Animated takes a function of monotonic seconds and foreground color. Its result describes the paint at that instant. Disabled animations sample time zero and stop requesting frames. Copies share the shape and absolute clock. Use Button or Card for automatic frame requests. Custom hosts can call Icon::AnimatingIn with a lazy slot rectangle as in demo.cpp.
- For one contour, start is a fraction of total length, duty is the on fraction within each repeated interval. A clockwise circle starting at twelve uses start = degrees / 360. Dash lengths use path length divided by stroke width and repeat count. Caps extend past both geometric endpoints. Very short gaps can disappear. Multi-figure dash timing, arbitrary trim across subpaths and path morphs are unimplemented.
- The gradient runs horizontally across the view, independent of the dash. Fill and stroke are separate choices. Brushes, gradient stops and stroke styles are created during paint. Measure cost with many icons before production use. Keep shapes on a single UI thread.

## Partial presentation and idle

[damage.cpp](damage.cpp) runs a hidden Windows surface. The normal animation walk requests frames only while the icon intersects the visible area. During the bounds probe, the same walk combines declared icon bounds with other bounded animations. The first frame, a changed region, invalidation, unbounded custom shapes or concurrent hover animation can require full presentation. Several distant icons still share one enclosing rectangle. A visible looping sampler keeps the frame clock active even when consecutive samples happen to be identical.

The vector renderer clips strokes to the same square used in the probe. A custom IconShape may override AnimationBounds if it can guarantee a stable envelope. Legacy shapes default to full presentation. The test checks three Button placements, Card, concurrent icons, clipping during scroll, disabled animations, fallback and unchanged measure counts. A separate target reruns the original scroll and progress regression.

## Measurements

[verify.cpp](verify.cpp) reads back 120 x 120 Direct2D pixels. It checks fill, lines, arc coverage over time, direction, round cap, gradient, periodicity, dash count, transform restoration, animation policy and distinct consecutive samples at 60, 144 and 240 Hz. Fixed-time sampling does not measure actual monitor presentation or sustainable throughput.

[size.cpp](size.cpp) builds the same Button program with a glyph, a glyph plus unused definitions, or the animated ring. Local Release results in bytes on x64 at base 9cf1566.

| Toolchain | baseline | unused | used |
|---|---:|---:|---:|
| MSVC 19.44 /Gy /Gw /OPT:REF /OPT:ICF | 60928 | 60928 | 68096 |
| MinGW GCC 13.2 default Release | 588349 | 585329 | 602160 |

Before adding bounded redraw the MSVC baseline was 59904 bytes. Shared scheduling now costs 1024 bytes in this probe, even for a glyph. Including the unused vector headers adds no further MSVC file size. Executable sizes include linker metadata. These results cover this prototype only.

For future SVG import, test real documents against SCL2 XML2 before integration. Its standalone marker describes independence. Namespace URI resolution and custom entities are among its declared limitations. Fix missing XML syntax support upstream in SCL2 before relying on it here.

An optional editor or asset compiler could emit path literals or command tables, leaving XML parsing outside the deployed program. ImageDB's PixelSteps motivated the static example. Keep IconShape available for bitmap, composite and external-state icons.
