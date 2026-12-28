#include <micula/syntax.h>
#include <micula/micula.h>
#include <cstdio>
#include <random>
#include <tuple>
#include <cstdlib>

using namespace micula;
using Microsoft::WRL::ComPtr;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr); std::exit(1); } } while (0)

static ComPtr<ID2D1SolidColorBrush> Ink(IDWriteTextLayout *layout, UINT32 at) {
    ComPtr<IUnknown> effect;
    CHECK(layout && SUCCEEDED(layout->GetDrawingEffect(at, &effect)));
    ComPtr<ID2D1SolidColorBrush> brush;
    if (effect) CHECK(SUCCEEDED(effect.As(&brush)));
    return brush;
}

static void RegexPatterns() {
    using T = SyntaxToken;
    using V = std::wstring_view;
    CHECK(Syntax::ForLanguage(L"Regex") == Syntax::Regex());
    CHECK(Syntax::ForLanguage(L"regexp") == Syntax::Regex());
    auto scan = [](V text) {
        std::vector<SyntaxSpan> out;
        SyntaxBlock line(text, 9, out);
        Syntax::Regex()->HighlightBlock(line);
        CHECK(line.state == 0 && !line.continuation);
        size_t end = 0;
        for (auto span : out) {
            CHECK(span.at >= end && span.len > 0 && span.at+span.len <= text.size());
            end = span.at + span.len;
        }
        return out;
    };
    auto check = [&](V pattern, std::initializer_list<std::pair<V,T>> expected) {
        auto out = scan(pattern);
        CHECK(out.size() == expected.size());
        size_t i = 0;
        for (auto [text, kind] : expected) {
            CHECK(out[i].token == kind && pattern.substr(out[i].at, out[i].len) == text);
            ++i;
        }
    };
    check(LR"(^(?<id>\w{2,4}?)-\k<id>$)", {
        {L"^", T::Anchor}, {L"(?<", T::Group}, {L"id", T::GroupName}, {L">", T::Group},
        {LR"(\w)", T::Escape}, {L"{2,4}?", T::Quantifier}, {L")", T::Group},
        {LR"(\k<id>)", T::Backreference}, {L"$", T::Anchor}});
    check(LR"([?*{2}()\]\d]+|\{3\})", {
        {L"[?*{2}()", T::CharacterClass}, {LR"(\])", T::Escape}, {LR"(\d)", T::Escape},
        {L"]", T::CharacterClass}, {L"+", T::Quantifier}, {L"|", T::Operator},
        {LR"(\{)", T::Escape}, {LR"(\})", T::Escape}});
    check(LR"((?<=a)(?:b){2}(?!z).{1,}+\1)", {
        {L"(?<=", T::Group}, {L")", T::Group}, {L"(?:", T::Group}, {L")", T::Group},
        {L"{2}", T::Quantifier}, {L"(?!", T::Group}, {L")", T::Group},
        {L".", T::Operator}, {L"{1,}+", T::Quantifier}, {LR"(\1)", T::Backreference}});
    check(LR"((?P<name>\p{L}+)(?P=name))", {
        {L"(?P<", T::Group}, {L"name", T::GroupName}, {L">", T::Group},
        {LR"(\p{L})", T::Escape}, {L"+", T::Quantifier}, {L")", T::Group},
        {L"(?P=name)", T::Backreference}});
    check(LR"(\Q{4}?\E\)", {{LR"(\Q)", T::Escape}, {LR"(\E)", T::Escape}, {L"\\", T::Invalid}});
    check(LR"(a{12,)", {});
    check(LR"(\u0041\x42\b)", {{LR"(\u0041)", T::Escape}, {LR"(\x42)", T::Escape}, {LR"(\b)", T::Anchor}});

    std::vector<SyntaxSpan> out;
    SyntaxBlock line(L"\U0001F600=\\w+{3}", 7, out);
    line.SetToken(0, 2, T::Literal);
    line.HighlightRange(3, 3, Syntax::Regex());
    CHECK(line.state == 7 && out.size() == 3 && out[0].at == 0 && out[1].at == 3 && out[2].at == 5);
    SyntaxCache cache;
    cache.SetHighlighter(Syntax::Regex());
    CHECK(cache.Update(L"[abc\n\\w+\nx") == 3);
    CHECK(cache.Update(L"[abc]\n\\w+\nx") == 1);

    std::mt19937 rng(987);
    const V chars = LR"rx((?P<abc>)+*?[\]^{2,}$#|'\k\p\u\Q\E)rx";
    for (int i = 0; i < 500; ++i) {
        std::wstring pattern;
        for (int j = 0; j < 80; ++j) pattern += chars[rng()%chars.size()];
        scan(pattern);
    }
}

static void Presets() {
    using T = SyntaxToken;
    auto rgb = [](ColorF c) {
        return (unsigned(c.r*255+.5f)<<16) | (unsigned(c.g*255+.5f)<<8) | unsigned(c.b*255+.5f);
    };
    for (size_t i = 0; i < SyntaxPresets.size(); ++i) {
        const auto &entry = SyntaxPresets[i];
        CHECK(size_t(entry.preset) == i && !entry.name.empty() && !entry.id.empty());
        for (size_t j = 0; j < i; ++j) CHECK(entry.id != SyntaxPresets[j].id);
        SyntaxTheme theme(entry.preset);
        for (const auto &pair : theme.colors) CHECK(pair.light.a == 1 && pair.dark.a == 1);
    }
    SyntaxTheme modern(SyntaxPreset::VSCodeModern), classic(SyntaxPreset::VisualStudio);
    CHECK(rgb(modern.Resolve(T::Keyword, true)) == 0x569cd6);
    CHECK(rgb(modern.Resolve(T::ControlFlow, true)) == 0xc586c0);
    CHECK(rgb(modern.Resolve(T::TypeName, true)) == 0x4ec9b0);
    CHECK(rgb(modern.Resolve(T::Identifier, true)) == 0x9cdcfe);
    CHECK(rgb(modern.Resolve(T::Function, false)) == 0x795e26);
    CHECK(rgb(classic.Resolve(T::ControlFlow, true)) == 0x569cd6);
    CHECK(rgb(classic.Resolve(T::Function, true)) == 0xd4d4d4);
    modern.Set(T::Function, Rgb(0x123456));
    CHECK(rgb(SyntaxTheme(SyntaxPreset::VSCodeModern).Resolve(T::Function, true)) == 0xdcdcaa);
    std::vector<SyntaxSpan> out;
    SyntaxBlock line(L"struct Controller final : Window { int size() { return count; } };", 0, out);
    Syntax::Cpp()->HighlightBlock(line);
    const std::vector<T> expected{T::Keyword, T::TypeName, T::Keyword, T::TypeName, T::Type,
                                  T::Function, T::ControlFlow, T::Identifier};
    CHECK(out.size() == expected.size());
    for (size_t i = 0; i < out.size(); ++i) CHECK(out[i].token == expected[i]);
}

static void Standards() {
    using namespace Syntax;
    using T = SyntaxToken;
    static_assert(CppStandard::Latest == CppStandard::Cpp26);
    static_assert(CStandard::Latest == CStandard::C23);
    CHECK(Cpp() == ForLanguage(L"c++26") && C() == ForLanguage(L"c23"));
    CHECK(Cpp(CppStandard::Cpp17) == ForLanguage(L"CPP17 test"));
    CHECK(C(CStandard::C90) == ForLanguage(L"c89"));
    CHECK(!ForLanguage(L"cpp27") && !ForLanguage(L"c26"));
    auto first = [](std::wstring_view language, std::wstring_view text) {
        std::vector<SyntaxSpan> spans;
        SyntaxBlock line(text, 0, spans);
        ForLanguage(language)->HighlightBlock(line);
        return spans.empty() || spans.front().at ? T::Count : spans.front().token;
    };
    CHECK(first(L"cpp11", L"constexpr") == T::Keyword);
    CHECK(first(L"cpp14", L"concept") == T::Identifier);
    CHECK(first(L"cpp17", L"char8_t") == T::Identifier);
    CHECK(first(L"cpp20", L"char8_t") == T::Type);
    CHECK(first(L"cpp20", L"requires") == T::Keyword);
    CHECK(first(L"cpp17", L"module m;") == T::Identifier);
    CHECK(first(L"cpp20", L"module m;") == T::Keyword);
    CHECK(first(L"cpp20", L"module = 1;") == T::Identifier);
    CHECK(first(L"cpp20", L"#elifdef X") == T::Count);
    CHECK(first(L"cpp23", L"#elifdef X") == T::Preprocessor);
    CHECK(first(L"cpp23", L"contract_assert(x);") == T::Function);
    CHECK(first(L"cpp", L"contract_assert(x);") == T::Keyword);
    CHECK(first(L"cpp26", L"pre (x)") == T::Keyword);
    CHECK(first(L"cpp23", L"#embed <data>") == T::Count);
    CHECK(first(L"cpp26", L"#embed <data>") == T::Preprocessor);
    CHECK(first(L"c90", L"// test") == T::Count);
    CHECK(first(L"c99", L"// test") == T::Comment);
    CHECK(first(L"c90", L"inline") == T::Identifier);
    CHECK(first(L"c99", L"restrict") == T::Keyword);
    CHECK(first(L"c99", L"_Generic") == T::Identifier);
    CHECK(first(L"c11", L"_Generic") == T::Keyword);
    CHECK(first(L"c17", L"bool") == T::Identifier);
    CHECK(first(L"c23", L"bool") == T::Type);
    CHECK(first(L"c", L"typeof_unqual") == T::Keyword);
    CHECK(first(L"c", L"nullptr") == T::Literal);
    CHECK(first(L"c", L"class") == T::Identifier);
    CHECK(first(L"cpp", L"restrict") == T::Identifier);
    CHECK(first(L"cpp", L"u8R\"x(//)x\"") == T::String);
    SyntaxCache cache;
    cache.SetHighlighter(Cpp());
    CHECK(cache.Update(L"R\"abc(\n/*\n)abc\"; int n;\nreturn;") == 4);
    CHECK(cache.Update(L"R\"xyz(\n/*\n)abc\"; int n;\nreturn;") == 4);
    cache.ForEach([](auto span) { CHECK(span.token == T::String); });
    CHECK(cache.Update(L"R\"xyz(\n/*\n)xyz\"; int n;\nreturn;") == 2);
    cache.SetHighlighter(C(CStandard::C11));
    CHECK(cache.Update(L"// continued\\\nint x;\nreturn;") == 3);
    std::vector<T> tokens;
    cache.ForEach([&](auto span) { tokens.push_back(span.token); });
    CHECK(tokens.size() == 3 && tokens[1] == T::Comment && tokens[2] == T::ControlFlow);
}

static void LayoutGroups(const Fonts &fonts) {
    detail::CodeLayout layout;
    std::wstring source;
    for (int i = 0; i < 1024; ++i) source += L"int x;\r\n";
    CHECK(layout.Update(fonts, source, 0, 1.5f) == 32);
    CHECK(layout.GroupCount() == 32 && layout.ResidentCount() == 8);
    const float row = fonts.mono->GetFontSize()*1.5f;
    CHECK(layout.height == 1025*row);
    CHECK(layout.Hit(fonts, 0, row*32) == 32*8);
    CHECK(layout.Hit(fonts, 0, row*1000) == 1000*8);
    CHECK(layout.Hit(fonts, 0, row*1024) == source.size());
    CHECK(layout.ResidentCount() == 8);
    source[512*8+4] = L'y';
    CHECK(layout.Update(fonts, source, 0, 1.5f) == 1);
    CHECK(layout.Update(fonts, source, 0, 1.5f) == 0);
    source.insert(512*8, L"\n");
    CHECK(layout.Update(fonts, source, 0, 1.5f) == 1);
    CHECK(layout.height == 1026*row);
    CHECK(layout.Hit(fonts, 0, row*513) == 512*8+1);
    source.erase(512*8, 1);
    CHECK(layout.Update(fonts, source, 0, 1.5f) == 0);
    CHECK(layout.height == 1025*row);
    CHECK(layout.Update(fonts, source, 26, 1.5f) == 32);
    CHECK(layout.height > 1025*row);

    std::mt19937 rng(4321);
    source.resize(1040);
    const std::wstring pieces[] = {L"\n", L"\r", L"\r\n", L" ", L"int", L"", L"\n\n"};
    for (int n = 0; n < 120; ++n) {
        source.replace(rng()%(source.size()+1), rng()%6, pieces[rng()%7]);
        layout.Update(fonts, source, 94, 1.5f);
        TextLayoutOptions options;
        options.lineHeight = 1.5f;
        TextLayout full(fonts, fonts.mono, source, 94, options);
        auto extent = full.Extent(true);
        CHECK(layout.width == extent.width && layout.height == extent.height);
        for (int j = 0; j < 5; ++j) {
            const float y = float(rng()%unsigned(extent.height));
            CHECK(layout.Hit(fonts, 0, y) == detail::TextHit(full, 0, y, source.size()));
        }
    }
}

static void Separators(const Fonts &fonts) {
    struct Probe : RichLabel {
        using RichLabel::RichLabel;
        TextLayout Inspect(const Fonts &f) const { return StyledLayout(f, 420, {}, Spans(), {}, nullptr); }
    };
    auto object = [](const TextLayout &line, UINT32 at) {
        ComPtr<IDWriteInlineObject> item;
        CHECK(line && SUCCEEDED(line.Native()->GetInlineObject(at, &item)));
        return item;
    };
    Spec spec{};
    Room room{&fonts, &spec, 420};
    TextSeparator rule;
    CHECK(rule.Measure(room).w.size > 1 && !rule.Covers(0, 0));
    struct Caption : Label {
        using Label::Label;
        using Label::Paragraph;
    };
    Caption caption(L"A\u00b7B \u00b7 C");
    CHECK(caption.GetMiddleDotMode() == MiddleDotMode::Spaced);
    CHECK(!object(caption.Paragraph(fonts, 420, 100), 1));
    CHECK(object(caption.Paragraph(fonts, 420, 100), 4));
    caption.SetText(L" \u00b7 item\n \u00b7 item");
    CHECK(!object(caption.Paragraph(fonts, 420, 100), 1));
    CHECK(!object(caption.Paragraph(fonts, 420, 100), 9));
    Caption math(L"a \u00b7 b", TextRole::Body, MiddleDotMode::Literal);
    CHECK(!object(math.Paragraph(fonts, 420, 100), 2));
    CHECK(CodeBlock(L"a \u00b7 b").GetMiddleDotMode() == MiddleDotMode::Literal);
    Probe label(L"A\u00b7B \u00b7 C");
    const auto original = label.Measure(room).w.size;
    CHECK(!object(label.Inspect(fonts), 4));
    label.SetMiddleDotMode(MiddleDotMode::Spaced);
    auto line = label.Inspect(fonts);
    CHECK(!object(line, 1) && object(line, 4));
    DWRITE_INLINE_OBJECT_METRICS metrics{};
    CHECK(SUCCEEDED(object(line, 4)->GetMetrics(&metrics)));
    CHECK(metrics.height > 0 && metrics.height < fonts.body->GetFontSize());
    label.SetMiddleDotMode(MiddleDotMode::All);
    CHECK(object(label.Inspect(fonts), 1) && label.Measure(room).w.size > original);
    CHECK(label.GetText() == L"A\u00b7B \u00b7 C" && label.GetText() == label.AccessibleName());
    label.SetMarkup(L"<code>A \u00b7 B</code> \u00b7 C");
    line = label.Inspect(fonts);
    CHECK(!object(line, 2) && object(line, 6));
    label.SetMiddleDotMode(MiddleDotMode::Literal);
    label.SetRichText(RichText().Append(L"\U0001F600").Separator().Bold(L"B"));
    CHECK(label.GetText() == L"\U0001F600\u00b7B" && object(label.Inspect(fonts), 2));
    CHECK(label.Spans()[1].at == 3);
    label.SetMarkup(L"A<sep/>B");
    CHECK(label.GetText() == L"A\u00b7B" && object(label.Inspect(fonts), 1));
    MarkdownView page(L"A \u00b7 B");
    CHECK(page.GetMiddleDotMode() == MiddleDotMode::Literal);
    page.SetMiddleDotMode(MiddleDotMode::Spaced);
    auto checkMode = [&] {
        CHECK(!page.children.empty());
        auto *row = dynamic_cast<RichLabel *>(page.children.front().get());
        CHECK(row && row->GetMiddleDotMode() == MiddleDotMode::Spaced);
    };
    checkMode();
    page.SetMarkdown(L"X \u00b7 Y");
    checkMode();
}

int main() {
    Standards();
    Presets();
    RegexPatterns();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    RichText text;
    CHECK(&text.Append(L"\U0001F600").Bold(L"ok").Color(L"!", TextColorRole::Success) == &text);
    CHECK(text.spans.size() == 2 && text.spans[0].at == 2 && text.spans[1].at == 4);
    RichLabel label(L"");
    label.SetRichText(RichText().Append(L"Hi").Bold(L"!"));
    CHECK(label.GetText() == L"Hi!" && label.Spans()[0].bold == true);
    label.SetMarkup(L"<u>a<span color='#ff000080' background='accent'>b</span></u><br/>&lt;");
    CHECK(label.GetText() == L"ab\n<" && label.Spans().size() == 2);
    CHECK(label.Spans()[1].foreground->color.a > .50f && label.Spans()[1].foreground->color.a < .51f);
    CHECK(label.Spans()[1].background->role == TextColorRole::Accent);
    CHECK(RichText::FromMarkup(L"<b>x</u>").text == L"<b>x</u>");
    CHECK(RichText::FromMarkup(EscapeMarkup(L"<b>&\"")).text == L"<b>&\"");
    auto styled = RichText::FromMarkup(L"<span font='Segoe UI' size='18'>text</span>");
    CHECK(styled.spans.size() == 1 && styled.spans[0].family == L"Segoe UI" && styled.spans[0].size == 18);
    auto &fonts = CurrentFonts();
    LayoutGroups(fonts);
    Separators(fonts);
    auto spans = label.Spans();
    TextStyle off;
    off.underline = false;
    spans.emplace_back(0, 1, off);
    TextLayout layout(fonts, fonts.body, label.GetText(), 200, {}, spans);
    BOOL underline = FALSE;
    CHECK(layout && SUCCEEDED(layout.Native()->GetUnderline(1, &underline)) && underline);
    CHECK(SUCCEEDED(layout.Native()->GetUnderline(0, &underline)) && !underline);

    CHECK(Syntax::ForLanguage(L"C++ title") == Syntax::Cpp());
    CHECK(!Syntax::ForLanguage(L"unknown"));
    SyntaxCache cache;
    cache.SetHighlighter(Syntax::ForLanguage(L"JSON"));
    std::vector<SyntaxToken> json;
    cache.Update(L"{\"x\":[true,null,1.2e-3]}");
    cache.ForEach([&](auto span) { json.push_back(span.token); });
    CHECK(json.size() == 4 && json[0] == SyntaxToken::Property && json[3] == SyntaxToken::Number);
    cache.SetHighlighter(Syntax::Cpp());
    CHECK(cache.Update(L"int a;\r\nx\n*/\nreturn 2;") == 4);
    CHECK(cache.Update(L"/*\r\nx\n*/\nreturn 2;") == 3);
    CHECK(cache.Update(L"/*\r\nx\n*/\nreturn 2;") == 0);
    CHECK(cache.Update(L"/*\r\ny\nx\n*/\nreturn 2;") == 1);
    std::vector<SyntaxSpan> tokens;
    cache.ForEach([&](auto span) { tokens.push_back(span); });
    CHECK(tokens.size() == 6 && tokens[4].at == 11 && tokens[4].token == SyntaxToken::ControlFlow);
    CHECK(cache.Update(L"/*\r\nx\n*/\nreturn 2;") == 0);
    CHECK(cache.Update(L"") == 0);
    tokens.clear();
    cache.Update(L"#define F 1\nconst char *s = \"//\"; // comment");
    cache.ForEach([&](auto span) { tokens.push_back(span); });
    CHECK(tokens.size() == 8 && tokens[0].token == SyntaxToken::Preprocessor &&
          tokens[6].token == SyntaxToken::String && tokens[7].token == SyntaxToken::Comment);
    std::wstring many;
    for (int i = 0; i < 10000; ++i) many += L"int a;\n";
    CHECK(cache.Update(many) == 10000);
    many[35004] = L'b';
    CHECK(cache.Update(many) == 1);

    // Compare edits at CR/LF boundaries and comment delimiters to a cold scan.
    std::mt19937 random(123);
    const std::wstring pieces[] = {L"\r", L"\n", L"/*", L"*/", L"int ", L"2", L"//", L"\""};
    std::wstring edited;
    auto collect = [](const SyntaxCache &doc) {
        std::vector<std::tuple<size_t, size_t, SyntaxToken>> result;
        doc.ForEach([&](auto span) { result.emplace_back(span.at, span.len, span.token); });
        return result;
    };
    for (int i = 0; i < 2000; ++i) {
        edited.replace(random() % (edited.size()+1), random()%5, pieces[random()%8]);
        cache.Update(edited);
        SyntaxCache cold;
        cold.SetHighlighter(Syntax::Cpp());
        cold.Update(edited);
        CHECK(collect(cache) == collect(cold));
    }

    MarkdownView page(L"~~~cpp\nint x;\n~~~");
    int lookups = 0;
    page.SetCodeHighlighter([&](std::wstring_view name) {
        ++lookups;
        return name == L"cpp" ? Syntax::Cpp() : nullptr;
    });
    page.SetMarkdown(L"~~~cpp\nreturn 1;\n~~~");
    CHECK(lookups == 2);

    Surface host;
    ComPtr<ID2D1DeviceContext> dc;
    CHECK(SUCCEEDED(Device().d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc)));
    auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ComPtr<ID2D1Bitmap1> target;
    CHECK(SUCCEEDED(dc->CreateBitmap(D2D1::SizeU(420, 320), nullptr, 0, props, &target)));
    dc->SetTarget(target.Get());
    ComPtr<ID2D1SolidColorBrush> brush;
    CHECK(SUCCEEDED(dc->CreateSolidColorBrush(Rgb(0), &brush)));
    Painter painter{dc.Get(), brush.Get(), &fonts, &host.pal};
    host.dc = dc.Get();
    TextBox box;
    box.host = &host;
    box.rect = Rect(0, 0, 300, 40);
    box.SetText(L"return 2;");
    int calls = 0;
    box.SetHighlighter(std::make_shared<RuleHighlighter>([&](SyntaxBlock &line) {
        ++calls;
        Syntax::Cpp()->HighlightBlock(line);
    }));
    dc->BeginDraw();
    box.SetSyntaxTheme(SyntaxTheme().Set(SyntaxToken::ControlFlow, Rgb(0xff0000)));
    box.Paint(painter);
    auto first = box.layout;
    auto red = Ink(first, 1);
    CHECK(red && red->GetColor().r == 1);
    box.SetSyntaxTheme(SyntaxTheme().Set(SyntaxToken::ControlFlow, Rgb(0x00ff00)));
    box.Paint(painter);
    CHECK(calls == 1 && first == box.layout && red->GetColor().g == 1 && red->GetColor().r == 0);
    for (const auto &preset : SyntaxPresets) {
        const SyntaxTheme theme(preset.preset);
        box.SetSyntaxTheme(theme);
        box.Paint(painter);
        const auto expected = theme.Resolve(SyntaxToken::ControlFlow, host.pal.dark);
        auto actual = Ink(box.layout, 1)->GetColor();
        CHECK(actual.r == expected.r && actual.g == expected.g && actual.b == expected.b);
        CHECK(calls == 1 && first == box.layout);
    }
    box.anchor = 2;
    box.caret = 4;
    box.OnComposition(L"x", 1);
    box.Paint(painter);
    CHECK(Ink(box.composed, 0) && !Ink(box.composed, 2) && Ink(box.composed, 4));
    box.OnComposition(L"", 0);
    box.SetHighlighter(nullptr);
    box.Paint(painter);
    CHECK(!Ink(box.layout, 1) && box.text == L"return 2;");
    box.SetText(LR"((?<id>\w{2,4}))");
    box.SetHighlighter(Syntax::Regex());
    box.SetSyntaxTheme(SyntaxTheme().Set(SyntaxToken::Escape, Rgb(0xff0000))
        .Set(SyntaxToken::GroupName, Rgb(0x00ff00)).Set(SyntaxToken::Quantifier, Rgb(0x0000ff)));
    box.Paint(painter);
    CHECK(box.mode == TextMode::SingleLine && box.text == LR"((?<id>\w{2,4}))");
    CHECK(Ink(box.layout, 3)->GetColor().g == 1 && Ink(box.layout, 6)->GetColor().r == 1 &&
          Ink(box.layout, 8)->GetColor().b == 1);
    label.rect = Rect(0, 40, 300, 40);
    label.Paint(painter);
    CodeBlock code(L"return 3;");
    code.SetHighlighter(Syntax::Cpp());
    code.rect = Rect(0, 80, 300, 120);
    code.Paint(painter);
    int blockCalls = 0;
    code.SetHighlighter(std::make_shared<RuleHighlighter>([&](SyntaxBlock &line) {
        ++blockCalls;
        Syntax::C()->HighlightBlock(line);
    }));
    code.Paint(painter);
    code.Paint(painter);
    CHECK(blockCalls == 1);
    static_cast<Label &>(code).SetText(L"int a;\nint b;");
    code.Paint(painter);
    CHECK(blockCalls == 3);
    code.SetHighlighter(nullptr);
    code.Paint(painter);
    detail::CodeLayout pages;
    pages.Update(fonts, many, 0, 1.5f);
    detail::SyntaxPaint colored;
    colored.SetHighlighter(Syntax::Cpp());
    colored.Update(many);
    const float y = 9000*fonts.mono->GetFontSize()*1.5f;
    painter.clipBounds = Rect(0, 0, 420, 320);
    pages.Paint(painter, Point(0, -y), {8998*7, 9002*7}, colored);
    CHECK(pages.ResidentCount() == 8);
    std::vector<SyntaxSpan> range;
    SyntaxCache visible;
    visible.SetHighlighter(Syntax::Cpp());
    visible.Update(L"int a;\nreturn;");
    visible.ForRange(1, 10, [&](auto span) { range.push_back(span); });
    CHECK(range.size() == 3 && range[0].at == 1 && range[0].len == 2 &&
          range[1].at == 4 && range[1].token == SyntaxToken::Identifier &&
          range[2].at == 7 && range[2].len == 3);
    CHECK(SUCCEEDED(dc->EndDraw()));
    box.host = nullptr;
    host.dc = nullptr;
}
