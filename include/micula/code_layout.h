#pragma once

#include "syntax_paint.h"
#include "text_selection.h"

namespace micula::detail {

// Group complete logical lines so wrapping never crosses a layout boundary.
// Keep exact extents for all groups but bound the number of live DWrite objects.
class CodeLayout {
    static constexpr size_t groupLines = 32, residentLimit = 8;
    struct Group {
        size_t at, length, consumed;
        float top = 0, width = 0, height = 0;
        TextLayout layout;
        bool bound = false;
        ID2D1DeviceContext *target = nullptr;
    };
    std::vector<Group> groups_;
    std::vector<size_t> recent_;
    std::wstring text_;
    TextFormat *font_ = nullptr;
    unsigned generation_ = 0;
    float wrapWidth_ = 0, multiple_ = 0;

    TextLayout Shape(const Fonts &fonts, const Group &group) const {
        TextLayoutOptions options;
        options.wrap = wrapWidth_ > 0;
        options.lineHeight = multiple_;
        return TextLayout(fonts, font_, text_.substr(group.at, group.length),
                          options.wrap ? wrapWidth_ : 100000.f, options);
    }
    Group &Access(const Fonts &fonts, size_t index) {
        auto &group = groups_[index];
        if (!group.layout) {
            group.layout = Shape(fonts, group);
            group.bound = false;
        }
        auto it = std::find(recent_.begin(), recent_.end(), index);
        if (it != recent_.end()) recent_.erase(it);
        recent_.push_back(index);
        if (recent_.size() > residentLimit) {
            groups_[recent_.front()].layout = {};
            recent_.erase(recent_.begin());
        }
        return group;
    }
    size_t Index(float y) const {
        const auto it = std::lower_bound(groups_.begin(), groups_.end(), y,
            [](const Group &g, float pos) { return g.top + g.height <= pos; });
        return size_t(it - groups_.begin());
    }
    static bool Boundary(std::wstring_view s, size_t i) {
        return !i || s[i-1] == L'\n' || (s[i-1] == L'\r' && (i == s.size() || s[i] != L'\n'));
    }

public:
    float width = 0, height = 0;
    size_t ResidentCount() const { return recent_.size(); }
    size_t GroupCount() const { return groups_.size(); }

    bool Matches(const Fonts &fonts, float wrapWidth, float multiple) const {
        return font_ == fonts.mono && generation_ == fonts.formatGeneration &&
               wrapWidth_ == wrapWidth && multiple_ == multiple;
    }
    void ClearSyntax() {
        for (auto index : recent_) {
            auto &g = groups_[index];
            if (g.layout) g.layout.Native()->SetDrawingEffect(nullptr, {0, UINT32(g.length)});
            g.bound = false;
        }
    }

    // Return the number of groups measured. A text change can invalidate
    // colors even on reused groups if an earlier line opens a comment.
    size_t Update(const Fonts &fonts, const std::wstring &text, float wrapWidth, float multiple) {
        const bool compatible = Matches(fonts, wrapWidth, multiple);
        if (compatible && text_ == text) return 0;
        ClearSyntax();
        font_ = fonts.mono;
        generation_ = fonts.formatGeneration;
        wrapWidth_ = wrapWidth;
        multiple_ = multiple;
        size_t first = 0, last = groups_.size(), start = 0, stop = text.size();
        if (compatible) {
            // Rebuild the old last group on append so small appends coalesce.
            while (first+1 < last) {
                const auto &g = groups_[first];
                if (g.at+g.consumed >= text.size() || !Boundary(text, g.at+g.consumed) ||
                    text.compare(g.at, g.consumed, text_, g.at, g.consumed)) break;
                start += g.consumed;
                ++first;
            }
            while (last > first) {
                const auto &g = groups_[last-1];
                if (g.consumed > stop-start) break;
                const size_t at = stop-g.consumed;
                if (!Boundary(text, at) || text.compare(at, g.consumed, text_, g.at, g.consumed)) break;
                stop = at;
                --last;
            }
        }

        std::vector<Group> next;
        next.reserve(groups_.size());
        for (size_t n = 0; n < first; ++n) next.push_back(std::move(groups_[n]));
        while (start < stop) {
            size_t end = start, visible = start;
            for (size_t line = 0; line < groupLines && end < stop; ++line) {
                visible = text.find_first_of(L"\r\n", end);
                if (visible == text.npos) { end = stop; break; }
                end = visible+1;
                if (text[visible] == L'\r' && end < stop && text[end] == L'\n') ++end;
            }
            // Omit the boundary newline to avoid an extra empty visual line.
            // A final newline at EOF does create an empty line.
            const auto length = (end == text.size() ? end : visible) - start;
            next.push_back({start, length, end-start});
            start = end;
        }
        const size_t changed = next.size()-first;
        for (size_t n = last; n < groups_.size(); ++n) {
            auto &g = groups_[n];
            g.at = start;
            start += g.consumed;
            next.push_back(std::move(g));
        }
        groups_.swap(next);
        text_ = text;
        recent_.clear();
        width = height = 0;
        for (size_t index = 0; index < groups_.size(); ++index) {
            auto &g = groups_[index];
            g.top = height;
            if (index >= first && index < first+changed) {
                auto layout = Shape(fonts, g);
                auto extent = layout.Extent(true);
                g.width = extent.width;
                g.height = extent.height;
                if (recent_.size() < residentLimit) g.layout = std::move(layout);
            }
            if (g.layout) {
                if (recent_.size() < residentLimit) recent_.push_back(index);
                else g.layout = {};
            }
            height += g.height;
            width = (std::max)(width, g.width);
        }
        return changed;
    }

    size_t Hit(const Fonts &fonts, float x, float y) {
        if (groups_.empty()) return 0;
        auto &group = Access(fonts, (std::min)(Index(y), groups_.size()-1));
        return group.at + TextHit(group.layout, x, y-group.top, group.length);
    }

    void Paint(const Painter &p, PointF origin, const TextSelection &selection, SyntaxPaint &syntax) {
        const auto m = p.Save();
        const bool translation = m._11 == 1 && m._22 == 1 && !m._12 && !m._21;
        const float top = translation ? p.clipBounds.top-m._32-origin.y : 0;
        const float bottom = translation ? p.clipBounds.bottom-m._32-origin.y : height;
        for (size_t i = Index(top); i < groups_.size() && groups_[i].top < bottom; ++i) {
            auto &g = Access(*p.font, i);
            if (!g.layout) continue;
            if (g.target != p.rt) { g.bound = false; g.target = p.rt; }
            syntax.PaintRange(p, g.bound, g.layout, g.at, g.at+g.length);
            const auto pos = Point(origin.x, origin.y+g.top);
            auto local = [&](size_t at) { return at <= g.at ? size_t(0) : (std::min)(at-g.at, g.length); };
            TextSelection{local(selection.anchor), local(selection.end)}.Paint(p, g.layout, pos);
            g.layout.Paint(p, pos, p.pal->textPrimary);
        }
    }
};

} // namespace micula::detail
