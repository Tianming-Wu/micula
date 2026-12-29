#include "support/viewport.h"

int wmain(int argc, wchar_t **argv) {
    if (argc == 2 && !wcscmp(argv[1],L"--smoke")) {
        Fixture w;
        if (!w.Create(840,720,true,nullptr)) return 8;
        w.Paint();
        auto *k = w.scene;
        int initial = k->frames;
        POINT pt{320,320};
        ClientToScreen(w.hwnd,&pt);
        auto origin = k->Origin();
        SendMessageW(w.hwnd,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),MAKELPARAM(pt.x,pt.y));
        SendMessageW(w.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(320,320));
        SendMessageW(w.hwnd,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(365,340));
        SendMessageW(w.hwnd,WM_LBUTTONUP,0,MAKELPARAM(365,340));
        w.Paint();
        bool ok = initial && k->frames>initial && k->Origin().y>origin.y && k->camera.angle.x!=0 && k->Status()==S_OK;
        std::printf("frames %d -> %d, pan %.2f, rotation %.2f, MSAA %u\n",
                    initial,k->frames,k->Origin().y-origin.y,k->camera.angle.x,k->Samples());
        auto drag = [&](UINT down,UINT up,WPARAM flag) {
            SendMessageW(w.hwnd,down,flag,MAKELPARAM(320,320));
            SendMessageW(w.hwnd,WM_MOUSEMOVE,flag,MAKELPARAM(365,340));
            SendMessageW(w.hwnd,up,0,MAKELPARAM(365,340));
        };
        w.Select(1);
        w.Paint();
        drag(WM_LBUTTONDOWN,WM_LBUTTONUP,MK_LBUTTON);
        bool freeLeft = k->camera.angle.x == 0;
        drag(WM_RBUTTONDOWN,WM_RBUTTONUP,MK_RBUTTON);
        SendMessageW(w.hwnd,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),MAKELPARAM(pt.x,pt.y));
        bool orbit = k->camera.angle.x != 0 && k->camera.distance < 11;
        w.Select(2);
        SendMessageW(w.hwnd,WM_MOUSEMOVE,0,MAKELPARAM(330,320));
        bool hover = k->camera.angle.x != 0;
        w.Select(3);
        drag(WM_MBUTTONDOWN,WM_MBUTTONUP,MK_MBUTTON);
        bool custom = k->camera.angle.x != 0;
        std::printf("left %d orbit %d hover %d custom %d\n",freeLeft,orbit,hover,custom);
        w.Select(4);
        drag(WM_LBUTTONDOWN,WM_LBUTTONUP,MK_LBUTTON);
        bool ball = k->camera.rotation.w < 1;
        k->ResetCamera();
        w.Paint();
        auto offset=w.OriginOf(k);
        auto c=k->Corner();
        LPARAM target=MAKELPARAM(int((offset.x+c.x+26)*w.scale()),int((offset.y+c.y-26)*w.scale()));
        SendMessageW(w.hwnd,WM_MOUSEMOVE,0,target);
        SendMessageW(w.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,target);
        SendMessageW(w.hwnd,WM_LBUTTONUP,0,target);
        for (int i=0;i<18;++i) k->Tick(1.f/60);
        w.Paint();
        bool cube=k->Dot(k->camera.Axes().forward,{-1,-1,1})>1.731f;
        std::printf("trackball %d cube %d\n",ball,cube);
        ok = ok && freeLeft && orbit && hover && custom && ball && cube;
        k->ResetCamera();
        LPARAM middle=MAKELPARAM(int((offset.x+c.x)*w.scale()),int((offset.y+c.y)*w.scale()));
        SendMessageW(w.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,middle);
        SendMessageW(w.hwnd,WM_MOUSEMOVE,MK_LBUTTON,target);
        SendMessageW(w.hwnd,WM_LBUTTONUP,0,target);
        bool cubeDrag=!k->Transitioning() && k->camera.Axes().forward.z<.99f;
        std::printf("cube drag %d\n",cubeDrag);
        ok = ok && cubeDrag;
        w.Select(0);
        k->DragScene({},{60,30});
        auto before=k->camera.Axes();
        drag(WM_RBUTTONDOWN,WM_RBUTTONUP,MK_RBUTTON);
        bool roll=std::abs(k->camera.roll)>.1f && k->Dot(before.forward,k->camera.Axes().forward)>.99999f;
        auto doubleTap=[&](LPARAM at) {
            k->RollBy(.25f);
            for (int i=0;i<2;++i) {
                SendMessageW(w.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,at);
                SendMessageW(w.hwnd,WM_LBUTTONUP,0,at);
                k->Tick(.04f);
            }
            k->Tick(.32f);
            auto basis=k->camera.Axes();
            return basis.forward.z>.99999f && basis.up.y>.99999f;
        };
        bool mainReset=doubleTap(MAKELPARAM(360,350));
        bool cubeReset=doubleTap(middle);
        std::printf("right roll %d, main double-click %d, cube double-click %d\n",roll,mainReset,cubeReset);
        ok = ok && roll && mainReset && cubeReset;
        w.Close();
        w.Run();
        return ok ? 0 : 9;
    }
    if (argc != 3 || wcscmp(argv[1],L"--render")) return 2;
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    ComPtr<IDWriteFactory> dw;
    Fonts fonts;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown **>(dw.GetAddressOf()))) || !fonts.Create(dw.Get())) return 3;
    Fixture w;
    auto *k = w.scene;
    auto draw = [&](float width, float dpi, const wchar_t *path) {
        w.content->rect = {0,0,width,720};
        ArrangeSubtree(w.content.get(),fonts);
        PlaceSubtree(w.content.get());
        for (int i=0; i<240 && w.content->Animating(); ++i) w.content->Tick(1.f/60);
        HRESULT hr = testing::DrawOffscreen(w,fonts,path,width,720,dpi,[](auto&&...){return E_FAIL;});
        std::printf("D2D %08lx D3D %08lx frames %d\n",hr,k->Status(),k->frames);
        if (FAILED(k->cubeStatus)) std::printf("cube %08lx\n",k->cubeStatus);
        return SUCCEEDED(hr) && k->Status()==S_OK && SUCCEEDED(k->cubeStatus);
    };
    if (!draw(840,96,argv[2]) || k->frames!=1) return 4;
    if (!draw(840,96,argv[2]) || k->frames!=1) return 5;
    // Track the initial front face center in screen space, not just the angle fields.
    bool follows=true;
    auto checkDrag=[&](PointF start,float dx,float dy,MouseButton button) {
        k->ResetCamera();
        k->OnPress(start.x,start.y,button);
        k->OnDrag(start.x+dx,start.y+dy);
        k->OnRelease(button);
        auto [r,u,f]=k->camera.Axes();
        float s=ViewCube3D::unit/(1-ViewCube3D::Perspective(k->camera)*f.z);
        float x=-s*r.z, y=s*u.z;
        std::printf("drag (%g,%g) -> front center (%.2f,%.2f)\n",dx,dy,x,y);
        follows &= x*dx+y*dy>.97f*std::hypot(dx,dy)*std::hypot(x,y);
    };
    checkDrag(k->Corner(),10,0,MouseButton::Left);
    checkDrag(k->Corner(),0,10,MouseButton::Left);
    checkDrag(k->Corner(),10,10,MouseButton::Left);
    checkDrag(k->Origin(),10,10,MouseButton::Left);
    for (int mode : {1,4,5}) {
        w.Select(mode);
        checkDrag(k->Corner(),-10,10,MouseButton::Left);
        checkDrag(k->Origin(),-10,10,mode==1?MouseButton::Right:MouseButton::Left);
    }
    w.Select(0);
    if (!follows) return 43;
    k->ResetCamera();
    PointF anchor{301,280};
    auto scene = k->ToScene(anchor);
    k->ZoomAt(anchor,1.25f);
    auto view = k->ToView(scene);
    if (std::abs(view.x-anchor.x)>.001 || std::abs(view.y-anchor.y)>.001) return 6;
    k->Pan(-30,12);
    k->DragScene({0,0},{80,50});
    auto alt = std::wstring(argv[2])+L".orbit.png";
    if (!draw(760,144,alt.c_str()) || k->frames!=2) return 7;
    w.SwitchMode();
    auto flat = std::wstring(argv[2])+L".2d.png";
    if (!draw(840,96,flat.c_str()) || k->frames!=2) return 10;
    auto *pixels = w.pixels;
    pixels->ZoomAt(pixels->Origin(),2);
    pixels->Pan(25,30);
    auto pt = pixels->ToView({12,12});
    bool before = pixels->cells[8][8];
    pixels->OnPress(pt.x,pt.y);
    if (before == pixels->cells[8][8]) return 11;
    w.SwitchMode();
    if (!draw(760,96,(flat+L".return.png").c_str()) || k->frames!=3) return 12;
    w.Select(1);
    k->OnPress(10,10,MouseButton::Right);
    k->OnDrag(60,45);
    k->OnRelease(MouseButton::Right);
    k->PanTarget({36,18});
    k->OnWheel(0,0,1);
    if (k->camera.target.z==0 || std::abs(k->camera.distance-10)>.001) return 14;
    if (!draw(840,96,(std::wstring(argv[2])+L".pivot.png").c_str())) return 15;
    w.Select(2);
    auto center = k->Origin();
    k->OnPointerMove(center.x+100,center.y);
    if (k->camera.angle.x<=0) return 16;
    k->OnPointerMove(center.x,center.y);
    if (std::abs(k->camera.angle.x)>.001) return 17;
    w.Select(0);
    k->OnPress(0,0,MouseButton::Left);
    k->OnDrag(100,0);
    k->OnDrag(100,120);
    k->OnDrag(0,120);
    k->OnDrag(0,0);
    k->OnRelease(MouseButton::Left);
    if (std::abs(k->camera.angle.x)+std::abs(k->camera.angle.y)>.001) return 18;
    w.Select(4);
    auto o=k->Origin();
    k->OnPress(o.x,o.y,MouseButton::Left);
    k->OnDrag(o.x+110,o.y+35);
    k->OnDrag(o.x+100,o.y+120);
    k->OnRelease(MouseButton::Left);
    if (std::abs(k->camera.rotation.z)<.001f) return 20;
    for (int i : {2,3,1}) {
        if (!w.planeBox->Choose(i) || !k->guides.plane || int(k->guides.orientation)!=i-1) return 41;
    }
    w.axesBox->OnClick();
    k->Redraw();
    if (!draw(840,96,(std::wstring(argv[2])+L".ball.png").c_str())) return 21;
    k->ResetCamera();
    auto corner=k->Corner();
    for (int x=-1;x<=1;++x) for (int y=-1;y<=1;++y) {
        auto hit=k->HitCube({corner.x+26*x,corner.y-26*y});
        if (!k->Same(hit,{float(x),float(y),-1})) return 22;
    }
    k->OnPress(corner.x+26,corner.y-26,MouseButton::Left);
    k->OnRelease(MouseButton::Left);
    k->Tick(.14f);
    float halfway=k->camera.Axes().forward.z;
    k->Tick(.15f);
    if (halfway>=1 || halfway<=.58f || k->Dot(k->camera.Axes().forward,{-1,-1,1})<1.731f) return 23;
    if (!draw(840,96,(std::wstring(argv[2])+L".cube.png").c_str())) return 24;
    int directions=0;
    for (int x=-1;x<=1;++x) for (int y=-1;y<=1;++y) for (int z=-1;z<=1;++z) {
        if (!x && !y && !z) continue;
        Camera3D::Vector d{float(x),float(y),float(z)};
        k->AlignTo(d);
        k->Tick(.3f);
        if (-k->Dot(k->camera.Axes().forward,d)<.9999f*std::sqrt(k->Dot(d,d))) return 25;
        ++directions;
    }
    std::printf("%d camera directions verified\n",directions);
    k->AlignTo({1,1,-1});
    k->Tick(.3f);
    k->compass=Compass3D::Axes;
    k->PanTarget({-60,40});
    if (!draw(840,96,(std::wstring(argv[2])+L".axes.png").c_str())) return 26;
    k->compass=Compass3D::Cube;
    w.orthoBox->OnClick();
    w.planeBox->Choose(0);
    w.infiniteBox->OnClick();
    if (!k->guides.plane || w.planeBox->selected!=1) return 42;
    if (!draw(840,96,(std::wstring(argv[2])+L".ortho.png").c_str())) return 27;
    if (k->camera.projection!=Projection3D::Orthographic || !k->guides.infinite) return 28;
    w.infiniteBox->OnClick();
    k->ResetCamera();
    k->hover=true;
    corner=k->Corner();
    k->OnPointerMove(corner.x-26,corner.y);
    int old=k->HoverIndex();
    k->Tick(.03f);
    if (Animations() && !(k->HoverAmount(old)>0 && k->HoverAmount(old)<1)) return 29;
    k->OnPress(corner.x-26,corner.y,MouseButton::Left);
    if (k->Transitioning()) return 30;
    k->OnRelease(MouseButton::Left);
    k->Tick(.3f);
    k->Tick(.1f);
    if (k->HoverIndex()==old || k->HoverAmount(old)!=0 || k->HoverAmount(k->HoverIndex())!=1) return 31;
    k->OnPress(corner.x,corner.y,MouseButton::Left);
    k->OnDrag(corner.x+24,corner.y+12);
    auto rotated=k->camera.Axes().forward;
    k->OnRelease(MouseButton::Left);
    if (k->Transitioning() || std::abs(rotated.y)<.01f) return 32;
    k->hover=false;
    k->ResetCamera();
    k->SelectDirection({1,0,0});
    k->Tick(.1f);
    k->SelectDirection({0,1,0});
    k->Tick(.2f);
    if (Animations() && (k->Transitioning() || k->camera.Axes().forward.x>-.999f)) return 33;
    k->SelectDirection({0,1,0});
    k->Tick(.3f);
    for (int i=1;i<=4;++i) {
        k->OnPress(corner.x,corner.y,MouseButton::Left);
        k->OnRelease(MouseButton::Left);
        k->Tick(.3f);
        auto basis=k->camera.Axes();
        if (std::abs(basis.right.x-std::cos(i*DirectX::XM_PIDIV2))>.001f ||
            std::abs(basis.up.x-std::sin(i*DirectX::XM_PIDIV2))>.001f) return 34;
        if (i==2 && !draw(840,96,(std::wstring(argv[2])+L".roll.png").c_str())) return 35;
    }
    k->OnPress(10,10,MouseButton::Left);
    k->OnRelease(MouseButton::Left);
    k->doubleClickReset=false;
    k->OnDoubleClick();
    if (k->Transitioning()) return 36;
    k->doubleClickReset=true;
    k->OnDoubleClick();
    if (!k->Transitioning()) return 37;
    k->Tick(.3f);
    if (k->camera.Axes().forward.z<.999f) return 38;
    for (auto face:ViewCube3D::faces) {
        k->AlignTo(face.n);
        k->Tick(.3f);
        for (int i=1;i<=4;++i) {
            k->SelectDirection(face.n);
            k->Tick(.3f);
            auto basis=k->camera.Axes();
            if (std::abs(k->Dot(face.right,basis.right)-std::cos(i*DirectX::XM_PIDIV2))>.001f ||
                std::abs(k->Dot(face.right,basis.up)-std::sin(i*DirectX::XM_PIDIV2))>.001f) return 39;
        }
    }
    for (int mode:{0,5}) {
        w.Select(mode);
        k->ResetCamera();
        for (int i=0;i<360;++i) {
            float a=i*DirectX::XM_2PI/360, b=(i+1)*DirectX::XM_2PI/360;
            k->DragScene({50*std::cos(a),50*std::sin(a)},{50*std::cos(b),50*std::sin(b)});
        }
        auto q=k->camera.Quaternion();
        float angle=2*std::acos(std::min(1.f,std::abs(DirectX::XMVectorGetW(q))))*180/DirectX::XM_PI;
        std::printf("circle mode %d residual %.3f degrees\n",mode,angle);
        if (mode==0 ? angle>.01f : angle<1) return 40;
    }
    std::puts("projection, hover, release, drag, rate limit, roll and reset checks passed");
    k->ResetCamera();
    bool ok = true;
    auto forward=k->camera.Axes().forward;
    auto distance=k->camera.distance;
    k->SetUpright(false);
    k->RollBy(.4f);
    std::printf("free roll right.y=%.4f\n",k->camera.Axes().right.y);
    ok=ok && std::abs(k->camera.Axes().right.y)>.1f;
    k->SetUpright(true);
    std::printf("relock forward dot=%.7f\n",k->Dot(forward,k->camera.Axes().forward));
    ok=ok && k->Dot(forward,k->camera.Axes().forward)>.9999f && distance==k->camera.distance;
    k->DragScene({},{300,1000});
    ok=ok && k->camera.Axes().up.y>=-.00001f;
    k->AlignTo({1,1,-1});
    for (int i=0;i<20;++i) {
        k->Tick(1.f/60);
        auto axes=k->camera.Axes();
        ok=ok && std::abs(axes.right.y)<.00001f && axes.up.y>=-.00001f;
    }
    if (!ok) return 43;
    fonts.Release();
    return 0;
}
