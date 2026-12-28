#include <micula/radial_chart.h>
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace micula;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); std::exit(1); } } while (0)

static void Pie() {
    PieChart chart;
    chart.rect = Rect(0,0,200,200);
    CHECK(!chart.HitTest({100,100}));
    auto &a = chart.AddSlice(L"A", 1);
    auto &b = chart.AddSlice(L"B", 1);
    CHECK(chart.HitTest({150,100}) == &a);
    CHECK(chart.HitTest({50,100}) == &b);
    CHECK(!a.SetValue(-2) && !a.SetValue(std::numeric_limits<double>::infinity()));
    CHECK(a.Value() == 1 && chart.Root().Value() == 2);
    chart.innerRadius = .5f;
    chart.gap = 6;
    CHECK(!chart.HitTest({100,100}) && !chart.HitTest({100,20}));
    chart.OnPress(155,100);
    chart.OnClick();
    CHECK(chart.Selection() == &a && chart.HitTest({194,100}) == &a);
    chart.OnClick();
    CHECK(!chart.Selection() && !chart.HitTest({194,100}));
    chart.animation = {true,true,true,true,1};
    chart.Replay();
    CHECK(!chart.HitTest({155,100}));
    chart.Tick(.1f);
    CHECK(chart.Animating() && !chart.HitTest({45,95}));
    chart.FinishAnimations();
    CHECK(chart.HitTest({45,95}) == &b);
    CHECK(a.SetValue(5));
    CHECK(chart.HitTest({45,95}) == &b);
    chart.FinishAnimations();
    CHECK(chart.HitTest({45,95}) == &a);
    chart.Select(&a);
    CHECK(chart.Remove(a) && !chart.Selection());
    chart.Tick(.2f);
    CHECK(b.SetValue(3));
    chart.FinishAnimations();
    CHECK(chart.HitTest({155,100}) == &b && !chart.HitTest({100,100}));
    Animations(false);
    chart.Replay();
    CHECK(!chart.Animating() && chart.HitTest({155,100}) == &b);
    Animations(true);
    chart.Clear();
    CHECK(chart.Root().Count() == 0 && !chart.HitTest({155,100}));
}

static void ConstantGap() {
    PieChart c;
    c.rect = Rect(0,0,240,240);
    c.gap = 8;
    auto &a = c.AddSlice(L"east",1);
    auto &b = c.AddSlice(L"west",1);
    for (float hole : {0.f,.3f}) {
        c.innerRadius = hole;
        for (float y : {75.f,25.f}) {
            CHECK(!c.HitTest({123.9f,y}) && !c.HitTest({116.1f,y}));
            CHECK(c.HitTest({124.1f,y}) == &a && c.HitTest({115.9f,y}) == &b);
        }
    }
    c.startAngle = 0;
    c.tilt = .5f;
    for (float x : {165.f,215.f}) {
        CHECK(!c.HitTest({x,123.9f}) && !c.HitTest({x,116.1f}));
        CHECK(c.HitTest({x,124.1f}) == &a && c.HitTest({x,115.9f}) == &b);
    }
    c.innerRadius = 0;
    c.tilt = 1;
    a.SetValue(3);
    CHECK(c.HitTest({65,120}) == &a && !c.HitTest({121,119}));
    c.gap = 500;
    CHECK(!c.HitTest({65,120}));
    c.Clear();
    c.gap = 4;
    c.startAngle = -90;
    c.animation.change = true;
    auto &first = c.AddSlice(L"first", 1);
    auto &second = c.AddSlice(L"second", 1);
    CHECK(c.HitTest({50,120}) == &first);
    c.FinishAnimations();
    CHECK(c.HitTest({50,120}) == &second);
    CHECK(c.Remove(second));
    c.Tick(.03f);
    CHECK(c.HitTest({190,120}) == &first);
    c.FinishAnimations();
    CHECK(c.HitTest({50,120}) == &first);
}

static void Hierarchy() {
    SunburstChart c;
    c.rect = Rect(0,0,200,200);
    auto &branch = c.Root().Add(L"group");
    auto &leaf = branch.Add(L"leaf",1);
    branch.Add(L"two",1);
    auto &other = c.Root().Add(L"other",2);
    CHECK(branch.Value() == 2 && !branch.SetValue(4));
    CHECK(c.HitTest({140,100}) == &branch && c.HitTest({160,45}) == &leaf);
    CHECK(c.HitTest({60,100}) == &other && !c.HitTest({20,100}));
    c.OnPress(140,100);
    c.OnClick();
    CHECK(&c.FocusNode() == &branch && c.HitTest({140,100}) == &leaf);
    c.OnPress(100,100);
    c.OnClick();
    CHECK(&c.FocusNode() == &c.Root() && !c.Back());
    c.maxLevels = 1;
    CHECK(c.HitTest({160,45}) == &branch);
    c.animation.drill = true;
    CHECK(c.DrillTo(branch));
    c.Tick(.04f);
    CHECK(c.Animating());
    c.FinishAnimations();
    CHECK(c.Remove(branch) && &c.FocusNode() == &c.Root());

    MultiRingChart rings;
    rings.rect = c.rect;
    auto &inner = rings.AddRing(L"in").Add(L"all",1);
    auto &outer = rings.AddRing(L"out");
    outer.Add(L"small",1);
    auto &big = outer.Add(L"big",9);
    CHECK(rings.HitTest({140,100}) == &inner && rings.HitTest({180,100}) == &big);
    RoseChart rose;
    rose.rect = c.rect;
    auto &shorter = rose.AddSlice(L"short",1);
    auto &taller = rose.AddSlice(L"tall",2);
    CHECK(rose.HitTest({130,100}) == &shorter && !rose.HitTest({160,100}));
    CHECK(rose.HitTest({40,100}) == &taller);
}

static void Render() {
    using Microsoft::WRL::ComPtr;
    ComPtr<ID2D1DeviceContext> dc;
    CHECK(Device().d2dDevice);
    CHECK(SUCCEEDED(Device().d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,&dc)));
    ComPtr<ID2D1SolidColorBrush> brush;
    CHECK(SUCCEEDED(dc->CreateSolidColorBrush(Rgb(0),&brush)));
    const auto palette = MakePalette(false);
    Painter painter{dc.Get(),brush.Get(),&CurrentFonts(),&palette};
    const auto size = D2D1::SizeU(200,200);
    auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
    ComPtr<ID2D1Bitmap1> target, read;
    CHECK(SUCCEEDED(dc->CreateBitmap(size,nullptr,0,props,&target)));
    props.bitmapOptions = D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    CHECK(SUCCEEDED(dc->CreateBitmap(size,nullptr,0,props,&read)));
    PieChart c;
    c.rect = Rect(0,0,200,200);
    c.tilt = .6f;
    c.depth = 20;
    c.innerRadius = .55f;
    c.gap = 3;
    c.cornerRadius = 5;
    auto &a = c.AddSlice(L"A",1);
    auto &b = c.AddSlice(L"B",1);
    a.color = Rgb(0xff0000);
    b.color = Rgb(0x0000ff);
    CHECK(!c.HitTest({100,90}));
    CHECK(c.HitTest({120,150}) == &a && c.HitTest({80,150}) == &b);
    CHECK(c.HitTest({115,70}) == &a);
    dc->SetTarget(target.Get());
    dc->BeginDraw();
    dc->Clear(Rgb(0,0));
    c.Paint(painter);
    CHECK(SUCCEEDED(dc->EndDraw()));
    dc->SetTarget(nullptr);
    CHECK(SUCCEEDED(read->CopyFromBitmap(nullptr,target.Get(),nullptr)));
    D2D1_MAPPED_RECT map{};
    CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ,&map)));
    for (int y=3; y<200; y+=5) for (int x=3; x<200; x+=5) {
        auto *pixel = map.bits + y*map.pitch + x*4;
        auto *hit = c.HitTest({x+.5f,y+.5f});
        if (pixel[3] == 0) CHECK(!hit);
        if (pixel[3] == 255) CHECK(hit == (pixel[2] > pixel[0] ? &a : &b));
    }
    read->Unmap();
}

int main() {
    Animations(true);
    Pie();
    ConstantGap();
    Hierarchy();
    Render();
}
