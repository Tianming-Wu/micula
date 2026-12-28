#pragma once
#include "view_cube3d.h"

namespace micula {

enum class Compass3D { Hidden, Cross, Axes, Cube };

// Orientation overlays share the world orientation but have their own camera origin.
struct OrientedView3D : InteractiveView3D {
    using V = Camera3D::Vector;
    Compass3D compass = Compass3D::Hidden;
    bool coordinates = false;
    enum FaceId { Left,Right,Bottom,Top,Front,Back };
    bool cycleRoll[6]{};
    void SelectDirection(V d) {
        using namespace DirectX;
        // No queued jumps. A drag or explicit reset may still take control.
        if (Transitioning()) return;
        if (Mode()==Navigation3D::Turntable) { AlignTo(d); return; }
        int turns=0;
        for (int i=0;i<6;++i) {
            if (!cycleRoll[i] || !Same(d,ViewCube3D::faces[i].n)) continue;
            auto [r,u,f]=camera.Axes();
            if (Dot(f,d)<-.99999f) {
                V a=ViewCube3D::faces[i].right;
                float angle=std::atan2(Dot(a,u),Dot(a,r));
                turns=(int(std::lround(angle/XM_PIDIV2))+5)%4;
            }
        }
        AlignTo(d,turns);
    }

    PointF Corner() const { return {rect.right-72,rect.top+74}; }
    static float Dot(V a,V b) { return ViewCube3D::Dot(a,b); }
    static bool Same(V a,V b) { return a.x==b.x && a.y==b.y && a.z==b.z; }
    V HitCube(PointF pt) const {
        auto o=Corner();
        if (compass!=Compass3D::Cube) return {};
        return ViewCube3D::Hit(camera,{pt.x-o.x,pt.y-o.y});
    }
    V Highlight() const { return hover && !draggingCube ? HitCube(pointer) : V{}; }
    int HoverIndex() const {
        auto h=Highlight();
        return Same(h,{}) ? -1 : int(13+h.x+3*h.y+9*h.z);
    }
    float HoverAmount(int i) const { return i>=0 && i<27 ? weights[i] : 0.f; }
    bool Animating() const override {
        if (InteractiveView3D::Animating()) return true;
        int index=HoverIndex();
        for (int i=0;i<27;++i) if (weights[i]!=(i==index?1.f:0.f)) return true;
        return false;
    }
    void Tick(float dt) override {
        InteractiveView3D::Tick(dt);
        int index=HoverIndex();
        for (int i=0;i<27;++i)
            motion::Ramp(&weights[i],i==index?1.f:0.f,dt,motion::kFaster);
    }
    void OnPointerMove(float x,float y) override {
        auto old=Highlight();
        pointer={x,y};
        auto hit=HitCube(pointer);
        if (!Same(old,hit)) Invalidate();
        if (Same(hit,{}) && !cubePress) InteractiveView3D::OnPointerMove(x,y);
    }
    void OnPress(float x,float y,MouseButton button) override {
        pointer={x,y};
        pressedPart=HitCube(pointer);
        suppressDouble=false;
        cubePress=button==MouseButton::Left && !Same(pressedPart,{});
        lockedAtPress=Transitioning();
        if (cubePress) {
            anchor=last=pointer;
            draggingCube=false;
        } else InteractiveView3D::OnPress(x,y,button);
    }
    using InteractiveView3D::OnPress;
    void OnDrag(float x,float y) override {
        if (!cubePress) { InteractiveView3D::OnDrag(x,y); return; }
        pointer={x,y};
        if (!draggingCube && std::hypot(x-anchor.x,y-anchor.y)<4) return;
        draggingCube=suppressDouble=true;
        float dx=(x-last.x)*.018f,dy=(y-last.y)*.018f;
        if (Mode()==Navigation3D::Drag || Mode()==Navigation3D::Orbit || Mode()==Navigation3D::Turntable) {
            StopTransition();
            RotateDrag(dx,dy);
        } else RotateFree(dx,dy);
        last=pointer;
    }
    void OnRelease(MouseButton b) override {
        if (!cubePress) { InteractiveView3D::OnRelease(b); return; }
        if (auto *host=surface(); host && host->hwnd)
            pointer=host->LocalPoint(this,host->pointerX,host->pointerY);
        if (!lockedAtPress && !draggingCube && std::hypot(pointer.x-anchor.x,pointer.y-anchor.y)<4 &&
            Same(pressedPart,HitCube(pointer))) SelectDirection(pressedPart);
        cubePress=draggingCube=false;
        Invalidate();
    }
    void OnDoubleClick() override {
        if (!suppressDouble) InteractiveView3D::OnDoubleClick();
    }
    void OnPressCanceled() override {
        cubePress=draggingCube=false;
        InteractiveView3D::OnPressCanceled();
    }
    HRESULT cubeStatus=S_FALSE;
    void DrawCompass(const Painter &p) {
        auto [r,u,f]=camera.Axes();
        if (coordinates) {
            auto t=camera.target;
            wchar_t label[160];
            auto name=micula::Text(strings::CameraPosition).Resolve(LanguageContext()?*LanguageContext():Language{});
            swprintf_s(label,L"X %.2f    Y %.2f    Z %.2f",t.x-f.x*camera.distance,
                t.y-f.y*camera.distance,t.z-f.z*camera.distance);
            p.Text(name+L"  "+label,{rect.left+16,rect.bottom-36,rect.right,rect.bottom-8},p.font->bodyStrong,Rgb(0xe1edff));
        }
        if (compass==Compass3D::Cube) {
            cubeStatus=cube.Paint(p,Corner(),camera,weights,LanguageContext());
        } else if (compass!=Compass3D::Hidden) {
            bool cross=compass==Compass3D::Cross;
            auto o=cross ? Origin() : Corner();
            float length=cross ? 26.f : 43.f;
            V axis[]={{1,0,0},{0,1,0},{0,0,1}};
            unsigned colors[]={0xff6068,0x79db83,0x539dff};
            const wchar_t *names[]={L"X",L"Y",L"Z"};
            struct End { int i,sign; float z; };
            End ends[6];
            for (int i=0;i<6;++i) {
                int sign=i<3?1:-1;
                ends[i]={i%3,sign,Dot(axis[i%3],f)*sign};
            }
            std::sort(ends,ends+6,[](End a,End b){return a.z>b.z;});
            for (int pass=0;pass<(cross?1:2);++pass) for (auto e:ends) {
                if (cross && e.sign<0) continue;
                int i=e.i;
                auto c=Rgb(colors[i]);
                float x=o.x+e.sign*length*Dot(axis[i],r), y=o.y-e.sign*length*Dot(axis[i],u);
                if (e.sign<0) { c.r*=.65f; c.g*=.65f; c.b*=.65f; }
                if (!pass) p.Line(o.x,o.y,x,y,c,2);
                if (pass) {
                    p.FillEllipse(x,y,e.sign>0?10.f:5.f,e.sign>0?10.f:5.f,c);
                    if (e.sign>0) CenterGlyph(p.rt,*p.font,p.font->caption,p.Brush(Rgb(0x101926)),names[i],{x,y},14);
                }
            }
        }
    }
private:
    float weights[28]{};
    ViewCube3D cube;
    bool cubePress=false,draggingCube=false,suppressDouble=false;
    PointF pointer{},anchor{},last{};
    V pressedPart{};
    bool lockedAtPress=false;
};
} // namespace micula
