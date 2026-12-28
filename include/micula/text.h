#pragma once

// The page's own words, as widgets.
//
// Headings and labels used to be drawn by the page, from rectangles its own layout had worked out:
// a page kept an array of "where the headings are" and painted them after everything else, which
// meant the text could not be arranged, could not scroll on its own, and was invisible to a screen
// reader. A heading is a thing on the page like a button is, and it measures and paints like one.

#include "text_layout.h"   // `Painter`, which a line of text is drawn through

namespace micula {

// Which of the window's formats a line is drawn in. Not every one of the ten: these are the four a
// page has words in, and a page that wants the title size says so by being the page title.
enum class TextRole { Body, Strong, Caption, Subtitle };

inline TextFormat *FormatOf(const Fonts &f, TextRole role) {
    switch (role) {
    case TextRole::Strong:   return f.bodyStrong;
    case TextRole::Caption:  return f.caption;
    case TextRole::Subtitle: return f.subtitle;
    default:                 return f.body;
    }
}

// One line of text, or one paragraph of it.
//
//     page->Add(new Label(L"Nothing here yet.", TextRole::Caption));
//     page->Add(new Label(explanation, TextRole::Body))->wrap = true;
struct Label : Widget {
private:
    detail::ControlText text_;
    size_t textRevision_ = 0;
protected:
    // A translation can also change when LanguageContext() changes.
    size_t TextRevision() const { return textRevision_; }
public:
    const std::wstring &GetText() const { return text_.Get(LanguageContext()); }
    void SetText(micula::Text value) {
        text_.Set(std::move(value));
        ++textRevision_;
        InvalidateLayout();
        Invalidate();
    }
    TextRole role = TextRole::Body;
    TextAlign align = TextAlign::Left;
    bool wrap = false;
    // The second colour: what a page says under a control, or a line of explanation. Set rather than
    // a role, because a caption can be primary-coloured and a body line can be secondary.
    bool secondary = false;

    Label(micula::Text s, TextRole r = TextRole::Body)
        : text_(std::move(s)), role(r) {}

    void SetAlign(TextAlign alignment) {
        if (align == alignment) return;
        align = alignment;
        Invalidate();
    }

    micula::Want Measure(const Room &room) const override {
        const Fonts *f = room.fonts;
        TextFormat *fmt = FormatOf(*f, role);
        const auto &text = GetText();
        const float width = wrap ? room.width : 0;
        if (last_.format != fmt || last_.generation != f->formatGeneration || last_.wrap != wrap ||
            last_.width != width || last_.text != text) {
            last_ = {fmt, f->formatGeneration, wrap, width,
                     wrap ? f->WrappedHeight(fmt, text, width) : f->Measure(fmt, text), text};
            // labelH is a body line. Reserve a full subtitle line even when the
            // current title has no descenders, so changing it cannot move the row.
            if (!wrap && role == TextRole::Subtitle)
                last_.lineHeight = f->WrappedHeight(fmt, L"Ag", 1000.f);
        }
        if (wrap) return micula::Want(Axis::Fill(), Axis::Content(last_.size));
        return micula::Want(Axis::Content(last_.size), Axis::Fixed((std::max)(room.spec->labelH, last_.lineHeight)));
    }

    void Paint(const Painter &p) override {
        if ((wrap || align != TextAlign::Left) && !p.IntersectsClip(rect)) return;
        const ColorF fg = secondary ? p.pal->textSecondary : p.pal->textPrimary;
        if (align != TextAlign::Left) {
            if (GetText().empty() || Width(rect) <= 0.0f || Height(rect) <= 0.0f) return;
            const auto layout = Paragraph(*p.font, Width(rect), Height(rect));
            if (layout) {
                layout.PaintClipped(p, Point(rect.left, rect.top), fg);
                return;
            }
        }
        TextFormat *fmt = FormatOf(*p.font, role);
        if (wrap) p.TextWrapped(GetText(), rect, fmt, fg, false, true);
        else      p.Text(GetText(), rect, fmt, fg);
    }

    const wchar_t *AccessibleName() const override { return GetText().empty() ? nullptr : GetText().c_str(); }
    AccessibleRole DescribeRole() const override { return AccessibleRole::Text; }

    // **Words are not something the pointer can act on.** A line of text is a widget because the
    // arrangement and the screen reader both have to reach it, and the pointer is the one thing that
    // does not: a click on a label is a click on the page, so it is the page that takes the capture and
    // the page that the focus rule hears about. What is behind it is not covered up either -- see
    // Widget::Covers -- so a label over something is not in that thing's way.
    bool Covers(float, float) const override { return false; }

private:
    struct Measurement {
        TextFormat *format = nullptr;
        unsigned generation = 0;
        bool wrap = false;
        float width = 0, size = 0;
        std::wstring text;
        float lineHeight = 0;
    };
    mutable Measurement last_;

protected:
    TextLayout Paragraph(const Fonts &fonts, float width, float height) const {
        TextLayoutOptions options;
        options.wrap = wrap;
        options.height = height;
        options.align = align;
        options.centerVertically = !wrap;
        return TextLayout(fonts, FormatOf(fonts, role), GetText(), width, options);
    }
#ifdef _WIN32
    Microsoft::WRL::ComPtr<IDWriteTextLayout> MakeTextLayout(const Fonts &fonts, float width, float height) const {
        return Paragraph(fonts, width, height).Native();
    }
#endif
};

// A section heading: the line a group of cards is under.
//
// It carries the band above itself as part of its own height, which is what makes a page read like
// Windows Settings without the page knowing how far a heading sits below what came before it:
//
//     page->Add(new Card(...));               // rows, gap 4 apart
//     page->Add(new Heading(L"Advanced"));    // 24 above it, because a heading says so
//     page->Add(new Card(...));
//
// Nothing is drawn in the band: a heading is its own margin. The two numbers come from the spec and
// are fields because this is the one widget whose spacing belongs to it rather than to the layout
// around it -- a page that wants its headings tighter says so on the heading.
struct Heading : Widget {
private:
    detail::ControlText text_;
public:
    const std::wstring &GetText() const { return text_.Get(LanguageContext()); }
    void SetText(micula::Text value) {
        text_.Set(std::move(value));
        InvalidateLayout();
        Invalidate();
    }
    float band = Spec{}.headingTop;   // above the line, empty
    float line = Spec{}.headingH;     // the line's own height

    explicit Heading(micula::Text s) : text_(std::move(s)) {}

    micula::Want Measure(const Room &) const override {
        return micula::Want(Axis::Fill(), Axis::Content(band + line));
    }

    void Paint(const Painter &p) override {
        // The strong body format, not the subtitle: a heading names the group under it rather than
        // being a line of its own, and at the subtitle size it outweighed the card titles it was
        // grouping -- twice the measured weight of those words reads as the heading of a *page*,
        // which is what `PageTitle` is.
        p.Text(GetText(), { rect.left, rect.top + band, rect.right, rect.top + band + line },
               p.font->bodyStrong, p.pal->textPrimary);
    }

    // A heading is its own margin and a line of words: the pointer goes past it the same way it goes
    // past a label. See Label::Covers.
    bool Covers(float, float) const override { return false; }

    const wchar_t *AccessibleName() const override { return GetText().empty() ? nullptr : GetText().c_str(); }
    AccessibleRole DescribeRole() const override { return AccessibleRole::Text; }
};

// The page's own title: the one line at the top of a page, in the window's title size.
//
// `Heading` groups what is under it; this is what everything on the page is under. They are two
// widgets rather than one with a size on it because they are the two ends of a page's hierarchy and
// each is wrong for the other's job: a page title is a 44 DIP line with 8 above it, a heading is 30
// with 24 above it.
//
//     page->Add(new PageTitle(kPages[0].title));
//     page->Add(new Card(...));                  // rows, gap 4 apart
//     page->Add(new Heading(L"Advanced"));
struct PageTitle : Widget {
private:
    detail::ControlText text_;
public:
    const std::wstring &GetText() const { return text_.Get(LanguageContext()); }
    void SetText(micula::Text value) {
        text_.Set(std::move(value));
        InvalidateLayout();
        Invalidate();
    }
    float band = 8.0f;    // above the line, empty
    float line = 44.0f;   // the line's own height

    explicit PageTitle(micula::Text s) : text_(std::move(s)) {}

    micula::Want Measure(const Room &) const override {
        return micula::Want(Axis::Fill(), Axis::Content(band + line));
    }

    void Paint(const Painter &p) override {
        p.Text(GetText(), { rect.left, rect.top + band, rect.right, rect.top + band + line }, p.font->title,
               p.pal->textPrimary);
    }

    // Its own margin and a line of words, like a heading. See Label::Covers.
    bool Covers(float, float) const override { return false; }

    const wchar_t *AccessibleName() const override { return GetText().empty() ? nullptr : GetText().c_str(); }
    AccessibleRole DescribeRole() const override { return AccessibleRole::Text; }
};

}  // namespace micula
