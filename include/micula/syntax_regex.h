#pragma once

#include "syntax_highlighter.h"

namespace micula::Syntax {

namespace regex_detail {
using View = std::wstring_view;
using T = SyntaxToken;

inline bool Digit(wchar_t c) { return c >= L'0' && c <= L'9'; }
inline bool Hex(wchar_t c) {
    return Digit(c) || (c >= L'a' && c <= L'f') || (c >= L'A' && c <= L'F');
}
inline bool Name(wchar_t c) {
    return Digit(c) || (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
           c == L'_' || c >= 128;
}

inline size_t Escape(SyntaxBlock &line, size_t start, bool inClass) {
    const auto s = line.text;
    if (start+1 == s.size()) {
        line.SetToken(start, 1, T::Invalid);
        return s.size();
    }
    const auto c = s[start+1];
    size_t i = start+2;
    auto token = T::Escape;
    if (!inClass && c == L'Q') {
        const auto end = s.find(L"\\E", i);
        line.SetToken(start, 2, T::Escape);
        if (end == s.npos) return s.size();
        line.SetToken(end, 2, T::Escape);
        return end+2;
    }
    if (!inClass && View(L"AbBGZz").find(c) != s.npos) token = T::Anchor;
    else if (!inClass && Digit(c) && c != L'0') {
        while (i < s.size() && Digit(s[i])) ++i;
        token = T::Backreference;
    } else if (!inClass && (c == L'k' || c == L'g') && i < s.size() &&
               View(L"<{'").find(s[i]) != s.npos) {
        const wchar_t close = s[i] == L'<' ? L'>' : s[i] == L'{' ? L'}' : L'\'';
        const size_t name = ++i;
        while (i < s.size() && Name(s[i])) ++i;
        if (i > name && i < s.size() && s[i] == close) { ++i; token = T::Backreference; }
        else token = T::Invalid;
    } else if (View(L"pPxu").find(c) != s.npos && i < s.size() && s[i] == L'{') {
        const size_t body = ++i;
        const bool property = c == L'p' || c == L'P';
        while (i < s.size() && (property ? Name(s[i]) || s[i] == L'=' : Hex(s[i]))) ++i;
        if (i > body && i < s.size() && s[i] == L'}') ++i;
        else token = T::Invalid;
    } else if (c == L'x' || c == L'u' || c == L'U') {
        const size_t digits = c == L'x' ? 2 : c == L'u' ? 4 : 8;
        while (i < s.size() && i-start-2 < digits && Hex(s[i])) ++i;
        if (i-start-2 != digits) token = T::Invalid;
    } else if (c >= 0xd800 && c <= 0xdbff && i < s.size() && s[i] >= 0xdc00 && s[i] <= 0xdfff) ++i;
    line.SetToken(start, i-start, token);
    return i;
}

inline size_t Group(SyntaxBlock &line, size_t start) {
    const auto s = line.text;
    auto rest = s.substr(start);
    size_t i = start+1;
    if (rest.substr(0,2) == L"(?") {
        ++i;
        const auto prefix = rest.substr(0,3);
        if (prefix == L"(?#") {
            const auto end = s.find(L')', i+1);
            i = end == s.npos ? s.size() : end+1;
            line.SetToken(start, i-start, T::Comment);
            return i;
        }
        if (rest.substr(0,4) == L"(?<=" || rest.substr(0,4) == L"(?<!") i += 2;
        else if (rest.substr(0,4) == L"(?P=") {
            i += 2;
            while (i < s.size() && Name(s[i])) ++i;
            if (i < s.size() && s[i] == L')') ++i;
            line.SetToken(start, i-start, T::Backreference);
            return i;
        } else if (prefix == L"(?<" || prefix == L"(?'" || rest.substr(0,4) == L"(?P<") {
            i += prefix == L"(?P" ? 2 : 1;
            line.SetToken(start, i-start, T::Group);
            const size_t name = i;
            while (i < s.size() && Name(s[i])) ++i;
            line.SetToken(name, i-name, T::GroupName);
            if (i < s.size() && s[i] == (prefix == L"(?'" ? L'\'' : L'>'))
                line.SetToken(i++, 1, T::Group);
            return i;
        } else if (i < s.size() && View(L":=!>|").find(s[i]) != s.npos) ++i;
        else {
            while (i < s.size() && View(L"aimnsuxU-").find(s[i]) != s.npos) ++i;
            if (i < s.size() && (s[i] == L':' || s[i] == L')')) ++i;
        }
    }
    line.SetToken(start, i-start, T::Group);
    return i;
}

// Consume a complete count only. Incomplete braces remain ordinary text while typing.
inline size_t Quantifier(View s, size_t start) {
    size_t i = start+1;
    if (s[start] == L'{') {
        if (i == s.size() || !Digit(s[i])) return start;
        while (i < s.size() && Digit(s[i])) ++i;
        if (i < s.size() && s[i] == L',') {
            ++i;
            while (i < s.size() && Digit(s[i])) ++i;
        }
        if (i == s.size() || s[i] != L'}') return start;
        ++i;
    }
    if (i < s.size() && (s[i] == L'?' || s[i] == L'+')) ++i;
    return i;
}

inline void Highlight(SyntaxBlock &line) {
    const auto s = line.text;
    line.state = 0;
    line.continuation.reset();
    for (size_t i = 0; i < s.size();) {
        const auto c = s[i];
        if (c == L'\\') i = Escape(line, i, false);
        else if (c == L'(') i = Group(line, i);
        else if (c == L'[') {
            size_t run = i++;
            while (i < s.size()) {
                if (s[i] == L'\\') {
                    line.SetToken(run, i-run, T::CharacterClass);
                    run = i = Escape(line, i, true);
                } else if (s[i++] == L']') break;
            }
            line.SetToken(run, i-run, T::CharacterClass);
        } else if (View(L"*+?{").find(c) != s.npos) {
            const auto end = Quantifier(s, i);
            if (end == i) { ++i; continue; }
            line.SetToken(i, end-i, T::Quantifier);
            i = end;
        } else {
            if (c == L')') line.SetToken(i, 1, T::Group);
            else if (c == L'^' || c == L'$') line.SetToken(i, 1, T::Anchor);
            else if (c == L'|' || c == L'.') line.SetToken(i, 1, T::Operator);
            ++i;
        }
    }
}
} // namespace regex_detail

// Scan pattern text only. Never compile a regex or match against user input.
inline SyntaxRules Regex() {
    static const auto rules = std::make_shared<const RuleHighlighter>(regex_detail::Highlight);
    return rules;
}

} // namespace micula::Syntax
