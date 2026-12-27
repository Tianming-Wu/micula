#pragma once

#include "code_block.h"
#include "image_view.h"
#include "markdown_alert.h"
#include "rich_label.h"
#include "scroll_view.h"
#include "stack_layout.h"
#include "view.h"

#include <map>
#include <optional>
#include <string_view>
#include <utility>

namespace micula {

namespace detail {

// DirectWrite owns each inline object for the lifetime of one RichLabel layout.
// The widget is a detached drawing object, never a child or a hit-test target.
class InlineWidget final : public IDWriteInlineObject {
    LONG refs_ = 1;
    std::shared_ptr<Widget> view_;
    const Painter *painter_;
    Surface *surface_;
    DWRITE_INLINE_OBJECT_METRICS metrics_;
    float pad_;

public:
    InlineWidget(std::shared_ptr<Widget> view, const Painter *painter, Surface *surface,
                 DWRITE_INLINE_OBJECT_METRICS metrics, float pad)
        : view_(std::move(view)), painter_(painter), surface_(surface), metrics_(metrics), pad_(pad) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(IDWriteInlineObject)) return E_NOINTERFACE;
        *out = static_cast<IDWriteInlineObject *>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs_); }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto left = InterlockedDecrement(&refs_);
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE GetMetrics(DWRITE_INLINE_OBJECT_METRICS *m) override {
        *m = metrics_;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetOverhangMetrics(DWRITE_OVERHANG_METRICS *m) override {
        *m = {};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetBreakConditions(DWRITE_BREAK_CONDITION *before,
                                                  DWRITE_BREAK_CONDITION *after) override {
        *before = *after = DWRITE_BREAK_CONDITION_CAN_BREAK;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Draw(void *, IDWriteTextRenderer *, FLOAT x, FLOAT y,
                                   BOOL, BOOL rtl, IUnknown *) override {
        if (!painter_) return S_OK;
        if (rtl) x -= metrics_.width;
        view_->rect = Rect(x + pad_, y + pad_, metrics_.width - 2 * pad_, metrics_.height - 2 * pad_);
        view_->host = surface_;
        const auto old = painter_->br->GetColor();
        view_->Paint(*painter_);
        view_->host = nullptr;
        painter_->br->SetColor(old);
        return S_OK;
    }
};

} // namespace detail

// Wrap a detached widget for a RichLabel inline factory. Dimensions are in DIPs.
inline Microsoft::WRL::ComPtr<IDWriteInlineObject> MakeInlineWidget(
    const std::shared_ptr<Widget> &view, const Painter *p, Surface *surface,
    float width, float height, float baseline, float pad = 0) {
    Microsoft::WRL::ComPtr<IDWriteInlineObject> object;
    object.Attach(new detail::InlineWidget(view, p, surface,
        {width + 2 * pad, height + 2 * pad, baseline + pad, FALSE}, pad));
    return object;
}

// An empty callback disables formula syntax. An enabled callback may return
// an empty factory to keep an unsupported formula literal.
using MarkdownMath = std::function<RichLabel::InlineFactory(std::wstring, bool display)>;

// Destinations are exact, application-provided keys. They are never opened as URLs or files.
using MarkdownImages = std::map<std::wstring, std::shared_ptr<const ImagePixels>, std::less<>>;

using MarkdownImageReady = std::function<void(std::shared_ptr<const ImagePixels>)>;
using MarkdownImageLoader = std::function<void(std::wstring, MarkdownImageReady)>;

namespace detail {

struct ImageSlot {
    std::shared_ptr<const ImagePixels> pixels;
};
using ImageRequests = std::map<std::wstring, std::shared_ptr<ImageSlot>>;

inline bool ValidPixels(const std::shared_ptr<const ImagePixels> &p) {
    return p && p->width && p->height && p->bytes.size() / (std::uint64_t(p->width) * 4) >= p->height;
}

// Only a small set of tags has rendering semantics. Attribute values are
// data for the image resolver, never instructions to navigate or execute.
struct HtmlTag {
    std::wstring_view name, alt, src, media, srcset, width, id, href;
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


// A complete picture on its own line(s), with one fallback and optional
// dark-mode source. Do not consume the following paragraph if it is malformed.
struct PictureTags {
    HtmlTag image;
    std::wstring_view dark;

    bool Read(std::wstring_view s) {
        while (!s.empty()) {
            if (iswspace(s.front())) { s.remove_prefix(1); continue; }
            auto tag = HtmlTag::Read(s);
            if (!tag.size || tag.closing) return false;
            if (tag.name == L"img") image = tag;
            else if (tag.name == L"source") {
                if (tag.media == L"(prefers-color-scheme: dark)") dark = tag.srcset;
            } else return false;
            s.remove_prefix(tag.size);
        }
        return !image.src.empty();
    }
};


// Both image keys and link targets can contain balanced parentheses.
inline size_t DestinationEnd(std::wstring_view s, size_t start) {
    size_t depth = 1;
    for (size_t i = start; i < s.size(); ++i) {
        if (s[i] == L'(') ++depth;
        if (s[i] == L')' && --depth == 0) return i;
    }
    return s.npos;
}

struct MarkdownImage {
    std::wstring_view alt, key;
    size_t length = 0;

    static MarkdownImage Read(std::wstring_view s) {
        if (!s.empty() && s.front() == L'<') {
            const auto tag = HtmlTag::Read(s);
            if (tag.name == L"img" && !tag.closing && !tag.src.empty()) return {tag.alt, tag.src, tag.size};
            return {};
        }
        if (s.substr(0, 2) != L"![") return {};
        const size_t close = s.find(L']', 2);
        if (close == s.npos || s.substr(close, 2) != L"](") return {};
        const auto start = close + 2;
        const auto end = DestinationEnd(s, start);
        if (end == start || end == s.npos) return {};
        return {s.substr(2, close - 2), s.substr(start, end - start), end + 1};
    }

    std::wstring_view Description() const { return alt.empty() ? key : alt; }

    std::shared_ptr<ImageSlot> Resolve(const MarkdownImages &images, ImageRequests *requests) const {
        const auto found = images.find(key);
        if (found != images.end()) {
            if (!ValidPixels(found->second)) return {};
            return std::make_shared<ImageSlot>(ImageSlot{found->second});
        }
        if (!requests) return {};
        auto &slot = (*requests)[std::wstring(key)];
        if (!slot) slot = std::make_shared<ImageSlot>();
        return slot;
    }
};

inline constexpr float markdownLineHeight = 1.5f;

struct MarkdownPicture : ImageView {
    MarkdownPicture(std::shared_ptr<ImageSlot> source, std::wstring_view alt)
        : ImageView(L"", 0, 0), slot(std::move(source)), fallback(alt) {
        fallback.wrap = fallback.secondary = true;
        fallback.SetLineHeight(markdownLineHeight);
    }

    micula::Want Measure(const Room &room) const override {
        const auto pixels = slot->pixels ? slot->pixels : dark ? dark->pixels : nullptr;
        if (!pixels) return fallback.Measure(room);
        const float limit = widthHint > 0 ? widthHint : float(pixels->width);
        const float h = std::clamp(room.width, 0.f, limit) * pixels->height / pixels->width;
        return {Axis::Fill(), Axis::Content(h)};
    }
    void Paint(const Painter &p) override {
        if (dark && dark->pixels && (p.pal->dark || !slot->pixels)) PaintSource(p, dark->pixels);
        else if (slot->pixels) PaintSource(p, slot->pixels);
        else {
            fallback.rect = rect;
            fallback.Paint(p);
        }
        if (selected) p.Fill(rect, Fade(p.pal->accent, .25f));
    }
    const wchar_t *AccessibleName() const override { return fallback.AccessibleName(); }
    AccessibleRole DescribeRole() const override { return AccessibleRole::Image; }
    bool Covers(float, float) const override { return false; }

    bool selected = false;
    float widthHint = 0;
    std::shared_ptr<ImageSlot> slot, dark;
    RichLabel fallback;
};


inline std::wstring_view MarkdownTrim(std::wstring_view s) {
    const auto first = s.find_first_not_of(L" \t");
    if (first == s.npos) return {};
    return s.substr(first, s.find_last_not_of(L" \t") - first + 1);
}

inline std::optional<AlertKind> AlertMarker(std::wstring_view line) {
    if (line.empty() || line.front() != L'>') return {};
    const auto marker = MarkdownTrim(line.substr(1));
    if (marker == L"[!NOTE]") return AlertKind::Note;
    if (marker == L"[!TIP]") return AlertKind::Tip;
    if (marker == L"[!IMPORTANT]") return AlertKind::Important;
    if (marker == L"[!WARNING]") return AlertKind::Warning;
    if (marker == L"[!CAUTION]") return AlertKind::Caution;
    return {};
}

inline size_t MarkdownPrefix(std::wstring_view s, wchar_t ch) {
    size_t n = 0;
    while (n < s.size() && s[n] == ch) ++n;
    return n;
}

// Pipes inside matched code spans and escaped pipes belong to the cell.
inline std::vector<std::wstring_view> TableCells(std::wstring_view line) {
    std::vector<std::wstring_view> cells;
    if (line.find(L'|') == line.npos) return cells;
    const bool leading = line.front() == L'|';
    size_t start = leading ? 1 : 0;
    for (size_t i = start; i < line.size();) {
        if (line[i] == L'\\') { i += 2; continue; }
        if (line[i] == L'`') {
            const auto n = MarkdownPrefix(line.substr(i), L'`');
            i += n;
            size_t end = i;
            while ((end = line.find(L'`', end)) != line.npos) {
                const auto count = MarkdownPrefix(line.substr(end), L'`');
                if (count == n) { i = end + n; break; }
                end += count;
            }
            continue;
        }
        if (line[i] == L'|') {
            cells.push_back(MarkdownTrim(line.substr(start, i - start)));
            start = i + 1;
        }
        ++i;
    }
    if (start < line.size() && (leading || !cells.empty()))
        cells.push_back(MarkdownTrim(line.substr(start)));
    return cells;
}

inline std::vector<TextAlign> TableAlignment(std::wstring_view line) {
    std::vector<TextAlign> align;
    for (auto cell : TableCells(line)) {
        const bool left = !cell.empty() && cell.front() == L':';
        if (left) cell.remove_prefix(1);
        const bool right = !cell.empty() && cell.back() == L':';
        if (right) cell.remove_suffix(1);
        if (cell.empty() || cell.find_first_not_of(L'-') != cell.npos) return {};
        align.push_back(right ? (left ? TextAlign::Center : TextAlign::Right) : TextAlign::Left);
    }
    return align;
}

struct MarkdownTable : View {
    explicit MarkdownTable(size_t columns) : columns_(columns) {
        SetLayout(new CustomLayout([this](Widget *, const Room &room, const RectF &) {
            ArrangeCells(room, true);
        }));
    }

    void EndRow() { ends_.push_back(children.size()); }
    bool Covers(float, float) const override { return false; }
    size_t RowOf(size_t index) const {
        return size_t(std::upper_bound(ends_.begin(), ends_.end(), index) - ends_.begin());
    }

    micula::Want Measure(const Room &room) const override {
        return {Axis::Fill(), Axis::Content(ArrangeCells(room, false))};
    }

    void Paint(const Painter &p) override {
        if (rows_.empty() || Width(rect) <= 0 || !p.IntersectsClip(rect)) return;
        p.PushClip(rect);
        p.FillRound(rect, 5, p.pal->cardBg);
        p.PushClip({rect.left, rect.top, rect.right, rect.top + rows_.front()});
        p.FillRound(rect, 5, p.pal->subtleHover);
        p.PopClip();
        for (size_t i = 0; i + 1 < rows_.size(); ++i) {
            const float y = rect.top + rows_[i];
            p.Fill({rect.left, y - 1, rect.right, y}, p.pal->controlStroke);
        }
        for (size_t i = 0; i + 1 < edges_.size(); ++i) {
            const float x = rect.left + edges_[i];
            p.Fill({x - 1, rect.top, x, rect.bottom}, p.pal->controlStroke);
        }
        p.StrokeRound(rect, 5, p.pal->controlStroke);
        p.PopClip();
    }

private:
    size_t columns_;
    // Store only supplied cells, so a short row needs no placeholder widgets.
    std::vector<size_t> ends_;
    mutable std::vector<float> rows_, edges_;

    float ArrangeCells(const Room &room, bool place) const {
        const float width = (std::max)(0.f, room.width);
        const float average = width / float(columns_);
        const float pad = (std::min)(12.f, average * .06f);
        const float minimum = (std::min)(60.f, average * .6f);
        std::vector<float> widths(columns_, minimum);
        size_t start = 0;
        for (size_t end : ends_) {
            for (size_t i = start; i < end; ++i) {
                const auto &cell = static_cast<const RichLabel &>(*children[i]);
                const float natural = cell.NaturalWidth(*room.fonts);
                auto &w = widths[i - start];
                w = (std::max)(w, (std::min)(natural + 2 * pad + 4, width));
            }
            start = end;
        }
        // Reserve natural widths for short columns before sharing the remaining
        // space between wider ones. With room to spare, expand all columns equally.
        float total = 0;
        for (float w : widths) total += w;
        if (total <= width) {
            for (auto &w : widths) w += (width - total) / float(columns_);
        } else {
            auto sorted = widths;
            std::sort(sorted.begin(), sorted.end());
            float remaining = width;
            for (size_t i = 0; i < columns_; ++i) {
                const float cap = remaining / float(columns_ - i);
                if (sorted[i] >= cap) {
                    for (auto &w : widths) w = (std::min)(w, cap);
                    break;
                }
                remaining -= sorted[i];
            }
        }
        if (place) {
            rows_.clear();
            edges_.clear();
            float x = 0;
            for (float w : widths) edges_.push_back(x += w);
        }
        float y = 0;
        start = 0;
        Room inner = room;
        std::vector<float> heights(place ? columns_ : 0);
        for (size_t end : ends_) {
            float h = room.spec->labelH;
            for (size_t i = start; i < end; ++i) {
                inner.width = (std::max)(0.f, widths[i - start] - 2 * pad);
                const float height = children[i]->Measure(inner).h.size;
                if (place) heights[i - start] = height;
                h = (std::max)(h, height);
            }
            if (place) {
                float x = 0;
                for (size_t i = start; i < end; ++i) {
                    const float cellHeight = heights[i - start], w = widths[i - start];
                    children[i]->rect = Rect(x + pad, y + 8 + (h - cellHeight) / 2, w - 2 * pad, cellHeight);
                    x += w;
                }
            }
            y += h + 16;
            if (place) rows_.push_back(y);
            start = end;
        }
        return y;
    }
};


struct MarkdownLink {
    size_t start, end;
    std::wstring target;
};

struct MarkdownLine {
    std::vector<MarkdownLink> links;
    std::vector<std::wstring> ids;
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
    void Parse(std::wstring_view s, const MarkdownMath &math, const MarkdownImages &images = {},
               ImageRequests *requests = nullptr) {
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
            if (ch == L'<') {
                auto tag = HtmlTag::Read(s);
                const auto name = tag.name;
                if (name == L"br" && !tag.closing) {
                    tokens.push_back({L"\n", 0});
                    s.remove_prefix(tag.size);
                    continue;
                }
                if (name == L"img" && !tag.closing && !tag.src.empty()) {
                    tokens.push_back({s.substr(0, tag.size), L'!'});
                    s.remove_prefix(tag.size);
                    continue;
                }
                if ((name == L"code" || name == L"kbd") && !tag.closing) {
                    const auto close = name == L"code" ? L"</code>" : L"</kbd>";
                    const auto end = s.find(close, tag.size);
                    if (end != s.npos) {
                        tokens.push_back({s.substr(tag.size, end - tag.size), L'K'});
                        s.remove_prefix(end + wcslen(close));
                        continue;
                    }
                }
                if (name == L"a" || name == L"b" || name == L"strong" || name == L"i" || name == L"em" ||
                    name == L"s" || name == L"del" || name == L"u") {
                    Token token{s.substr(0, tag.size), L'<'};
                    if (!tag.closing) open.push_back(tokens.size());
                    else if (!open.empty() && tokens[open.back()].kind == L'<' &&
                             HtmlTag::Read(tokens[open.back()].value).name == name) {
                        token.pair = open.back();
                        tokens[open.back()].pair = tokens.size();
                        open.pop_back();
                    }
                    tokens.push_back(token);
                    s.remove_prefix(tag.size);
                    continue;
                }
            }

            if (ch == L'[') {
                open.push_back(tokens.size());
                tokens.push_back({s.substr(0, 1), ch});
                s.remove_prefix(1);
                continue;
            }
            if (ch == L']' && !open.empty() && tokens[open.back()].kind == L'[') {
                const auto start = open.back();
                open.pop_back();
                const auto end = s.substr(0, 2) == L"](" ? DestinationEnd(s, 2) : s.npos;
                if (end != s.npos && end > 2 && start + 1 < tokens.size()) {
                    tokens[start].pair = tokens.size();
                    tokens.push_back({s.substr(2, end - 2), ch, start});
                    s.remove_prefix(end + 1);
                    continue;
                }
            }
            if (ch == L'!') {
                const auto image = MarkdownImage::Read(s);
                if (image.length) {
                    tokens.push_back({s.substr(0, image.length), ch});
                    s.remove_prefix(image.length);
                    continue;
                }
            }
            if (ch == L'\\' && s.size() > 1 &&
                std::wstring_view(L"\\`*_{}[]()#+-.!>~|$%&").find(s[1]) != s.npos) {
                tokens.push_back({s.substr(1, 1), 0});
                s.remove_prefix(2);
                continue;
            }
            if (ch == L'`' || (math && ch == L'$')) {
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
            size_t n = s.find_first_of(L"\\`$*~!<[]", 1);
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
            } else if (t.kind == L'K') {
                AppendDecoded(text, t.value);
                runs.push_back(Run::Code(t.offset, text.size() - t.offset));
            } else if (t.kind == L'!') {
                const auto image = MarkdownImage::Read(t.value);
                const auto description = image.Description();
                text.append(description);
                if (auto slot = image.Resolve(images, requests)) {
                    auto view = std::make_shared<MarkdownPicture>(slot, description);
                    objects.push_back({{UINT32(t.offset), UINT32(description.size())},
                        [view](const RichLabel::InlineContext &ctx) {
                            const auto &pixels = view->slot->pixels;
                            if (!pixels) return Microsoft::WRL::ComPtr<IDWriteInlineObject>{};
                            const float w = (std::min)(ctx.width, ctx.fontSize * pixels->width / pixels->height);
                            const float h = w * pixels->height / pixels->width;
                            return MakeInlineWidget(view, ctx.painter, ctx.owner, w, h, h * .85f);
                        }});
                }
            } else if (t.kind == L'$') {
                Formula(t.value, MarkdownPrefix(t.value, t.kind), math);
            } else if (t.pair == s.npos) {
                AppendDecoded(text, t.value);
            } else if (t.pair < i) {
                Run r;
                r.at = tokens[t.pair].offset;
                r.len = text.size() - r.at;
                if (t.kind == L']' || (t.kind == L'<' && HtmlTag::Read(t.value).name == L"a")) {
                    const auto tag = HtmlTag::Read(tokens[t.pair].value);
                    if (!tag.id.empty()) ids.emplace_back(tag.id);
                    const auto target = t.kind == L']' ? t.value : tag.href;
                    if (target.empty() || !r.len) continue;
                    links.push_back({r.at, text.size(), std::wstring(target)});
                    r.underline = true;
                } else if (t.kind == L'<') {
                    const auto name = HtmlTag::Read(t.value).name;
                    r.bold = name == L"b" || name == L"strong";
                    r.italic = name == L"i" || name == L"em";
                    r.strike = name == L"del" || name == L"s";
                    r.underline = name == L"u";
                } else {
                    r.strike = t.kind == L'~';
                    r.bold = !r.strike && t.value.size() >= 2;
                    r.italic = !r.strike && t.value.size() != 2;
                }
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

inline void SetMarkdownInline(RichLabel &label, std::wstring_view source, const MarkdownMath &math = {},
                              const MarkdownImages &images = {}) {
    detail::MarkdownLine line;
    line.Parse(source, math, images);
    line.Apply(label);
}

namespace detail {

// Text drags belong to the document. Only the code toolbar and scrollbar
// take their own capture, even when the block lives inside an alert.
struct DocumentCode : CodeBlock {
    using CodeBlock::CodeBlock;
    bool Covers(float x, float y) const override { return ControlHit(x, y); }
    bool Focusable() const override { return ScrollMax() > 0; }
};

struct DocumentAlert : MarkdownAlert {
    using MarkdownAlert::MarkdownAlert;
    bool Covers(float x, float y) const override {
        for (const auto &child : children)
            if (child->visible && child->Covers(x - rect.left, y - rect.top)) return true;
        return false;
    }
};

struct DocumentLabel : RichLabel {
    using RichLabel::RichLabel;
    size_t heading = 0;
    std::vector<MarkdownLink> links;
};

struct DocumentPart {
    RectF box;
    RichLabel *label = nullptr;
    CodeBlock *code = nullptr;
    MarkdownPicture *picture = nullptr;
    MarkdownTable *table = nullptr;
    MarkdownAlert *alert = nullptr;
    size_t row = 0;

    const std::wstring &Text() const {
        return label ? label->GetText() : code ? code->GetText() : picture->fallback.GetText();
    }

    void Select(size_t a, size_t b) const {
        if (label) label->SetSelection(a, b);
        else if (code) code->SetSelection(a, b);
        else picture->selected = a != b;
    }

    size_t Hit(const Fonts &fonts, float x, float y) const {
        if (y < box.top) return 0;
        if (y >= box.bottom) return Text().size();
        x -= box.left;
        y -= box.top;
        if (code) return code->HitOffset(fonts, x, y);
        if (label) return label->HitOffset(fonts, x, y);
        return x > Width(box) / 2 ? Text().size() : 0;
    }
};

inline void DocumentParts(const Widget &parent, PointF origin, std::vector<DocumentPart> &out,
                          MarkdownTable *table = nullptr, MarkdownAlert *alert = nullptr) {
    for (size_t i = 0; i < parent.children.size(); ++i) {
        auto *w = parent.children[i].get();
        if (!w->visible) continue;
        const auto r = w->VisualBounds();
        const auto pos = Point(origin.x + r.left, origin.y + r.top);
        if (auto *grid = dynamic_cast<MarkdownTable *>(w)) {
            DocumentParts(*grid, pos, out, grid, alert);
        } else if (auto *note = dynamic_cast<MarkdownAlert *>(w)) {
            DocumentParts(*note, pos, out, nullptr, note);
        } else {
            DocumentPart part{Rect(pos.x, pos.y, Width(r), Height(r))};
            part.code = dynamic_cast<CodeBlock *>(w);
            part.label = dynamic_cast<RichLabel *>(w);
            part.picture = dynamic_cast<MarkdownPicture *>(w);
            if (!part.code && !part.label && !part.picture) continue;
            part.table = table;
            part.alert = alert;
            if (alert && w == alert->children.front().get()) part.box.left += 24;
            if (table) part.row = table->RowOf(i);
            out.push_back(part);
        }
    }
}

struct SelectedContent {
    std::wstring text, html, markdown;
};

// Close runs at the selection boundaries as well as their actual ends.
// Sorting outer spans first keeps nested bold/italic/code tags balanced.
inline void AppendRuns(SelectedContent &out, const RichLabel &label, size_t first, size_t last) {
    struct Span { size_t start, end; std::wstring tag, marker; };
    std::vector<Span> spans;
    for (auto &r : label.Runs()) {
        const auto a = (std::max)(first, r.at), b = (std::min)(last, r.at + r.len);
        if (a >= b) continue;
        if (r.bold) spans.push_back({a,b,L"strong",L"**"});
        if (r.italic) spans.push_back({a,b,L"em",L"*"});
        if (r.underline) spans.push_back({a,b,L"u",L""});
        if (r.strike) spans.push_back({a,b,L"del",L"~~"});
        if (r.code) spans.push_back({a,b,L"code",L"`"});
    }
    std::stable_sort(spans.begin(), spans.end(), [](const Span &a, const Span &b) {
        return a.start == b.start ? a.end > b.end : a.start < b.start;
    });
    std::vector<const Span *> open;
    size_t start = first;
    auto emit = [&](size_t end) {
        auto t = std::wstring_view(label.GetText()).substr(start, end - start);
        out.html += EscapeHtml(t, true);
        out.markdown += t;
        start = end;
    };
    auto close = [&] {
        const auto &span = *open.back();
        emit(span.end);
        out.html += L"</" + span.tag + L">";
        out.markdown += span.marker;
        open.pop_back();
    };
    for (const auto &span : spans) {
        while (!open.empty() && open.back()->end <= span.start) close();
        emit(span.start);
        out.html += L"<" + span.tag + L">";
        out.markdown += span.marker;
        open.push_back(&span);
    }
    while (!open.empty()) close();
    emit(last);
}

using DocumentPosition = std::pair<size_t, size_t>;

inline SelectedContent FormatSelection(const std::vector<DocumentPart> &parts, DocumentPosition a,
                                       DocumentPosition b, const std::wstring &source) {
    SelectedContent out;
    if (b < a) std::swap(a, b);
    if (a == b || b.first >= parts.size()) return out;
    for (size_t i = a.first; i <= b.first; ++i) {
        const auto &part = parts[i];
        const auto &s = part.Text();
        const size_t first = i == a.first ? (std::min)(s.size(), a.second) : 0;
        const size_t last = i == b.first ? (std::min)(s.size(), b.second) : s.size();
        const auto t = std::wstring_view(s).substr(first, last - first);
        const auto *prev = i == a.first ? nullptr : &parts[i - 1];
        const auto *next = i == b.first ? nullptr : &parts[i + 1];
        const bool sameGrid = prev && part.table && prev->table == part.table;
        const bool sameRow = sameGrid && prev->row == part.row;
        if (prev) {
            out.text += sameRow ? L"\t" : sameGrid ? L"\n" : L"\n\n";
            out.markdown += sameRow ? L" | " : sameGrid ? L"\n" : L"\n\n";
        }
        out.text += t;
        if (part.alert && (!prev || prev->alert != part.alert)) out.html += L"<blockquote>";
        if (part.table && !sameGrid) out.html += L"<table>";
        if (part.table && !sameRow) out.html += L"<tr>";
        if (part.code) {
            out.html += L"<pre><code>" + EscapeHtml(t) + L"</code></pre>";
            std::wstring fence = L"```";
            while (t.find(fence) != t.npos) fence += L'`';
            out.markdown += fence + part.code->LanguageTag() + L"\n";
            out.markdown += t;
            out.markdown += L"\n" + fence;
        } else {
            auto *line = dynamic_cast<DocumentLabel *>(part.label);
            std::wstring tag = L"p";
            if (part.table) tag = part.row ? L"td" : L"th";
            else if (line && line->heading) {
                tag = L"h" + std::to_wstring(line->heading);
                out.markdown += std::wstring(line->heading, L'#') + L" ";
            }
            out.html += L"<" + tag + L">";
            if (part.label) AppendRuns(out, *part.label, first, last);
            else { out.html += EscapeHtml(t); out.markdown += t; }
            out.html += L"</" + tag + L">";
        }
        if (part.table) {
            if (!next || next->table != part.table || next->row != part.row) out.html += L"</tr>";
            if (!next || next->table != part.table) out.html += L"</table>";
        }
        if (part.alert && (!next || next->alert != part.alert)) out.html += L"</blockquote>";
    }
    if (a.first == 0 && a.second == 0 && b.first + 1 == parts.size() && b.second == parts.back().Text().size())
        out.markdown = source;
    return out;
}

} // namespace detail


// A content-sized column. The host decides whether it scrolls with other controls.
struct MarkdownView : View {
    explicit MarkdownView(std::wstring_view source = {}, MarkdownMath math = {}, MarkdownImages images = {})
        : math_(std::move(math)), images_(std::move(images)) {
        auto *stack = new DocumentLayout;
        stack->padX = 0;
        stack->spec.gap = 10;
        SetLayout(stack);
        SetMarkdown(source);
    }

    bool Focusable() const override { return true; }
    // Only fragment-only links are local. The application owns every other
    // destination, including its fragment, and may replace this view on click.
    std::function<void(std::wstring)> onLink;

    const Widget *FindAnchor(std::wstring_view id) const {
        if (!id.empty() && id.front() == L'#') id.remove_prefix(1);
        if (id.empty()) return this;
        const auto found = anchors_.find(id);
        if (found == anchors_.end() || found->second >= children.size()) return nullptr;
        return children[found->second].get();
    }

    bool ScrollToAnchor(std::wstring_view id, bool glide = true) {
        if (!FindAnchor(id) || !Viewport()) return false;
        // The document may have just been replaced or its page just shown.
        pendingJump_ = Jump{std::wstring(id), glide};
        InvalidateLayout();
        return true;
    }

    HCURSOR NativeCursor() const override {
        const auto p = Cursor();
        return LoadCursorW(nullptr, PointerAt(p.x, p.y).cursor);
    }
    void OnClick() override {
        auto target = std::exchange(pressedLink_, {});
        if (target.empty()) return;
        const auto p = Cursor();
        if (surface() && LinkAt(p.x, p.y) != target) return;
        if (target.front() == L'#') ScrollToAnchor(target);
        else if (auto open = onLink) open(std::move(target));
    }
    bool Dragging() const override { return selecting_; }
    bool TracksPointer() const override { return selecting_; }

    void ClearSelection() {
        if (anchor_ != end_) UpdateSelection(Parts(), {}, {});
        anchor_ = end_ = {};
    }
    void SelectAll() {
        const auto parts = Parts();
        if (!parts.empty()) UpdateSelection(parts, {}, {parts.size() - 1, parts.back().Text().size()});
    }
    std::wstring SelectedText() const { return Selection().text; }
    std::wstring SelectedMarkdown() const { return Selection().markdown; }
    bool CopySelection(bool asMarkdown = false) const {
        if (!surface()) return false;
        const auto data = Selection();
        if (asMarkdown) return detail::CopyFormatted(surface()->hwnd, data.markdown, {}, data.markdown);
        return detail::CopyFormatted(surface()->hwnd, data.text, data.html, data.markdown);
    }

    void OnPress(float x, float y, MouseButton button) override {
        if (button == MouseButton::Left) OnPress(x, y);
    }
    void OnPress(float x, float y) override {
        const bool extend = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        pressedLink_ = extend ? std::wstring{} : LinkAt(x, y);
        if (surface() && surface()->capturing == Surface::Hand::Finger) return;
        selecting_ = true;
        const auto parts = Parts();
        const auto at = Position(parts, x, y, false);
        UpdateSelection(parts, extend ? anchor_ : at, at);
    }
    void OnDrag(float x, float y) override {
        if (!pressedLink_.empty() && LinkAt(x, y) != pressedLink_) pressedLink_.clear();
        if (!selecting_) return;
        const auto parts = Parts();
        UpdateSelection(parts, anchor_, Position(parts, x, y, true));
        if (anchor_ != end_) pressedLink_.clear();
        if (!surface()) return;
        const auto area = VisibleArea();
        if (y < area.top || y > area.bottom) {
            if (!autoScroll_.Running()) autoScroll_.Start(surface(), 32, [this] {
                const auto p = Cursor();
                const auto area = VisibleArea();
                const float dy = p.y - std::clamp(p.y, area.top, area.bottom);
                if (!dy) { autoScroll_.Stop(); return; }
                for (auto *w = parent; w; w = w->parent)
                    if (w->DragScroll(std::clamp(dy, -40.f, 40.f))) break;
                const auto cursor = Cursor();
                const auto parts = Parts();
                UpdateSelection(parts, anchor_, Position(parts, cursor.x, cursor.y, false));
            });
        } else autoScroll_.Stop();
    }
    void OnRelease() override { selecting_ = false; autoScroll_.Stop(); }
    void OnPressCanceled() override { pressedLink_.clear(); OnRelease(); }
    void OnBlur() override { OnPressCanceled(); ClearSelection(); }
    bool OnKey(WPARAM key) override {
        if (GetKeyState(VK_CONTROL) & 0x8000) {
            if (key == 'A') { SelectAll(); return true; }
            if (key == 'C') return CopySelection((GetKeyState(VK_SHIFT) & 0x8000) != 0);
        }
        if (key == VK_ESCAPE && anchor_ != end_) { ClearSelection(); return true; }
        const auto parts = Parts();
        if (end_.first >= parts.size()) return false;
        auto *code = parts[end_.first].code;
        return code && code->OnKey(key);
    }
    bool OnHorizontalWheel(float x, float y, float notches) override {
        for (const auto &part : Parts())
            if (part.code && Inside(part.box, x, y)) return part.code->OnHorizontalWheel(x, y, notches);
        return false;
    }
    bool OnWheel(float x, float y, float notches) override {
        return (GetKeyState(VK_SHIFT) & 0x8000) && OnHorizontalWheel(x, y, -notches);
    }

private:
    struct Jump { std::wstring id; bool glide; };
    std::optional<Jump> pendingJump_;
    std::map<std::wstring, size_t, std::less<>> anchors_;
    std::wstring pressedLink_;
    bool hasLinks_ = false;

    ScrollView *Viewport() const {
        for (auto *w = parent; w; w = w->parent)
            if (auto *view = dynamic_cast<ScrollView *>(w)) return view;
        return nullptr;
    }

    struct DocumentLayout : StackLayout {
        void Arrange(const Room &room, const RectF &box) override {
            StackLayout::Arrange(room, box);
            auto &doc = *static_cast<MarkdownView *>(host());
            if (!doc.pendingJump_ || room.width <= 0) return;
            auto *view = doc.Viewport();
            if (!view || Height(view->rect) <= 0) return;
            const auto jump = std::exchange(doc.pendingJump_, std::nullopt);
            float y = 0;
            for (auto *w = doc.FindAnchor(jump->id); w; w = w->parent) {
                if (w == view->content) {
                    view->ScrollTo(y, jump->glide);
                    return;
                }
                y += w->rect.top;
            }
        }
    };

    struct PointerHit {
        LPCWSTR cursor = kCursorArrow;
        std::wstring_view link;
    };

    // Selection snaps to the nearest caret. Hover must stay inside the text
    // or the code body, even when the whole column receives pointer events.
    PointerHit PointerAt(float x, float y) const {
        for (const auto &part : Parts()) {
            if (!Inside(part.box, x, y)) continue;
            const float dx = x - part.box.left, dy = y - part.box.top;
            if (auto *code = part.code) {
                const float cx = code->rect.left + dx, cy = code->rect.top + dy;
                if (code->BodyHit(cx, cy) && !code->ControlHit(cx, cy))
                    return {kCursorIBeam, {}};
                return {};
            }
            if (!part.label) return {};
            const auto &fonts = surface() ? surface()->fonts : CurrentFonts();
            size_t at;
            if (!part.label->HitCharacter(fonts, dx, dy, at)) return {};
            if (auto *line = dynamic_cast<detail::DocumentLabel *>(part.label))
                for (const auto &link : line->links)
                    if (at >= link.start && at < link.end) return {kCursorHand, link.target};
            return {kCursorIBeam, {}};
        }
        return {};
    }

    std::wstring LinkAt(float x, float y) const {
        return hasLinks_ ? std::wstring(PointerAt(x, y).link) : std::wstring{};
    }

    void RegisterHeading(const std::wstring &text) {
        std::wstring base;
        for (auto ch : text) {
            if (ch == L' ') base += L'-';
            else if (ch == L'-' || ch == L'_' || IsCharAlphaNumericW(ch))
                base += wchar_t(towlower(ch));
        }
        if (base.empty()) return;
        auto id = base;
        for (size_t n = 1; !anchors_.emplace(id, children.size() - 1).second; ++n)
            id = base + L"-" + std::to_wstring(n);
    }

    using PositionInText = detail::DocumentPosition;
    using PartList = std::vector<detail::DocumentPart>;
    PositionInText anchor_{}, end_{};
    bool selecting_ = false;
    Timer autoScroll_;

    PartList Parts() const {
        PartList parts;
        detail::DocumentParts(*this, Point(rect.left, rect.top), parts);
        return parts;
    }
    detail::SelectedContent Selection() const {
        return detail::FormatSelection(Parts(), anchor_, end_, source_);
    }
    PositionInText Position(const PartList &parts, float x, float y, bool drag) const {
        if (parts.empty()) return {};
        size_t nearest = 0;
        float best = (std::numeric_limits<float>::max)();
        for (size_t i = 0; i < parts.size(); ++i) {
            const auto &r = parts[i].box;
            const float dx = (std::max)({0.f, r.left - x, x - r.right});
            const float dy = (std::max)({0.f, r.top - y, y - r.bottom});
            const float distance = dx * dx + dy * dy;
            if (distance < best) { best = distance; nearest = i; }
            if (best == 0) break;
        }
        const auto &part = parts[nearest];
        if (drag && part.code && nearest == anchor_.first)
            part.code->FollowSelection(x - part.box.left);
        const auto &fonts = surface() ? surface()->fonts : CurrentFonts();
        return {nearest, part.Hit(fonts, x, y)};
    }
    void UpdateSelection(const PartList &parts, PositionInText anchor, PositionInText end) {
        if (anchor == anchor_ && end == end_) return;
        const auto a = (std::min)(anchor, end), b = (std::max)(anchor, end);
        const auto first = (std::min)({a.first, anchor_.first, end_.first});
        const auto last = (std::max)({b.first, anchor_.first, end_.first});
        for (size_t i = first; i <= last && i < parts.size(); ++i) {
            if (i < a.first || i > b.first) parts[i].Select(0, 0);
            else parts[i].Select(i == a.first ? a.second : 0,
                                 i == b.first ? b.second : parts[i].Text().size());
        }
        anchor_ = anchor;
        end_ = end;
        Invalidate();
    }

public:

    bool CodeCopyButtonsVisible() const { return copyButtons_; }

    void SetCodeCopyButtonsVisible(bool show) {
        copyButtons_ = show;
        ForCodeBlocks(*this, [show](CodeBlock &block) { block.SetCopyButtonVisible(show); });
    }

    bool CodeWrap() const { return codeWrap_; }
    void SetCodeWrap(bool wrap) {
        codeWrap_ = wrap;
        ForCodeBlocks(*this, [wrap](CodeBlock &block) { block.SetWrap(wrap); });
    }

    float CodeLineHeight() const { return codeLineHeight_; }
    void SetCodeLineHeight(float multiple) {
        if (!std::isfinite(multiple) || multiple <= 0) return;
        codeLineHeight_ = multiple;
        ForCodeBlocks(*this, [multiple](CodeBlock &block) { block.SetLineHeight(multiple); });
    }

    // The loader owns scheduling. Complete on the UI thread, synchronously or later.
    void SetImageLoader(MarkdownImageLoader loader) {
        loader_ = std::move(loader);
        SetMarkdown(source_);
    }

    void SetMarkdown(std::wstring_view source) {
        OnPressCanceled();
        pendingJump_.reset();
        anchors_.clear();
        hasLinks_ = false;
        anchor_ = end_ = {};
        source_ = std::wstring(source);
        generation_ = std::make_shared<int>(0);
        const auto oldCount = children.size();
        detail::ImageRequests requests;
        Append(*this, source_, loader_ ? &requests : nullptr);
        for (size_t i = oldCount; i > 0; --i) Remove(children[i - 1].get());
        for (auto &entry : anchors_) entry.second -= oldCount;
        InvalidateLayout();
        Invalidate();

        // Dispatch after building the tree. Repeated destinations share a slot.
        auto load = loader_;
        std::weak_ptr<int> generation = generation_;
        for (const auto &entry : requests) {
            if (generation.expired()) break;
            load(entry.first, [this, generation, weak = std::weak_ptr<detail::ImageSlot>(entry.second)]
                 (std::shared_ptr<const ImagePixels> pixels) {
                auto slot = weak.lock();
                if (generation.expired() || !slot || !detail::ValidPixels(pixels)) return;
                slot->pixels = std::move(pixels);
                InvalidateLayout();
                Invalidate();
            });
        }
    }

private:
    template<class F>
    static void ForCodeBlocks(View &target, const F &apply) {
        for (const auto &child : target.children) {
            if (auto *block = dynamic_cast<CodeBlock *>(child.get())) apply(*block);
            if (auto *alert = dynamic_cast<MarkdownAlert *>(child.get())) ForCodeBlocks(*alert, apply);
        }
    }

    void Append(View &target, std::wstring_view source, detail::ImageRequests *requests) {
        auto addText = [&](View &parent, std::wstring_view text, TextRole role = TextRole::Body) {
            auto *label = parent.Add(new detail::DocumentLabel(L"", role));
            label->wrap = true;
            label->SetLineHeight(detail::markdownLineHeight);
            detail::MarkdownLine line;
            line.Parse(text, math_, images_, requests);
            for (const auto &id : line.ids) anchors_.emplace(id, children.size() - 1);
            if (!line.links.empty()) hasLinks_ = true;
            label->links = std::move(line.links);
            line.Apply(*label);
            return label;
        };
        std::wstring paragraph;
        bool hardBreak = false;
        auto flush = [&] {
            if (!paragraph.empty()) addText(target, paragraph);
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
            const auto remaining = source;
            const auto original = next();
            const auto line = detail::MarkdownTrim(original);
            if (line.empty()) { flush(); continue; }
            // A standalone anchor names the next block without adding an empty row.
            const auto tag = detail::HtmlTag::Read(line);
            if (&target == this && tag.name == L"a" && !tag.closing && !tag.id.empty() &&
                line.substr(tag.size) == L"</a>") {
                flush();
                anchors_.emplace(tag.id, children.size());
                continue;
            }
            const auto kind = detail::AlertMarker(line);
            if (&target == this && kind) {
                flush();
                std::wstring body;
                wchar_t fence = 0;
                size_t fenceLength = 0;
                while (!source.empty()) {
                    const auto before = source;
                    auto quoted = next();
                    const auto at = quoted.find_first_not_of(L" \t");
                    if (at == quoted.npos || quoted[at] != L'>' ||
                        (!fence && detail::AlertMarker(quoted.substr(at)))) {
                        source = before;
                        break;
                    }
                    quoted.remove_prefix(at + 1);
                    if (!quoted.empty() && quoted.front() == L' ') quoted.remove_prefix(1);
                    const auto content = detail::MarkdownTrim(quoted);
                    if (!content.empty() && (content.front() == L'`' || content.front() == L'~')) {
                        const size_t count = detail::MarkdownPrefix(content, content.front());
                        if (!fence && count >= 3) {
                            fence = content.front();
                            fenceLength = count;
                        } else if (content.front() == fence && count >= fenceLength && count == content.size()) {
                            fence = 0;
                        }
                    }
                    body.append(quoted);
                    body += L'\n';
                }
                Append(*target.Add(new detail::DocumentAlert(*kind)), body, requests);
                continue;
            }
            if (line.find(L'|') != line.npos && !source.empty() &&
                line.substr(0, 3) != L"```" && line.substr(0, 3) != L"~~~") {
                const auto before = source;
                const auto align = detail::TableAlignment(detail::MarkdownTrim(next()));
                const auto heading = detail::TableCells(line);
                if (!align.empty() && align.size() == heading.size()) {
                    flush();
                    auto *table = target.Add(new detail::MarkdownTable(align.size()));
                    auto row = [&](const auto &cells, TextRole role) {
                        const auto count = (std::min)(align.size(), cells.size());
                        for (size_t i = 0; i < count; ++i)
                            addText(*table, cells[i], role)->SetAlign(align[i]);
                        table->EndRow();
                    };
                    row(heading, TextRole::Strong);
                    while (!source.empty()) {
                        const auto rest = source;
                        const auto raw = detail::MarkdownTrim(next());
                        auto cells = detail::TableCells(raw);
                        if (cells.empty() || raw.substr(0, 3) == L"```" || raw.substr(0, 3) == L"~~~") {
                            source = rest;
                            break;
                        }
                        row(cells, TextRole::Body);
                    }
                    continue;
                }
                source = before;
            }
            auto image = detail::MarkdownImage::Read(line);
            detail::PictureTags picture;
            if (line.substr(0, 9) == L"<picture>") {
                const auto rest = remaining.substr(size_t(line.data() - remaining.data()));
                const auto end = rest.find(L"</picture>");
                if (end != rest.npos && picture.Read(rest.substr(9, end - 9))) {
                    source = rest.substr(end + 10);
                    image = {picture.image.alt, picture.image.src, line.size()};
                }
            }
            if (image.length == line.size()) {
                flush();
                auto slot = image.Resolve(images_, requests);
                std::shared_ptr<detail::ImageSlot> dark;
                if (!picture.dark.empty())
                    dark = detail::MarkdownImage{{}, picture.dark}.Resolve(images_, requests);
                if (slot || dark) {
                    auto *view = target.Add(new detail::MarkdownPicture(slot ? slot : dark, image.Description()));
                    view->dark = std::move(dark);
                    view->widthHint = (picture.image.size ? picture.image : detail::HtmlTag::Read(line)).WidthHint();
                } else {
                    auto *alt = target.Add(new RichLabel(image.Description()));
                    alt->wrap = true;
                    alt->SetLineHeight(detail::markdownLineHeight);
                }
                continue;
            }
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
                auto *block = target.Add(new detail::DocumentCode(std::move(code), std::wstring(detail::MarkdownTrim(line.substr(n)))));
                block->SetCopyButtonVisible(copyButtons_);
                block->SetWrap(codeWrap_);
                block->SetLineHeight(codeLineHeight_);
            } else if (math_ && (line == L"$$" ||
                       (line.size() > 4 && line.substr(0, 2) == L"$$" && line.substr(line.size() - 2) == L"$$"))) {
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
                auto *label = target.Add(new RichLabel(formula));
                label->wrap = true;
                label->SetLineHeight(detail::markdownLineHeight);
                label->SetAlign(TextAlign::Center);
                if (formula.size() > 4 && formula.substr(formula.size() - 2) == L"$$") {
                    detail::MarkdownLine display;
                    display.Formula(formula, 2, math_);
                    display.Apply(*label);
                }
            } else if (ch == L'#' && n <= 6 && n < line.size() && line[n] == L' ') {
                flush();
                auto *heading = addText(target, detail::MarkdownTrim(line.substr(n)),
                                        n <= 2 ? TextRole::Subtitle : TextRole::Strong);
                heading->heading = n;
                RegisterHeading(heading->GetText());
            } else if ((ch == L'-' || ch == L'+' || ch == L'*') && line.size() > 2 && line[1] == L' ') {
                flush();
                addText(target, L"\u2022  " + std::wstring(line.substr(2)));
            } else {
                if (!paragraph.empty()) paragraph += hardBreak ? L'\n' : L' ';
                paragraph.append(line);
                hardBreak = original.size() >= 2 && original.substr(original.size() - 2) == L"  ";
            }
        }
        flush();
    }

    MarkdownImageLoader loader_;
    std::wstring source_;
    std::shared_ptr<int> generation_;
    MarkdownMath math_;
    MarkdownImages images_;
    bool copyButtons_ = false, codeWrap_ = false;
    float codeLineHeight_ = CodeBlock::defaultLineHeight;

};

} // namespace micula
