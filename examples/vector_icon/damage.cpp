#include <micula/micula.h>
#include "icons.h"
#include <cstdio>
#include <cstdlib>
using namespace micula;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); std::exit(1); } } while(0)

struct Host : Window {
    const wchar_t *ClassName() const override { return L"Micula.VectorDamage"; }
    const wchar_t *Title() const override { return L"Icon redraw test"; }
    RectF last{};
    void PaintFurniture(const Painter &p) override { last=p.clipBounds; }
    void OnRenderFailure(const char *, HRESULT) override { CHECK(false); }
    bool Partial() const { return last.left!=D2D1::InfiniteRect().left; }
};
struct Probe : Button {
    Probe() : Button(L"Center",ButtonStyle::Standard,[]{}) {}
    mutable int measures=0;
    micula::Want Measure(const Room &room) const override {
        ++measures;
        return Button::Measure(room);
    }
};
struct Legacy : IconShape {
    bool AnimationWanted() const override { return true; }
    float Width(const Fonts &, IDWriteTextFormat *) const override { return 16; }
    void Paint(const Painter &,const RectF &,const ColorF &,IDWriteTextFormat *) const override {}
};
int main() {
    Host w;
    w.showCommand=SW_HIDE;
    w.SetLayout(new StackLayout);
    CHECK(w.Create(600,420,true,nullptr));
    Animations(true);
    auto *view=w.Add(new ScrollView);
    auto *b=view->Add(new Probe);
    auto *card=view->Add(new Card(glyph::kSettings,L"Status"));
    for (int i=0;i<60;++i) view->Add(new Label(L"Row"));
    auto icon=vector_icon::Animated<icons::ring>(24,icons::sweep);
    b->glyph=icon;
    auto arrange=[&] {
        w.ArrangeTree();
        PlaceSubtree(w.content.get());
        w.animOn=true;
        w.Invalidate();
    };
    auto check=[&](Widget *host,RectF slot) {
        const auto origin=w.OriginOf(host);
        float x=origin.x+(slot.left+slot.right)/2, y=origin.y+(slot.top+slot.bottom)/2;
        CHECK(w.Animating());
        w.Paint();
        CHECK(!w.Partial());
        int count=b->measures;
        for(int i=0;i<6;++i) {
            w.Paint();
            CHECK(w.Partial() && !w.layoutDirty && b->measures==count);
            CHECK(Width(w.last)<=22 && Height(w.last)<=22);
            CHECK(w.last.left<=x-8 && w.last.right>=x+8);
            CHECK(w.last.top<=y-8 && w.last.bottom>=y+8);
        }
        std::printf("clip %.1f x %.1f DIP\n",Width(w.last),Height(w.last));
    };
    arrange();
    check(b,b->IconBox(w.fonts));
    b->hover=true;
    w.Paint();
    CHECK(!w.Partial());
    b->hover=false;
    b->leftAlign=true;
    arrange();
    check(b,b->IconBox(w.fonts));
    b->SetLabel(L"");
    arrange();
    check(b,b->IconBox(w.fonts));
    card->icon=icon;
    w.Paint();
    CHECK(!w.Partial());
    w.Paint();
    CHECK(w.Partial() && Height(w.last)>25);
    b->glyph=glyph::kSettings;
    w.Invalidate();
    check(card,card->IconBox());
    Animations(false);
    CHECK(!w.Animating());
    w.Paint();
    CHECK(!w.Partial());
    Animations(true);
    CHECK(w.Animating());
    card->visible=false;
    CHECK(!w.Animating());
    card->visible=true;
    // Leave the bottom of the card in view, with its entire icon above the clip.
    auto bounds=w.DrawnBox(card);
    float top=w.DrawnBox(view).top;
    view->ScrollTo((bounds.top+bounds.bottom)*.5f+10-top,false);
    CHECK(card->Seen() && !card->Animating());
    view->ScrollTo(view->ScrollMax(),false);
    CHECK(!card->Seen() && !card->Animating());
    view->ScrollTo(0,false);
    CHECK(card->Animating());
    card->icon=Icon{std::make_shared<Legacy>()};
    w.Paint();
    w.Paint();
    CHECK(!w.Partial());
    DestroyWindow(w.hwnd);
}
