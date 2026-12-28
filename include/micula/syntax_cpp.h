#pragma once

#include "syntax_highlighter.h"

namespace micula::Syntax {

namespace cpp {
inline constexpr std::wstring_view keywords =
    L"alignas alignof and and_eq asm auto bitand bitor break case catch class compl concept const "
    L"consteval constexpr constinit const_cast continue co_await co_return co_yield decltype default "
    L"delete do dynamic_cast else enum explicit export extern for friend goto if inline mutable "
    L"namespace new noexcept not not_eq operator or or_eq private protected public register "
    L"reinterpret_cast requires return sizeof static static_assert static_cast struct switch "
    L"template this thread_local throw try typedef typeid typename union using virtual volatile "
    L"while xor xor_eq override final import module";
inline constexpr std::wstring_view types =
    L"bool char char8_t char16_t char32_t double float int long short signed unsigned void wchar_t";
inline bool Contains(std::wstring_view words, std::wstring_view word) {
    for (size_t i = words.find(word); i != words.npos; i = words.find(word, i+1))
        if ((!i || words[i-1] == L' ') && (i+word.size() == words.size() || words[i+word.size()] == L' '))
            return true;
    return false;
}
inline bool Digit(wchar_t c) { return c >= L'0' && c <= L'9'; }
inline bool Letter(wchar_t c) {
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || c == L'_' || c >= 128;
}

inline void Highlight(SyntaxBlock &block) {
    using T = SyntaxToken;
    const auto s = block.text;
    const size_t first = s.find_first_not_of(L" \t");
    for (size_t i = 0; i < s.size();) {
        const auto start = i;
        const auto c = s[i];
        if (block.state == 1 || s.substr(i,2) == L"/*") {
            const auto end = s.find(L"*/", i + (block.state ? 0 : 2));
            block.state = end == s.npos;
            i = block.state ? s.size() : end + 2;
            block.SetToken(start, i-start, T::Comment);
        } else if (s.substr(i,2) == L"//") {
            block.SetToken(i, s.size()-i, T::Comment);
            break;
        } else if (c == L'#' && i == first) {
            ++i;
            while (i < s.size() && (s[i] == L' ' || s[i] == L'\t')) ++i;
            while (i < s.size() && Letter(s[i])) ++i;
            block.SetToken(start, i-start, T::Preprocessor);
        } else if (c == L'"' || c == L'\'') {
            ++i;
            while (i < s.size()) {
                auto ch = s[i++];
                if (ch == c) break;
                if (ch == L'\\' && i < s.size()) ++i;
            }
            block.SetToken(start, i-start, T::String);
        } else if (Digit(c) || (c == L'.' && i+1 < s.size() && Digit(s[i+1]))) {
            ++i;
            while (i < s.size()) {
                const auto ch = s[i];
                if (!(Digit(ch) || Letter(ch) || ch == L'.' || ch == L'\'' ||
                      ((ch == L'+' || ch == L'-') && std::wstring_view(L"eEpP").find(s[i-1]) != s.npos))) break;
                ++i;
            }
            block.SetToken(start, i-start, T::Number);
        } else if (Letter(c)) {
            while (i < s.size() && (Letter(s[i]) || Digit(s[i]))) ++i;
            auto word = s.substr(start, i-start);
            if (Contains(types, word)) block.SetToken(start, word.size(), T::Type);
            else if (Contains(keywords, word)) block.SetToken(start, word.size(), T::Keyword);
            else if (Contains(L"true false nullptr", word)) block.SetToken(start, word.size(), T::Literal);
            else if (i < s.size() && s[i] == L'(') block.SetToken(start, word.size(), T::Function);
        } else ++i;
    }
}
} // namespace cpp

inline SyntaxRules Cpp() {
    static const auto rules = std::make_shared<const RuleHighlighter>(cpp::Highlight);
    return rules;
}

} // namespace micula::Syntax
