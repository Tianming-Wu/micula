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
public:
    TextLayout() = default;
    TextLayout(const Fonts &, TextFormat *fmt, const std::wstring &text, float width) {
        auto *e = android::Env();
        if (!e || !android::canvasClass || !fmt || !(width > 0)) return;
        if (e->PushLocalFrame(5) < 0) return;
        auto body = android::String(e, text);
        auto family = android::String(e, fmt->family);
        auto file = android::String(e, fmt->file);
        auto local = e->CallStaticObjectMethod(android::canvasClass, android::methods.paragraph,
            body, fmt->size, fmt->weight, jboolean(fmt->italic), family, file, width);
        if (local) {
            if (auto ref = e->NewGlobalRef(local)) layout_ = std::make_shared<Paragraph>(ref);
        }
        e->PopLocalFrame(nullptr);
    }
    explicit operator bool() const { return bool(layout_); }
    SizeF Extent() const {
        if (!layout_) return {};
        auto *e = android::Env();
        auto a = static_cast<jfloatArray>(e->CallStaticObjectMethod(android::canvasClass,
            android::methods.extent, layout_->value));
        if (!a) return {};
        jfloat v[2]{};
        e->GetFloatArrayRegion(a, 0, 2, v);
        e->DeleteLocalRef(a);
        return Size(v[0], v[1]);
    }
    TextLayoutHit Hit(PointF point) const {
        if (!layout_) return {};
        auto *e = android::Env();
        auto a = static_cast<jintArray>(e->CallStaticObjectMethod(android::canvasClass,
            android::methods.hit, layout_->value, point.x, point.y));
        if (!a) return {};
        jint v[3]{};
        e->GetIntArrayRegion(a, 0, 3, v);
        e->DeleteLocalRef(a);
        return {size_t(v[0]), size_t(v[1]), v[2] != 0};
    }
    void PaintSelection(const Painter &p, PointF origin, size_t first, size_t last, ColorF color) const {
        if (!layout_ || first >= last || last > INT32_MAX) return;
        android::Env()->CallVoidMethod(p.canvas, android::methods.selection, layout_->value,
            origin.x, origin.y, jint(first), jint(last), android::Color(color));
    }
    void Paint(const Painter &p, PointF origin, ColorF color) const {
        if (layout_) android::Env()->CallVoidMethod(p.canvas, android::methods.drawParagraph,
            layout_->value, origin.x, origin.y, android::Color(color));
    }
};
