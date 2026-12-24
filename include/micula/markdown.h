#pragma once

#include "code_block.h"
#include "rich_label.h"
#include "stack_layout.h"
#include "view.h"

#include <string_view>

namespace micula {

// An empty factory leaves the original delimiters and formula readable.
using MarkdownMath = std::function<RichLabel::InlineFactory(std::wstring, bool display)>;

namespace detail {

inline std::wstring_view MarkdownTrim(std::wstring_view s) {
    const auto first = s.find_first_not_of(L" \t");
    if (first == s.npos) return {};
    return s.substr(first, s.find_last_not_of(L" \t") - first + 1);
}

inline size_t MarkdownPrefix(std::wstring_view s, wchar_t ch) {
    size_t n = 0;
    while (n < s.size() && s[n] == ch) ++n;
    return n;
}

struct MarkdownLine {
    std::wstring text;
    std::vector<Run> runs;
    std::vector<RichLabel::Inline> objects;

    void Formula(std::wstring_view source, size_t delimiter, const MarkdownMath &math) {
        const auto at = text.size();
        text.append(source);
        if (!math) return;
        auto make = math(std::wstring(source.substr(delimiter, source.size() - 2 * delimiter)), delimiter == 2);
        if (make) objects.push_back({{UINT32(at), UINT32(source.size())}, std::move(make)});
    }

    // Pair emphasis markers before removing any. Unmatched markers stay visible,
    // and literal spans never contribute markers to the stack.
    void Parse(std::wstring_view s, const MarkdownMath &math) {
        struct Token {
            std::wstring_view value;
            wchar_t kind;
            size_t pair = std::wstring_view::npos;
            size_t offset = 0;
        };
        std::vector<Token> tokens;
        std::vector<size_t> open;
        while (!s.empty()) {
            const wchar_t ch = s.front();
            if (ch == L'\\' && s.size() > 1 &&
                std::wstring_view(L"\\`*_{}[]()#+-.!>~|$%&").find(s[1]) != s.npos) {
                tokens.push_back({s.substr(1, 1), 0});
                s.remove_prefix(2);
                continue;
            }
            if (ch == L'`' || ch == L'$') {
                const size_t n = MarkdownPrefix(s, ch);
                size_t end = n;
                while ((end = s.find(ch, end)) != s.npos) {
                    const auto count = MarkdownPrefix(s.substr(end), ch);
                    if (count == n && (ch != L'$' || s[end - 1] != L'\\')) break;
                    end += count;
                }
                if (end != s.npos && (ch != L'$' || n <= 2)) {
                    tokens.push_back({s.substr(0, end + n), ch});
                    s.remove_prefix(end + n);
                } else {
                    tokens.push_back({s.substr(0, n), 0});
                    s.remove_prefix(n);
                }
                continue;
            }
            if (ch == L'*' || ch == L'~') {
                const size_t n = MarkdownPrefix(s, ch);
                const auto marker = s.substr(0, n);
                if ((ch == L'*' && n <= 3) || (ch == L'~' && n == 2)) {
                    if (!open.empty() && tokens[open.back()].value == marker &&
                        tokens.size() > open.back() + 1 && tokens.back().value.back() != L' ') {
                        tokens[open.back()].pair = tokens.size();
                        tokens.push_back({marker, ch, open.back()});
                        open.pop_back();
                    } else {
                        if (n < s.size() && s[n] != L' ') open.push_back(tokens.size());
                        tokens.push_back({marker, ch});
                    }
                } else tokens.push_back({marker, 0});
                s.remove_prefix(n);
                continue;
            }
            size_t n = s.find_first_of(L"\\`$*~", 1);
            if (n == s.npos) n = s.size();
            tokens.push_back({s.substr(0, n), 0});
            s.remove_prefix(n);
        }
        for (size_t i = 0; i < tokens.size(); ++i) {
            auto &t = tokens[i];
            t.offset = text.size();
            if (t.kind == L'`') {
                const auto n = MarkdownPrefix(t.value, t.kind);
                auto code = t.value.substr(n, t.value.size() - 2 * n);
                if (code.front() == L' ' && code.back() == L' ' && code.find_first_not_of(L' ') != code.npos)
                    code = code.substr(1, code.size() - 2);
                runs.push_back(Run::Code(text.size(), code.size()));
                text.append(code);
            } else if (t.kind == L'$') {
                Formula(t.value, MarkdownPrefix(t.value, t.kind), math);
            } else if (t.pair == s.npos) {
                text.append(t.value);
            } else if (t.pair < i) {
                Run r;
                r.at = tokens[t.pair].offset;
                r.len = text.size() - r.at;
                r.strike = t.kind == L'~';
                r.bold = !r.strike && t.value.size() >= 2;
                r.italic = !r.strike && t.value.size() != 2;
                runs.push_back(r);
            }
        }
    }

    void Apply(RichLabel &label) {
        label.SetText(std::move(text));
        label.SetRuns(std::move(runs));
        label.SetInlines(std::move(objects));
    }
};

} // namespace detail

inline void SetMarkdownInline(RichLabel &label, std::wstring_view source, const MarkdownMath &math = {}) {
    detail::MarkdownLine line;
    line.Parse(source, math);
    line.Apply(label);
}

// A content-sized column. The host decides whether it scrolls with other controls.
struct MarkdownView : View {
    explicit MarkdownView(std::wstring_view source = {}, MarkdownMath math = {}) : math_(std::move(math)) {
        auto *stack = new StackLayout;
        stack->padX = 0;
        stack->spec.gap = 10;
        SetLayout(stack);
        SetMarkdown(source);
    }

    bool CodeCopyButtonsVisible() const { return copyButtons_; }

    void SetCodeCopyButtonsVisible(bool show) {
        copyButtons_ = show;
        for (const auto &child : children)
            if (auto *block = dynamic_cast<CodeBlock *>(child.get())) block->SetCopyButtonVisible(show);
    }

    void SetMarkdown(std::wstring_view source) {
        const auto oldCount = children.size();
        std::wstring paragraph;
        auto flush = [&] {
            if (!paragraph.empty()) AddLine(paragraph);
            paragraph.clear();
        };
        auto next = [&] {
            const auto end = source.find_first_of(L"\r\n");
            const auto line = source.substr(0, end);
            if (end == source.npos) source = {};
            else source.remove_prefix(end + (source.substr(end, 2) == L"\r\n" ? 2 : 1));
            return line;
        };
        while (!source.empty()) {
            const auto line = detail::MarkdownTrim(next());
            if (line.empty()) { flush(); continue; }
            const auto ch = line.front();
            const size_t n = detail::MarkdownPrefix(line, ch);
            if ((ch == L'`' || ch == L'~') && n >= 3) {
                flush();
                std::wstring code;
                bool first = true;
                while (!source.empty()) {
                    const auto raw = next();
                    const auto trimmed = detail::MarkdownTrim(raw);
                    if (trimmed.size() >= n && detail::MarkdownPrefix(trimmed, ch) == trimmed.size()) break;
                    if (!first) code += L'\n';
                    code.append(raw);
                    first = false;
                }
                auto *block = Add(new CodeBlock(std::move(code), std::wstring(detail::MarkdownTrim(line.substr(n)))));
                block->SetCopyButtonVisible(copyButtons_);
            } else if (line == L"$$" || (line.size() > 4 && line.substr(0, 2) == L"$$" &&
                                          line.substr(line.size() - 2) == L"$$")) {
                flush();
                std::wstring formula(line);
                if (line == L"$$") {
                    while (!source.empty()) {
                        const auto raw = next();
                        formula += L'\n';
                        formula.append(raw);
                        if (detail::MarkdownTrim(raw) == L"$$") {
                            formula.resize(formula.size() - raw.size());
                            formula += L"$$";
                            break;
                        }
                    }
                }
                auto *label = Add(new RichLabel(formula));
                label->wrap = true;
                label->SetAlign(TextAlign::Center);
                if (formula.size() > 4 && formula.substr(formula.size() - 2) == L"$$") {
                    detail::MarkdownLine display;
                    display.Formula(formula, 2, math_);
                    display.Apply(*label);
                }
            } else if (ch == L'#' && n <= 6 && n < line.size() && line[n] == L' ') {
                flush();
                AddLine(detail::MarkdownTrim(line.substr(n)), n <= 2 ? TextRole::Subtitle : TextRole::Strong);
            } else if ((ch == L'-' || ch == L'+' || ch == L'*') && line.size() > 2 && line[1] == L' ') {
                flush();
                AddLine(L"\u2022  " + std::wstring(line.substr(2)));
            } else {
                if (!paragraph.empty()) paragraph += L' ';
                paragraph.append(line);
            }
        }
        flush();
        // The source may be a view into one of the previous labels.
        for (size_t i = oldCount; i > 0; --i) Remove(children[i - 1].get());
        InvalidateLayout();
        Invalidate();
    }

private:
    MarkdownMath math_;
    bool copyButtons_ = false;
    void AddLine(std::wstring_view text, TextRole role = TextRole::Body) {
        auto *label = Add(new RichLabel(L"", role));
        label->wrap = true;
        SetMarkdownInline(*label, text, math_);
    }
};

} // namespace micula
