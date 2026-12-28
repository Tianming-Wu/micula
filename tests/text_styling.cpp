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
    CHECK(first(L"cpp14", L"concept") == T::Count);
    CHECK(first(L"cpp17", L"char8_t") == T::Count);
    CHECK(first(L"cpp20", L"char8_t") == T::Type);
    CHECK(first(L"cpp20", L"requires") == T::Keyword);
    CHECK(first(L"cpp17", L"module m;") == T::Count);
    CHECK(first(L"cpp20", L"module m;") == T::Keyword);
    CHECK(first(L"cpp20", L"module = 1;") == T::Count);
    CHECK(first(L"cpp20", L"#elifdef X") == T::Count);
    CHECK(first(L"cpp23", L"#elifdef X") == T::Preprocessor);
    CHECK(first(L"cpp23", L"contract_assert(x);") == T::Function);
    CHECK(first(L"cpp", L"contract_assert(x);") == T::Keyword);
    CHECK(first(L"cpp26", L"pre (x)") == T::Keyword);
    CHECK(first(L"cpp23", L"#embed <data>") == T::Count);
    CHECK(first(L"cpp26", L"#embed <data>") == T::Preprocessor);
    CHECK(first(L"c90", L"// test") == T::Count);
    CHECK(first(L"c99", L"// test") == T::Comment);
    CHECK(first(L"c90", L"inline") == T::Count);
    CHECK(first(L"c99", L"restrict") == T::Keyword);
    CHECK(first(L"c99", L"_Generic") == T::Count);
    CHECK(first(L"c11", L"_Generic") == T::Keyword);
    CHECK(first(L"c17", L"bool") == T::Count);
    CHECK(first(L"c23", L"bool") == T::Type);
    CHECK(first(L"c", L"typeof_unqual") == T::Keyword);
    CHECK(first(L"c", L"nullptr") == T::Literal);
    CHECK(first(L"c", L"class") == T::Count);
    CHECK(first(L"cpp", L"restrict") == T::Count);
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
    CHECK(tokens.size() == 3 && tokens[1] == T::Comment && tokens[2] == T::Keyword);
}

int main() {
    Standards();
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
    CHECK(json.size() == 4 && json[0] == SyntaxToken::String && json[3] == SyntaxToken::Number);
    cache.SetHighlighter(Syntax::Cpp());
    CHECK(cache.Update(L"int a;\r\nx\n*/\nreturn 2;") == 4);
    CHECK(cache.Update(L"/*\r\nx\n*/\nreturn 2;") == 3);
    CHECK(cache.Update(L"/*\r\nx\n*/\nreturn 2;") == 0);
    CHECK(cache.Update(L"/*\r\ny\nx\n*/\nreturn 2;") == 1);
    std::vector<SyntaxSpan> tokens;
    cache.ForEach([&](auto span) { tokens.push_back(span); });
    CHECK(tokens.size() == 6 && tokens[4].at == 11 && tokens[4].token == SyntaxToken::Keyword);
    CHECK(cache.Update(L"/*\r\nx\n*/\nreturn 2;") == 0);
    CHECK(cache.Update(L"") == 0);
    tokens.clear();
    cache.Update(L"#define F 1\nconst char *s = \"//\"; // comment");
    cache.ForEach([&](auto span) { tokens.push_back(span); });
    CHECK(tokens.size() == 6 && tokens[0].token == SyntaxToken::Preprocessor &&
          tokens[4].token == SyntaxToken::String && tokens[5].token == SyntaxToken::Comment);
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
    box.SetSyntaxTheme(SyntaxTheme().Set(SyntaxToken::Keyword, Rgb(0xff0000)));
    box.Paint(painter);
    auto first = box.layout;
    auto red = Ink(first, 1);
    CHECK(red && red->GetColor().r == 1);
    box.SetSyntaxTheme(SyntaxTheme().Set(SyntaxToken::Keyword, Rgb(0x00ff00)));
    box.Paint(painter);
    CHECK(calls == 1 && first == box.layout && red->GetColor().g == 1 && red->GetColor().r == 0);
    box.anchor = 2;
    box.caret = 4;
    box.OnComposition(L"x", 1);
    box.Paint(painter);
    CHECK(Ink(box.composed, 0) && !Ink(box.composed, 2) && Ink(box.composed, 4));
    box.OnComposition(L"", 0);
    box.SetHighlighter(nullptr);
    box.Paint(painter);
    CHECK(!Ink(box.layout, 1) && box.text == L"return 2;");
    label.rect = Rect(0, 40, 300, 40);
    label.Paint(painter);
    CodeBlock code(L"return 3;");
    code.SetHighlighter(Syntax::Cpp());
    code.rect = Rect(0, 80, 300, 120);
    code.Paint(painter);
    CHECK(SUCCEEDED(dc->EndDraw()));
    box.host = nullptr;
    host.dc = nullptr;
}
