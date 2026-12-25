#pragma once

#include "window.h"
#include <algorithm>
#include <cstring>
#include <string_view>

namespace micula::detail {

inline size_t TextHit(IDWriteTextLayout *layout, float x, float y, size_t size) {
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS m{};
    if (!layout || FAILED(layout->HitTestPoint(x, y, &trailing, &inside, &m))) return 0;
    return (std::min)(size, size_t(m.textPosition) + (trailing ? m.length : 0));
}

struct TextSelection {
    size_t anchor = 0, end = 0;
    size_t First() const { return (std::min)(anchor, end); }
    size_t Last() const { return (std::max)(anchor, end); }
    bool Empty() const { return anchor == end; }

    void Paint(const Painter &p, IDWriteTextLayout *layout, PointF origin) const {
        if (!layout || Empty()) return;
        UINT32 count = 0;
        layout->HitTestTextRange(UINT32(First()), UINT32(Last() - First()), origin.x, origin.y,
                                 nullptr, 0, &count);
        if (!count) return;
        std::vector<DWRITE_HIT_TEST_METRICS> boxes(count);
        if (FAILED(layout->HitTestTextRange(UINT32(First()), UINT32(Last() - First()), origin.x, origin.y,
                                            boxes.data(), count, &count))) return;
        const auto color = Fade(p.pal->accent, p.pal->dark ? .42f : .25f);
        for (const auto &b : boxes)
            p.Fill(Rect(b.left, b.top, (std::max)(b.width, 2.f), b.height), color);
    }
};

inline std::wstring EscapeHtml(std::wstring_view s, bool breaks = false) {
    std::wstring out;
    for (auto c : s) {
        switch (c) {
        case L'&': out += L"&amp;"; break;
        case L'<': out += L"&lt;"; break;
        case L'>': out += L"&gt;"; break;
        case L'\n': out += breaks ? L"<br>" : L"\n"; break;
        default: out += c;
        }
    }
    return out;
}

inline std::string SelectionUtf8(std::wstring_view s) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    std::string bytes(n, 0);
    if (n) WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), bytes.data(), n, nullptr, nullptr);
    return bytes;
}

// CF_HTML offsets count UTF-8 bytes from the beginning of the fixed-width header.
inline std::string ClipboardHtml(std::wstring_view fragment) {
    std::string header = "Version:1.0\r\nStartHTML:0000000000\r\nEndHTML:0000000000\r\n"
                         "StartFragment:0000000000\r\nEndFragment:0000000000\r\n";
    const std::string before = "<html><body><!--StartFragment-->";
    const std::string after = "<!--EndFragment--></body></html>";
    const auto html = SelectionUtf8(fragment);
    auto offset = [&](const char *name, size_t value) {
        const auto digits = std::to_string(value);
        header.replace(header.find(name) + std::strlen(name) + 10 - digits.size(), digits.size(), digits);
    };
    const auto start = header.size() + before.size();
    offset("StartHTML:", header.size());
    offset("EndHTML:", start + html.size() + after.size());
    offset("StartFragment:", start);
    offset("EndFragment:", start + html.size());
    return header + before + html + after;
}

inline HGLOBAL SelectionMemory(const void *bytes, size_t size) {
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!h) return nullptr;
    if (auto *p = GlobalLock(h)) {
        std::memcpy(p, bytes, size);
        GlobalUnlock(h);
        return h;
    }
    GlobalFree(h);
    return nullptr;
}

inline bool CopyFormatted(HWND owner, std::wstring_view text, std::wstring_view html,
                          std::wstring_view markdown = {}) {
    if (!owner || text.empty()) return false;
    std::wstring plain;
    for (auto c : text) {
        if (c == L'\n' && (plain.empty() || plain.back() != L'\r')) plain += L'\r';
        plain += c;
    }
    const auto rich = html.empty() ? std::string{} : ClipboardHtml(html);
    const auto md = SelectionUtf8(markdown);
    const auto data = SelectionMemory(plain.c_str(), (plain.size() + 1) * sizeof(wchar_t));
    if (!data) return false;
    bool ok = false;
    if (OpenClipboard(owner)) {
        if (EmptyClipboard()) {
            auto publish = [](const wchar_t *name, const std::string &bytes) {
                if (bytes.empty()) return;
                if (auto format = RegisterClipboardFormatW(name))
                    if (auto h = SelectionMemory(bytes.c_str(), bytes.size() + 1))
                        if (!SetClipboardData(format, h)) GlobalFree(h);
            };
            publish(L"HTML Format", rich);
            publish(L"text/markdown", md);
            ok = SetClipboardData(CF_UNICODETEXT, data) != nullptr;
        }
        CloseClipboard();
    }
    if (!ok) GlobalFree(data);
    return ok;
}

} // namespace micula::detail
