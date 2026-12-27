#pragma once

#include "stack_layout.h"
#include "rich_label.h"
#include "view.h"

namespace micula {

enum class AlertKind { Note, Tip, Important, Warning, Caution };

// Keep the title in the accessibility tree and the body in the normal stack.
// Only the icon, title and card accents use the alert's semantic color.
struct MarkdownAlert : View {
    const AlertKind kind;

    explicit MarkdownAlert(AlertKind value) : kind(value) {
        auto *stack = new StackLayout;
        stack->padX = 16;
        stack->padY = 10;
        stack->spec.gap = 6;
        SetLayout(stack);
        Add(new Title(value));
    }

    void Paint(const Painter &p) override {
        if (Width(rect) <= 0 || Height(rect) <= 0 || !p.IntersectsClip(rect)) return;
        const auto ink = Style(kind).Ink(p.pal->dark);
        p.FillRound(rect, 6, Fade(ink, p.pal->dark ? .10f : .055f));
        p.StrokeRound(rect, 6, Fade(ink, .22f));
        p.FillRound(Rect(rect.left, rect.top + 6, (std::min)(4.f, Width(rect)),
                         (std::max)(0.f, Height(rect) - 12)), 2, ink);
    }

private:
    struct Appearance {
        const wchar_t *title;
        Glyph icon;
        unsigned light, dark;
        ColorF Ink(bool isDark) const { return Rgb(isDark ? dark : light); }
    };

    static Appearance Style(AlertKind kind) {
        switch (kind) {
        case AlertKind::Tip:       return {L"Tip", Glyph{L"\uEA80"}, 0x1a7f37, 0x3fb950};
        case AlertKind::Important: return {L"Important", Glyph{L"\uE8C9"}, 0x8250df, 0xab7df8};
        case AlertKind::Warning:   return {L"Warning", glyph::kWarning, 0x9a6700, 0xd29922};
        case AlertKind::Caution:   return {L"Caution", glyph::kError, 0xd1242f, 0xf85149};
        default:                   return {L"Note", glyph::kInfo, 0x0969da, 0x4493f8};
        }
    }

    struct Title : RichLabel {
        Appearance style;
        explicit Title(AlertKind kind) : RichLabel(Style(kind).title, TextRole::Strong), style(Style(kind)) {}

        void Paint(const Painter &p) override {
            if (Width(rect) <= 0 || !p.IntersectsClip(rect)) return;
            const auto ink = style.Ink(p.pal->dark);
            auto icon = rect;
            icon.right = (std::min)(icon.right, icon.left + 18);
            p.Text(style.icon, icon, p.font->icon, ink);
            if (Width(rect) <= 24) return;
            auto palette = *p.pal;
            palette.textPrimary = ink;
            auto local = p;
            local.pal = &palette;
            const auto original = rect;
            rect.left += 24;
            RichLabel::Paint(local);
            rect = original;
        }
    };
};

} // namespace micula
