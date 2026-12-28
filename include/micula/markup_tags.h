#pragma once

#include <cwctype>
#include <string>
#include <string_view>

namespace micula::detail {

// Only a small set of tags has rendering semantics. Attribute values are
// data for the image resolver, never instructions to navigate or execute.
struct HtmlTag {
    std::wstring_view name, alt, src, media, srcset, width, id, href, color, background, font, fontSize;
    size_t size = 0;
    bool closing = false;

    static HtmlTag Read(std::wstring_view input) {
        if (input.size() < 3 || input.front() != L'<') return {};
        HtmlTag tag;
        size_t i = 1;
        if (input[i] == L'/') { tag.closing = true; ++i; }
        auto word = [&]() {
            const auto start = i;
            while (i < input.size() && ((input[i] >= L'a' && input[i] <= L'z') || input[i] == L'-')) ++i;
            return input.substr(start, i - start);
        };
        auto spaces = [&] { while (i < input.size() && iswspace(input[i])) ++i; };
        tag.name = word();
        if (tag.name.empty()) return {};
        for (;;) {
            spaces();
            if (input.substr(i, 2) == L"/>") ++i;
            if (i >= input.size()) return {};
            if (input[i] == L'>') { tag.size = i + 1; return tag; }
            const auto key = word();
            if (key.empty()) return {};
            spaces();
            if (i >= input.size() || input[i++] != L'=') return {};
            spaces();
            if (i >= input.size() || (input[i] != L'"' && input[i] != L'\'')) return {};
            const wchar_t quote = input[i++];
            const auto end = input.find(quote, i);
            if (end == input.npos) return {};
            const auto value = input.substr(i, end - i);
            i = end + 1;
            if (key == L"id" || key == L"name") tag.id = value;
            if (key == L"font") tag.font = value;
            if (key == L"size") tag.fontSize = value;
            if (key == L"color") tag.color = value;
            if (key == L"background") tag.background = value;
            if (key == L"href") tag.href = value;
            if (key == L"src") tag.src = value;
            if (key == L"alt") tag.alt = value;
            if (key == L"media") tag.media = value;
            if (key == L"srcset") tag.srcset = value;
            if (key == L"width") tag.width = value;
        }
    }

    float WidthHint() const {
        float n = 0;
        for (auto ch : width) {
            if (ch < L'0' || ch > L'9' || n > 100000) return 0;
            n = n * 10 + float(ch - L'0');
        }
        return n;
    }
};

inline void AppendDecoded(std::wstring &out, std::wstring_view s) {
    while (!s.empty()) {
        auto amp = s.find(L'&');
        out.append(s.substr(0, amp));
        if (amp == s.npos) break;
        s.remove_prefix(amp + 1);
        const auto end = s.substr(0, 12).find(L';');
        if (end == s.npos) { out += L'&'; continue; }
        auto entity = s.substr(0, end);
        unsigned cp = 0;
        if (entity == L"amp") cp = '&';
        else if (entity == L"lt") cp = '<';
        else if (entity == L"gt") cp = '>';
        else if (entity == L"quot") cp = '"';
        else if (entity == L"apos") cp = 39;
        else if (entity == L"nbsp") cp = 160;
        else if (!entity.empty() && entity.front() == L'#') {
            entity.remove_prefix(1);
            const bool hex = !entity.empty() && (entity.front() == L'x' || entity.front() == L'X');
            if (hex) entity.remove_prefix(1);
            for (auto ch : entity) {
                unsigned d = ch >= '0' && ch <= '9' ? ch - '0' :
                    hex && ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 :
                    hex && ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : 16;
                if (d == 16) { cp = 0; break; }
                cp = cp * (hex ? 16 : 10) + d;
                if (cp > 0x10ffff) break;
            }
        }
        if (!cp || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) { out += L'&'; continue; }
        if (cp < 0x10000) out += wchar_t(cp);
        else {
            cp -= 0x10000;
            out += wchar_t(0xd800 + (cp >> 10));
            out += wchar_t(0xdc00 + (cp & 1023));
        }
        s.remove_prefix(end + 1);
    }
}

} // namespace micula::detail
