#include "icons.h"
#include <micula/button.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
using namespace micula;
namespace vi=micula::vector_icon;
using Microsoft::WRL::ComPtr;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); std::exit(1); } } while(0)

constexpr auto panel=vi::CompilePath("M1 12 H23 V22 H1 Z");
constexpr auto slip=vi::CompilePath("M8 8 H16 V16 H8 Z");
constexpr auto line=vi::CompilePath("M2 12 H22");
constexpr auto curves=vi::CompilePath("M1,1 L3 4 Q.5 -1 2 2 C1 2 3 4 5 6 Z M0 0 H1 V2");
static_assert(curves.count==8 && curves.commands[2].v[0]==.5f);
static_assert(icons::steps.count==6 && icons::ring.count==4);
int main() {
    for(auto bad : {"L1 1","M0 0 A3 3 0 0 2 4 5","M1 2 Q1 2","M. .","M0 0 X"}) {
        char input[32]{};
        std::memcpy(input,bad,std::strlen(bad));
        std::memset(input+std::strlen(bad),' ',31-std::strlen(bad));
        try { (void)vi::CompilePath(input); CHECK(false); } catch (const char *) {}
    }
    Button b(L"test",ButtonStyle::Standard,[]{});
    b.icon=vi::Animated<icons::ring>(24,icons::sweep);
    Animations(true);
    CHECK(b.Animating());
    Animations(false);
    CHECK(!b.Animating());
    Animations(true);
    CHECK(!vi::Static<icons::steps>(16).AnimationWanted());

    CHECK(Device().d2dDevice);
    ComPtr<ID2D1DeviceContext> dc;
    CHECK(SUCCEEDED(Device().d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,&dc)));
    ComPtr<ID2D1SolidColorBrush> brush;
    CHECK(SUCCEEDED(dc->CreateSolidColorBrush(Rgb(0),&brush)));
    Painter p{dc.Get(),brush.Get()};
    const auto size=D2D1::SizeU(120,120);
    auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
    ComPtr<ID2D1Bitmap1> target,read;
    CHECK(SUCCEEDED(dc->CreateBitmap(size,nullptr,0,&props,&target)));
    props.bitmapOptions=D2D1_BITMAP_OPTIONS_CPU_READ|D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    CHECK(SUCCEEDED(dc->CreateBitmap(size,nullptr,0,&props,&read)));
    vi::Shape arc(vi::Source<icons::ring>{},24,120,{},icons::sweep);
    vi::Shape dots(vi::Source<icons::ring>{},24,120,{},icons::dots);
    vi::Frame fill;
    fill.fill=true;
    vi::Shape disk(vi::Source<icons::ring>{},24,120,fill,nullptr);
    vi::Shape steps(vi::Source<icons::steps>{},16,120,{},nullptr);
    std::vector<unsigned> pixels(120*120);
    auto draw=[&](auto paint) {
        dc->SetTarget(target.Get());
        dc->SetDpi(96,96);
        dc->BeginDraw();
        dc->Clear(D2D1::ColorF(0,0,0,0));
        paint();
        CHECK(p.Save().IsIdentity());
        CHECK(SUCCEEDED(dc->EndDraw()));
        dc->SetTarget(nullptr);
        CHECK(SUCCEEDED(read->CopyFromBitmap(nullptr,target.Get(),nullptr)));
        D2D1_MAPPED_RECT m{};
        CHECK(SUCCEEDED(read->Map(D2D1_MAP_OPTIONS_READ,&m)));
        double area=0;
        for(int y=0;y<120;++y) {
            std::memcpy(&pixels[y*120],m.bits+y*m.pitch,480);
            for(int x=0;x<120;++x) area+=(pixels[y*120+x]>>24)/255.;
        }
        read->Unmap();
        return area;
    };
    auto at=[&](int x,int y){ return pixels[y*120+x]; };
    auto render=[&](const vi::Shape &shape,double time) {
        return draw([&]{ shape.PaintAt(p,{0,0,120,120},Rgb(0xffffff),time); });
    };

    auto artwork=vi::Layers(24,{
        vi::Layer<slip>(fill,[](vi::LayerFrame &f,float t) {
            f.offset.y=-6*t;
            f.ink=Rgb(0xff0000);
        }),
        vi::Layer<panel>(fill,[](vi::LayerFrame &f,float t) {
            f.pivot=Point(12,22);
            f.scaleY=1-t*.5f;
            f.opacity=.5f;
        })
    },120);
    const auto copy=artwork;
    CHECK(!artwork.AnimationWanted());
    auto paintAt=[&](const Icon &icon,float phase) {
        draw([&]{icon.PaintProgress(p,{0,0,120,120},Rgb(0xffffff),nullptr,phase);});
    };
    paintAt(artwork,0);
    CHECK(!at(60,20) && at(60,50)==0xffff0000 && (at(60,95)>>24)==128);
    const auto rest=pixels;
    paintAt(copy,1);
    CHECK(at(60,20)==0xffff0000 && !at(60,70) && (at(60,95)>>24)==128);
    draw([&]{artwork.Paint(p,{0,0,120,120},Rgb(0xffffff),nullptr);});
    CHECK(rest==pixels);
    auto trace=vi::Layers(24,{vi::Layer<line>({},[](vi::LayerFrame &f,float t) {
        f.style.duty=t;
    })},120);
    paintAt(trace,.5f);
    CHECK(at(30,60) && !at(90,60));
    paintAt(trace,2);
    CHECK(at(90,60));

    // Activity retracts and redraws one open contour. A new dash must not
    // leave a round cap at (15,4) while the leading stroke is still far away.
    for (float side : {16.f, 24.f, 120.f}) {
        auto activity=vi::Layers(16,{vi::Layer<icons::steps>({},[](vi::LayerFrame &f,float t) {
            f.style.duty=std::abs(2*t-1);
        })},side);
        auto endpoint=[&](float t) {
            draw([&]{activity.PaintProgress(p,{0,0,side,side},Rgb(0xffffff),nullptr,t);});
            const int x=int(side*15/16), y=int(side/4);
            return (at(x,y)|at(x-1,y)|at(x,y-1)|at(x-1,y-1))>>24;
        };
        CHECK(endpoint(0)>0 && endpoint(1)>0);
        for (int i=10;i<=90;++i) {
            const auto alpha=endpoint(i/100.f);
            if (alpha) std::fprintf(stderr,"side %.0f phase %d endpoint alpha %u\n",side,i,alpha);
            CHECK(alpha==0);
        }
    }

    // A caller can build and reuse paths directly, without a path literal or icon.
    Painter::Path path;
    CHECK(!path.Ready(p) && path.Begin(p));
    path.MoveTo(Point(0,0));
    path.LineTo(Point(40,0));
    path.QuadraticTo(Point(50,20),Point(40,40));
    path.CubicTo(Point(30,45),Point(10,45),Point(0,40));
    path.Close();
    path.MoveTo(Point(10,20));
    path.ArcTo(Point(30,20),10,10,0,false,true);
    path.ArcTo(Point(10,20),10,10,0,false,true);
    path.Close();
    CHECK(path.Finish() && path.Ready(p));
    PathStyle style;
    style.fill=style.gradient=true;
    style.from=Rgb(0xff0000);
    style.to=Rgb(0x0000ff);
    auto paint=[&] {
        const auto state=p.Save();
        p.Translate(10,12);
        p.Scale(2,2,0,0);
        p.DrawPath(path,Rgb(0),style,Point(0,0),Point(40,0));
        p.Restore(state);
    };
    CHECK(draw(paint)>5000 && !at(50,52) && !at(8,12));
    CHECK((at(15,20)&255)<(at(85,20)&255));
    const auto reference=pixels;
    draw(paint);
    // Direct2D can round an antialiased gradient edge one channel level differently.
    int maxDiff = 0;
    for (size_t i=0;i<pixels.size();++i) {
        for (int shift : {0,8,16,24}) {
            int diff = std::abs(int((pixels[i]>>shift)&255)-int((reference[i]>>shift)&255));
            maxDiff = (std::max)(maxDiff,diff);
        }
    }
    CHECK(maxDiff <= 1);
    CHECK(path.Begin(p) && !path.Ready(p));
    path.MoveTo(Point(0,0));
    path.LineTo(Point(10,0));
    path.LineTo(Point(10,10));
    path.Close();
    CHECK(draw(paint)<210 && !at(85,20));

    CHECK(render(disk,0)>7700 && at(60,60)==0xffffffffu);
    CHECK(render(steps,0)>900 && at(18,97));
    double minArea=render(arc,0);
    CHECK(at(95,25) && !at(25,25) && !at(60,110));
    CHECK(at(56,10) && !at(51,10)); // round cap before start
    auto first=pixels;
    double maxArea=render(arc,.8);
    CHECK(maxArea>3*minArea && at(10,60) && at(60,10) && at(95,25));
    CHECK(((at(10,60)>>16)&255)<((at(95,25)>>16)&255));
    render(arc,1.6);
    CHECK(first==pixels);
    CHECK(render(dots,.4)>0);
    int edges=0;
    bool last=false;
    for (int i=0;i<=360;++i) {
        double a=i*3.14159265359/180;
        bool on=(at(int(60+50*std::cos(a)),int(60+50*std::sin(a)))>>24)>127;
        if (i && last!=on) ++edges;
        last=on;
    }
    CHECK(edges==20);
    for(int fps : {60,144,240}) {
        render(arc,0);
        auto before=pixels;
        for(int i=1;i<=fps;++i) {
            double t=double(i)/fps;
            double area=render(arc,t);
            double expected=icons::sweep(t,{}).duty*314.159*12+113.1;
            CHECK(std::abs(area-expected)<80);
            CHECK(pixels!=before);
            before=pixels;
        }
        std::printf("%d distinct consecutive changes at 1/%d s\n",fps,fps);
    }
    std::printf("sweep coverage %.1f -> %.1f pixels, OK\n",minArea,maxArea);
}
