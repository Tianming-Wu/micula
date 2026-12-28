#include <micula/micula.h>
#include <cstdio>
#include <cstdlib>

using namespace micula;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr); std::exit(1); } } while (0)

int main() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    detail::MarkdownLine line;
    line.Parse(L"\U0001F600 **a *b* c** ~~d~~ `` `**x**` `` \\* *open", {});
    CHECK(line.text == L"\U0001F600 a b c d `**x**` * *open");
    CHECK(line.runs.size() == 4);
    CHECK(line.runs[0].italic && line.runs[1].bold && line.runs[1].at == 3);
    CHECK(line.runs[2].strike && line.runs[3].code && line.runs[3].len == 7);
    MarkdownView page(L"# Title\r\n\r\nHello\nworld\n- **item**\n````cpp\n  **x**\n\n```\n````");
    CHECK(page.children.size() == 4);
    auto *code = dynamic_cast<CodeBlock *>(page.children.back().get());
    CHECK(code && code->LanguageTag() == L"cpp" && code->GetText() == L"  **x**\n\n```");
    CHECK(std::wstring(page.children[1]->AccessibleName()) == L"Hello world");
    page.SetMarkdown(L"~~~\n\tfoo");
    CHECK(page.children.size() == 1 && std::wstring(page.children[0]->AccessibleName()) == L"\tfoo");
    CHECK(!page.CodeCopyButtonsVisible());
    page.SetCodeCopyButtonsVisible(true);
    CHECK(page.children.front()->children.size() == 1);
    page.SetMarkdown(L"```cpp\nint x;\n```\n\nText\n\n~~~\na\n~~~");
    CHECK(page.children.size() == 3 && page.children.back()->children.size() == 1);
    page.SetCodeCopyButtonsVisible(true);
    CHECK(page.children.front()->children.size() == 1 && page.children[1]->children.empty());
    page.SetCodeCopyButtonsVisible(false);
    CHECK(page.children.front()->children.empty() && page.children.back()->children.empty());
    page.SetMarkdown(L"");
    CHECK(page.children.empty());

    auto &fonts = CurrentFonts();
    Spec spec;
    Room room{&fonts, &spec, 420};
    {
        const auto animationMode = AnimationsSetting();
        Animations(true);
        ScrollView reader;
        reader.rect = Rect(0, 0, 420, 68);
        reader.Add(new RichLabel(L"Page header"));
        auto *doc = reader.Add(new MarkdownView(L"[**Open**](guide(1).md#install) and \x60[x](#y)\x60"));
        ArrangeSubtree(&reader, fonts);
        CHECK(doc->children.front()->AccessibleName() == std::wstring(L"Open and [x](#y)"));
        auto clickLink = [&](bool drag = false) {
            const float x = doc->rect.left + 3, y = doc->rect.top + 9;
            doc->OnPress(x, y);
            if (drag) doc->OnDrag(x + 60, y);
            doc->OnRelease();
            doc->OnClick();
        };
        clickLink(); // no handler, no navigation
        int opens = 0;
        doc->onLink = [&](std::wstring target) {
            CHECK(target == L"guide(1).md#install");
            ++opens;
            doc->SetMarkdown(L"[Jump](#install)\n\n# Intro\n\n<a id='install'></a>\n"
                             L"## Install \u4e2d\u6587!\n\n# Intro\n\nMore\n\nEnd");
            CHECK(doc->ScrollToAnchor(target.substr(target.find(L'#'))));
        };
        clickLink(true);
        CHECK(!opens && !doc->SelectedText().empty());
        clickLink();
        CHECK(opens == 1);
        CHECK(doc->FindAnchor(L"install") == doc->children[2].get());
        CHECK(doc->FindAnchor(L"install-\u4e2d\u6587") == doc->children[2].get());
        CHECK(doc->FindAnchor(L"intro-1") == doc->children[3].get());
        CHECK(!doc->ScrollToAnchor(L"missing"));
        ArrangeSubtree(&reader, fonts);
        const float dest = doc->rect.top + doc->children[2]->rect.top;
        CHECK(dest > 0 && reader.scroll == dest);
        CHECK(reader.content->drawn.top == 0);
        reader.Tick(1.f / 60);
        CHECK(reader.content->drawn.top < 0 && reader.content->drawn.top > -dest);
        for (int i = 0; i < 120; ++i) reader.Tick(1.f / 60);
        CHECK(reader.content->drawn.top == -dest);
        CHECK(doc->ScrollToAnchor(L"#", false));
        ArrangeSubtree(&reader, fonts);
        CHECK(reader.content->drawn.top == -doc->rect.top);
        clickLink();
        ArrangeSubtree(&reader, fonts);
        CHECK(reader.scroll == dest && opens == 1);
        CHECK(doc->ScrollToAnchor(L"intro"));
        doc->SetMarkdown(L"new document");
        CHECK(!doc->FindAnchor(L"intro"));
        ArrangeSubtree(&reader, fonts);
        Animations(animationMode);
    }

    CodeBlock snippet(L"  x\n\ty");
    const float plain = snippet.Measure(room).h.size;
    snippet.SetCopyButtonVisible(true);
    CHECK(snippet.CopyButtonVisible() && snippet.Measure(room).h.size > plain);
    CodeBlock tagged(snippet.GetText(), L"long-language-name");
    CHECK(tagged.Measure(room).h.size == snippet.Measure(room).h.size);
    tagged.SetCopyButtonVisible(true);
    Room narrow{&fonts, &spec, 90};
    CHECK(tagged.Measure(narrow).h.size == snippet.Measure(narrow).h.size);
    snippet.SetCopyButtonVisible(false);
    CHECK(snippet.Measure(room).h.size == plain && snippet.children.empty());
    // Measure actual DirectWrite baselines in both orders, including CJK fallback.
    auto mixedLines = [&](IDWriteTextFormat *format, const std::wstring &source) {
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
        CHECK(SUCCEEDED(fonts.dw->CreateTextLayout(source.data(), UINT32(source.size()), format,
                                                   400, 400, &layout)));
        DWRITE_TEXT_METRICS metrics{};
        CHECK(detail::UniformTextLines(layout.Get(), format->GetFontSize(), 1.5f, metrics));
        DWRITE_LINE_METRICS lines[4]{};
        UINT32 count = 0;
        CHECK(SUCCEEDED(layout->GetLineMetrics(lines, 4, &count)) && count == 4);
        for (const auto &line : lines)
            CHECK(line.height == lines[0].height && line.baseline == lines[0].baseline);
        return std::make_pair(lines[0].height, lines[0].baseline);
    };
    for (auto *format : {fonts.body, fonts.bodyStrong, fonts.mono, fonts.subtitle}) {
        const auto english = mixedLines(format, L"abc\nxyz\nabc\nxyz");
        CHECK(english == mixedLines(format, L"abc\n\u4e2d\u6587\nxyz\n\u6c49\u5b57"));
        CHECK(english == mixedLines(format, L"\u4e2d\u6587\nabc\n\u6c49\u5b57\nxyz"));
        CHECK(english == mixedLines(format, L"\u4e2d\n\u6587\n\u6c49\n\u5b57"));
    }
    MarkdownView prose(L"English\n\n\u4e2d\u6587\n\n**English**\n\n`code`");
    for (auto &child : prose.children)
        CHECK(child->Measure(room).h.size == fonts.body->GetFontSize() * 1.5f);
    prose.SetMarkdown(L"English  \n\u4e2d\u6587  \nEnglish  \n\u4e2d\u6587");
    CHECK(prose.children.size() == 1 && prose.Measure(room).h.size == 4 * fonts.body->GetFontSize() * 1.5f);
    CodeBlock overflow(std::wstring(80, L'A') + L"\n\u4e2d\u6587\nlast");
    auto place = [&](float width) {
        overflow.rect = Rect(13, 17, width, overflow.Measure({&fonts, &spec, width}).h.size);
        ArrangeSubtree(&overflow, fonts);
    };
    place(180);
    const float shortHeight = Height(overflow.rect);
    CHECK(!overflow.wrap && overflow.ScrollMax() > 0 && overflow.OnHorizontalWheel(0, 0, 1));
    CHECK(overflow.ScrollOffset() > 0 && overflow.OnKey(VK_HOME));
    overflow.OnPress(overflow.rect.left + 14, overflow.rect.bottom - 10);
    CHECK(overflow.Dragging());
    overflow.OnDrag(500, 0);
    overflow.OnRelease();
    CHECK(overflow.ScrollOffset() == overflow.ScrollMax());
    place(900);
    CHECK(overflow.ScrollOffset() == 0 && overflow.ScrollMax() == 0);
    CHECK(Height(overflow.rect) < shortHeight && overflow.Focusable());
    overflow.SetWrap(true);
    place(180);
    CHECK(overflow.ScrollMax() == 0 && Height(overflow.rect) > shortHeight);
    const float wrapped = Height(overflow.rect);
    overflow.SetLineHeight(2);
    place(180);
    CHECK(Height(overflow.rect) > wrapped);
    auto embedded = DecodeImageResource(nullptr, 101);
    CHECK(embedded && embedded->width == 1);
    auto banner = std::make_shared<ImagePixels>();
    banner->width = 80;
    banner->height = 40;
    banner->bytes.resize(80 * 40 * 4, 255);
    for (size_t i = 0; i < banner->bytes.size(); i += 4)
        banner->bytes[i] = banner->bytes[i + 1] = 0;
    MarkdownImages images{{L"dot", embedded}, {L"img/banner(1).png", banner}};
    MarkdownView markup(L"<strong>Bold <em>text</em></strong><br/><kbd>A</kbd> &amp; &#x4e2d;\n"
                        L"<picture>\n<source media=\"(prefers-color-scheme: dark)\" srcset=\"dot\">\n"
                        L"<img src=\"img/banner(1).png\" width=\"40\" alt=\"Preview\">\n</picture>\n"
                        L"```cpp\n<b>literal</b>\n```", {}, images);
    CHECK(markup.children.size() == 3);
    auto *preview = dynamic_cast<detail::MarkdownPicture *>(markup.children[1].get());
    CHECK(preview && preview->dark->pixels == embedded && preview->Measure(room).h.size == 20);
    markup.SelectAll();
    CHECK(markup.SelectedText() == L"Bold text\nA & \u4e2d\n\nPreview\n\n<b>literal</b>");
    CHECK(markup.SelectedMarkdown().find(L"<picture>") != std::wstring::npos);
    markup.SetMarkdown(L"abc **bold**\n\n```cpp\nxyz\n```");
    CHECK(markup.SelectedText().empty());
    markup.rect = Rect(20, 30, room.width, markup.Measure(room).h.size);
    ArrangeSubtree(&markup, fonts);
    markup.OnPress(20, 36);
    markup.OnDrag(200, markup.rect.bottom - 17);
    markup.OnRelease();
    CHECK(markup.SelectedText() == L"abc bold\n\nxyz");
    markup.OnPress(200, markup.rect.bottom - 17);
    markup.OnDrag(20, 36);
    markup.OnRelease();
    CHECK(markup.SelectedText() == L"abc bold\n\nxyz");
    markup.ClearSelection();
    CHECK(markup.SelectedText().empty());
    auto html = detail::ClipboardHtml(L"<b>\u4e2d</b>");
    const auto begin = std::stoul(html.substr(html.find("StartFragment:") + 14, 10));
    const auto end = std::stoul(html.substr(html.find("EndFragment:") + 12, 10));
    CHECK(html.substr(begin, end - begin) == detail::SelectionUtf8(L"<b>\u4e2d</b>"));

    MarkdownView pics(L"A ![dot](dot) B\n![banner](img/banner(1).png)", {}, images);
    CHECK(pics.children.size() == 2);
    auto *picture = dynamic_cast<ImageView *>(pics.children.back().get());
    CHECK(picture && std::wstring(picture->AccessibleLabel()) == L"banner");
    CHECK(picture->Measure(room).h.size == 40 && picture->Measure({&fonts, &spec, 40}).h.size == 20);
    CHECK(std::wstring(pics.children.front()->AccessibleName()) == L"A dot B");
    pics.rect = Rect(0, 0, room.width, pics.Measure(room).h.size);
    ArrangeSubtree(&pics, fonts);
    page.SetMarkdown(L"![missing](file.png)\n![](missing)\n`![literal](dot)`");
    CHECK(page.children.size() == 3 && std::wstring(page.children[0]->AccessibleName()) == L"missing");
    CHECK(std::wstring(page.children[1]->AccessibleName()) == L"missing");
    CHECK(std::wstring(page.children[2]->AccessibleName()) == L"![literal](dot)");
    MarkdownView alerts(L">[!NOTE]\r\n>This is a **notice**\r\n>\r\n> ![image](dot)\n"
                        L"> [!TIP]\n> ```cpp\n>   int x;\n> [!WARNING]\n> ```\n\n> [!IMPORTANT]\n> a\n"
                        L"> [!WARNING]\n> b\n> [!CAUTION]\n> c\nOutside\n\n> [!UNKNOWN]\n"
                        L"```\n>[!NOTE]\n```", {}, images);
    CHECK(alerts.children.size() == 8);
    for (int i = 0; i < 5; ++i) {
        auto *alert = dynamic_cast<MarkdownAlert *>(alerts.children[i].get());
        CHECK(alert && int(alert->kind) == i);
    }
    auto &note = alerts.children[0]->children;
    CHECK(note.size() == 3 && std::wstring(note[1]->AccessibleName()) == L"This is a notice");
    CHECK(dynamic_cast<ImageView *>(note[2].get()));
    CHECK(std::wstring(alerts.children[5]->AccessibleName()) == L"Outside");
    CHECK(std::wstring(alerts.children[6]->AccessibleName()) == L"> [!UNKNOWN]");
    CHECK(std::wstring(alerts.children[7]->AccessibleName()) == L">[!NOTE]");
    alerts.SetCodeCopyButtonsVisible(true);
    auto *inside = dynamic_cast<CodeBlock *>(alerts.children[1]->children[1].get());
    CHECK(inside && inside->CopyButtonVisible() && inside->GetText() == L"  int x;\n[!WARNING]");
    alerts.SetCodeWrap(true);
    alerts.SetCodeLineHeight(1.6f);
    CHECK(inside->wrap && inside->LineHeight() == 1.6f);
    alerts.SetMarkdown(L"```\nagain\n```");
    auto *again = dynamic_cast<CodeBlock *>(alerts.children.front().get());
    CHECK(again && again->wrap && again->LineHeight() == 1.6f);
    MarkdownView grid(L"| Name | Status | Size |\r\n| :--- | :---: | ---: |\r\n"
                      L"| **Left** | `a|b` | 12 |\nA\\|B | ![icon](dot)\n"
                      L"Long words that wrap | middle | right | ignored\nAfter", {}, images);
    CHECK(grid.children.size() == 2);
    auto &table = *grid.children[0];
    CHECK(table.children.size() == 11);
    auto cell = [&](size_t i) { return dynamic_cast<RichLabel *>(table.children[i].get()); };
    CHECK(cell(0)->role == TextRole::Strong && cell(1)->align == TextAlign::Center);
    CHECK(cell(2)->align == TextAlign::Right && cell(3)->GetText() == L"Left");
    CHECK(cell(4)->GetText() == L"a|b" && cell(6)->GetText() == L"A|B");
    CHECK(table.Measure(narrow).h.size > table.Measure(room).h.size);
    table.rect = Rect(0, 0, room.width, table.Measure(room).h.size);
    ArrangeSubtree(&table, fonts);
    CHECK(cell(0)->rect.left == cell(3)->rect.left && cell(1)->rect.left == cell(7)->rect.left);
    CHECK(cell(2)->rect.right <= room.width && cell(10)->rect.bottom < Height(table.rect));
    grid.SetMarkdown(L"a | b\n--- | --- | ---\n\n```\na | b\n--- | ---\n```");
    CHECK(grid.children.size() == 2 && dynamic_cast<RichLabel *>(grid.children[0].get()));
    MarkdownImageReady finish;
    int loads = 0;
    {
        MarkdownView dynamic(L"![x](dot)\n![wait](late)\nA ![dot](late) B", {}, images);
        dynamic.SetImageLoader([&](std::wstring key, MarkdownImageReady ready) {
            CHECK(key == L"late");
            ++loads;
            finish = std::move(ready);
        });
        CHECK(loads == 1);
        auto stale = finish;
        dynamic.SetMarkdown(L"![wait](late)");
        CHECK(loads == 2);
        auto *pending = dynamic.children.front().get();
        stale(banner);
        CHECK(pending->Measure(room).h.size != 40);
        finish(banner);
        CHECK(dynamic.children.front().get() == pending && pending->Measure(room).h.size == 40);
    }
    finish(banner);
    for (const auto *word : {L"x", L"code", L"\U0001f600"}) {
        RichLabel padded(word);
        padded.SetSpans({TextSpan::Code(0, padded.GetText().size())});
        const auto extra = padded.Measure(room).w.size - fonts.Measure(fonts.mono, word);
        CHECK(extra > 9.9f && extra < 10.1f && padded.GetText() == word);
    }
    RichLabel label(L"");
    label.wrap = true;
    SetMarkdownInline(label, L"Use `long code text that wraps` here");
    const auto wide = label.Measure(room).h.size;
    CHECK(wide > 0 && label.Measure({&fonts, &spec, 64}).h.size > wide);
    // Ordinary Markdown treats dollar signs like text, including unmatched
    // display delimiters before a heading and prices around emphasis.
    MarkdownView plainDoc(L"$5 **to** $10\n$$\n# Next");
    CHECK(plainDoc.children.size() == 2 && plainDoc.FindAnchor(L"next"));
    auto *prices = dynamic_cast<RichLabel *>(plainDoc.children.front().get());
    CHECK(prices && prices->GetText() == L"$5 to $10 $$");
    CHECK(prices->Spans().size() == 1 && prices->Spans()[0].bold);
    RichLabel hint(L"");
    SetMarkdownInline(hint, L"$**bold**$");
    CHECK(hint.GetText() == L"$bold$" && hint.Spans().size() == 1);

    std::vector<std::pair<std::wstring, bool>> formulas;
    MarkdownMath math = [&](std::wstring source, bool display) -> RichLabel::InlineFactory {
        formulas.emplace_back(std::move(source), display);
        return {}; // An unsupported formula keeps the literal source.
    };
    MarkdownView doc(L"## Markdown\nUse **bold**, *italic*, ~~old~~ and `code`.\n\n"
                     L"Inline $\\frac{a}{b}$ here.\n\n$$\n\\frac{-b \\pm \\sqrt{b^2-4ac}}{2a}\n$$\n"
                     L"```cpp\n  auto x = 42;\n```", math);
    CHECK(formulas.size() == 2 && !formulas[0].second && formulas[1].second);
    CHECK(formulas[0].first == L"\\frac{a}{b}");
    CHECK(doc.children.size() == 5);
    CHECK(std::wstring(doc.children[2]->AccessibleName()) == L"Inline $\\frac{a}{b}$ here.");
    doc.SetCodeCopyButtonsVisible(true);
    doc.rect = Rect(0, 0, room.width, doc.Measure(room).h.size);
    ArrangeSubtree(&doc, fonts);
    auto *block = doc.children.back().get();
    auto *copy = block->children.front().get();
    CHECK(copy->Focusable() && copy->AccessibleType() == UIA_ButtonControlTypeId);
    CHECK(std::wstring(copy->AccessibleLabel()) == L"Copy code");
    Surface probe;
    {
        MarkdownView hover(L"[Link](#here)\n\nText\n\n```cpp\nx\n```");
        hover.rect = Rect(12, 16, room.width, hover.Measure(room).h.size);
        ArrangeSubtree(&hover, fonts);
        hover.host = &probe;
        auto cursor = [&](size_t i, float x, float y, LPCWSTR expected) {
            const auto box = hover.children[i]->rect;
            probe.pointerX = hover.rect.left + box.left + x;
            probe.pointerY = hover.rect.top + box.top + y;
            CHECK(hover.NativeCursor() == LoadCursorW(nullptr, expected));
        };
        cursor(0, 4, 9, kCursorHand);
        cursor(0, 300, 9, kCursorArrow);
        cursor(1, 4, 9, kCursorIBeam);
        cursor(1, 4, -4, kCursorArrow);
        cursor(1, 300, 9, kCursorArrow);
        cursor(2, 300, 8, kCursorArrow);
        cursor(2, 300, Height(hover.children[2]->rect) - 8, kCursorIBeam);
        hover.host = nullptr;
    }
    CHECK(probe.HitTestIn(&doc, block->rect.left + copy->rect.left + 8,
                          block->rect.top + copy->rect.top + 8) == copy);
    CHECK(!block->Covers(block->rect.left + 16, block->rect.bottom - 16));
    using Microsoft::WRL::ComPtr;
    ComPtr<ID2D1DeviceContext> dc;
    CHECK(Device().d2dDevice);
    CHECK(SUCCEEDED(Device().d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc)));
    auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ComPtr<ID2D1Bitmap1> target, cpu;
    CHECK(SUCCEEDED(dc->CreateBitmap(D2D1::SizeU(420, 320), nullptr, 0, props, &target)));
    dc->SetTarget(target.Get());
    ComPtr<ID2D1SolidColorBrush> brush;
    CHECK(SUCCEEDED(dc->CreateSolidColorBrush(Rgb(0), &brush)));
    auto palette = MakePalette(false);
    Painter painter{dc.Get(), brush.Get(), &fonts, &palette};
    dc->BeginDraw();
    dc->Clear(Rgb(0xffffff));
    PaintTree(painter, &doc, 0, 0);
    probe.dc = dc.Get();
    pics.host = &probe;
    PaintTree(painter, &pics, 0, 250);
    CHECK(probe.images.size() == 2);
    CHECK(SUCCEEDED(dc->EndDraw()));
    probe.ReleaseImages();
    pics.host = nullptr;
    probe.dc = nullptr;
    dc->SetTarget(nullptr);
    props.bitmapOptions = D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    CHECK(SUCCEEDED(dc->CreateBitmap(target->GetPixelSize(), nullptr, 0, props, &cpu)));
    CHECK(SUCCEEDED(cpu->CopyFromBitmap(nullptr, target.Get(), nullptr)));
    D2D1_MAPPED_RECT map{};
    CHECK(SUCCEEDED(cpu->Map(D2D1_MAP_OPTIONS_READ, &map)));
    const auto r = doc.children[3]->rect;
    unsigned ink = 0;
    for (int y = int(r.top); y < int(r.bottom) && y < 320; ++y)
        for (int x = 120; x < 300; ++x)
            if (map.bits[y * map.pitch + x * 4] < 160) ++ink;
    CHECK(ink > 30);
    auto red = [&](int x, int y) {
        auto *pixel = map.bits + y * map.pitch + x * 4;
        return pixel[2] > 230 && pixel[1] < 200 && pixel[0] < 200;
    };
    CHECK(red(210, 300));
    bool inlineRed = false;
    for (int y = 250; y < 270; ++y)
        for (int x = 0; x < 60; ++x) inlineRed |= red(x, y);
    CHECK(inlineRed);
    cpu->Unmap();
}
