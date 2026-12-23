#include <micula/micula.h>
#include "icons.h"
using namespace micula;

struct Preview : Widget {
    Icon arc=vector_icon::Animated<icons::ring>(24,icons::sweep,100);
    Icon dots=vector_icon::Animated<icons::ring>(24,icons::dots,100);
    micula::Want Measure(const Room &) const override { return {240,124}; }
    bool Animating() const override {
        const float mid=(rect.left+rect.right)*.5f;
        return Widget::Animating() ||
               arc.AnimatingIn(*this,[&]{ return RectF{rect.left,rect.top,mid,rect.bottom}; }) ||
               dots.AnimatingIn(*this,[&]{ return RectF{mid,rect.top,rect.right,rect.bottom}; });
    }
    void Paint(const Painter &p) override {
        float mid=(rect.left+rect.right)*.5f;
        arc.Paint(p,{rect.left,rect.top,mid,rect.bottom},Rgb(0),nullptr);
        dots.Paint(p,{mid,rect.top,rect.right,rect.bottom},Rgb(0),nullptr);
    }
};

struct Demo : Window {
    const wchar_t *ClassName() const override { return L"Micula.VectorIcons"; }
    const wchar_t *Title() const override { return L"Micula vector icon prototype"; }
    void Build() {
        auto *root=EnsureContent();
        root->SetLayout(new StackLayout);
        root->Add(new PageTitle(L"Vector icons"));
        root->Add(new Preview);
        auto add=[&](const wchar_t *label, Icon icon) {
            auto *b=root->Add(new Button(label,ButtonStyle::Standard,[]{}));
            b->glyph=icon;
        };
        vector_icon::Frame line;
        line.width=1;
        line.round=false;
        add(L"Pixel steps",vector_icon::Static<icons::steps>(16,line));
        add(L"Continuous sweep",vector_icon::Animated<icons::ring>(24,icons::sweep));
        add(L"Moving dashes",vector_icon::Animated<icons::ring>(24,icons::dots));
    }
};
int main() {
    Demo demo;
    demo.Build();
    return demo.Create(430,440,true,nullptr) ? demo.Run() : 1;
}
