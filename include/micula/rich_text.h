#pragma once

#include "markup_tags.h"
#include "text_style.h"
#include <vector>

namespace micula {

inline std::wstring EscapeMarkup(std::wstring_view text) {
    std::wstring out;
    for (auto c : text) {
        if (c == L'<') out += L"&lt;";
        else if (c == L'>') out += L"&gt;";
        else if (c == L'&') out += L"&amp;";
        else if (c == L'"') out += L"&quot;";
        else if (c == L'\'') out += L"&apos;";
        else out += c;
    }
    return out;
}

namespace detail {
inline std::optional<TextColor> MarkupColor(std::wstring_view value) {
    using R = TextColorRole;
    if (value == L"primary") return R::Primary;
    if (value == L"secondary") return R::Secondary;
    if (value == L"disabled") return R::Disabled;
    if (value == L"accent") return R::Accent;
    if (value == L"error") return R::Error;
    if (value == L"warning") return R::Warning;
    if (value == L"success") return R::Success;
    if ((value.size() != 7 && value.size() != 9) || value.front() != L'#') return {};
    unsigned n = 0;
    for (auto c : value.substr(1)) {
        n <<= 4;
        if (c >= L'0' && c <= L'9') n += c - L'0';
        else if (c >= L'a' && c <= L'f') n += c - L'a' + 10;
        else if (c >= L'A' && c <= L'F') n += c - L'A' + 10;
        else return {};
    }
    return value.size() == 7 ? Rgb(n) : Rgb(n >> 8, float(n & 255) / 255);
}
} // namespace detail

struct RichText {
    std::wstring text;
    std::vector<TextSpan> spans;

    RichText &Append(std::wstring_view value) {
        text.append(value);
        return *this;
    }
    RichText &Append(std::wstring_view value, TextStyle style) {
        if (!value.empty()) spans.emplace_back(text.size(), value.size(), std::move(style));
        return Append(value);
    }
    RichText &Separator() {
        spans.push_back(TextSpan::Separator(text.size()));
        text += L'\u00b7';
        return *this;
    }
    RichText &Bold(std::wstring_view value) { return Append(value, TextStyle::Bold()); }
    RichText &Color(std::wstring_view value, TextColor color) { return Append(value, TextStyle::Color(color)); }

    static RichText FromMarkup(std::wstring_view input) {
        RichText result;
        std::vector<std::pair<std::wstring_view, size_t>> stack;
        auto literal = [&] { RichText plain; plain.Append(input); return plain; };
        auto rest = input;
        while (!rest.empty()) {
            const auto pos = rest.find(L'<');
            detail::AppendDecoded(result.text, rest.substr(0, pos));
            if (pos == rest.npos) break;
            rest.remove_prefix(pos);
            const auto tag = detail::HtmlTag::Read(rest);
            if (!tag.size) return literal();
            rest.remove_prefix(tag.size);
            const auto name = tag.name;
            if (tag.closing) {
                if (stack.empty() || stack.back().first != name) return literal();
                auto &span = result.spans[stack.back().second];
                span.len = result.text.size() - span.at;
                stack.pop_back();
                continue;
            }
            if (name == L"sep") { result.Separator(); continue; }
            if (name == L"br") { result.text += L'\n'; continue; }
            TextStyle style;
            if (name == L"b" || name == L"strong") style.bold = true;
            else if (name == L"i" || name == L"em") style.italic = true;
            else if (name == L"u") style.underline = true;
            else if (name == L"s" || name == L"del") style.strike = true;
            else if (name == L"code") style.code = true;
            else if (name == L"mark") style.background = Rgb(0xffc000, .35f);
            else if (name == L"span") {
                style.family = tag.font;
                if (!tag.fontSize.empty()) {
                    unsigned size = 0;
                    for (auto digit : tag.fontSize) {
                        if (digit < L'0' || digit > L'9' || size > 10000) return literal();
                        size = size * 10 + digit - L'0';
                    }
                    if (!size || size > 10000) return literal();
                    style.size = float(size);
                }
                style.foreground = detail::MarkupColor(tag.color);
                style.background = detail::MarkupColor(tag.background);
                if ((!tag.color.empty() && !style.foreground) ||
                    (!tag.background.empty() && !style.background)) return literal();
            } else return literal();
            stack.emplace_back(name, result.spans.size());
            result.spans.emplace_back(result.text.size(), 0, std::move(style));
        }
        if (!stack.empty()) return literal();
        return result;
    }
};

} // namespace micula
