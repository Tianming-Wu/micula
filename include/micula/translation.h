#pragma once

// Portable C++17 messages. IDs, catalogs and built-in fallbacks have static storage.
#include <cstdint>
#include <memory>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace micula {
using TranslationId = std::uint64_t;

constexpr TranslationId MakeTranslationId(std::string_view name) noexcept {
    TranslationId h = 14695981039346656037ULL;
    for (unsigned char c : name) h = (h ^ c) * 1099511628211ULL;
    return h;
}

struct TranslationKey {
    const char *name;
    TranslationId id;
    constexpr TranslationKey(const char *s) : name(s), id(MakeTranslationId(s)) {}
};

struct TranslationEntry {
    TranslationKey key;
    std::wstring_view values;
    template<size_t N, size_t M>
    constexpr TranslationEntry(const char (&name)[N], const wchar_t (&s)[M])
        : key(name), values(s, M-1) {
        if (std::string_view(name).size() != N-1) throw "Embedded NUL in ID";
    }
};

struct TranslationCatalog {
    const TranslationEntry *data = nullptr;
    size_t count = 0;
    constexpr TranslationCatalog() = default;
    template<size_t N>
    constexpr TranslationCatalog(const TranslationEntry (&entries)[N]) : data(entries), count(N) {}

    // Check each static catalog independently. Overrides may repeat an ID across catalogs.
    constexpr bool Unique() const {
        // C++17 needs a fixed array extent even during constant evaluation.
        if (count <= 64) return UniqueBlocks<64>();
        if (count <= 1024) return UniqueBlocks<1024>();
        return UniqueBlocks<16384>();
    }

private:
    template<size_t Block>
    constexpr bool UniqueBlocks() const {
        // Index one block and probe the remaining tail against it. This bounds
        // scratch space even for runtime catalogs larger than the largest block.
        static_assert(Block <= UINT16_MAX, "Translation block offset must fit in a slot");
        constexpr size_t capacity = 2 * Block + 1;
        for (size_t first = 0; first < count; first += Block) {
            std::uint16_t slots[capacity] = {}; // one-based offsets, zero means empty
            for (size_t i = first; i < count; ++i) {
                const TranslationId id = data[i].key.id;
                size_t slot = id % capacity;
                while (slots[slot]) {
                    if (data[first + slots[slot] - 1].key.id == id) return false;
                    if (++slot == capacity) slot = 0;
                }
                if (i - first < Block)
                    slots[slot] = static_cast<std::uint16_t>(i - first + 1);
            }
        }
        return true;
    }

public:
    const TranslationEntry *Find(TranslationKey k) const {
        for (size_t i = 0; i < count; ++i) {
            const auto &e = data[i];
            if (e.key.id != k.id) continue;
            if (std::string_view(e.key.name) != k.name)
                throw std::logic_error("Translation ID collision: " + std::string(k.name)
                                       + " / " + std::string(e.key.name));
            return &e;
        }
        return nullptr;
    }
};

struct Language {
    TranslationCatalog application, framework, base;
    std::string locale = "en-US";
    void (*report)(const char *) noexcept = nullptr;
};

struct Text;
struct TranslationMessage {
    TranslationKey key;
    size_t index = 0;
    const wchar_t *english = nullptr;

    constexpr TranslationMessage operator[](size_t i) const { return {key, i, english}; }
    template<class... A> Text operator()(A&&... args) const;

    std::wstring_view Pattern(const Language &lang) const {
        const bool builtin = std::string_view(key.name).substr(0, 7) == "micula.";
        auto e = lang.application.Find(key);
        if (!e) e = (builtin ? lang.framework : lang.base).Find(key);
        if (!e && !builtin) throw std::out_of_range(std::string(key.name));
        auto s = e ? e->values : (english ? std::wstring_view(english) : std::wstring_view{});
        if (!e && !s.data()) throw std::out_of_range(std::string(key.name));
        for (size_t i = 0; i < index; ++i) {
            auto end = s.find(L'\0');
            if (end == s.npos) throw std::out_of_range(std::string(key.name));
            s.remove_prefix(end+1);
        }
        return s.substr(0, s.find(L'\0'));
    }
};

namespace literals {
constexpr TranslationMessage operator""_tr(const char *p, size_t n) {
    if (std::string_view(p).size() != n) throw "Embedded NUL in ID";
    return {TranslationKey(p)};
}
}

struct Text {
    using Formatter = std::function<std::wstring(const Language &)>;
    using Argument = std::variant<std::wstring, Formatter>;
    struct Format { TranslationMessage message; std::vector<Argument> args; };
    using Deferred = std::shared_ptr<const Format>;
    std::variant<std::wstring, std::wstring_view, TranslationMessage, Deferred> value;
    Text() = default;
    Text(const wchar_t *s) : value(std::wstring(s)) {}
    Text(std::wstring s) : value(std::move(s)) {}
    Text(std::wstring_view s) : value(std::wstring(s)) {}
    Text(TranslationMessage m) : value(m) {}
    explicit Text(Format f) : value(std::make_shared<Format>(std::move(f))) {}
    static Text Borrow(std::wstring_view s) {
        Text t(std::wstring{});
        t.value = s;
        return t;
    }
    static Text Borrow(std::wstring&&) = delete;
    template<size_t N>
    static Text Borrow(const wchar_t (&s)[N]) { return Borrow(std::wstring_view(s,N-1)); }

    // A broken or incomplete catalog must not unwind through a native window callback.
    std::wstring Resolve(const Language &lang = {}) const {
        try { return ResolveChecked(lang); }
        catch (const std::exception &error) {
            if (lang.report) lang.report(error.what());
            const auto *m = std::get_if<TranslationMessage>(&value);
            if (auto d = std::get_if<Deferred>(&value); d && *d) m = &(*d)->message;
            if (!m) return {};
            if (m->english) {
                try { return ResolveChecked({}); } catch (const std::exception &) {}
            }
            std::string_view name(m->key.name);
            return std::wstring(name.begin(), name.end());
        }
    }

    std::wstring ResolveChecked(const Language &lang = {}) const {
        if (auto s = std::get_if<std::wstring>(&value)) return *s;
        if (auto s = std::get_if<std::wstring_view>(&value)) return std::wstring(*s);
        if (auto m = std::get_if<TranslationMessage>(&value)) return std::wstring(m->Pattern(lang));
        const auto &ptr = std::get<Deferred>(value);
        if (!ptr) return {};
        const auto &f = *ptr;
        if (f.args.empty()) return std::wstring(f.message.Pattern(lang));
        auto s = f.message.Pattern(lang);
        std::wstring result;
        for (size_t i = 0; i < s.size();) {
            wchar_t c = s[i++];
            if (c != L'{' && c != L'}') { result += c; continue; }
            if (i < s.size() && s[i] == c) { result += c; ++i; continue; }
            if (c == L'}' || i == s.size() || s[i] < L'0' || s[i] > L'9')
                throw std::invalid_argument("Invalid placeholder");
            size_t n = 0;
            while (i < s.size() && s[i] >= L'0' && s[i] <= L'9') {
                const size_t digit = s[i++] - L'0';
                if (n > (SIZE_MAX-digit)/10) throw std::out_of_range("Argument index");
                n = n*10 + digit;
            }
            if (i == s.size() || s[i++] != L'}') throw std::invalid_argument("Missing }");
            const auto &arg = f.args.at(n);
            if (auto literal = std::get_if<std::wstring>(&arg)) result += *literal;
            else result += std::get<Formatter>(arg)(lang);
        }
        return result;
    }
};

namespace detail {
template<class T> Text::Argument Snapshot(const T &arg) {
    if constexpr (std::is_constructible_v<std::wstring, const T &>) {
        return std::wstring(arg);
    } else {
        // Copy values now. Resolve locale-sensitive objects through ADL at display time.
        return Text::Formatter([v = arg](const Language &language) -> std::wstring {
            if constexpr (std::is_arithmetic_v<T>) return std::to_wstring(v);
            else return FormatArgument(v, language);
        });
    }
}

} // namespace detail

template<class... A> Text TranslationMessage::operator()(A&&... args) const {
    return Text(Text::Format{*this, {detail::Snapshot(args)...}});
}
namespace detail {
using LanguageRef = std::shared_ptr<const Language>;

// Keep ordinary text in place. A translated control owns its resolved buffer so UIA
// and DirectWrite see the same stable, null-terminated string between language changes.
class ControlText {
    struct Binding {
        Text source;
        LanguageRef language;
        bool resolved = false;
    };
    mutable std::wstring display_;
    std::unique_ptr<Binding> binding_;
public:
    ControlText() = default;
    ControlText(Text source) { Set(std::move(source)); }
    ControlText(TranslationMessage source) : ControlText(Text(source)) {}
    ControlText(const wchar_t *source) : display_(source) {}
    ControlText(std::wstring source) : display_(std::move(source)) {}
    ControlText(const ControlText &other) {
        if (other.binding_) Set(other.binding_->source);
        else display_ = other.display_;
    }
    ControlText(ControlText &&) noexcept = default;
    ControlText &operator=(ControlText other) noexcept {
        display_.swap(other.display_);
        binding_.swap(other.binding_);
        return *this;
    }
    Text Source() const { return binding_ ? binding_->source : Text(display_); }
    void Set(Text source) {
        if (auto s = std::get_if<std::wstring>(&source.value)) {
            display_ = std::move(*s);
            binding_.reset();
        } else {
            binding_ = std::make_unique<Binding>(Binding{std::move(source), {}, false});
        }
    }
    const std::wstring &Get(const LanguageRef &env) const {
        if (binding_ && (!binding_->resolved || binding_->language != env)) {
            auto language = env;
            display_ = language ? binding_->source.Resolve(*language) : binding_->source.Resolve();
            binding_->language = std::move(language);
            binding_->resolved = true;
        }
        return display_;
    }
};
} // namespace detail

// Fixed membership keeps selection, scrolling and accessibility indices stable across locales.
class TextOptions {
    std::vector<Text> source_;
    mutable detail::LanguageRef language_;
    mutable std::vector<std::wstring> resolved_;
public:
    size_t Size() const { return source_.size(); }
    TextOptions(std::initializer_list<Text> items) : source_(items) {}
    TextOptions(std::vector<Text> items) : source_(std::move(items)) {}
    TextOptions(std::vector<std::wstring> items) {
        source_.reserve(items.size());
        for (auto &s : items) source_.emplace_back(std::move(s));
    }
    TextOptions(TranslationMessage list, size_t count) {
        source_.reserve(count);
        for (size_t i = 0; i < count; ++i) source_.emplace_back(list[i]);
    }
    const std::vector<std::wstring> &Get(const detail::LanguageRef &env) const {
        if (resolved_.size() != source_.size() || language_ != env) {
            auto current = env;
            std::vector<std::wstring> next;
            next.reserve(source_.size());
            for (const auto &s : source_) next.push_back(current ? s.Resolve(*current) : s.Resolve());
            resolved_.swap(next);
            language_ = std::move(current);
        }
        return resolved_;
    }
};
} // namespace micula
