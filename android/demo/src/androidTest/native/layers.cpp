#include <micula/micula.h>
#include <micula/backend/android/application.h>
#include <jni.h>
#include <type_traits>

namespace {
template<class T,class=void> struct HasPopup : std::false_type {};
template<class T> struct HasPopup<T,std::void_t<decltype(T::Popup)>> : std::true_type {};
static_assert(!HasPopup<micula::ColorPickerHost>::value);
static_assert(std::is_constructible_v<micula::ColorPickerButton,micula::ColorF,bool,
              micula::ColorPickerVariant,micula::ColorPickerLayout,micula::ColorPickerHost>);

std::string result="WAIT: application not mounted";
micula::Surface *probeHost=nullptr;
bool painted=false;
struct ParagraphProbe : micula::Widget {
    micula::Want Measure(const micula::Room &) const override {
        return {micula::Axis::Fill(), micula::Axis::Fixed(48)};
    }
    void Paint(const micula::Painter &p) override {
        using namespace micula;
        const auto state=p.Save();
        p.Origin(12,16);
        auto offset=p.Translation();
        TextLayout layout(*p.font,p.font->body,L"Selection \U0001f600",240);
        p.PushOpacity(Rect(0,0,240,40),.75f);
        layout.PaintSelection(p,Point(0,0),0,9,Rgb(0x00ff00));
        layout.Paint(p,Point(0,0),Rgb(0));
        p.PopOpacity();
        p.Restore(state);
        painted=std::abs(offset.x-12)<.01f && std::abs(offset.y-16)<.01f;
    }
};
struct FocusProbe : micula::Widget {
    int blurs=0;
    bool Focusable()const override{return true;}
    void Paint(const micula::Painter &)override{}
    void OnBlur()override{++blurs;}
};
bool CheckPickerLayout(){
    using namespace micula;
    Surface host;
    auto *button=host.content->Add(new ColorPickerButton(Rgb(0),true,
        ColorPickerVariant::WithInputs,ColorPickerLayout::WheelTriangle));
    button->rect=Rect(32,32,64,32);
    host.clientW=400;host.clientH=800;
    host.ArrangeTree();
    button->SetOpen(true);
    host.ArrangeTree();
    auto *fly=static_cast<Flyout *>(host.TopLayer());
    if(!fly||!fly->panel)return false;
    const auto narrow=fly->panel->rect;
    host.clientW=1280;host.clientH=720;
    host.ArrangeTree();
    const auto wide=fly->panel->rect;
    host.clientW=400;host.clientH=300;
    host.ArrangeTree();
    return Width(narrow)<Width(wide)&&Height(narrow)>Height(wide)
        &&Height(fly->panel->rect)==Height(wide);
}
bool CheckBlankFocus(){
    using namespace micula;
    Surface host;host.clientW=400;host.clientH=300;
    auto *layer=host.content->Add(new Layer());
    auto *field=layer->Add(new FocusProbe());field->rect=Rect(50,50,150,82);
    host.ArrangeTree();host.SetFocusTo(field);layer->blurOnBlankPress=true;
    host.Touch(0,10,10);host.Touch(2,10,10);
    if(host.focused||field->blurs!=1)return false;
    layer->blurOnBlankPress=false;host.SetFocusTo(field);
    host.Touch(0,10,10);host.Touch(2,10,10);
    return host.focused==field&&field->blurs==1;
}
struct LayerProbe : micula::android::Application {
    micula::Surface *host=nullptr;
    micula::DropDown *choice=nullptr;
    micula::Flyout *popup=nullptr;
    int phase=0,frames=0;
    void Build(micula::Surface &surface,const micula::android::Environment &)override{
        using namespace micula;
        result="WAIT: initial layout";probeHost=host=&surface;Animations(true);
        TextLayout wide(surface.fonts,surface.fonts.body,L"A\U0001f600B",400);
        TextLayout lines(surface.fonts,surface.fonts.body,L"A\nB",400);
        if(!wide || lines.Extent().height<=wide.Extent().height || wide.Hit(Point(500,2)).caret!=4 ||
           wide.Hit(Point(500,2)).inside || !wide.Hit(Point(1,5)).inside){
            result="FAIL: Android paragraph geometry";phase=9;return;
        }
        Run styled=Run::Code(1,2);
        styled.font=Font::Make(L"sans-serif",28);
        styled.bold=styled.underline=styled.hasColor=true;
        styled.color=Rgb(0xff0000);
        TextLayoutOptions options;
        options.wrap=false;
        TextLayout rich(surface.fonts,surface.fonts.body,L"A\U0001f600B\nCD",12,options,{styled});
        auto metrics=rich.Lines();
        if(metrics.size()!=2 || metrics[0].length!=5 || metrics[0].newlineLength!=1 ||
           metrics[1].start!=5 || metrics[0].height<=metrics[1].height ||
           rich.Caret(3).x<=rich.Caret(1).x || rich.RangeBoxes(0,7).size()!=2) {
            result="FAIL: styled UTF-16 lines, nowrap, caret or selection bounds";phase=9;return;
        }
        auto *root=host->EnsureContent();root->SetLayout(new StackLayout());
        painted=false;
        root->Add(new ParagraphProbe());
        choice=root->Add(new DropDown({L"Home",L"Settings",L"Folder"},0,[](int){}));
        choice->optionIcons={Icon(glyph::kHome),Icon(glyph::kSettings),Icon(glyph::kFolder)};
    }
    void Tick(float)override{
        using namespace micula;
        auto fail=[](const char *why){result=std::string("FAIL: ")+why;};
        if(phase==0){
            choice->SetOpen(true);popup=choice->flyout;
            if(!popup||!host->content->Animating()){fail("empty reveal did not request frames");phase=9;return;}
            popup->OnPress(-100,-100);
            if(popup->Leaving()){fail("backdrop dismissed during arrival");phase=9;return;}
            phase=1;result="WAIT: arrival";
        }else if(phase==1){
            ++frames;
            if(!popup->BackdropReady())return;
            if(frames<2||Height(popup->Body())<=0){fail("reveal never advanced");phase=9;return;}
            popup->OnPress(-100,-100);
            if(!popup->Leaving()){fail("arrived backdrop did not close");phase=9;return;}
            phase=2;result="WAIT: removal";
        }
    }
    void Close()override{probeHost=nullptr;}
};
const bool registered=micula::android::RegisterApplication("micula.layer-probe",[]{return std::make_unique<LayerProbe>();});
}
extern "C" JNIEXPORT jstring JNICALL Java_dev_micula_LayerProbeChecks_status(JNIEnv *env,jclass){
    // Cleanup runs after Application::Tick. Observe it without forcing extra UI
    // frames: an idle tree should be allowed to stop on the final fade frame.
    if(result=="WAIT: removal"&&probeHost&&!probeHost->TopLayer())
        result=!painted?"FAIL: paragraph drawing or translation":
            !CheckPickerLayout()?"FAIL: adaptive picker layout":CheckBlankFocus()
            ?"PASS: paragraph geometry and paint, translation, opacity, reveal frames, backdrop gate, removal and focus"
            :"FAIL: opt-in blank focus";
    return env->NewStringUTF(result.c_str());
}
