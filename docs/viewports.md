# Viewports

## Viewport2D

Include `micula/viewport2d.h` and implement `Draw`. The viewport fills the
available space. The scene origin starts at the center. Micula applies the
pan, zoom and clip before calling `Draw`. Use the visible scene rectangle
to skip objects outside the view.

```cpp
#include <micula/viewport2d.h>

struct Canvas : micula::Viewport2D {
    void Draw(const micula::Painter &p, micula::RectF visible) override {
        p.FillRound({-48, -32, 48, 32}, 8, p.pal->accent);
    }
};
```

Use `ToScene` to convert a pointer position and `ToView` to project a point
back into the view. `ZoomAt(anchor, value)` keeps the scene point under the
anchor fixed and clamps the zoom to 0.125–8. Ctrl+wheel zooms, the wheel
pans vertically and Shift+wheel pans horizontally. Alt+drag pans. Override
`DragScene` for ordinary drags. Double-click calls `ResetView()`.

## Viewport3D

The experimental Windows control in `micula/viewport3d.h` hosts a Direct3D 11
scene. Override the following member in your subclass.

```cpp
HRESULT Render(ID3D11Device *device, ID3D11DeviceContext *context,
               UINT width, UINT height) override;
```

Record commands on the UI thread using the supplied deferred context.
Dimensions are in pixels. Output premultiplied BGRA and call `Redraw()` after
changing scene data. View changes request a redraw automatically. `Status()`
reports the last render result and `Samples()` reports the sample count.
A target above 8192 pixels on either side or 16,777,216 pixels in total
returns `E_INVALIDARG`.

Set `compass` to `Compass3D::Cross`, `Axes` or `Cube` for an orientation
overlay. The default is `Hidden`. `SetGuides` supplies grid and axis settings
to your renderer. The application draws these guides in scene units.

See the [viewport demo](../examples/viewport3d/demo.cpp) for camera and
rendering code and the [static GLB example](../examples/glb/README.md)
for the optional model reader and its limitations.

[All controls](controls.md)
