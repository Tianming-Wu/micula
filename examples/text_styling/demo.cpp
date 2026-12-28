// Native text styling workbench. --render uses the interactive widget tree.
#include <micula/micula.h>
#include <micula/syntax.h>
#include "../render.h"
#include <cstdio>

namespace {
using namespace micula;
using Token = SyntaxToken;
constexpr int kDemoWidth = 1060, kDemoHeight = 760;
constexpr auto pattern = LR"(^(?<user>[a-zA-Z]\w{2,15})@(?<domain>[\w.-]+)\.(?:com|net|org)$)";
constexpr auto markup = LR"(<b>构建完成</b><sep/><span color="success">128 个通过</span><sep/><code>build.log</code>)";
constexpr auto cppSample =
    L"namespace tray {\n"
    L"// C++20 concept, C++26 contract_assert\n"
    L"template<class T> concept Item = sizeof(T) > 0;\n"
    L"struct Controller final : Window {\n"
    L"    static constexpr int limit = 41;\n"
    L"    const char* Title() const override {\n"
    L"        contract_assert(limit > 0);\n"
    L"        return \"Micula\";\n"
    L"    }\n"
    L"    std::unique_ptr<Settings> settings;\n"
    L"}; }";
constexpr auto cSample =
    L"// C11 的 _Generic 与 C23 的 bool\n"
    L"#include <stdio.h>\n\n"
    L"constexpr int limit = 16;\n"
    L"bool ready = true;\n\n"
    L"int main(void) {\n"
    L"    printf(\"limit = %d\\n\", limit);\n"
    L"    return 0;\n"
    L"}";
constexpr auto jsonSample = LR"({
    "name": "Micula",
    "enabled": true,
    "retries": 3,
    "colors": ["violet", "teal"],
    "fallback": null
})";

struct Panel : Widget {
    void Paint(const Painter &p) override {
        p.FillRound(rect, 9, p.pal->cardBg);
        p.StrokeRound(rect, 9, p.pal->cardStroke);
    }
};

struct Demo : Window {
    const wchar_t *ClassName() const override { return L"MiculaTextStyling"; }
    const wchar_t *Title() const override { return L"Micula • Text styling"; }
    void MinSize(int *w, int *h) const override { *w = 900; *h = 710; }

    DropDown *language, *palette;
    TextBox *regex, *editor, *source;
    RichLabel *legend, *result;
    Label *tokens, *stats;
    Button *large;
    ScrollView *viewport;
    MarkdownView *markdown;
    SyntaxTheme colors;
    std::wstring samples[3]{cppSample, cSample, jsonSample};
    bool longSample = false;
    int family = 0;

    void UpdateRegex(const std::wstring &text) {
        std::vector<SyntaxSpan> spans;
        SyntaxBlock line(text, 0, spans);
        Syntax::Regex()->HighlightBlock(line);
        tokens->SetText(std::to_wstring(spans.size()) + L" 个高亮区间");
    }

    void Recolor() {
        colors = SyntaxTheme(SyntaxPresets.at(size_t(palette->selected)).preset);
        for (auto *field : {editor, regex}) field->SetSyntaxTheme(colors);
        markdown->SetSyntaxTheme(colors);
        RichText text;
        auto key = [&](const wchar_t *name, Token kind) {
            text.Color(L"● ", colors.Resolve(kind, DarkTheme())).Append(name).Append(L"      ");
        };
        key(L"锚点", Token::Anchor);
        key(L"分组", Token::Group);
        key(L"捕获组名", Token::GroupName);
        key(L"字符类", Token::CharacterClass);
        key(L"转义", Token::Escape);
        key(L"量词", Token::Quantifier);
        key(L"运算符", Token::Operator);
        legend->SetRichText(std::move(text));
    }

    void UpdateStats(const std::wstring &text) {
        stats->SetText(std::to_wstring(1 + std::count(text.begin(), text.end(), L'\n')) +
                       L" 行   ·   " + std::to_wstring(text.size()) + L" UTF-16");
    }

    void ChangeLanguage(int index) {
        const int next = index < 6 ? 0 : index < 11 ? 1 : 2;
        static constexpr const wchar_t *ids[]{L"cpp26", L"cpp23", L"cpp20", L"cpp17", L"cpp14", L"cpp11",
                                               L"c23", L"c17", L"c11", L"c99", L"c90", L"json"};
        if (family != next) {
            samples[family] = editor->text;
            family = next;
            editor->SetText(samples[family]);
        }
        editor->SetHighlighter(Syntax::ForLanguage(ids[index]));
        UpdateStats(editor->text);
    }

    void Preview(bool many) {
        longSample = many;
        large->SetLabel(many ? L"返回短示例" : L"载入 10,000 行");
        viewport->ScrollTo(0, false);
        if (many) {
            std::wstring document = L"~~~cpp\n";
            for (int i = 1; i <= 10000; ++i)
                document += L"int value_" + std::to_wstring(i) + L" = " + std::to_wstring(i) + L";\n";
            markdown->SetMarkdown(document + L"~~~");
        } else {
            markdown->SetMarkdown(
                L"**服务配置**  ·  读取 `config.json` 中的默认值。\n\n"
                L"~~~json\n{\n  \"service\": \"micula\",\n  \"port\": 8080,\n"
                L"  \"host\": \"localhost\",\n  \"enabled\": true,\n  \"timeout\": null\n}\n~~~");
        }
    }

    void Reset() {
        regex->SetText(pattern);
        UpdateRegex(regex->text);
        source->SetText(markup);
        result->SetMarkup(source->text);
        samples[0] = cppSample;
        samples[1] = cSample;
        samples[2] = jsonSample;
        family = 0;
        language->selected = 0;
        editor->SetText(samples[0]);
        ChangeLanguage(0);
        Preview(false);
        Recolor();
        Invalidate();
    }

    // Exercise the same change callbacks as editing and choosing options in the window.
    bool Check() {
        auto arrange = [this] {
            ArrangeSubtree(content.get(), fonts);
            PlaceSubtree(content.get());
        };
        content->rect = Rect(0, 0, kDemoWidth, kDemoHeight);
        arrange();
        if (editor->MaxScrollY() > 0 || viewport->ScrollMax() > 0) return false;
        if (!regex->AccessibleSetValue(LR"(\w{2})") || tokens->GetText() != L"2 个高亮区间") return false;
        if (!source->AccessibleSetValue(L"<b>文本</b>") || result->GetText() != L"文本" ||
            result->Spans().size() != 1) return false;
        editor->AccessibleSetValue(L"concept Example = true;");
        language->Choose(3);
        language->Choose(6);
        if (editor->text != cSample) return false;
        language->Choose(0);
        if (editor->text != L"concept Example = true;") return false;
        for (size_t i = 0; i < SyntaxPresets.size(); ++i) palette->Choose(int(i));
        large->OnClick();
        arrange();
        if (viewport->ScrollMax() < 100000) return false;
        viewport->ScrollTo(viewport->ScrollMax() * .9f, false);
        arrange();
        if (viewport->scroll < 90000) return false;
        Reset();
        arrange();
        return viewport->scroll == 0 && viewport->ScrollMax() == 0 && editor->text == cppSample;
    }

    Demo() {
        auto *root = EnsureContent();
        auto *title = Add(new PageTitle(L"文本样式"));
        std::vector<std::wstring> names;
        for (const auto &entry : SyntaxPresets) names.emplace_back(entry.name);
        palette = Add(new DropDown(std::move(names), 0, [this](int) { Recolor(); }));
        palette->SetAccessibleName(L"语法配色");
        auto *dividers = Add(new ToggleSwitch(L"分隔线", true, [this](bool on) {
            const auto mode = on ? MiddleDotMode::Spaced : MiddleDotMode::Literal;
            stats->SetMiddleDotMode(mode);
            markdown->SetMiddleDotMode(mode);
        }));
        auto *dark = Add(new ToggleSwitch(L"深色模式", DarkTheme(), [this](bool checked) {
            Theme(checked ? ThemeMode::Dark : ThemeMode::Light);
            ReloadTheme();
            Recolor();
        }));
        auto *reset = Add(new Button(L"重置示例", ButtonStyle::Standard, [this] { Reset(); }));
        auto *top = Add(new Panel());
        auto *regexTitle = Add(new Label(L"正则表达式", TextRole::Strong));
        tokens = Add(new Label(L"", TextRole::Caption));
        tokens->secondary = true;
        tokens->SetAlign(TextAlign::Right);
        regex = Add(new TextBox());
        regex->SetAccessibleName(L"正则表达式");
        regex->SetFont(Font::Make(L"Consolas", 18));
        regex->SetHighlighter(Syntax::Regex());
        regex->onChange = [this](const std::wstring &text) { UpdateRegex(text); };
        legend = Add(new RichLabel(L""));

        auto *left = Add(new Panel());
        auto *editTitle = Add(new Label(L"代码编辑", TextRole::Strong));
        language = Add(new DropDown({L"C++26", L"C++23", L"C++20", L"C++17", L"C++14", L"C++11",
                                     L"C23", L"C17", L"C11", L"C99", L"C90", L"JSON"}, 0,
                                    [this](int i) { ChangeLanguage(i); }));
        language->SetAccessibleName(L"语言标准");
        editor = Add(new TextBox());
        editor->SetAccessibleName(L"代码编辑");
        editor->SetMode(TextMode::Multiline);
        editor->SetFont(Font::Make(L"Consolas", 15));
        editor->SetLineSpacing(1.12f);
        editor->onChange = [this](const std::wstring &text) { UpdateStats(text); };
        stats = Add(new Label(L"", TextRole::Caption));
        stats->SetMiddleDotMode(MiddleDotMode::Spaced);
        stats->secondary = true;

        auto *right = Add(new Panel());
        auto *previewTitle = Add(new Label(L"Markdown 预览", TextRole::Strong));
        large = Add(new Button(L"", ButtonStyle::Standard, [this] { Preview(!longSample); }));
        viewport = Add(new ScrollView());
        static_cast<StackLayout *>(viewport->content->layout.get())->padX = 0;
        markdown = viewport->Add(new MarkdownView(L""));
        markdown->SetMiddleDotMode(MiddleDotMode::Spaced);
        markdown->SetCodeHighlighter(Syntax::ForLanguage);
        markdown->SetCodeCopyButtonsVisible(true);
        markdown->SetCodeLineHeight(1.85f);

        auto *bottom = Add(new Panel());
        auto *markupTitle = Add(new Label(L"富文本标记", TextRole::Strong));
        source = Add(new TextBox());
        source->SetFont(Font::Make(L"Consolas", 15));
        source->SetAccessibleName(L"富文本标记源码");
        result = Add(new RichLabel(L""));
        source->onChange = [this](const std::wstring &text) { result->SetMarkup(text); };
        root->SetLayout(new CustomLayout([=](Widget *, const Room &, const RectF &box) {
            const float w = Width(box), h = Height(box), x = 24, r = w-x, mid = w/2;
            title->rect = Rect(x, 6, 260, 52);
            dividers->rect = Rect(r-554, 20, 116, 32);
            palette->rect = Rect(r-424, 20, 182, 32);
            dark->rect = Rect(r-220, 20, 118, 32);
            reset->rect = Rect(r-90, 20, 90, 32);
            top->rect = Rect(x, 72, w-2*x, 134);
            regexTitle->rect = Rect(x+18, 84, 200, 24);
            tokens->rect = Rect(r-218, 84, 200, 24);
            regex->rect = Rect(x+18, 117, w-2*x-36, 40);
            legend->rect = Rect(x+18, 165, w-2*x-36, 28);
            const float y = 220, foot = h-162, bottomY = foot-14;
            left->rect = Rect(x, y, mid-x-7, bottomY-y);
            right->rect = Rect(mid+7, y, mid-x-7, bottomY-y);
            editTitle->rect = Rect(x+18, y+14, 140, 32);
            language->rect = Rect(mid-151, y+14, 126, 32);
            editor->rect = Rect(x+18, y+58, mid-x-43, bottomY-y-100);
            // TextBox centers the requested rows in its assigned rectangle.
            const float pitch = editor->LineH();
            if (pitch > 0)
                editor->lines = size_t((std::max)(1.f, std::floor((Height(editor->rect)-10)/pitch)));
            stats->rect = Rect(x+18, bottomY-35, mid-x-43, 24);
            previewTitle->rect = Rect(mid+25, y+14, 190, 32);
            large->rect = Rect(r-152, y+14, 134, 32);
            viewport->rect = Rect(mid+25, y+58, mid-x-43, bottomY-y-74);
            bottom->rect = Rect(x, foot, w-2*x, 140);
            markupTitle->rect = Rect(x+18, foot+12, 180, 24);
            source->rect = Rect(x+18, foot+44, w-2*x-36, 36);
            result->rect = Rect(x+18, foot+88, w-2*x-36, 36);
        }));
        Reset();
    }
};
} // namespace

int wmain(int argc, wchar_t **argv) {
    using namespace micula;
    const wchar_t *path = nullptr;
    bool many = false, compare = false, check = false;
    int preset = 0;
    for (int i = 1; i < argc; ++i) {
        if (!wcscmp(argv[i], L"--dark")) Theme(ThemeMode::Dark);
        else if (!wcscmp(argv[i], L"--light")) Theme(ThemeMode::Light);
        else if (!wcscmp(argv[i], L"--compare")) {
            compare = true;
            preset = int(SyntaxPreset::Ocean);
        } else if (!wcscmp(argv[i], L"--preset") && i+1 < argc) {
            const std::wstring_view id = argv[++i];
            auto entry = std::find_if(SyntaxPresets.begin(), SyntaxPresets.end(),
                                      [id](const auto &item) { return item.id == id; });
            if (entry == SyntaxPresets.end()) return 2;
            preset = int(entry->preset);
        }
        else if (!wcscmp(argv[i], L"--check")) check = true;
        else if (!wcscmp(argv[i], L"--long")) many = true;
        else if (!wcscmp(argv[i], L"--render") && i+1 < argc) path = argv[++i];
        else return 2;
    }
    if (!path && !check) {
        DWORD owners = 0;
        if (GetConsoleProcessList(&owners, 1) == 1) FreeConsole();
        Demo window;
        if (compare) window.language->Choose(3);
        window.palette->Choose(preset);
        if (many) window.Preview(true);
        return window.Create(kDemoWidth, kDemoHeight + int(kCaptionH), true, nullptr) ? window.Run() : 1;
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    Animations(false);
    HRESULT status;
    {
        Demo window;
        if (compare) window.language->Choose(3);
        window.palette->Choose(preset);
        if (many) window.Preview(true);
        auto &fonts = CurrentFonts();
        window.content->rect = Rect(0, 0, kDemoWidth, kDemoHeight);
        ArrangeSubtree(window.content.get(), fonts);
        PlaceSubtree(window.content.get());
        if (many) {
            window.viewport->ScrollTo(window.viewport->ScrollMax() * .9f, false);
            ArrangeSubtree(window.content.get(), fonts);
            PlaceSubtree(window.content.get());
        }
        status = path ? examples::Render(window, fonts, path, kDemoWidth, kDemoHeight, 96) : S_OK;
        if (check) {
            window.Reset();
            if (!window.Check()) status = E_FAIL;
        }
    }
    CoUninitialize();
    if (FAILED(status)) std::fprintf(stderr, "Text styling demo failed (0x%08lx)\n", (unsigned long)status);
    return FAILED(status) ? 1 : 0;
}
