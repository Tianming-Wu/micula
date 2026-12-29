#pragma once
#include "offscreen.h"
#include <micula/viewport3d.h>
#include <cstdio>

namespace {
using namespace micula;
using Microsoft::WRL::ComPtr;

// Count backend renders independently of the window paint count.
struct Probe : Viewport3D {
    int frames = 0;
    HRESULT Render(ID3D11Device *, ID3D11DeviceContext *, UINT, UINT) override {
        ++frames;
        return S_OK;
    }
};

struct Pixels : Viewport2D {
    bool cells[16][16]{};
    void OnPress(float x, float y) override {
        Viewport::OnPress(x,y);
        if (GetKeyState(VK_MENU)<0) return;
        auto pt = ToScene({x,y});
        int i = int(std::floor(pt.x/24))+8, j = int(std::floor(pt.y/24))+8;
        if (i>=0 && i<16 && j>=0 && j<16) {
            cells[j][i] = !cells[j][i];
            Invalidate();
        }
    }
    void Draw(const Painter &p, RectF area) override { p.Fill(area,Rgb(0x101926)); }
};

struct Fixture : Window {
    Probe *scene;
    Pixels *pixels;
    DropDown *planeBox;
    CheckBox *axesBox, *orthoBox, *infiniteBox;
    const wchar_t *ClassName() const override { return L"ViewportTest"; }

    void Select(int index) {
        scene->SetMode(static_cast<Navigation3D>(index));
        scene->input = {};
        if (index == 3) scene->input = [this](const ViewInput3D &e) {
            if (e.kind == ViewInput3D::Drag && e.button == MouseButton::Middle)
                scene->DragScene({},e.delta);
            else if (e.kind == ViewInput3D::Wheel)
                scene->camera.distance = std::clamp(scene->camera.distance-e.notches,5.f,50.f);
            else return false;
            return true;
        };
    }
    void SwitchMode() {
        bool flat = scene->visible;
        pixels->visible = flat;
        scene->visible = !flat;
        content->InvalidateLayout();
    }

    Fixture() {
        auto *root = EnsureContent();
        root->SetLayout(new StackLayout());
        scene = root->Add(new Probe());
        pixels = root->Add(new Pixels());
        pixels->visible = false;
        scene->compass = Compass3D::Cube;
        scene->coordinates = true;
        for (auto &enabled:scene->cycleRoll) enabled=true;
        scene->doubleClickReset=true;
        auto *guides = root->Add(new View());
        guides->SetLayout(new RowLayout());
        planeBox=guides->Add(new DropDown({L"grid",L"XZ",L"XY",L"YZ"},0,[this](int i) {
            auto g=scene->guides;
            g.plane=i!=0;
            if (g.plane) g.orientation=static_cast<Viewport3D::GridPlane>(i-1);
            else if (g.infinite) { g.infinite=false; infiniteBox->OnClick(); }
            scene->SetGuides(g);
        }));
        axesBox=guides->Add(new CheckBox(L"axes",false,[this](bool b){scene->guides.axes=b; scene->Redraw();}));
        orthoBox=guides->Add(new CheckBox(L"ortho",false,[this](bool b){
            scene->SetProjection(b?Projection3D::Orthographic:Projection3D::Perspective);
        }));
        infiniteBox=guides->Add(new CheckBox(L"infinite",false,[this](bool b){
            scene->guides.infinite=b;
            if (b && !scene->guides.plane) planeBox->Choose(1);
            scene->Redraw();
        }));
    }
};
} // namespace
