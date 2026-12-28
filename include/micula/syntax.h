#pragma once

#include "syntax_cpp.h"

namespace micula::Syntax {

inline SyntaxRules Json() {
    static const auto rules = std::make_shared<const RuleHighlighter>([](SyntaxBlock &line) {
        const auto s = line.text;
        for (size_t i = 0; i < s.size();) {
            const size_t start = i;
            const auto c = s[i++];
            if (c == L'"') {
                bool closed = false;
                while (i < s.size()) {
                    const auto next = s[i++];
                    if (next == L'"') { closed = true; break; }
                    if (next == L'\\' && i < s.size()) ++i;
                }
                line.SetToken(start, i-start, closed ? SyntaxToken::String : SyntaxToken::Invalid);
            } else if (c == L'-' || (c >= L'0' && c <= L'9')) {
                while (i < s.size() && std::wstring_view(L"0123456789.eE+-").find(s[i]) != s.npos) ++i;
                line.SetToken(start, i-start, SyntaxToken::Number);
            } else if (c >= L'a' && c <= L'z') {
                while (i < s.size() && s[i] >= L'a' && s[i] <= L'z') ++i;
                const auto word = s.substr(start, i-start);
                line.SetToken(start, i-start, word == L"true" || word == L"false" || word == L"null"
                    ? SyntaxToken::Literal : SyntaxToken::Invalid);
            }
        }
    });
    return rules;
}

inline SyntaxRules ForLanguage(std::wstring_view info) {
    auto name = std::wstring(info.substr(0, info.find_first_of(L" \t")));
    for (auto &c : name) if (c >= L'A' && c <= L'Z') c += L'a' - L'A';
    if (name == L"cpp" || name == L"c++" || name == L"cxx" || name == L"hpp") return Cpp();
    if (name == L"json") return Json();
    return nullptr;
}

} // namespace micula::Syntax
