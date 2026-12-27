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
    void PaintFurniture(const Painter &p) override { last=p.clipBounds; Window::PaintFurniture(p); }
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
    float Width(const Fonts &, TextFormat *) const override { return 16; }
    void Paint(const Painter &,const RectF &,const ColorF &,TextFormat *) const override {}
};
struct RecordedIcon final : IconShape {
    mutable int paints = 0;
    mutable float phase = 0;
    void PaintProgress(const Painter &p,const RectF &box,const ColorF &ink,
                       TextFormat *format,float t) const override {
        phase=t;
        Paint(p,box,ink,format);
    }
    mutable RectF last{};
    mutable D2D1_MATRIX_3X2_F matrix{};
    bool moving = false;
    float Width(const Fonts &, TextFormat *) const override { return 14; }
    bool AnimationWanted() const override { return moving; }
    bool AnimationBounds(const RectF &slot,RectF &bounds) const override {
        bounds=Rect(slot.left,(slot.top+slot.bottom)/2-7,14,14);
        return true;
    }
    void Paint(const Painter &p,const RectF &slot,const ColorF &fg,TextFormat *) const override {
        ++paints;
        last=slot;
        matrix=p.Save();
        p.FillEllipse((slot.left+slot.right)/2,(slot.top+slot.bottom)/2,6,6,fg);
    }
};

static void Slots() {
    Host w;
    w.showCommand=SW_HIDE;
    w.SetLayout(new StackLayout);
    CHECK(w.Create(600,420,true,nullptr));
    auto caption=std::make_shared<RecordedIcon>(), clear=std::make_shared<RecordedIcon>();
    auto fixed=std::make_shared<RecordedIcon>(), regular=std::make_shared<RecordedIcon>();
    auto buttons=w.DefaultCaptionButtons();
    buttons.insert(buttons.begin(),CaptionButton{CaptionButtonRole::Custom,true,Icon{caption}});
    w.SetCaptionButtons(buttons);
    auto *tabs=w.Add(new TabStrip);
    tabs->AddTab(L"Pinned",Icon{fixed});
    tabs->AddTab(L"Page",Icon{regular});
    tabs->fixedIconOnly=true;
    tabs->fixedPrefix=1;
    auto *field=w.Add(new TextBox);
    field->showClearButton=true;
    field->clearButtonRequiresFocus=false;
    field->clearIcon=clear;
    field->SetText(L"Hello");
    w.ArrangeTree();
    PlaceSubtree(w.content.get());
    w.animOn=true;
    w.Paint();
    for (auto &shape : {caption,clear,fixed,regular}) {
        CHECK(shape->paints>0 && Width(shape->last)==14);
        shape->moving=true;
        CHECK(w.Animating());
        w.Paint();
        w.Paint();
        CHECK(w.Partial() && Width(w.last)<21 && Height(w.last)<21);
        shape->moving=false;
    }
    CHECK(!w.Animating());
    DestroyWindow(w.hwnd);
}

static void Selection() {
    Host w;
    w.showCommand=SW_HIDE;
    w.SetLayout(new StackLayout);
    CHECK(w.Create(640,480,true,nullptr));
    auto *nav=w.Add(new NavigationView);
    auto *pane=nav->pane;
    pane->style=PaneStyle::Fixed;
    auto shape=std::make_shared<RecordedIcon>();
    nav->AddPage({glyph::kHome,L"Home"},new View);
    nav->AddRow(NavItem::Heading(L"Other"));
    nav->AddPage(NavItem::Animated(Icon{shape},L"Library",IconMotion::Pulse()),new View);
    nav->AddFooter(NavItem::Animated(glyph::kSettings,L"Settings",IconMotion::Tilt()),new View);
    w.ArrangeTree();
    PlaceSubtree(w.content.get());
    w.animOn=true;
    auto advance=[&](int frames) {
        for (int i=0;i<frames;i++) w.Tick(.01f);
        w.Paint();
    };
    advance(150);
    CHECK(!pane->IconPlaying() && shape->paints>0);
    CHECK(nav->Select(1) && pane->IconPlaying());
    advance(19);
    CHECK(shape->matrix._11>1.2f && std::abs(shape->phase-.5f)<.01f);
    CHECK(!nav->Select(1));
    advance(20);
    CHECK(!pane->IconPlaying() && shape->matrix._11==1);
    CHECK(pane->Select(2) && pane->IconPlaying());
    advance(8);
    CHECK(pane->Select(1));
    advance(10);
    CHECK(shape->matrix._11>1);
    CHECK(nav->Select(0));
    advance(1);
    CHECK(!pane->IconPlaying() && shape->matrix._11==1);
    CHECK(pane->AccessibleSelect(2) && pane->IconPlaying());
    Animations(false);
    advance(1);
    CHECK(!pane->IconPlaying());
    CHECK(nav->Select(1) && !pane->IconPlaying());
    Animations(true);
    advance(200);
    CHECK(!pane->IconPlaying() && !pane->Animating());
    pane->items[2].selectionMotion.seconds=3;
    CHECK(nav->Select(0));
    advance(150);
    CHECK(nav->Select(1));
    advance(140);
    w.Paint();
    CHECK(pane->IconPlaying() && w.Partial() && Width(w.last)<40);
    advance(170);
    CHECK(!pane->IconPlaying() && !pane->Animating() && shape->matrix._11==1);
    shape->moving=true;
    CHECK(pane->Animating());
    w.Paint();
    w.Paint();
    CHECK(w.Partial() && Width(w.last)<22);
    shape->moving=false;
    DestroyWindow(w.hwnd);
}

template<class Rows>
static void RowIcons() {
    Host w;
    w.showCommand=SW_HIDE;
    w.SetLayout(new StackLayout);
    CHECK(w.Create(600,420,true,nullptr));
    auto *rows=w.Add(new Rows);
    auto first=std::make_shared<RecordedIcon>();
    auto last=std::make_shared<RecordedIcon>();
    rows->Add(L"First",Icon{first});
    for (int i=0;i<1000;++i) rows->Add(L"Still");
    rows->Add(L"Last",Icon{last});
    w.ArrangeTree();
    PlaceSubtree(w.content.get());
    w.animOn=true;
    for (int i=0;i<40;++i) w.Tick(.05f);
    w.Paint();
    CHECK(first->paints && !last->paints);
    last->moving=true;
    CHECK(!rows->Animating());
    first->moving=true;
    CHECK(rows->Animating());
    w.Paint();
    w.Paint();
    CHECK(w.Partial() && Width(w.last)<22);
    first->moving=false;
    rows->ScrollTo(rows->ScrollMax(),false);
    for (int i=0;i<80;++i) w.Tick(.05f);
    w.Paint();
    CHECK(last->paints && rows->Animating());
    last->moving=false;
    first->moving=true;
    CHECK(!rows->Animating());
    DestroyWindow(w.hwnd);
}

static void Options() {
    const unsigned repeats=6;
    const auto moving=vector_icon::Animated<icons::ring>(24,[repeats](double t,ColorF ink) {
        auto f=icons::dots(t,ink);
        f.repeat=repeats;
        return f;
    });
    DropDown dd({L"First",L"Second"},0,[](int){});
    dd.optionIcons={glyph::kHome,moving};
    CHECK(!dd.Animating());
    dd.selected=1;
    CHECK(dd.Animating());
    DropDownList list(&dd);
    list.rect=Rect(0,0,200,dd.RowH()+DropDown::kPad);
    CHECK(!list.Animating());
    list.rect.bottom+=dd.RowH();
    CHECK(list.Animating());
    Menu menu;
    auto &row=menu.Item(L"Moving",moving);
    row.h=32;
    row.top=Menu::kPad;
    menu.iconColumn=true;
    menu.viewH=32;
    menu.panel->rect=Rect(0,0,160,48);
    menu.content->rect=menu.panel->rect;
    CHECK(menu.panel->Animating());
    row.top+=32;
    CHECK(!menu.panel->Animating());
}

int main() {
    Animations(true);
    Slots();
    RowIcons<ListView>();
    RowIcons<TreeView>();
    Options();
    Selection();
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
    b->icon=icon;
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
    b->icon=glyph::kSettings;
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
