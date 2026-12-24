#pragma once

// Optional bridge. Only applications that include this header need miculaext-scl2.
#include "markdown.h"
#include <miculaext/math_view.hpp>

namespace micula {
// Load the faces before creating the document and keep them alive while it is in use.
inline MarkdownMath MarkdownMathView(miculaext::MathFonts &fonts, float size = 16, float displaySize = 22) {
    return [&fonts, size, displaySize](std::wstring source, bool display) -> RichLabel::InlineFactory {
        if (!fonts.main.ok() || !fonts.italic.ok() || !fonts.ams.ok() || !fonts.size1.ok() ||
            !fonts.size2.ok() || !fonts.size3.ok() || !fonts.size4.ok()) return {};
        auto view = std::make_shared<miculaext::MathView>(std::move(source), &fonts,
                                                         display ? displaySize : size, display);
        if (view->HasError() || view->Box().w <= 0) return {};
        return [view](const RichLabel::InlineContext &ctx) {
            const auto &box = view->Box();
            return detail::MakeInlineWidget(view, ctx.painter, ctx.owner, box.w, box.h + box.d, box.h, 2);
        };
    };
}

} // namespace micula
