#pragma once
#include "compass3d.h"
#include <wrl/client.h>

namespace micula {

// Experimental. Record on the UI thread into a private deferred context.
// Output premultiplied BGRA. Call Redraw after changing the scene.
struct Viewport3D : OrientedView3D {
    // Parameters for user-supplied world-space guide rendering. Lengths are in scene units.
    enum class GridPlane { XZ, XY, YZ };
    struct GuideSettings {
        GridPlane orientation=GridPlane::XZ;
        bool plane=false, axes=false, infinite=false;
        float gridRadius=3.f, gridStep=.5f, axisRadius=3.45f;
    };
    GuideSettings guides;
    void SetGuides(GuideSettings settings) { guides=settings; Redraw(); }
    void ViewChanged() override { Redraw(); }
    virtual HRESULT Render(ID3D11Device *, ID3D11DeviceContext *, UINT width, UINT height) = 0;
    void Redraw() { scene.dirty = true; Invalidate(); }
    UINT Samples() const { return scene.samples; }
    HRESULT Status() const { return status; }

    void PaintScene(const Painter &p) override {
        if (!p.IntersectsClip(rect)) return;
        float dx, dy;
        p.rt->GetDpi(&dx, &dy);
        float w = std::ceil((rect.right - rect.left) * dx / 96);
        float h = std::ceil((rect.bottom - rect.top) * dy / 96);
        if (w <= 0 || h <= 0) return;
        if (w > 8192 || h > 8192 || w*h > 16777216) { status = E_INVALIDARG; return; }
        status = scene.Prepare(p.rt, UINT(w), UINT(h), [this](auto *dev,auto *ctx,UINT w,UINT h){
            return Render(dev,ctx,w,h);
        });
        if (SUCCEEDED(status))
            p.rt->DrawBitmap(scene.bitmap.Get(), &rect, 1, D2D1_INTERPOLATION_MODE_LINEAR);
        DrawCompass(p);
    }

private:
    RenderSurface3D scene;
    HRESULT status=S_FALSE;
};
} // namespace micula
