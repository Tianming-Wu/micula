#pragma once

#include "syntax_highlighter.h"
#include "text_layout.h"

namespace micula::detail {

// One mutable brush per token kind, shared by the document's layouts.
// Recoloring these brushes leaves DirectWrite metrics and token ranges intact.
class SyntaxPainter {
    SyntaxCache cache_;
    SyntaxTheme theme_;
    std::array<Microsoft::WRL::ComPtr<ID2D1SolidColorBrush>, SyntaxTheme::count> ink_;
    ID2D1DeviceContext *target_ = nullptr;
public:
    explicit operator bool() const { return bool(cache_); }
    void SetHighlighter(SyntaxRules rules) { cache_.SetHighlighter(std::move(rules)); }
    void SetTheme(const SyntaxTheme &theme) { theme_ = theme; }
    void Update(std::wstring_view text) { cache_.Update(text); }

    template<class Map>
    void Bind(const Painter &p, bool &bound, Map map, size_t first = 0, size_t last = SIZE_MAX) {
        if (!cache_) return;
        if (target_ != p.rt) {
            target_ = p.rt;
            for (auto &brush : ink_) brush.Reset();
            bound = false;
        }
        for (size_t i = 0; i < ink_.size(); ++i)
            if (ink_[i]) ink_[i]->SetColor(theme_.Resolve(SyntaxToken(i), p.pal->dark));
        if (bound) return;
        bound = true;
        cache_.ForRange(first, last, [&](SyntaxSpan span) {
            auto &brush = ink_[size_t(span.token)];
            if (!brush && FAILED(p.rt->CreateSolidColorBrush(theme_.Resolve(span.token, p.pal->dark),
                                                             brush.GetAddressOf()))) {
                bound = false;
                return;
            }
            map(span, brush.Get());
        });
    }
    void Bind(const Painter &p, bool &bound, const TextLayout &layout, size_t first = 0, size_t last = SIZE_MAX) {
        Bind(p, bound, [&](SyntaxSpan span, ID2D1SolidColorBrush *brush) {
            layout.Native()->SetDrawingEffect(brush, {UINT32(span.at-first), UINT32(span.len)});
        }, first, last);
    }
};

// Plain labels and fields need no line table, theme array or device resources.
class SyntaxPaint {
    std::unique_ptr<SyntaxPainter> painter_;
    SyntaxPainter &Ensure() {
        if (!painter_) painter_ = std::make_unique<SyntaxPainter>();
        return *painter_;
    }
public:
    explicit operator bool() const { return painter_ && bool(*painter_); }
    void SetHighlighter(SyntaxRules rules) {
        if (painter_ || rules) Ensure().SetHighlighter(std::move(rules));
    }
    void SetTheme(const SyntaxTheme &theme) { Ensure().SetTheme(theme); }
    void Update(std::wstring_view text) { if (painter_) painter_->Update(text); }
    void PaintRange(const Painter &p, bool &bound, const TextLayout &layout, size_t first, size_t last) {
        if (painter_) painter_->Bind(p, bound, layout, first, last);
    }
    template<class T>
    void Paint(const Painter &p, bool &bound, T &&target) {
        if (painter_) painter_->Bind(p, bound, std::forward<T>(target));
    }
};

} // namespace micula::detail
