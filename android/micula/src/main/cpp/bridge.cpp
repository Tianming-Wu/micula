#include <micula/micula.h>
#include <micula/lang/zh_CN.h>
#include <micula/backend/android/application.h>
#include <unordered_map>
#include <map>
#include <limits>

using namespace micula;
namespace {
struct Field : Widget {
    int id;
    explicit Field(int id):id(id) {}
    micula::Want Measure(const Room &r) const override { return {Axis::Fill(),Axis::Fixed(r.spec->controlH)}; }
    void Paint(const Painter &p) override { android::PaintTextFieldFrame(p,*this);p.NativeView(id); }
    AccessibleRole DescribeRole() const override { return AccessibleRole::Edit; }
};
template<class T> struct SizedRows : T {
    float viewport;
    explicit SizedRows(float height):viewport(height){}
    micula::Want Measure(const Room &) const override {return {Axis::Fill(),Axis::Fixed(viewport)};}
};
ColorF Argb(const std::wstring &hex) {
    const auto bits=std::wcstoul(hex.c_str(),nullptr,16);
    return Rgb(bits&0xffffff,((bits>>24)&255)/255.f);
}
struct Host : Surface {
    std::unique_ptr<android::Application> application;
    std::function<void()> wake;
    std::unordered_map<int,int> dynamicIds; // Widget UID -> Android node ID
    bool painting=false;
    ~Host()override {dispatch.Close();CancelCapture();SetFocusTo(nullptr);if(application)application->Close();}
    void OnTick(float dt)override {if(application)application->Tick(dt);}
    bool AnimationWanted()const override{return application&&application->WantsFrame();}
    void IndexDynamicNodes(){
        if(painting)return;
        // C++ owns the entire tree in an application, but just the temporary
        // picker layers in a Kotlin page. Keep the IDs of the DSL nodes intact.
        for(const auto &[uid,id]:dynamicIds)nodes.erase(id);
        std::unordered_map<int,int> current;
        auto visit=[&](auto &self, Widget *w)->void {
            auto it=dynamicIds.find(w->uid);
            int id=it==dynamicIds.end()?next++:it->second;
            current[w->uid]=id;nodes[id]=w;
            if(auto *field=dynamic_cast<TextBox *>(w))field->nativeId=id;
            for(auto &child:w->children)self(self,child.get());
        };
        if(application){
            nodes[1]=content.get();
            visit(visit,content.get());
        }else{
            for(auto &child:content->children)
                if(auto *fly=dynamic_cast<Flyout *>(child.get());fly&&dynamic_cast<ColorPicker *>(fly->panel))
                    visit(visit,fly);
        }
        dynamicIds=std::move(current);
    }
    float fontScale=1;
    int next=2;
    std::unordered_map<int,Widget *> nodes;
    std::vector<double> events;
    struct NavAction { NavigationView *nav;int index;std::wstring label; };
    std::map<int,NavAction> navActions;
    struct RowAction { int owner,uid,key; };
    std::unordered_map<int,RowAction> rowActions;
    bool navigationRoot=false;
    void Reset() {
        dispatch.Reset();dispatch.SetWake(wake);
        CancelCapture(); SetFocusTo(nullptr); hovered=panning=nullptr; isPanning=false;
        if(application)application->Close();application.reset();dynamicIds.clear();
        // A DropDown destructor may detach its flyout. The host is tearing down
        // the entire old tree, so its children must not erase their siblings.
        tearingDown=true; content.reset(); tearingDown=false;
        timers.clear(); retired.clear(); nodes.clear(); events.clear();navActions.clear();rowActions.clear();navigationRoot=false;
        auto *scroll=EnsureContent()->Add(new ScrollView());
        content->SetLayout(new StackLayout());
        auto *rootLayout=static_cast<StackLayout *>(content->layout.get());
        rootLayout->padX=rootLayout->padY=0;
        scroll->content->SetLayout(new StackLayout());
        nodes[1]=scroll;
        layoutDirty=true;
    }
    void Event(int id,int kind,double value) { events.insert(events.end(),{double(id),double(kind),value}); }
    Widget *Node(int id) { auto it=nodes.find(id); return it==nodes.end()?nullptr:it->second; }
    void Attach(Widget *parent, Widget *w) {
        if (auto *p=dynamic_cast<ScrollView *>(parent)) p->Add(w);
        else if (auto *p=dynamic_cast<CardGroup *>(parent)) p->Add(static_cast<Card *>(w));
        else if (auto *p=dynamic_cast<CardExpander *>(parent)) p->Add(static_cast<Card *>(w));
        else if (auto *p=dynamic_cast<Card *>(parent)) p->Set(w);
        else parent->Add(w);
    }
};
// Opaque monotonically increasing tokens, never exposed native pointers. Stale
// Kotlin nodes and closed views are rejected before native memory is touched.
std::unordered_map<jlong,std::unique_ptr<Host>> hosts;
jlong nextHost=1;
Host *Get(JNIEnv *e,jlong token) {
    auto it=hosts.find(token);
    if (it!=hosts.end()) return it->second.get();
    e->ThrowNew(e->FindClass("java/lang/IllegalStateException"),"MiculaView is closed");
    return nullptr;
}
Widget *Node(JNIEnv *e,Host *h,jint id) {
    auto *w=h->Node(id);
    if (!w) e->ThrowNew(e->FindClass("java/lang/IllegalStateException"),"Micula node belongs to an earlier content tree");
    return w;
}
bool SeenInTree(const Widget *w) {
    for (auto *p=w;p;p=p->parent) if (!p->visible || p->opacity<=0) return false;
    return true;
}
}

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm,void *) { android::vm=vm; return JNI_VERSION_1_6; }
extern "C" JNIEXPORT void JNICALL Java_dev_micula_Native_init(JNIEnv *e,jclass,jclass cls) {
    if (!android::canvasClass) android::methods.Init(e,cls);
    platform::TextBackend().measure=android::Measure;
}
extern "C" JNIEXPORT void JNICALL Java_dev_micula_Native_locale(JNIEnv *e,jclass,jlong token,jstring tag,jboolean simplified) {
    auto *h=Get(e,token);if(!h)return;
    const auto name=android::String(e,tag);
    Language lang;
    lang.locale.assign(name.begin(),name.end());
    if(simplified)lang.framework=lang::zh_CN;
    h->systemLanguage=std::make_shared<Language>(std::move(lang));
    h->LanguageChanged();
}
extern "C" JNIEXPORT jlong JNICALL Java_dev_micula_Native_create(JNIEnv *,jclass,jboolean dark,jboolean animations) {
    platform::SystemSettings().dark=dark;
    platform::SystemSettings().animations=animations;
    RefreshAnimations();
    auto h=std::make_unique<Host>(); h->Reset();
    const auto token=nextHost++; hosts.emplace(token,std::move(h)); return token;
}
extern "C" JNIEXPORT void JNICALL Java_dev_micula_Native_destroy(JNIEnv *,jclass,jlong id) { hosts.erase(id); }
extern "C" JNIEXPORT void JNICALL Java_dev_micula_Native_clear(JNIEnv *e,jclass,jlong id) { if(auto *h=Get(e,id)) h->Reset(); }
extern "C" JNIEXPORT void JNICALL Java_dev_micula_Native_bind(JNIEnv *e,jclass,jlong id,jobject view) {
    if(auto *h=Get(e,id)){
        auto wake=std::make_shared<android::WakeView>(e,view);
        auto cls=e->GetObjectClass(view);
        auto copy=e->GetMethodID(cls,"copyMiculaText","(Ljava/lang/String;)V");
        e->DeleteLocalRef(cls);
        h->copyText=[wake,copy](const std::wstring &text){
            auto *env=android::Env();
            if(auto owner=env->NewLocalRef(wake->view)){
                auto value=android::String(env,text);
                env->CallVoidMethod(owner,copy,value);
                env->DeleteLocalRef(value);env->DeleteLocalRef(owner);
            }
        };
        h->wake=[wake]{(*wake)();};h->dispatch.SetWake(h->wake);
    }
}
extern "C" JNIEXPORT void JNICALL Java_dev_micula_Native_mount(JNIEnv *e,jclass,jlong token,jstring name,jobjectArray paths) {
    auto *h=Get(e,token);if(!h)return;
    auto narrow=[](const std::wstring &s){
        std::string out;for(unsigned c:s){
            if(c<128)out+=char(c);
            else if(c<2048){out+=char(192|(c>>6));out+=char(128|(c&63));}
            else if(c<65536){out+=char(224|(c>>12));out+=char(128|((c>>6)&63));out+=char(128|(c&63));}
            else{out+=char(240|(c>>18));out+=char(128|((c>>12)&63));out+=char(128|((c>>6)&63));out+=char(128|(c&63));}
        }return out;
    };
    auto key=narrow(android::String(e,name));auto it=android::Applications().find(key);
    if(it==android::Applications().end()){
        e->ThrowNew(e->FindClass("java/lang/IllegalArgumentException"),"C++ application is not linked into this native library");return;
    }
    android::Environment env;
    std::string *values[]={&env.filesDir,&env.cacheDir,&env.resourceDir,&env.locale};
    if(!paths||e->GetArrayLength(paths)!=4){e->ThrowNew(e->FindClass("java/lang/IllegalArgumentException"),"Expected four environment strings");return;}
    for(int i=0;i<4;i++){auto p=static_cast<jstring>(e->GetObjectArrayElement(paths,i));*values[i]=narrow(android::String(e,p));e->DeleteLocalRef(p);}
    h->Reset();h->content->children.clear();h->nodes.clear();h->nodes[1]=h->content.get();
    h->application=it->second();
    try{h->application->Build(*h,env);if(h->resumed)h->application->Resume();h->IndexDynamicNodes();}
    catch(const std::exception &ex){h->Reset();e->ThrowNew(e->FindClass("java/lang/IllegalStateException"),ex.what());}
    h->layoutDirty=true;h->Invalidate();
}
extern "C" JNIEXPORT void JNICALL Java_dev_micula_Native_resume(JNIEnv *e,jclass,jlong token,jboolean resumed) {
    auto *h=Get(e,token);if(!h||h->resumed==bool(resumed))return;
    h->resumed=resumed;
    if(h->application){if(resumed)h->application->Resume();else h->application->Pause();}
    if(!resumed){h->CancelCapture();h->Hover(false,0,0);}h->Invalidate();
}
extern "C" JNIEXPORT jint JNICALL Java_dev_micula_Native_add(JNIEnv *e,jclass,jlong token,jint parentId,jint type,
    jstring text,jstring detail,jobjectArray options,jfloat value,jfloat min,jfloat max,jfloat step) {
    auto *h=Get(e,token); if(!h) return 0;
    if(h->application){e->ThrowNew(e->FindClass("java/lang/IllegalStateException"),"C++ application owns this tree");return 0;}
    auto *parent=Node(e,h,parentId); if(!parent) return 0;
    if ((type==18 && (parentId!=1 || !static_cast<ScrollView *>(parent)->content->children.empty())) ||
        (parentId==1 && h->navigationRoot)) {
        e->ThrowNew(e->FindClass("java/lang/IllegalArgumentException"),"NavigationView must be the only top-level node");return 0;
    }
    if ((type==19)!=bool(dynamic_cast<NavigationView *>(parent))) {
        e->ThrowNew(e->FindClass("java/lang/IllegalArgumentException"),"A NavigationView accepts pages only");return 0;
    }
    if ((dynamic_cast<CardGroup *>(parent)||dynamic_cast<CardExpander *>(parent)) && type!=11) {
        e->ThrowNew(e->FindClass("java/lang/IllegalArgumentException"),"A card group accepts cards only"); return 0;
    }
    if (auto *card=dynamic_cast<Card *>(parent); card && card->content) {
        e->ThrowNew(e->FindClass("java/lang/IllegalArgumentException"),"A card accepts one content widget; use a row or column for several controls"); return 0;
    }
    const int id=h->next++;
    auto s=android::String(e,text), under=android::String(e,detail);
    if (type==19) {
        auto *nav=static_cast<NavigationView *>(parent);
        // Footer indices remain stable when normal pages are built before footers.
        if(min==0 && !nav->pane->footer.empty()) {
            e->ThrowNew(e->FindClass("java/lang/IllegalArgumentException"),"Add normal pages before footer pages");return 0;
        }
        auto *page=new ScrollView();
        auto *layout=static_cast<StackLayout *>(page->content->layout.get());
        layout->maxWidth=1000;
        Icon icon;
        if(under==L"Home")icon=glyph::kHome;
        else if(under==L"Settings")icon=glyph::kSettings;
        else if(under==L"Calendar")icon=glyph::kCalendar;
        else if(under==L"Folder")icon=glyph::kFolder;
        else if(under==L"Info")icon=glyph::kInfo;
        if(min!=0)nav->AddFooter({icon,s},page);else nav->AddPage({icon,s},page);
        h->navActions.emplace(h->next++,Host::NavAction{nav,nav->pane->Selectable()-1,s});
        h->nodes[id]=page;h->layoutDirty=true;h->Invalidate();return id;
    }
    std::vector<std::wstring> opts;
    if(options) for(jsize i=0;i<e->GetArrayLength(options);++i) {
        auto str=static_cast<jstring>(e->GetObjectArrayElement(options,i));
        opts.push_back(android::String(e,str)); e->DeleteLocalRef(str);
    }
    Widget *w=nullptr;
    switch(type) {
    case 1: { auto *v=new View(); v->SetLayout(new StackLayout()); auto *l=static_cast<StackLayout *>(v->layout.get());l->padX=0;w=v;break; }
    case 2: { auto *v=new View();v->SetLayout(new RowLayout());w=v;break; }
    case 3: { auto *v=new Label(s);v->wrap=true;w=v;break; }
    case 4: w=new Heading(s);break;
    case 5: w=new Button(s,static_cast<ButtonStyle>(int(value)),[h,id]{h->Event(id,0,0);});break;
    case 6: w=new ToggleSwitch(s,value!=0,[h,id](bool v){h->Event(id,1,v);});break;
    case 7: w=new CheckBox(s,value!=0,[h,id](bool v){h->Event(id,1,v);});break;
    case 8: {auto *v=new Slider(value,min,max,step,[h,id](float v){h->Event(id,2,v);});v->onCommit=[h,id](float v){h->Event(id,4,v);};w=v;break;}
    case 9: {auto *v=new ProgressBar();v->value=value;v->indeterminate=min!=0;w=v;break;}
    case 10:{auto *v=new ProgressRing();v->value=value;v->indeterminate=min!=0;w=v;break;}
    case 11:w=new Card(s,under);break;
    case 12:w=new CardGroup();break;
    case 13:{auto *v=new CardExpander(s,under,value!=0);v->onExpanded=[h,id](bool v){h->Event(id,1,v);};w=v;break;}
    case 14:w=new DropDown(opts,int(value),[h,id](int v){h->Event(id,3,v);});break;
    case 15:w=new Segmented(opts,int(value),[h,id](int v){h->Event(id,3,v);});break;
    case 16:w=new Field(id);break;
    case 17:w=new PageTitle(s);break;
    case 18:{
        auto *nav=new NavigationView();
        nav->onSelect=[h,id](int index){h->Event(id,5,index);};
        nav->pane->onToggle=[h,id](bool open){h->Event(id,6,open);};
        h->navActions.emplace(h->next++,Host::NavAction{nav,-1,L"Navigation"});
        auto *layout=static_cast<StackLayout *>(static_cast<ScrollView *>(parent)->content->layout.get());
        layout->padX=layout->padY=0;layout->spec.gap=0;h->navigationRoot=true;
        w=nav;break;
    }
    case 20: {
        auto *list=new SizedRows<ListView>(value);
        auto count=int(opts.size());
        list->itemText=[labels=std::move(opts)](int i){return labels.at(i);};
        list->SetItemCount(count);
        if(min>=0)list->Select(int(min));
        list->onSelectionChanged=[h,id](const ListSelectionChanged &c){h->Event(id,7,c.current);};
        w=list;break;
    }
    case 21: {
        auto tree=std::make_unique<SizedRows<TreeView>>(value);
        std::vector<TreeNode *> stack;
        for(size_t i=0;i<opts.size();i+=2){
            const auto depth=std::wcstoul(opts[i].c_str(),nullptr,10);
            if(i+1>=opts.size()||depth>stack.size()||depth>128){
                e->ThrowNew(e->FindClass("java/lang/IllegalArgumentException"),"Invalid tree depth");return 0;
            }
            stack.resize(depth);
            auto *node=depth?stack.back()->Add(opts[i+1]):tree->Add(opts[i+1]);
            stack.push_back(node);
        }
        if(min!=0)tree->ExpandAll();
        tree->onSelectionChanged=[h,id](const TreeSelectionChanged &c){h->Event(id,7,int(c.current)-1);};
        tree->onExpanded=[h,id](TreeNode &n){h->Event(id,8,n.id-1);};
        tree->onCollapsed=[h,id](TreeNode &n){h->Event(id,9,n.id-1);};
        w=tree.release();break;
    }
    case 23: {
        auto *button=new ColorPickerButton(Argb(s),min!=0,max!=0?ColorPickerVariant::WithInputs:ColorPickerVariant::Compact,
                                           ColorPickerLayout(int(value)));
        button->onChange=[h,id](ColorF c){h->Event(id,10,android::Color(c));};
        button->onCommit=[h,id](ColorF c){h->Event(id,11,android::Color(c));};
        w=button;break;
    }
    case 22: {
        auto *picker=new ColorPicker(Argb(s),min!=0,max!=0?ColorPickerVariant::WithInputs:ColorPickerVariant::Compact,
                                     ColorPickerLayout(int(value)));
        picker->onChange=[h,id](ColorF c){h->Event(id,10,android::Color(c));};
        picker->onCommit=[h,id](ColorF c){h->Event(id,11,android::Color(c));};
        // Editors are real Android views even in a Kotlin-created picker.
        for(auto &child:picker->children) {
            int childId=h->next++;
            h->nodes[childId]=child.get();
            if(auto *field=dynamic_cast<TextBox *>(child.get()))field->nativeId=childId;
        }
        w=picker;break;
    }
    default:e->ThrowNew(e->FindClass("java/lang/IllegalArgumentException"),"Unknown Micula widget type");return 0;
    }
    h->Attach(parent,w);h->nodes[id]=w;h->Invalidate();return id;
}
extern "C" JNIEXPORT void JNICALL Java_dev_micula_Native_update(JNIEnv *e,jclass,jlong token,jint id,jint property,jstring text,jfloat value) {
    auto *h=Get(e,token);if(!h)return;auto *w=Node(e,h,id);if(!w)return;
    switch(property) {
    case 0:w->enabled=value!=0;break;
    case 1:w->visible=value!=0;break;
    case 2:
        if(auto *v=dynamic_cast<Label *>(w))v->SetText(android::String(e,text));
        else if(auto *v=dynamic_cast<Button *>(w))v->SetLabel(android::String(e,text));
        else if(auto *v=dynamic_cast<Heading *>(w))v->SetText(android::String(e,text));
        else if(auto *v=dynamic_cast<PageTitle *>(w))v->SetText(android::String(e,text));
        break;
    case 3:
        if(auto *v=dynamic_cast<ToggleSwitch *>(w))v->on=value!=0;
        else if(auto *v=dynamic_cast<CheckBox *>(w))v->checked=value!=0;
        else if(auto *v=dynamic_cast<Slider *>(w))v->value=std::clamp(value,v->lo,v->hi);
        else if(auto *v=dynamic_cast<ProgressBar *>(w))v->value=value;
        else if(auto *v=dynamic_cast<ProgressRing *>(w))v->value=value;
        else if(auto *v=dynamic_cast<CardExpander *>(w))v->SetExpanded(value!=0);
        break;
    case 10:if(auto *l=dynamic_cast<StackLayout *>(w->layout.get()))l->padX=value;break;
    case 11:if(w->layout)w->layout->spec.gap=value;break;
    case 12:if(auto *l=dynamic_cast<StackLayout *>(w->layout.get()))l->maxWidth=value;break;
    case 13:if(auto *l=dynamic_cast<RowLayout *>(w->layout.get()))l->align=static_cast<RowLayout::Align>(int(value));break;
    case 14:if(w->layout)w->layout->spec.rowGap=value;break;
    case 50:{
        auto color=Argb(android::String(e,text));
        if(auto *v=dynamic_cast<ColorPicker *>(w))v->SetColor(color);
        else if(auto *button=dynamic_cast<ColorPickerButton *>(w))button->SetColor(color);
        break;
    }
    case 52:if(auto *v=dynamic_cast<ColorPickerButton *>(w))v->SetOpen(value!=0);break;
    case 51:if(auto *v=dynamic_cast<ListView *>(w)){
        auto notify=std::move(v->onSelectionChanged);
        v->onSelectionChanged=nullptr;
        if(value<0)v->ClearSelection();else v->Select(int(value));
        v->onSelectionChanged=std::move(notify);
    }break;
    case 20:h->pal=MakePalette(value!=0);break;
    case 21:{
        const auto file=android::String(e,text);
        for(auto &fmt:h->fonts.formats) if(fmt.family==L"micula-icons")fmt.file=file;
        break;
    }
    case 40:w->SetAutomationId(android::String(e,text));return;
    case 41:w->SetAccessibleName(android::String(e,text));return;
    case 42:w->SetAccessibleDescription(android::String(e,text));return;
    case 30:if(auto *nav=dynamic_cast<NavigationView *>(w))nav->pane->style=static_cast<PaneStyle>(int(value));break;
    case 31:if(auto *nav=dynamic_cast<NavigationView *>(w)) {
        // Property setters do not echo user callbacks.
        auto changed=std::move(nav->pane->onToggle);nav->pane->SetOpen(value!=0);nav->pane->onToggle=std::move(changed);
        break;
    }break;
    case 32:if(auto *nav=dynamic_cast<NavigationView *>(w))nav->pane->openW=(std::max)(nav->pane->compactW,value);break;
    case 34:if(auto *nav=dynamic_cast<NavigationView *>(w)) {
        nav->pane->selected=int(value);nav->Show(int(value));
        if(h->focused&&!SeenInTree(h->focused))h->SetFocusTo(nullptr);
    }break;
    }
    h->layoutDirty=true;h->Invalidate();
}
extern "C" JNIEXPORT jint JNICALL Java_dev_micula_Native_draw(JNIEnv *e,jclass,jlong token,jobject canvas,jfloat width,jfloat height,jfloat dt,jfloat scale) {
    auto *h=Get(e,token);if(!h)return -1;
    if(h->clientW!=width||h->clientH!=height){h->clientW=width;h->clientH=height;h->layoutDirty=true;}
    if(std::isfinite(scale) && scale>0 && h->fontScale!=scale) {
        for(auto &fmt:h->fonts.formats) if(fmt.family!=L"micula-icons") fmt.size*=scale/h->fontScale;
        ++h->fonts.formatGeneration;h->fontScale=scale;h->layoutDirty=true;
    }
    const int delay=h->Frame(std::clamp(dt,0.0f,.05f));
    h->IndexDynamicNodes();
    Painter p{canvas,&h->fonts,&h->pal};
    p.Fill(Rect(0,0,width,height),h->pal.windowBg);
    struct PaintScope {Host *host;PaintScope(Host *h):host(h){host->painting=true;}~PaintScope(){host->painting=false;}} scope(h);
    PaintTree(p,h->content.get(),0,0);
    return delay;
}
extern "C" JNIEXPORT void JNICALL Java_dev_micula_Native_touch(JNIEnv *e,jclass,jlong token,jint action,jfloat x,jfloat y,jfloat vx,jfloat vy,jint tool,jint mods) {
    platform::InputScope input({bool(mods&1),bool(mods&2),bool(mods&4)});
    if(auto *h=Get(e,token)){
        if(action==0)h->capturing=tool==3?Surface::Hand::Mouse:tool==2?Surface::Hand::Pen:Surface::Hand::Finger;
        h->Touch(action,x,y,vx,vy);
    }
}
extern "C" JNIEXPORT void JNICALL Java_dev_micula_Native_hover(JNIEnv *e,jclass,jlong token,jboolean active,jfloat x,jfloat y) {
    if(auto *h=Get(e,token))h->Hover(active,x,y);
}
extern "C" JNIEXPORT void JNICALL Java_dev_micula_Native_fieldFocus(JNIEnv *e,jclass,jlong token,jint id,jboolean focused) {
    auto *h=Get(e,token);if(!h)return;h->IndexDynamicNodes();
    auto *w=h->Node(id);
    if(!w||(!dynamic_cast<Field *>(w)&&!dynamic_cast<TextBox *>(w)))return;
    ++h->dispatchDepth;
    if(focused)h->SetFocusTo(w);else if(h->focused==w)h->SetFocusTo(nullptr);
    --h->dispatchDepth;h->retired.clear();h->Invalidate();
}
extern "C" JNIEXPORT jboolean JNICALL Java_dev_micula_Native_wheel(JNIEnv *e,jclass,jlong token,jfloat x,jfloat y,jfloat notches,jboolean shift) {
    if(auto *h=Get(e,token)) {
        platform::InputScope input({bool(shift),false,false});
        const bool handled=h->Wheel(x,y,notches);
        return handled;
    }
    return false;
}
extern "C" JNIEXPORT jlong JNICALL Java_dev_micula_Native_edit(JNIEnv *e,jclass,jlong token,jint id,jlong revision,jstring body,jint anchor,jint caret,jfloat x,jfloat y,jfloat extent,jfloat line,jboolean commit) {
    auto *h=Get(e,token);if(!h)return revision;
    auto *field=dynamic_cast<TextBox *>(h->Node(id));if(!field)return revision;
    // A layout/selection callback may arrive after C++ rebuilt the text but
    // before Android received it. It must not overwrite the new logical place.
    if(jlong(field->revision)!=revision)return revision;
    ++h->dispatchDepth;
    if(body&&!field->readOnly)field->SetText(android::String(e,body));
    const auto &positions=field->Indices();
    field->anchor=positions.WideAt(anchor);field->caret=positions.WideAt(caret);
    if(std::isfinite(x)&&std::isfinite(y)){field->scroll=x;field->scrollY=y;}
    if(std::isfinite(extent)&&extent>0&&std::isfinite(line)&&line>0){
        field->nativeExtent=extent;field->nativeLine=line;field->nativeMetrics=true;
    }
    if(commit)field->Commit();
    const auto acceptedRevision=jlong(field->revision);
    --h->dispatchDepth;h->retired.clear();
    return acceptedRevision;
}
extern "C" JNIEXPORT jboolean JNICALL Java_dev_micula_Native_key(JNIEnv *e,jclass,jlong token,jint key,jboolean shift,jboolean ctrl,jboolean alt) {
    platform::InputScope input({bool(shift),bool(ctrl),bool(alt)});
    auto *h=Get(e,token);if(!h)return false;
    bool handled=false;++h->dispatchDepth;
    if(key==int(Key::Escape)) {
        std::function<Layer *(Widget *)> top=[&](Widget *w)->Layer *{for(auto it=w->children.rbegin();it!=w->children.rend();++it)if((*it)->visible)if(auto *l=top(it->get()))return l;return w->AsLayer();};
        if(auto *l=top(h->content.get()))handled=l->Escape();
        if(!handled)for(auto &[id,w]:h->nodes)if(auto *nav=dynamic_cast<NavigationView *>(w)) {
            if(SeenInTree(nav)&&nav->pane->open&&nav->pane->style!=PaneStyle::Fixed&&nav->pane->style!=PaneStyle::Minimal) {
                nav->pane->SetOpen(false);handled=true;break;
            }
        }
    } else if(key==int(Key::Tab)) {
        std::vector<Widget *> stops;
        auto *layer=h->TopLayer();
        h->CollectTab(layer?static_cast<Widget *>(layer):h->content.get(),stops);
        if(!stops.empty()){
            auto it=std::find(stops.begin(),stops.end(),h->focused);
            if(shift) it=it==stops.begin()||it==stops.end()?stops.end()-1:it-1;
            else it=it==stops.end()||it+1==stops.end()?stops.begin():it+1;
            h->showFocusRing=true;
            h->SetFocusTo(*it);handled=true;
        }
    } else if(h->focused) {
        handled=h->focused->OnKey(key);
        if(!handled&&(key==int(Key::Enter)||key==int(Key::Space))) {h->focused->OnActivate();handled=true;}
    }
    --h->dispatchDepth;h->retired.clear();h->Invalidate();return handled;
}
extern "C" JNIEXPORT jdoubleArray JNICALL Java_dev_micula_Native_events(JNIEnv *e,jclass,jlong token) {
    auto *h=Get(e,token);if(!h)return nullptr;
    auto out=e->NewDoubleArray(static_cast<jsize>(h->events.size()));
    if(out)e->SetDoubleArrayRegion(out,0,static_cast<jsize>(h->events.size()),h->events.data());
    h->events.clear();return out;
}
extern "C" JNIEXPORT jboolean JNICALL Java_dev_micula_Native_hasEditor(JNIEnv *e,jclass,jlong token,jint id) {
    auto *h=Get(e,token);
    return h && dynamic_cast<TextBox *>(h->Node(id));
}
extern "C" JNIEXPORT jboolean JNICALL Java_dev_micula_Native_pickerOpen(JNIEnv *e,jclass,jlong token,jint id) {
    auto *h=Get(e,token);if(!h)return false;
    auto *button=dynamic_cast<ColorPickerButton *>(Node(e,h,id));
    return button && button->AccessibleExpanded()==1;
}
extern "C" JNIEXPORT jfloatArray JNICALL Java_dev_micula_Native_bounds(JNIEnv *e,jclass,jlong token,jint id) {
    auto *h=Get(e,token);if(!h)return nullptr;h->IndexDynamicNodes();
    auto *w=h->Node(id);
    if(!w&&h->application){auto out=e->NewFloatArray(9);return out;}
    if(!w){Node(e,h,id);return nullptr;}
    auto r=w->VisualBounds();const auto o=h->OriginOf(w);auto clip=w->VisibleArea();
    const bool seen=SeenInTree(w);
    float values[]={r.left+o.x,r.top+o.y,r.right+o.x,r.bottom+o.y,
        clip.left+o.x,clip.top+o.y,clip.right+o.x,clip.bottom+o.y,seen?1.0f:0.0f};
    auto out=e->NewFloatArray(9);if(out)e->SetFloatArrayRegion(out,0,9,values);return out;
}
namespace {
bool Exposed(const Widget *w) {
    for(auto *p=w;p;p=p->parent)if(p->PaintOpacity()<=0)return false;
    return AccessibilityTree::Visible(w) && w->AccessibleControlElement();
}
bool Enabled(const Widget *w) {
    for(auto *p=w;p;p=p->parent)if(!p->enabled)return false;
    return true;
}
const char *AndroidClass(AccessibleRole role) {
    switch(role) {
    case AccessibleRole::Button:return "android.widget.Button";
    case AccessibleRole::CheckBox:return "android.widget.CheckBox";
    case AccessibleRole::Switch:return "android.widget.Switch";
    case AccessibleRole::RadioButton:return "android.widget.RadioButton";
    case AccessibleRole::Slider:return "android.widget.SeekBar";
    case AccessibleRole::ProgressBar:return "android.widget.ProgressBar";
    case AccessibleRole::ComboBox:return "android.widget.Spinner";
    case AccessibleRole::ScrollView:return "android.widget.ScrollView";
    case AccessibleRole::Tree:
    case AccessibleRole::List:return "android.widget.ListView";
    case AccessibleRole::Text:return "android.widget.TextView";
    case AccessibleRole::Image:return "android.widget.ImageView";
    case AccessibleRole::Group:return "android.view.ViewGroup";
    default:return "android.view.View";
    }
}
}
// Each row contains id, parent, bounds, enabled, clickable, toggle, selected,
// range min/max/value, writable, scroll position (-1 if not scrollable).
extern "C" JNIEXPORT jdoubleArray JNICALL Java_dev_micula_Native_semantics(JNIEnv *e,jclass,jlong token) {
    auto *h=Get(e,token);if(!h)return nullptr;
    std::vector<double> values;
    std::unordered_map<const Widget *,int> exposed;
    std::vector<const Widget *> parents;
    auto append=[&](int id,Widget *w,RectF box,bool click,int toggle,bool selected,bool item) {
        box=AccessibilityTree::Bounds(*h,*w,box);
        if(box.right<=box.left||box.bottom<=box.top)return;
        float v=0,lo=0,hi=0,step=0,at=0,view=0;bool can=false;
        if(!item) {
            w->AccessibleRange(v,lo,hi,step);
            w->AccessibleScroll(at,view,can);
            exposed[w]=id;
        }
        parents.push_back(item?w:w->parent);
        values.insert(values.end(),{double(id),-1.0,box.left,box.top,box.right,box.bottom,
            double(Enabled(w)),double(click),double(toggle),double(selected),lo,hi,v,double(!item&&w->AccessibleWritable()),can?at:-1.0});
    };
    for(auto &[id,action]:h->navActions) {
        auto *pane=action.nav->pane;
        if(!Exposed(pane))continue;
        if(action.index<0) {
            if(pane->ShowsToggle())append(id,pane,pane->ToggleBox(),true,-1,false,true);
        } else {
            Widget::Item item;
            if(pane->AccessibleItem(action.index,item)&&item.onscreen)
                append(id,pane,item.box,true,-1,item.selected,true);
        }
    }
    std::vector<int> ids;
    for(auto &[id,w]:h->nodes)if(!h->application||id!=1)ids.push_back(id);
    std::sort(ids.begin(),ids.end());
    // Retain virtual IDs while a row stays visible. Do not scan the full data source.
    std::map<std::pair<int,int>,int> previous;
    for(auto &[id,row]:h->rowActions)previous[{row.uid,row.key}]=id;
    h->rowActions.clear();
    for(auto id:ids) {
        auto *w=h->nodes.at(id);
        if(!Exposed(w)||dynamic_cast<Field *>(w)||dynamic_cast<TextBox *>(w))continue;
        if(!w->AccessibleLabel()&&!w->Focusable()&&w->GetAutomationId().empty()&&w->GetAccessibleDescription().empty()) {
            float at,view;bool can;
            if(!w->AccessibleScroll(at,view,can)||!can)continue;
        }
        auto row=[&](int key){
            Widget::Item item;
            if(!w->AccessibleItem(key,item)||!item.onscreen)return;
            auto it=previous.find({w->uid,key});
            int vid=it==previous.end()?h->next++:it->second;
            auto before=values.size();
            auto r=w->VisualBounds();
            const float dx=r.left-w->rect.left,dy=r.top-w->rect.top;
            auto b=item.box;
            append(vid,w,{b.left+dx,b.top+dy,b.right+dx,b.bottom+dy},item.index>=0||item.invokable,
                   item.toggle,item.selected,true);
            if(values.size()==before)return;
            values[before+6]=Enabled(w)&&item.enabled;
            h->rowActions[vid]={id,w->uid,key};
        };
        if(auto *list=dynamic_cast<ListView *>(w))list->VisitVisibleKeys(row);
        if(auto *tree=dynamic_cast<TreeView *>(w))tree->VisitVisibleKeys(row);
        int toggle=w->AccessibleToggle();
        append(id,w,w->VisualBounds(),w->AccessibleActionable()||toggle>=0,toggle,false,false);
    }
    for(size_t i=0;i<parents.size();++i)for(auto *p=parents[i];p;p=p->parent) {
        auto found=exposed.find(p);
        if(found!=exposed.end()){values[i*15+1]=found->second;break;}
    }
    auto out=e->NewDoubleArray(static_cast<jsize>(values.size()));if(out)e->SetDoubleArrayRegion(out,0,static_cast<jsize>(values.size()),values.data());return out;
}
extern "C" JNIEXPORT jstring JNICALL Java_dev_micula_Native_attribute(JNIEnv *e,jclass,jlong token,jint id,jint key) {
    auto *h=Get(e,token);if(!h)return nullptr;
    if(auto it=h->rowActions.find(id);it!=h->rowActions.end()){
        auto *owner=h->Node(it->second.owner);
        Widget::Item item;
        if(!owner||owner->uid!=it->second.uid||!owner->AccessibleItem(it->second.key,item))return nullptr;
        if(key==0)return e->NewStringUTF("android.view.View");
        if(key==1&&item.name)return android::String(e,item.name);
        if(key==4&&(item.expanded==0||item.expanded==1))return e->NewStringUTF(item.expanded?"1":"0");
        return nullptr;
    }
    if(auto it=h->navActions.find(id);it!=h->navActions.end()) {
        if(key==0)return e->NewStringUTF(AndroidClass(it->second.index<0?AccessibleRole::Button:AccessibleRole::ListItem));
        return key==1?android::String(e,it->second.label):nullptr;
    }
    auto *w=h->Node(id);if(!Exposed(w))return nullptr;
    if(key==0)return e->NewStringUTF(AndroidClass(w->GetAccessibleRole()));
    if(key==1){auto *label=w->AccessibleLabel();return label?android::String(e,label):nullptr;}
    if(key==4){
        if(auto *button=dynamic_cast<ColorPickerButton *>(w))
            return e->NewStringUTF(button->AccessibleExpanded()?"1":"0");
        return nullptr;
    }
    if(key==3&&w->GetAccessibleDescription().empty()&&(dynamic_cast<ColorPicker *>(w)||dynamic_cast<ColorPickerButton *>(w))){
        std::wstring value;
        if(w->AccessibleValue(value))return android::String(e,value);
    }
    const auto &s=key==2?w->GetAutomationId():w->GetAccessibleDescription();
    return s.empty()?nullptr:android::String(e,s);
}
extern "C" JNIEXPORT jboolean JNICALL Java_dev_micula_Native_accessAction(JNIEnv *e,jclass,jlong token,jint id,jint action,jfloat value) {
    auto *h=Get(e,token);if(!h||!std::isfinite(value))return false;
    if(auto row=h->rowActions.find(id);row!=h->rowActions.end()){
        auto [owner,uid,key]=row->second;
        Widget *target=h->Node(owner);
        Widget::Item item;
        if(!Exposed(target)||target->uid!=uid||!Enabled(target)||!target->AccessibleItem(key,item)||
           !item.enabled||!item.onscreen)return false;
        Surface::Dispatch dispatch(h);
        if(action==4||action==5)return target->AccessibleExpandKey(key,action==4);
        if(action!=0)return false;
        h->SetFocusTo(target);
        return item.index>=0?target->AccessibleSelect(key):target->AccessibleInvokeKey(key);
    }
    auto it=h->navActions.find(id);
    auto *w=it==h->navActions.end()?h->Node(id):it->second.nav->pane;
    if(!Exposed(w)||!Enabled(w))return false;
    ++h->dispatchDepth;
    bool ok=false;
    if(it!=h->navActions.end()) {
        if(action==0) {
            auto *pane=it->second.nav->pane;
            h->SetFocusTo(pane);
            if(it->second.index<0){pane->Toggle();ok=true;}
            else ok=pane->AccessibleSelect(it->second.index);
        }
    } else if((action==4||action==5)&&dynamic_cast<ColorPickerButton *>(w)) {
        ok=w->AccessibleSetExpanded(action==4);
    } else if(action==0&&(w->AccessibleActionable()||w->AccessibleToggle()>=0)) {
        h->SetFocusTo(w);w->OnActivate();ok=true;
    } else if(w->AccessibleWritable()) {
        float v,lo,hi,step,at,view;bool can;
        if(w->AccessibleRange(v,lo,hi,step)&&hi>lo) {
            if(action==1)ok=w->AccessibleSetRange(value);
            else if(action==2||action==3) {
                auto amount=step>0?step:(hi-lo)/20;
                auto next=std::clamp(v+(action==2?amount:-amount),lo,hi);
                ok=next!=v&&w->AccessibleSetRange(next);
            }
        } else if((action==2||action==3)&&w->AccessibleScroll(at,view,can)&&can) {
            auto page=view/std::max(0.001f,1-view);
            auto next=std::clamp(at+(action==2?page:-page),0.f,1.f);
            ok=next!=at&&w->AccessibleSetScroll(next);
        }
    }
    --h->dispatchDepth;h->retired.clear();h->Invalidate();return ok;
}
extern "C" JNIEXPORT jint JNICALL Java_dev_micula_Native_hitField(JNIEnv *e,jclass,jlong token,jfloat x,jfloat y) {
    auto *h=Get(e,token);if(!h)return 0;
    auto *hit=h->HitTest(x,y);
    if(auto *field=dynamic_cast<Field *>(hit))return field->id;
    if(auto *field=dynamic_cast<TextBox *>(hit))return field->nativeId;
    return 0;
}
