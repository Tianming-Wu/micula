#pragma once
#include "viewport2d.h"
#include <functional>
#include <DirectXMath.h>

namespace micula {

enum class Navigation3D { Drag, Orbit, Hover, Custom, Trackball, Free, Turntable };

enum class Projection3D { Perspective, Orthographic };

struct Camera3D {
    Projection3D projection = Projection3D::Perspective;
    struct Vector { float x=0, y=0, z=0; };
    Vector target{};
    PointF angle{}; // radians, rotate XZ then YZ
    float roll = 0; // Last rotation, around the current line of sight.
    float distance = 11;
    float focal = 2.65f; // normalized to half the shorter viewport side

    // Left-handed view space, +Z forward. Preserve the scale at the pivot when switching.
    DirectX::XMMATRIX ProjectionMatrix(float width,float height,float zoom=1,
                                      PointF ndcPan={},float nearZ=.1f,float farZ=200) const {
        using namespace DirectX;
        float scale=focal*zoom*std::min(width,height);
        auto m=projection==Projection3D::Orthographic
            ? XMMatrixOrthographicLH(2*distance*width/scale,2*distance*height/scale,nearZ,farZ)
            : XMMatrixPerspectiveLH(2*nearZ*width/scale,2*nearZ*height/scale,nearZ,farZ);
        return m*XMMatrixTranslation(ndcPan.x,ndcPan.y,0);
    }

    // World-to-view rotation rows. Camera position = target - distance * forward.
    struct Basis { Vector right, up, forward; };
    DirectX::XMFLOAT4 rotation{0,0,0,1};
    DirectX::XMVECTOR Quaternion() const {
        using namespace DirectX;
        return XMQuaternionMultiply(XMLoadFloat4(&rotation),
            XMQuaternionRotationMatrix(XMMatrixRotationY(-angle.x)*XMMatrixRotationX(angle.y)*XMMatrixRotationZ(roll)));
    }
    Basis Axes() const {
        using namespace DirectX;
        XMFLOAT3X3 m;
        XMStoreFloat3x3(&m,XMMatrixRotationQuaternion(Quaternion()));
        return {{m._11,m._21,m._31},{m._12,m._22,m._32},{m._13,m._23,m._33}};
    }
};

struct ViewInput3D {
    enum Kind { Press, Drag, Release, Cancel, Move, Wheel, HorizontalWheel, DoubleClick };
    Kind kind;
    MouseButton button;
    PointF point, delta;
    float notches;
    bool alt, shift, ctrl;
};

struct InteractiveView3D : Viewport {
    using Input = ViewInput3D;
    // True consumes an event. Consuming Press reserves the entire drag.
    std::function<bool(const Input &)> input;
    Navigation3D Mode() const { return mode; }
    Camera3D camera;
    float radiansPerDip = .01f, hoverLimit = .62f;
    float minDistance = 4.5f, maxDistance = 100;
    bool doubleClickReset = false;
    float transitionSeconds = .28f;
    void SetProjection(Projection3D p) { camera.projection=p; ViewChanged(); }
    void ResetCamera() {
        StopTransition();
        auto projection=camera.projection;
        camera={};
        camera.projection=projection;
        ResetView();
    }
    void CenterCamera() { Transition({},true); }
    bool Transitioning() const { return progress<1; }
    void StopTransition() { progress=1; }
    // Direction from the target towards the eye, in world coordinates.
    void AlignTo(Camera3D::Vector d, int quarterTurns=0) {
        using namespace DirectX;
        float horizontal = std::hypot(d.x,d.z);
        if (!horizontal && !d.y) return;
        Transition({horizontal ? std::atan2(-d.x,-d.z) : 0, std::atan2(-d.y,horizontal)},false,quarterTurns);
    }
    void Transition(PointF goal,bool home,int turns=0) {
        using namespace DirectX;
        destination=goal;
        goalTurns=turns;
        centering=home;
        initial=camera;
        initialOffset=offset;
        initialZoom=zoom;
        XMStoreFloat4(&start,camera.Quaternion());
        progress = 0;
        ViewChanged();
    }
    bool Animating() const override { return progress<1 || Viewport::Animating(); }
    void Tick(float dt) override {
        using namespace DirectX;
        Viewport::Tick(dt);
        if (progress>=1) return;
        progress = Animations() ? std::min(1.f,progress+dt/std::max(.001f,transitionSeconds)) : 1.f;
        float t = progress*progress*(3-2*progress);
        if (centering) {
            auto v=initial.target;
            camera.target={v.x*(1-t),v.y*(1-t),v.z*(1-t)};
            camera.distance=initial.distance*(1-t)+Camera3D{}.distance*t;
            zoom=initialZoom*(1-t)+t;
            offset={initialOffset.x*(1-t),initialOffset.y*(1-t)};
        }
        // Interpolate yaw and elevation separately. Slerp between upright views
        // can bank the camera halfway through a cube snap.
        if (mode==Navigation3D::Turntable) {
            float yaw=std::remainder(destination.x-initial.angle.x,XM_2PI);
            camera.angle={initial.angle.x+yaw*t,initial.angle.y+(destination.y-initial.angle.y)*t};
            camera.rotation={0,0,0,1};
            camera.roll=0;
            ViewChanged();
            return;
        }
        Camera3D end;
        end.angle = destination;
        auto finish=XMQuaternionMultiply(end.Quaternion(),XMQuaternionRotationRollPitchYaw(0,0,goalTurns*XM_PIDIV2));
        camera.angle = {};
        camera.roll=0;
        XMStoreFloat4(&camera.rotation,XMQuaternionSlerp(XMLoadFloat4(&start),finish,t));
        if (progress==1 && mode!=Navigation3D::Trackball && mode!=Navigation3D::Free) {
            camera.rotation = {0,0,0,1};
            camera.angle = destination;
            camera.roll = goalTurns*XM_PIDIV2;
        }
        ViewChanged();
    }
    void SetMode(Navigation3D value) {
        if (mode == value) return;
        OnPressCanceled();
        mode = value;
        ResetCamera();
    }
    // Switch inspection modes without losing framing. Discard only roll on locking.
    void SetUpright(bool upright) {
        auto next=upright ? Navigation3D::Turntable : Navigation3D::Free;
        if (mode==next) return;
        OnPressCanceled();
        StopTransition();
        if (upright) {
            auto f=camera.Axes().forward;
            float h=std::hypot(f.x,f.z);
            camera.angle={h<1e-5f ? 0.f : std::atan2(f.x,f.z),std::atan2(f.y,h)};
            camera.rotation={0,0,0,1};
            camera.roll=0;
        }
        mode=next;
        ViewChanged();
    }
    bool AcceptsMouseButton(MouseButton b) const override {
        return b == MouseButton::Left || (mode != Navigation3D::Custom && b == MouseButton::Right)
               || bool(input);
    }
    void OnPress(float x, float y) override { OnPress(x,y,MouseButton::Left); }
    void OnPress(float x, float y, MouseButton b) override {
        action = Idle;
        held = b;
        pos = {x,y};
        auto e = Event(Input::Press,pos);
        if (Dispatch(e)) return;
        if (mode==Navigation3D::Turntable) {
            if (b==MouseButton::Right || (b==MouseButton::Left && e.alt)) action=Slide;
            else if (b==MouseButton::Left) action=Rotate;
            return;
        }
        if (b==MouseButton::Right && mode!=Navigation3D::Custom &&
            (mode!=Navigation3D::Orbit || e.shift)) {
            action=Roll;
            return;
        }
        if ((mode == Navigation3D::Drag || mode == Navigation3D::Trackball || mode == Navigation3D::Free) && b == MouseButton::Left)
            action = e.alt ? Slide : Rotate;
        if (mode == Navigation3D::Orbit) {
            if (e.alt && (b == MouseButton::Left || b == MouseButton::Right)) action = Slide;
            else if (b == MouseButton::Right) action = Rotate;
        }
    }
    void OnDrag(float x, float y) override {
        auto e = Event(Input::Drag,{x,y});
        pos = e.point;
        if (Dispatch(e)) return;
        if (e.delta.x==0 && e.delta.y==0) return;
        if (action == Roll) RollBy(-e.delta.x*radiansPerDip);
        if (action == Rotate) DragScene({x-e.delta.x,y-e.delta.y},pos);
        if (action == Slide) {
            if (mode == Navigation3D::Orbit || mode == Navigation3D::Trackball || mode == Navigation3D::Turntable) PanTarget(e.delta);
            else Pan(e.delta.x,e.delta.y);
        }
    }
    void OnRelease(MouseButton) override { Finish(Input::Release); }
    void OnPressCanceled() override { Finish(Input::Cancel); }
    void OnDoubleClick() override {
        if (!Dispatch(Event(Input::DoubleClick,pos)) && doubleClickReset) CenterCamera();
    }
    void OnPointerMove(float x, float y) override {
        if (held != MouseButton::None) return;
        pos = {x,y};
        if (Dispatch(Event(Input::Move,pos)) || mode != Navigation3D::Hover) return;
        float w = rect.right-rect.left, h = rect.bottom-rect.top;
        if (w<=0 || h<=0) return;
        PointF a{hoverLimit*(2*(x-rect.left)/w-1),hoverLimit*(2*(y-rect.top)/h-1)};
        if (camera.angle.x == a.x && camera.angle.y == a.y) return;
        StopTransition();
        camera.rotation = {0,0,0,1};
        camera.angle = a;
        ViewChanged();
    }
    bool OnWheel(float x,float y,float n) override {
        if (Dispatch(Event(Input::Wheel,{x,y},n))) return true;
        if (mode == Navigation3D::Drag) return Viewport::OnWheel(x,y,n);
        if (mode == Navigation3D::Custom) return false;
        camera.distance = std::clamp(camera.distance*std::pow(1.1f,-n),minDistance,maxDistance);
        ViewChanged();
        return true;
    }
    bool OnHorizontalWheel(float x,float y,float n) override {
        return Dispatch(Event(Input::HorizontalWheel,{x,y},n)) ||
               (mode == Navigation3D::Drag && Viewport::OnHorizontalWheel(x,y,n));
    }
    void RollBy(float radians) {
        if (!radians || mode==Navigation3D::Turntable) return;
        StopTransition();
        camera.roll=std::remainder(camera.roll+radians,DirectX::XM_2PI);
        ViewChanged();
    }
    void RotateFree(float dx,float dy) {
        using namespace DirectX;
        StopTransition();
        auto delta=XMQuaternionRotationRollPitchYaw(-dy,-dx,0);
        XMStoreFloat4(&camera.rotation,XMQuaternionNormalize(XMQuaternionMultiply(camera.Quaternion(),delta)));
        camera.angle={};
        camera.roll=0;
        ViewChanged();
    }
    void DragScene(PointF a, PointF b) override {
        if (mode==Navigation3D::Free) {
            RotateFree((b.x-a.x)*radiansPerDip,(b.y-a.y)*radiansPerDip);
            return;
        }
        StopTransition();
        if (mode == Navigation3D::Trackball) {
            using namespace DirectX;
            // Project to a sphere with a hyperbolic skirt to keep drags outside continuous.
            auto sphere = [&](PointF p) {
                float size = std::max(1.f,.45f*std::min(rect.right-rect.left,rect.bottom-rect.top));
                auto o = Origin();
                float x=(p.x-o.x)/size, y=(o.y-p.y)/size, r=x*x+y*y;
                float z = r<.5f ? std::sqrt(1-r) : .5f/std::sqrt(r);
                return XMVector3Normalize(XMVectorSet(x,y,-z,0));
            };
            auto u=sphere(a), v=sphere(b);
            auto cross=XMVector3Cross(u,v);
            auto q=XMQuaternionNormalize(XMVectorSetW(cross,1+XMVectorGetX(XMVector3Dot(u,v))));
            XMStoreFloat4(&camera.rotation,XMQuaternionNormalize(XMQuaternionMultiply(camera.Quaternion(),q)));
            camera.angle={};
            camera.roll=0;
            ViewChanged();
            return;
        }
        RotateDrag((b.x-a.x)*radiansPerDip,(b.y-a.y)*radiansPerDip);
    }
    // Positive screen Y points down. The front face lies on the negative Z side.
    void RotateDrag(float dx,float dy) {
        camera.angle.x += dx;
        camera.angle.y -= dy;
        if (mode==Navigation3D::Turntable) {
            camera.angle.x=std::remainder(camera.angle.x,DirectX::XM_2PI);
            camera.angle.y=std::clamp(camera.angle.y,-DirectX::XM_PIDIV2,DirectX::XM_PIDIV2);
        } else if (mode == Navigation3D::Orbit)
            camera.angle.y = std::clamp(camera.angle.y,-1.565f,1.565f);
        ViewChanged();
    }
    void PanTarget(PointF d) {
        auto axes = camera.Axes();
        auto r = axes.right, u = axes.up;
        float size = std::min(rect.right-rect.left,rect.bottom-rect.top);
        if (size<=0 || camera.focal<=0) return;
        float unit = 2*camera.distance/(camera.focal*size*Zoom());
        camera.target.x += unit*(d.y*u.x-d.x*r.x);
        camera.target.y += unit*(d.y*u.y-d.x*r.y);
        camera.target.z += unit*(d.y*u.z-d.x*r.z);
        ViewChanged();
    }

private:
    int goalTurns=0;
    Camera3D initial{};
    PointF initialOffset{};
    float initialZoom=1;
    bool centering=false;
    float progress = 1;
    PointF destination{};
    DirectX::XMFLOAT4 start{};
    Navigation3D mode = Navigation3D::Drag;
    enum Action { Idle, Slide, Rotate, Roll } action = Idle;
    MouseButton held = MouseButton::None;
    PointF pos{};
    Input Event(Input::Kind k,PointF pt,float n=0) const {
        return {k,held,pt,{pt.x-pos.x,pt.y-pos.y},n,GetKeyState(VK_MENU)<0,
                GetKeyState(VK_SHIFT)<0,GetKeyState(VK_CONTROL)<0};
    }
    bool Dispatch(const Input &e) {
        if (!input || !input(e)) return false;
        ViewChanged();
        return true;
    }
    void Finish(Input::Kind kind) {
        if (held == MouseButton::None) return;
        auto e = Event(kind,pos);
        held = MouseButton::None;
        action = Idle;
        Dispatch(e);
    }
};
} // namespace micula
