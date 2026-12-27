#pragma once
#include "../../theme.h"
#include <algorithm>
#include "jni.h"

namespace micula {
struct GradientStop {float position;ColorF color;};
struct ImagePixels {
    unsigned width=0,height=0;
    std::vector<std::uint8_t> bytes;
};
struct Painter {
    void DrawPixels(RectF r,const std::shared_ptr<const ImagePixels> &image) const {
        if(!image||!image->width||!image->height||image->bytes.size()!=size_t(image->width)*image->height*4)return;
        auto *e=android::Env();
        // The two immutable wheel layers are shared. Keep only weak native references.
        struct Entry { std::weak_ptr<const ImagePixels> image; jlong id; };
        static thread_local std::vector<Entry> cache;
        static thread_local jlong next=0;
        jlong id=0;
        for(auto &entry:cache)if(entry.image.lock()==image){id=entry.id;break;}
        if(!id){
            if(cache.size()>=8)cache.erase(cache.begin());
            cache.push_back({image,id=++next});
        }
        auto paint=[&](jobject buffer){
            return e->CallBooleanMethod(canvas,android::methods.pixels,id,buffer,jint(image->width),
                jint(image->height),r.left,r.top,r.right,r.bottom);
        };
        if(paint(nullptr))return;
        auto bytes=image->bytes;
        for(size_t i=0;i<bytes.size();i+=4)std::swap(bytes[i],bytes[i+2]);
        auto buffer=e->NewDirectByteBuffer(bytes.data(),bytes.size());
        if(buffer){paint(buffer);e->DeleteLocalRef(buffer);}
    }
    void FillTriangle(PointF a,PointF b,PointF c,ColorF color) const {
        android::Env()->CallVoidMethod(canvas,android::methods.triangle,a.x,a.y,b.x,b.y,c.x,c.y,android::Color(color));
    }
    template<size_t N> void FillLinearGradient(RectF r,PointF from,PointF to,const GradientStop (&stops)[N]) const {
        auto *e=android::Env();
        jint colors[N];jfloat positions[N];
        for(size_t i=0;i<N;++i){colors[i]=android::Color(stops[i].color);positions[i]=stops[i].position;}
        auto c=e->NewIntArray(N);
        auto p=e->NewFloatArray(N);
        if(c&&p){
            e->SetIntArrayRegion(c,0,N,colors);
            e->SetFloatArrayRegion(p,0,N,positions);
            e->CallVoidMethod(canvas,android::methods.gradient,r.left,r.top,r.right,r.bottom,from.x,from.y,to.x,to.y,c,p);
        }
        if(c)e->DeleteLocalRef(c);
        if(p)e->DeleteLocalRef(p);
    }
    jobject canvas = nullptr; // borrowed for this JNI call, UI thread only
    const Fonts *font = nullptr;
    const Palette *pal = nullptr;
    bool IntersectsClip(RectF r) const {
        return android::Env()->CallBooleanMethod(canvas,android::methods.intersects,r.left,r.top,r.right,r.bottom);
    }
    void NativeView(int id) const { android::Env()->CallVoidMethod(canvas,android::methods.nativeView,id); }
    int Save() const { return android::Env()->CallIntMethod(canvas, android::methods.save); }
    void Restore(int state) const { android::Env()->CallVoidMethod(canvas, android::methods.restore, state); }
    PointF Translation() const {
        auto *e=android::Env();
        auto a=static_cast<jfloatArray>(e->CallObjectMethod(canvas,android::methods.translation));
        if (!a) return {};
        jfloat v[2]; e->GetFloatArrayRegion(a,0,2,v); e->DeleteLocalRef(a);
        return Point(v[0],v[1]);
    }
    void PushOpacity(const RectF &r,float alpha) const {
        android::Env()->CallVoidMethod(canvas,android::methods.boundedOpacity,r.left,r.top,r.right,r.bottom,alpha);
    }
    void PopOpacity() const { android::Env()->CallVoidMethod(canvas,android::methods.pop); }
    void Origin(float x, float y) const { android::Env()->CallVoidMethod(canvas, android::methods.origin, x, y); }
    void Rotate(float degrees, float x, float y) const { android::Env()->CallVoidMethod(canvas, android::methods.rotate, degrees, x, y); }
    void Scale(float x, float y, float cx, float cy) const { android::Env()->CallVoidMethod(canvas, android::methods.scale, x, y, cx, cy); }
    void PushClip(const RectF &r, Corners c = {}) const {
        android::Env()->CallVoidMethod(canvas, android::methods.clip, r.left,r.top,r.right,r.bottom,
            c.r[0],c.r[1],c.r[2],c.r[3]);
    }
    void PopClip() const { android::Env()->CallVoidMethod(canvas, android::methods.pop); }
    void PushOpacity(float opacity) const { android::Env()->CallVoidMethod(canvas, android::methods.opacity, opacity); }
    void Fill(const RectF &r, const ColorF &c) const {
        android::Env()->CallVoidMethod(canvas, android::methods.fill, r.left,r.top,r.right,r.bottom,android::Color(c));
    }
    void FillRound(const RectF &r, float radius, const ColorF &c) const {
        android::Env()->CallVoidMethod(canvas, android::methods.round, r.left,r.top,r.right,r.bottom,radius,android::Color(c),0.0f);
    }
    void StrokeRound(const RectF &r, float radius, const ColorF &c, float w = 1) const {
        android::Env()->CallVoidMethod(canvas, android::methods.round, r.left+w/2,r.top+w/2,r.right-w/2,r.bottom-w/2,
            (std::max)(0.0f,radius-w/2),android::Color(c),w);
    }
    void FillEllipse(float x,float y,float rx,float ry,const ColorF &c) const {
        android::Env()->CallVoidMethod(canvas,android::methods.ellipse,x,y,rx,ry,android::Color(c),0.0f);
    }
    void StrokeEllipse(float x,float y,float rx,float ry,const ColorF &c,float w=1) const {
        android::Env()->CallVoidMethod(canvas,android::methods.ellipse,x,y,rx,ry,android::Color(c),w);
    }
    void Line(float x,float y,float x1,float y1,const ColorF &c,float w=1) const {
        android::Env()->CallVoidMethod(canvas,android::methods.line,x,y,x1,y1,android::Color(c),w);
    }
    struct ArcStyle {};
    void Arc(float x,float y,float r,float start,float sweep,const ColorF &c,float w,ArcStyle * = nullptr) const {
        android::Env()->CallVoidMethod(canvas,android::methods.arc,x,y,r,start,sweep,android::Color(c),w);
    }
    void Panel(const RectF &r,const Corners &k,const ColorF &fill,const ColorF &border=Rgba(0,0,0,0),
               unsigned edges=edge::kAll,float w=1) const {
        android::Env()->CallVoidMethod(canvas,android::methods.panel,r.left,r.top,r.right,r.bottom,
            k.r[0],k.r[1],k.r[2],k.r[3],android::Color(fill),android::Color(border),static_cast<int>(edges),w);
    }
    void Shadow(const RectF &r,float radius,float opacity=1,float reach=14,float drop=4,int layers=12,float strength=.11f) const {
        for (int i=layers;i>=1;--i) {
            float e=reach*i/layers, a=float(layers-i+1)/layers;
            FillRound({r.left-e,r.top-e+drop,r.right+e,r.bottom+e+drop},radius+e,Rgb(0,strength*opacity*a*a*3/layers));
        }
    }
    float DrawText(const std::wstring &s,const RectF &r,TextFormat *fmt,const ColorF &c,int mode) const {
        if (!fmt || s.empty()) return 0;
        auto *e=android::Env();
        jstring str=android::String(e,s), family=android::String(e,fmt->family), file=android::String(e,fmt->file);
        float h=e->CallFloatMethod(canvas,android::methods.text,str,r.left,r.top,r.right,r.bottom,
            fmt->size,fmt->weight,static_cast<jboolean>(fmt->italic),family,file,android::Color(c),mode);
        e->DeleteLocalRef(str); e->DeleteLocalRef(family); e->DeleteLocalRef(file);
        return h;
    }
    void Text(const std::wstring &s,const RectF &r,TextFormat *fmt,const ColorF &c) const { DrawText(s,r,fmt,c,0); }
    void Text(const Glyph &g,const RectF &r,TextFormat *fmt,const ColorF &c) const {
        if (!g.empty()) Text(std::wstring(g.Code()),r,fmt,c);
    }
    float TextWrapped(const std::wstring &s,const RectF &r,TextFormat *fmt,const ColorF &c,bool measureOnly=false,bool clip=false) const {
        if (measureOnly) return font->WrappedHeight(fmt,s,r.right-r.left);
        if (clip) PushClip(r);
        float h=DrawText(s,r,fmt,c,1);
        if (clip) PopClip();
        return h;
    }
    float TextWrappedCentred(const std::wstring &s,const RectF &r,TextFormat *fmt,const ColorF &c) const {
        PushClip(r); float h=DrawText(s,r,fmt,c,2); PopClip(); return h;
    }
    float MeasureWidth(const std::wstring &s,TextFormat *fmt) const { return font->Measure(fmt,s); }
    float MeasureWidth(const Glyph &g,TextFormat *fmt) const { return g.empty()?0:font->Measure(fmt,std::wstring(g.Code())); }
};
} // namespace micula
