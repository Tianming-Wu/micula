#include <micula/micula.h>
#include <micula/syntax.h>
#include <cstdio>

using namespace micula;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); return 1; } } while (0)

int main() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    Animations(false);
    TextBox regex, source, editor;
    RichLabel result(L"");
    std::vector<SyntaxSpan> spans;
    regex.SetHighlighter(Syntax::Regex());
    regex.onChange = [&](const std::wstring &text) {
        SyntaxBlock line(text, 0, spans);
        Syntax::Regex()->HighlightBlock(line);
    };
    CHECK(regex.AccessibleSetValue(LR"(\w{2})") && spans.size() == 2);
    source.onChange = [&](const std::wstring &text) { result.SetMarkup(text); };
    CHECK(source.AccessibleSetValue(L"<b>text</b>"));
    CHECK(result.GetText() == L"text" && result.Spans().size() == 1);

    std::wstring buffers[]{L"int x;", L"int y;"};
    int active = 0;
    DropDown languages({L"C++26", L"C++17", L"C23"}, 0, [&](int index) {
        buffers[active] = editor.text;
        active = index == 2;
        editor.SetText(buffers[active]);
        editor.SetHighlighter(Syntax::ForLanguage(index == 2 ? L"c23" : index ? L"cpp17" : L"cpp26"));
    });
    CHECK(editor.AccessibleSetValue(L"concept Example = true;"));
    languages.Choose(1);
    languages.Choose(2);
    CHECK(editor.text == L"int y;");
    languages.Choose(0);
    CHECK(editor.text == L"concept Example = true;");

    ScrollView viewport;
    viewport.rect = Rect(0, 0, 480, 320);
    auto *doc = viewport.Add(new MarkdownView(L"Short"));
    doc->SetCodeHighlighter(Syntax::ForLanguage);
    auto arrange = [&] {
        ArrangeSubtree(&viewport, CurrentFonts());
        PlaceSubtree(&viewport);
    };
    arrange();
    CHECK(viewport.ScrollMax() == 0 && editor.MaxScrollY() == 0);
    for (const auto &entry : SyntaxPresets) {
        SyntaxTheme theme(entry.preset);
        editor.SetSyntaxTheme(theme);
        doc->SetSyntaxTheme(theme);
    }
    std::wstring text = L"~~~cpp\n";
    for (int i = 0; i < 10000; ++i) text += L"int value;\n";
    doc->SetMarkdown(text + L"~~~");
    arrange();
    CHECK(viewport.ScrollMax() > 100000);
    viewport.ScrollTo(viewport.ScrollMax() * .9f, false);
    arrange();
    CHECK(viewport.scroll > 90000);
    viewport.ScrollTo(0, false);
    doc->SetMarkdown(L"Short");
    arrange();
    CHECK(viewport.scroll == 0 && viewport.ScrollMax() == 0);
}
