#pragma once

#include "theme.h"
#include <algorithm>
#include <array>
#include <iterator>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace micula {

enum class SyntaxToken {
    Keyword, Type, String, Number, Comment, Preprocessor, Literal, Function, Invalid,
    Escape, Group, GroupName, Backreference, Quantifier, CharacterClass, Anchor, Operator,
    Count
};

struct SyntaxTheme {
    using Token = SyntaxToken;
    static constexpr size_t count = size_t(Token::Count);
    struct Pair { ColorF light, dark; };
    std::array<Pair, count> colors{{
        {Rgb(0x7835a1), Rgb(0xc586c0)}, {Rgb(0x006b68), Rgb(0x4ec9b0)},
        {Rgb(0xa31515), Rgb(0xce9178)}, {Rgb(0x135c36), Rgb(0xb5cea8)},
        {Rgb(0x387635), Rgb(0x80b070)}, {Rgb(0x77521b), Rgb(0xd7ba7d)},
        {Rgb(0x003dbe), Rgb(0x72b5ed)}, {Rgb(0x77521b), Rgb(0xdcdcaa)},
        {Rgb(0xc42b1c), Rgb(0xff9999)},
        {Rgb(0x005aba), Rgb(0x73c5ff)}, {Rgb(0x7835a1), Rgb(0xc586c0)},
        {Rgb(0x006b68), Rgb(0x4ec9b0)}, {Rgb(0x125791), Rgb(0x99d5ff)},
        {Rgb(0xa13e00), Rgb(0xffac70)}, {Rgb(0x287238), Rgb(0x9ad894)},
        {Rgb(0xb12060), Rgb(0xff8cbb)}, {Rgb(0x6242ad), Rgb(0xbca4ff)}
    }};
    SyntaxTheme &Set(Token token, ColorF light, ColorF dark) {
        colors.at(size_t(token)) = {light, dark};
        return *this;
    }
    SyntaxTheme &Set(Token token, ColorF color) { return Set(token, color, color); }
    ColorF Resolve(Token token, bool dark) const {
        const auto &pair = colors.at(size_t(token));
        return dark ? pair.dark : pair.light;
    }
};

struct SyntaxSpan { size_t at, len; SyntaxToken token; };

struct SyntaxHighlighter;
using SyntaxRules = std::shared_ptr<const SyntaxHighlighter>;

struct SyntaxBlock {
    const std::wstring_view text;
    // Input state from the preceding logical line. Leave unchanged to propagate it.
    int state;
    // Optional immutable continuation data, e.g. the end marker of a C++ raw string.
    std::shared_ptr<const std::wstring> continuation;
    SyntaxBlock(std::wstring_view line, int input, std::vector<SyntaxSpan> &spans)
        : text(line), state(input), output_(spans) {}

    // Apply another grammar to an isolated embedded fragment of this line.
    void HighlightRange(size_t at, size_t len, const SyntaxRules &rules);

    void SetToken(size_t at, size_t len, SyntaxToken token) {
        if (at < text.size() && len && size_t(token) < SyntaxTheme::count)
            output_.push_back({at, (std::min)(len, text.size() - at), token});
    }
private:
    std::vector<SyntaxSpan> &output_;
};

struct SyntaxHighlighter {
    virtual ~SyntaxHighlighter() = default;
    virtual void HighlightBlock(SyntaxBlock &block) const = 0;
};

inline void SyntaxBlock::HighlightRange(size_t at, size_t len, const SyntaxRules &rules) {
    if (!rules || !len || at >= text.size()) return;
    const size_t first = output_.size();
    SyntaxBlock fragment(text.substr(at, len), 0, output_);
    rules->HighlightBlock(fragment);
    for (size_t i = first; i < output_.size(); ++i) output_[i].at += at;
}

class RuleHighlighter final : public SyntaxHighlighter {
public:
    using Rule = std::function<void(SyntaxBlock &)>;
    explicit RuleHighlighter(Rule rule) : rule_(std::move(rule)) {}
    void HighlightBlock(SyntaxBlock &block) const override { if (rule_) rule_(block); }
private:
    Rule rule_;
};

// Per-document cache. Rule objects can be shared. Offsets remain line-relative
// so edits before a reused suffix never require rewriting its tokens.
class SyntaxCache {
    struct Line {
        size_t at, length;
        int input = 0, output = 0;
        std::vector<SyntaxSpan> spans;
        std::shared_ptr<const std::wstring> continuation;
    };
    SyntaxRules rules_;
    std::wstring source_;
    std::vector<Line> lines_;
public:
    void SetHighlighter(SyntaxRules rules) {
        rules_ = std::move(rules);
        lines_.clear();
        source_.clear();
    }
    explicit operator bool() const { return bool(rules_); }
    size_t Update(std::wstring_view text) {
        if (!rules_ || text == source_) return 0;
        // Compare complete lines at both ends. The prefix must retain its
        // offsets. Suffix lines may have moved by the total edit length.
        auto matches = [&](size_t i, size_t at) {
            auto &line = lines_[i];
            const size_t end = i+1 < lines_.size() ? lines_[i+1].at : source_.size();
            const size_t width = end - line.at;
            if (at > text.size() || width > text.size()-at) return false;
            if (text.substr(at, width) != std::wstring_view(source_).substr(line.at, width)) return false;
            if (width == line.length) return at+width == text.size();
            return at+width == text.size() || text[at+width-1] != L'\r' || text[at+width] != L'\n';
        };
        size_t first = 0, last = lines_.size(), start = 0, stop = text.size();
        while (first < last && matches(first, lines_[first].at)) {
            ++first;
            start = first < last ? lines_[first].at : source_.size();
        }
        while (last > first) {
            const auto tail = source_.size() - lines_[last-1].at;
            if (tail > text.size()-start) break;
            const size_t at = text.size()-tail;
            if (at && text[at-1] != L'\r' && text[at-1] != L'\n') break;
            if (at && text[at-1] == L'\r' && text[at] == L'\n') break;
            if (!matches(last-1, at)) break;
            stop = at;
            --last;
        }

        std::vector<Line> changed;
        int state = first ? lines_[first-1].output : 0;
        auto continuation = first ? lines_[first-1].continuation : nullptr;
        auto analyze = [&](size_t at, size_t length) {
            changed.push_back({at, length, state, 0, {}, {}});
            SyntaxBlock block{text.substr(at, length), state, changed.back().spans};
            block.continuation = continuation;
            rules_->HighlightBlock(block);
            changed.back().continuation = continuation = std::move(block.continuation);
            changed.back().output = state = block.state;
        };
        while (start < stop) {
            auto end = text.find_first_of(L"\r\n", start);
            if (end == text.npos) end = text.size();
            analyze(start, end-start);
            if (end < text.size() && text[end] == L'\r' && end+1 < text.size() && text[end+1] == L'\n') ++end;
            start = end+1;
        }
        auto shifted = [&](size_t at) { return text.size() - (source_.size()-at); };
        auto sameInput = [&] {
            const auto old = last ? lines_[last-1].continuation : nullptr;
            return lines_[last].input == state && (old == continuation ||
                (old && continuation && *old == *continuation));
        };
        while (last < lines_.size() && !sameInput()) {
            analyze(shifted(lines_[last].at), lines_[last].length);
            ++last;
        }
        const size_t visited = changed.size();
        lines_.reserve(lines_.size() - (last-first) + visited);
        source_.reserve(text.size());
        if (source_.size() != text.size())
            for (size_t i = last; i < lines_.size(); ++i) lines_[i].at = shifted(lines_[i].at);
        source_.assign(text);
        if (visited == last-first) {
            std::move(changed.begin(), changed.end(), lines_.begin()+first);
        } else {
            lines_.erase(lines_.begin()+first, lines_.begin()+last);
            lines_.insert(lines_.begin()+first, std::make_move_iterator(changed.begin()),
                          std::make_move_iterator(changed.end()));
        }
        return visited;
    }
    template<class F> void ForEach(F apply) const { ForRange(0, source_.size(), apply); }
    template<class F> void ForRange(size_t first, size_t last, F apply) const {
        auto it = std::lower_bound(lines_.begin(), lines_.end(), first,
            [](const Line &line, size_t offset) { return line.at + line.length <= offset; });
        for (; it != lines_.end() && it->at < last; ++it) {
            const auto &line = *it;
            for (auto span : line.spans) {
                span.at += line.at;
                const auto end = (std::min)(span.at+span.len, last);
                span.at = (std::max)(span.at, first);
                if (span.at >= end) continue;
                span.len = end - span.at;
                apply(span);
            }
        }
    }
};

} // namespace micula
