#pragma once

#include "syntax_highlighter.h"

namespace micula::Syntax {

enum class CppStandard { Cpp11, Cpp14, Cpp17, Cpp20, Cpp23, Cpp26, Latest = Cpp26 };
enum class CStandard { C90, C99, C11, C17, C23, Latest = C23 };

namespace c_family {

using T = SyntaxToken;
using View = std::wstring_view;

inline bool Contains(View words, View word) {
    if (word.empty()) return false;
    for (size_t i = words.find(word); i != words.npos; i = words.find(word, i+1))
        if ((!i || words[i-1] == L' ') && (i+word.size() == words.size() || words[i+word.size()] == L' '))
            return true;
    return false;
}
inline bool Digit(wchar_t c) { return c >= L'0' && c <= L'9'; }
inline bool Letter(wchar_t c) {
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || c == L'_' || c >= 128;
}
inline size_t Skip(View s, size_t i) {
    while (i < s.size() && (s[i] == L' ' || s[i] == L'\t' || s[i] == L'\v' || s[i] == L'\f')) ++i;
    return i;
}

class Scanner final : public SyntaxHighlighter {
    const bool cpp;
    const unsigned year;
    bool Modern() const { return year >= 2023; }
    bool Embed() const { return cpp ? year >= 2026 : Modern(); }

    bool Directive(View word) const {
        return Contains(L"define undef include if ifdef ifndef elif else endif line error pragma", word) ||
               (Modern() && Contains(L"warning elifdef elifndef", word)) ||
               (Embed() && word == L"embed");
    }

    // Contextual names are legal variables. Only recognize common declaration positions.
    bool Context(View word, View before, View after) const {
        if (!cpp) return false;
        if (year >= 2020 && (word == L"module" || word == L"import"))
            return (before.empty() || before == L"export") && !after.empty() &&
                (Letter(after.front()) || View(L":<\";").find(after.front()) != View::npos);
        if (word == L"override" || word == L"final") {
            if (word == L"final" && (before.substr(0,6) == L"class " || before.substr(0,7) == L"struct "))
                return !after.empty() && (after.front() == L'{' || after.front() == L':');
            return !before.empty() && (before.back() == L')' || before.back() == L']' ||
                Contains(L"const volatile noexcept override final", before.substr(before.find_last_of(L" \t")+1)));
        }
        if (year >= 2026 && (word == L"pre" || word == L"post"))
            return !after.empty() && after.front() == L'(' &&
                   (before.empty() || before.back() == L')' || before == L"const" || before == L"noexcept");
        return false;
    }

    T Classify(View word, View before, View after) const {
        if (Contains(L"char double float int long short signed unsigned void", word)) return T::Type;
        if (Contains(L"break case continue default do else for goto if return switch while", word))
            return T::ControlFlow;
        if (Contains(L"auto const enum extern register sizeof static struct typedef union volatile", word))
            return T::Keyword;
        if ((cpp || Modern()) && Contains(L"true false nullptr", word)) return T::Literal;
        if (cpp) {
            if (Contains(L"bool char16_t char32_t wchar_t", word) || (year >= 2020 && word == L"char8_t"))
                return T::Type;
            if (Contains(L"catch delete new operator throw try using", word) ||
                (year >= 2020 && Contains(L"co_await co_return co_yield", word))) return T::ControlFlow;
            if (Contains(L"alignas alignof and and_eq asm bitand bitor class compl constexpr const_cast "
                         L"decltype dynamic_cast explicit export friend inline mutable "
                         L"namespace noexcept not not_eq or or_eq private protected public "
                         L"reinterpret_cast static_assert static_cast template this thread_local "
                         L"typeid typename virtual xor xor_eq", word) ||
                (year >= 2020 && Contains(L"concept consteval constinit requires", word)) ||
                (year >= 2026 && word == L"contract_assert") || Context(word, before, after)) return T::Keyword;
            if ((year >= 2017 && word == L"__has_include") ||
                (year >= 2020 && word == L"__has_cpp_attribute")) return T::Preprocessor;
        } else {
            if (year >= 1999 && Contains(L"_Bool _Complex _Imaginary", word)) return T::Type;
            if (year >= 1999 && Contains(L"inline restrict", word)) return T::Keyword;
            if (year >= 1999 && word == L"_Pragma") return T::Preprocessor;
            if (year >= 2011 && Contains(L"_Alignas _Alignof _Atomic _Generic _Noreturn _Static_assert _Thread_local", word))
                return T::Keyword;
            if (Modern() && Contains(L"bool _BitInt _Decimal32 _Decimal64 _Decimal128", word)) return T::Type;
            if (Modern() && Contains(L"alignas alignof constexpr static_assert thread_local typeof typeof_unqual", word))
                return T::Keyword;
            if (Modern() && Contains(L"__has_include __has_c_attribute", word)) return T::Preprocessor;
        }
        if (Embed() && word == L"__has_embed") return T::Preprocessor;
        if (!after.empty() && after.front() == L'(') return T::Function;

        // Lexical hints only. No symbol table or cross-line name resolution.
        size_t previousStart = before.size();
        while (previousStart && Letter(before[previousStart-1])) --previousStart;
        const auto previous = before.substr(previousStart);
        if (Contains(L"struct enum union", previous) ||
            (cpp && (Contains(L"class namespace typename", previous) || after.substr(0,2) == L"::" ||
                     (before.size() >= 2 && before.substr(before.size()-2) == L"::" &&
                      !after.empty() && (after.front() == L'<' || Letter(after.front()))))))
            return T::TypeName;
        if (word.front() >= L'A' && word.front() <= L'Z') {
            if (word.find(L'_') != word.npos && word.find_first_of(L"abcdefghijklmnopqrstuvwxyz") == word.npos)
                return T::Constant;
            return T::TypeName;
        }
        return T::Identifier;
    }

    enum State { Normal, Comment, LineComment, Raw, String, Character };

    bool Quoted(SyntaxBlock &b, size_t &i) const {
        const auto s = b.text;
        const size_t start = i;
        if (b.state == Normal) {
            size_t q = i;
            if ((cpp || year >= 2011) && s.substr(q,2) == L"u8") q += 2;
            else if (s[q] == L'L' || ((cpp || year >= 2011) && (s[q] == L'u' || s[q] == L'U'))) ++q;
            if (cpp && s.substr(q,2) == L"R\"") {
                auto open = s.substr(q+2, 17).find_first_of(L"()\\ \t\v\f");
                if (open == s.npos || s[q+2+open] != L'(') return false;
                b.continuation = std::make_shared<const std::wstring>(L")" + std::wstring(s.substr(q+2, open)) + L"\"");
                b.state = Raw;
                i = q+3+open;
            } else {
                if (q == s.size() || (s[q] != L'"' && s[q] != L'\'')) return false;
                if (q == i+2 && s[q] == L'\'' && year < (cpp ? 2017u : 2023u)) return false;
                b.state = s[q] == L'"' ? String : Character;
                i = q+1;
            }
        }
        if (b.state == Raw && b.continuation) {
            auto end = s.find(*b.continuation, i);
            if (end == s.npos) i = s.size();
            else {
                i = end + b.continuation->size();
                b.continuation.reset();
                b.state = Normal;
            }
        } else {
            const wchar_t quote = b.state == String ? L'"' : L'\'';
            const int mode = b.state;
            b.state = Normal;
            while (i < s.size()) {
                auto ch = s[i++];
                if (ch == quote) break;
                if (ch == L'\\') {
                    if (i == s.size()) b.state = mode;
                    else ++i;
                }
            }
        }
        b.SetToken(start, i-start, T::String);
        return true;
    }
public:
    Scanner(bool isCpp, unsigned revision) : cpp(isCpp), year(revision) {}

    void HighlightBlock(SyntaxBlock &b) const override {
        const auto s = b.text;
        if (b.state == LineComment) {
            b.SetToken(0, s.size(), T::Comment);
            if (s.empty() || s.back() != L'\\') b.state = Normal;
            return;
        }
        if (s.empty() && (b.state == String || b.state == Character)) b.state = Normal;
        const auto first = Skip(s, 0);
        bool directiveAllowed = true;
        for (size_t i = 0; i < s.size();) {
            if (b.state == Normal) i = Skip(s, i);
            if (i == s.size()) break;
            const auto start = i;
            const auto c = s[i];
            if (b.state == Comment || (b.state == Normal && s.substr(i,2) == L"/*")) {
                const auto end = s.find(L"*/", i + (b.state == Comment ? 0 : 2));
                b.state = end == s.npos ? Comment : Normal;
                i = b.state == Comment ? s.size() : end+2;
                b.SetToken(start, i-start, T::Comment);
                continue;
            }
            if (Quoted(b, i)) {
                directiveAllowed = false;
                continue;
            }
            if (year >= 1999 && s.substr(i,2) == L"//") {
                b.SetToken(i, s.size()-i, T::Comment);
                if (s.back() == L'\\') b.state = LineComment;
                break;
            }
            if (c == L'#' && directiveAllowed) {
                i = Skip(s, i+1);
                const auto name = i;
                while (i < s.size() && (Letter(s[i]) || Digit(s[i]))) ++i;
                const auto word = s.substr(name, i-name);
                if (Directive(word)) {
                    b.SetToken(start, i-start, T::Preprocessor);
                    i = Skip(s, i);
                    if ((word == L"include" || word == L"embed") && i < s.size() && s[i] == L'<') {
                        const auto end = s.find(L'>', i+1);
                        if (end != s.npos) { b.SetToken(i, end+1-i, T::String); i = end+1; }
                    }
                }
            } else if (Digit(c) || (c == L'.' && i+1 < s.size() && Digit(s[i+1]))) {
                ++i;
                while (i < s.size()) {
                    const auto ch = s[i];
                    if (!(Digit(ch) || Letter(ch) || ch == L'.' ||
                          (ch == L'\'' && year >= (cpp ? 2014u : 2023u) && i+1 < s.size() &&
                           (Letter(s[i+1]) || Digit(s[i+1]))) ||
                          ((ch == L'+' || ch == L'-') && View(L"eEpP").find(s[i-1]) != s.npos))) break;
                    ++i;
                }
                b.SetToken(start, i-start, T::Number);
            } else if (Letter(c)) {
                while (i < s.size() && (Letter(s[i]) || Digit(s[i]))) ++i;
                auto before = s.substr((std::min)(first, start), start > first ? start-first : 0);
                before = before.substr(0, before.find_last_not_of(L" \t")+1);
                b.SetToken(start, i-start, Classify(s.substr(start, i-start), before, s.substr(Skip(s,i))));
            } else ++i;
            directiveAllowed = false;
        }
    }
};

template<bool IsCpp, unsigned Year>
inline SyntaxRules Rules() {
    static const auto rules = std::make_shared<const Scanner>(IsCpp, Year);
    return rules;
}
} // namespace c_family
} // namespace micula::Syntax
