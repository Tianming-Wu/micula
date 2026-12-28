#pragma once

#include "syntax_c.h"
#include "syntax_cpp.h"
#include "syntax_regex.h"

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
                const auto next = s.find_first_not_of(L" \t", i);
                const bool key = next != s.npos && s[next] == L':';
                line.SetToken(start, i-start, !closed ? SyntaxToken::Invalid :
                              key ? SyntaxToken::Property : SyntaxToken::String);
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
    if (name == L"hpp") return Cpp();
    for (std::wstring_view prefix : {L"cpp", L"c++", L"cxx"}) {
        if (name.compare(0, prefix.size(), prefix) != 0) continue;
        const auto tag = std::wstring_view(name).substr(prefix.size());
        if (tag.empty() || tag == L"latest") return Cpp();
        if (tag == L"11") return Cpp(CppStandard::Cpp11);
        if (tag == L"14") return Cpp(CppStandard::Cpp14);
        if (tag == L"17") return Cpp(CppStandard::Cpp17);
        if (tag == L"20") return Cpp(CppStandard::Cpp20);
        if (tag == L"23") return Cpp(CppStandard::Cpp23);
        if (tag == L"26") return Cpp(CppStandard::Cpp26);
        return nullptr;
    }
    if (name == L"c" || name == L"clatest") return C();
    if (name == L"c90" || name == L"c89") return C(CStandard::C90);
    if (name == L"c99") return C(CStandard::C99);
    if (name == L"c11") return C(CStandard::C11);
    if (name == L"c17" || name == L"c18") return C(CStandard::C17);
    if (name == L"c23") return C(CStandard::C23);
    if (name == L"regex" || name == L"regexp") return Regex();
    if (name == L"json") return Json();
    return nullptr;
}

} // namespace micula::Syntax
