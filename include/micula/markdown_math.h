#pragma once

// Optional bridge. Only applications that include this header need miculaext-scl2.
#include "markdown.h"
#include <miculaext/math_view.hpp>

namespace micula {
namespace detail {

// DirectWrite owns each inline object for the lifetime of one RichLabel layout.
// Keep the expensive MathView boxes across layouts, but never retain a render target.
class FormulaObject final : public IDWriteInlineObject {
    LONG refs_ = 1;
    std::shared_ptr<miculaext::MathView> view_;
    const Painter *painter_;

public:
    FormulaObject(std::shared_ptr<miculaext::MathView> view, const Painter *painter)
        : view_(std::move(view)), painter_(painter) {}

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
        const auto &box = view_->Box();
        *m = {box.w + 4, box.h + box.d + 4, box.h + 2, FALSE};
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
        const auto &box = view_->Box();
        if (rtl) x -= box.w + 4;
        view_->rect = Rect(x + 2, y + 2, box.w, box.h + box.d);
        const auto old = painter_->br->GetColor();
        view_->Paint(*painter_);
        painter_->br->SetColor(old);
        return S_OK;
    }
};

} // namespace detail

// Load the faces before creating the document and keep them alive while it is in use.
inline MarkdownMath MarkdownMathView(miculaext::MathFonts &fonts, float size = 16, float displaySize = 22) {
    return [&fonts, size, displaySize](std::wstring source, bool display) -> RichLabel::InlineFactory {
        if (!fonts.main.ok() || !fonts.italic.ok() || !fonts.ams.ok() || !fonts.size1.ok() ||
            !fonts.size2.ok() || !fonts.size3.ok() || !fonts.size4.ok()) return {};
        auto view = std::make_shared<miculaext::MathView>(std::move(source), &fonts,
                                                         display ? displaySize : size, display);
        if (view->HasError() || view->Box().w <= 0) return {};
        return [view](const Painter *p) {
            Microsoft::WRL::ComPtr<IDWriteInlineObject> object;
            object.Attach(new detail::FormulaObject(view, p));
            return object;
        };
    };
}

} // namespace micula
