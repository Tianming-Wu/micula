// Included inside namespace micula. Layout creation and painting run on the host UI thread.
class TextLayout {
    struct Paragraph {
        jobject value;
        explicit Paragraph(jobject ref) : value(ref) {}
        ~Paragraph() {
            android::ThreadEnv thread;
            if (thread.env) thread.env->DeleteGlobalRef(value);
        }
    };
    std::shared_ptr<Paragraph> layout_;
    float width_=0,height_=0,dy_=0;
public:
    TextLayout() = default;
    TextLayout(const Fonts &fonts, TextFormat *fmt, const std::wstring &text, float width, TextLayoutOptions options = {},
               const std::vector<Run> &runs = {}) : width_(width),height_(options.height) {
        auto *e = android::Env();
        if (!e || !android::canvasClass || !fmt || !(width > 0) || !(options.height>0)) return;
        if (e->PushLocalFrame(5) < 0) return;
        auto body = android::String(e, text);
        jobject content=body;
        if (!runs.empty()) {
            content=e->CallStaticObjectMethod(android::canvasClass,android::methods.styled,body);
            const auto length=size_t(e->GetStringLength(body));
            for(const auto &run:runs) {
                if(!run.len || run.at>=length)continue;
                auto *font=run.font.Empty() ? (run.code?fonts.mono:nullptr) : run.font.Get();
                const int flags=run.bold | (run.italic<<1) | (run.underline<<2) | (run.strike<<3) | (run.hasColor<<4);
                auto name=font?android::String(e,font->family):nullptr;
                auto path=font?android::String(e,font->file):nullptr;
                e->CallStaticVoidMethod(android::canvasClass,android::methods.applyRun,content,jint(run.at),
                    jint(run.at+std::min(run.len,length-run.at)),flags,android::Color(run.color),
                    font?font->size:0.f,font?font->weight:400,jboolean(font && font->italic),name,path);
                if(name)e->DeleteLocalRef(name);
                if(path)e->DeleteLocalRef(path);
            }
        }
        auto family = android::String(e, fmt->family);
        auto file = android::String(e, fmt->file);
        auto local = e->CallStaticObjectMethod(android::canvasClass, android::methods.paragraph,
            content, fmt->size, fmt->weight, jboolean(fmt->italic), family, file, width, options.height,
            jint(options.align),jboolean(options.wrap),jboolean(options.ellipsis),options.lineHeight);
        if (local) {
            if (auto ref = e->NewGlobalRef(local)) layout_ = std::make_shared<Paragraph>(ref);
        }
        e->PopLocalFrame(nullptr);
        if(options.centerVertically) dy_=(height_-Extent().height)*.5f;
    }
    explicit operator bool() const { return bool(layout_); }
    SizeF Extent(bool trailingWhitespace=false) const {
        if (!layout_) return {};
        auto *e = android::Env();
        auto a = static_cast<jfloatArray>(e->CallStaticObjectMethod(android::canvasClass,
            android::methods.extent, layout_->value,jboolean(trailingWhitespace)));
        if (!a) return {};
        jfloat v[2]{};
        e->GetFloatArrayRegion(a, 0, 2, v);
        e->DeleteLocalRef(a);
        return Size(v[0], v[1]);
    }
    std::vector<TextLine> Lines() const {
        if(!layout_)return {};
        auto *e=android::Env();
        auto a=static_cast<jintArray>(e->CallStaticObjectMethod(android::canvasClass,android::methods.lines,layout_->value));
        if(!a)return {};
        std::vector<jint> v(e->GetArrayLength(a));
        if(!v.empty())e->GetIntArrayRegion(a,0,v.size(),v.data());
        e->DeleteLocalRef(a);
        std::vector<TextLine> out;
        for(size_t i=0;i+4<v.size();i+=5)
            out.push_back({size_t(v[i]),size_t(v[i+1]),size_t(v[i+2]),float(v[i+3]),float(v[i+4])});
        return out;
    }
    PointF Caret(size_t offset,bool trailing=false) const {
        if(!layout_||offset>INT32_MAX)return {};
        auto *e=android::Env();
        auto a=static_cast<jfloatArray>(e->CallStaticObjectMethod(android::canvasClass,
            android::methods.caret,layout_->value,jint(offset),jboolean(trailing)));
        if(!a)return {};
        jfloat v[2]{};
        e->GetFloatArrayRegion(a,0,2,v);
        e->DeleteLocalRef(a);
        return Point(v[0],v[1]+dy_);
    }
    std::vector<RectF> RangeBoxes(size_t first,size_t last,PointF origin={}) const {
        if(!layout_||first>=last||first>INT32_MAX)return {};
        auto *e=android::Env();
        auto a=static_cast<jfloatArray>(e->CallStaticObjectMethod(android::canvasClass,
            android::methods.boxes,layout_->value,jint(first),jint(std::min<size_t>(INT32_MAX,last))));
        if(!a)return {};
        std::vector<jfloat> v(e->GetArrayLength(a));
        if(!v.empty())e->GetFloatArrayRegion(a,0,v.size(),v.data());
        e->DeleteLocalRef(a);
        std::vector<RectF> out;
        for(size_t i=0;i+3<v.size();i+=4)
            out.push_back({v[i]+origin.x,v[i+1]+origin.y+dy_,v[i+2]+origin.x,v[i+3]+origin.y+dy_});
        return out;
    }
    TextLayoutHit Hit(PointF point) const {
        if (!layout_) return {};
        auto *e = android::Env();
        auto a = static_cast<jintArray>(e->CallStaticObjectMethod(android::canvasClass,
            android::methods.hit, layout_->value, point.x, point.y-dy_));
        if (!a) return {};
        jint v[3]{};
        e->GetIntArrayRegion(a, 0, 3, v);
        e->DeleteLocalRef(a);
        return {size_t(v[0]), size_t(v[1]), v[2] != 0};
    }
    void PaintSelection(const Painter &p, PointF origin, size_t first, size_t last, ColorF color) const {
        if (!layout_ || first >= last || last > INT32_MAX) return;
        android::Env()->CallVoidMethod(p.canvas, android::methods.selection, layout_->value,
            origin.x, origin.y+dy_, jint(first), jint(last), android::Color(color));
    }
    void PaintClipped(const Painter &p, PointF origin, ColorF color) const {
        p.PushClip(Rect(origin.x,origin.y,width_,height_));
        Paint(p,origin,color);
        p.PopClip();
    }
    void Paint(const Painter &p, PointF origin, ColorF color) const {
        if (layout_) android::Env()->CallVoidMethod(p.canvas, android::methods.drawParagraph,
            layout_->value, origin.x, origin.y+dy_, android::Color(color));
    }
};
