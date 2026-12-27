namespace detail {

// DirectWrite owns each inline object for the lifetime of one RichLabel layout.
// The widget is a detached drawing object, never a child or a hit-test target.
class InlineWidget final : public IDWriteInlineObject {
    LONG refs_ = 1;
    std::shared_ptr<Widget> view_;
    const Painter *painter_;
    Surface *surface_;
    DWRITE_INLINE_OBJECT_METRICS metrics_;
    float pad_;

public:
    InlineWidget(std::shared_ptr<Widget> view, const Painter *painter, Surface *surface,
                 DWRITE_INLINE_OBJECT_METRICS metrics, float pad)
        : view_(std::move(view)), painter_(painter), surface_(surface), metrics_(metrics), pad_(pad) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(IDWriteInlineObject)) return E_NOINTERFACE;
        *out = static_cast<IDWriteInlineObject *>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs_); }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto left = InterlockedDecrement(&refs_);
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE GetMetrics(DWRITE_INLINE_OBJECT_METRICS *m) override {
        *m = metrics_;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetOverhangMetrics(DWRITE_OVERHANG_METRICS *m) override {
        *m = {};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetBreakConditions(DWRITE_BREAK_CONDITION *before,
                                                  DWRITE_BREAK_CONDITION *after) override {
        *before = *after = DWRITE_BREAK_CONDITION_CAN_BREAK;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Draw(void *, IDWriteTextRenderer *, FLOAT x, FLOAT y,
                                   BOOL, BOOL rtl, IUnknown *) override {
        if (!painter_) return S_OK;
        if (rtl) x -= metrics_.width;
        view_->rect = Rect(x + pad_, y + pad_, metrics_.width - 2 * pad_, metrics_.height - 2 * pad_);
        view_->host = surface_;
        const auto old = painter_->br->GetColor();
        view_->Paint(*painter_);
        view_->host = nullptr;
        painter_->br->SetColor(old);
        return S_OK;
    }
};

} // namespace detail

// Wrap a detached widget for a RichLabel inline factory. Dimensions are in DIPs.
inline Microsoft::WRL::ComPtr<IDWriteInlineObject> MakeInlineWidget(
    const std::shared_ptr<Widget> &view, const Painter *p, Surface *surface,
    float width, float height, float baseline, float pad = 0) {
    Microsoft::WRL::ComPtr<IDWriteInlineObject> object;
    object.Attach(new detail::InlineWidget(view, p, surface,
        {width + 2 * pad, height + 2 * pad, baseline + pad, FALSE}, pad));
    return object;
}
