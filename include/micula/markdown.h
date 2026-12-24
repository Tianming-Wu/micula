#pragma once

#include "code_block.h"
#include "image_view.h"
#include "markdown_alert.h"
#include "rich_label.h"
#include "stack_layout.h"
#include "view.h"

#include <map>
#include <optional>
#include <string_view>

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

inline Microsoft::WRL::ComPtr<IDWriteInlineObject> MakeInlineWidget(
    const std::shared_ptr<Widget> &view, const Painter *p, Surface *surface,
    float width, float height, float baseline, float pad = 0) {
    Microsoft::WRL::ComPtr<IDWriteInlineObject> object;
    object.Attach(new InlineWidget(view, p, surface,
        {width + 2 * pad, height + 2 * pad, baseline + pad, FALSE}, pad));
    return object;
}

} // namespace detail

// An empty factory leaves the original delimiters and formula readable.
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

struct MarkdownImage {
    std::wstring_view alt, key;
    size_t length = 0;

    static MarkdownImage Read(std::wstring_view s) {
        if (s.substr(0, 2) != L"![") return {};
        const size_t close = s.find(L']', 2);
        if (close == s.npos || s.substr(close, 2) != L"](") return {};
        const auto start = close + 2;
        size_t depth = 1;
        for (size_t i = start; i < s.size(); ++i) {
            if (s[i] == L'(') ++depth;
            if (s[i] == L')' && --depth == 0) {
                if (i == start) return {};
                return {s.substr(2, close - 2), s.substr(start, i - start), i + 1};
            }
        }
        return {};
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
        const auto &pixels = slot->pixels;
        if (!pixels) return fallback.Measure(room);
        const float h = std::clamp(room.width, 0.f, float(pixels->width)) * pixels->height / pixels->width;
        return {Axis::Fill(), Axis::Content(h)};
    }
    void Paint(const Painter &p) override {
        if (slot->pixels) PaintSource(p, slot->pixels);
        else {
            fallback.rect = rect;
            fallback.Paint(p);
        }
    }
    const wchar_t *AccessibleName() const override { return fallback.AccessibleName(); }
    int AccessibleType() const override { return UIA_ImageControlTypeId; }
    bool Covers(float, float) const override { return false; }

    std::shared_ptr<ImageSlot> slot;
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
            size_t n = s.find_first_of(L"\\`$*~!", 1);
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

inline void SetMarkdownInline(RichLabel &label, std::wstring_view source, const MarkdownMath &math = {},
                              const MarkdownImages &images = {}) {
    detail::MarkdownLine line;
    line.Parse(source, math, images);
    line.Apply(label);
}

// A content-sized column. The host decides whether it scrolls with other controls.
struct MarkdownView : View {
    explicit MarkdownView(std::wstring_view source = {}, MarkdownMath math = {}, MarkdownImages images = {})
        : math_(std::move(math)), images_(std::move(images)) {
        auto *stack = new StackLayout;
        stack->padX = 0;
        stack->spec.gap = 10;
        SetLayout(stack);
        SetMarkdown(source);
    }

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
        source_ = std::wstring(source);
        generation_ = std::make_shared<int>(0);
        const auto oldCount = children.size();
        detail::ImageRequests requests;
        Append(*this, source_, loader_ ? &requests : nullptr);
        for (size_t i = oldCount; i > 0; --i) Remove(children[i - 1].get());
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
            auto *label = parent.Add(new RichLabel(L"", role));
            label->wrap = true;
            label->SetLineHeight(detail::markdownLineHeight);
            detail::MarkdownLine line;
            line.Parse(text, math_, images_, requests);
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
            const auto original = next();
            const auto line = detail::MarkdownTrim(original);
            if (line.empty()) { flush(); continue; }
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
                Append(*target.Add(new MarkdownAlert(*kind)), body, requests);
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
            const auto image = detail::MarkdownImage::Read(line);
            if (image.length == line.size()) {
                flush();
                if (auto slot = image.Resolve(images_, requests))
                    target.Add(new detail::MarkdownPicture(std::move(slot), image.Description()));
                else {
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
                auto *block = target.Add(new CodeBlock(std::move(code), std::wstring(detail::MarkdownTrim(line.substr(n)))));
                block->SetCopyButtonVisible(copyButtons_);
                block->SetWrap(codeWrap_);
                block->SetLineHeight(codeLineHeight_);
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
                addText(target, detail::MarkdownTrim(line.substr(n)), n <= 2 ? TextRole::Subtitle : TextRole::Strong);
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
