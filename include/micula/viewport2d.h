#pragma once
#include "window.h"

namespace micula {

// Scene origin at the center of the widget. Coordinates in Micula layout DIPs.
struct Viewport : Widget {
    micula::Want Measure(const Room &) const override { return {Axis::Fill(), Axis::Fill()}; }
    PointF Origin() const {
        return {(rect.left + rect.right)*.5f + offset.x, (rect.top + rect.bottom)*.5f + offset.y};
    }
    PointF ToScene(PointF pt) const {
        auto o = Origin();
        return {(pt.x-o.x)/zoom, (pt.y-o.y)/zoom};
    }
    PointF ToView(PointF pt) const {
        auto o = Origin();
        return {o.x+pt.x*zoom, o.y+pt.y*zoom};
    }
    float Zoom() const { return zoom; }
    void ZoomAt(PointF anchor, float value) {
        auto pt = ToScene(anchor);
        zoom = std::clamp(value, .125f, 8.f);
        auto next = ToView(pt);
        Pan(anchor.x-next.x, anchor.y-next.y);
    }
    void Pan(float x, float y) {
        offset.x += x;
        offset.y += y;
        ViewChanged();
    }
    void ResetView() { zoom = 1; offset = {}; ViewChanged(); }
    bool OnWheel(float x, float y, float n) override {
        if (GetKeyState(VK_CONTROL) < 0) ZoomAt({x,y}, zoom * std::pow(1.1f, n));
        else if (GetKeyState(VK_SHIFT) < 0) Pan(40*n, 0);
        else Pan(0, 40*n);
        return true;
    }
    bool OnHorizontalWheel(float, float, float n) override { Pan(-40*n, 0); return true; }
    void OnPress(float x, float y) override {
        last = {x,y};
        panning = GetKeyState(VK_MENU) < 0;
    }
    void OnDrag(float x, float y) override {
        if (panning) Pan(x-last.x, y-last.y);
        else DragScene(last, {x,y});
        last = {x,y};
    }
    void OnDoubleClick() override { ResetView(); }

    // Clip in view space. Let scenes use ToView or their own projection.
    void Paint(const Painter &p) override {
        if (!p.IntersectsClip(rect)) return;
        p.PushClip(rect);
        PaintScene(p);
        p.PopClip();
    }

protected:
    virtual void PaintScene(const Painter &) = 0;
    virtual void DragScene(PointF, PointF) {}
    virtual void ViewChanged() { Invalidate(); }

float zoom = 1;
    PointF offset{};
private:
    PointF last{};
    bool panning = false;
};
// Draw directly in scene coordinates without transforming each primitive.
struct Viewport2D : Viewport {
    virtual void Draw(const Painter &p, RectF visible) = 0;
    void PaintScene(const Painter &p) final {
        auto saved = p.Save();
        auto o = Origin();
        auto a = ToScene({rect.left, rect.top});
        auto b = ToScene({rect.right, rect.bottom});
        p.Restore(D2D1::Matrix3x2F::Scale(Zoom(), Zoom()) *
                  D2D1::Matrix3x2F::Translation(o.x, o.y) * saved);
        Draw(p, {a.x,a.y,b.x,b.y});
        p.Restore(saved);
    }
};
} // namespace micula
