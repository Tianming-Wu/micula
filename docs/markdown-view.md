# MarkdownView

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/markdown-view-dark.png">
  <img src="img/markdown-view-light.png" width="510" alt="Markdown heading, formatted text and a shell code block with a copy button">
</picture>

Include `micula/markdown.h` or the usual `micula/micula.h`. A read-only
`MarkdownView` sizes itself to the column. Put it inside a `ScrollView` to
scroll it with other controls. Calling `SetMarkdown` replaces all its children.

```cpp
auto *page = Add(new micula::ScrollView());
auto *doc = page->Add(new micula::MarkdownView(
    L"## Build\n\nRun **CMake** in the `build` directory.\n\n"
    L"```sh\ncmake --build .\n```"));
doc->SetMarkdown(L"## Done\n\n- **Tests** passed\n- See `build.log`");
```

The subset includes ATX headings, paragraphs, flat bullets, `*italic*`,
`**bold**`, `~~strike~~`, backslash escapes, backtick spans and fenced code
(backticks or tildes). Blank lines separate paragraphs. Ordinary line breaks
become spaces. Two trailing spaces force a line break. The
optional fence info string is a caption. Pass `micula::Syntax::ForLanguage` to `SetCodeHighlighter` to opt into [syntax highlighting](text-styling.md).

Use the pieces independently when only part of a page needs formatting.

```cpp
auto *hint = page->Add(new micula::RichLabel(L""));
hint->wrap = true;
micula::SetMarkdownInline(*hint, L"Press **Enter** to run `build`.");

// Literal input, with UTF-16 offsets and no Markdown parsing.
auto *path = page->Add(new micula::RichLabel(L"Open build.log"));
path->SetSpans({micula::TextSpan::Code(5, 9)});
auto *block = page->Add(new micula::CodeBlock(L"auto x = 42;", L"cpp"));
block->SetCopyButtonVisible(true);
doc->SetCodeCopyButtonsVisible(true);
```

Copy buttons are off by default. The document setting applies to existing
fences and survives `SetMarkdown`. Pass `false` to either setter to hide the
button again. Copy uses the literal code, including indentation and line
breaks, without the caption, fence markers or visual wrapping. The header
shows the language on one line, with an ellipsis for long names. An untagged
block shows `text` when copying is enabled and omits the header otherwise.

`SetMarkdownInline` replaces the text, runs and inline objects. When reusing a
label for plain text, clear both `SetSpans({})` and `SetInlines({})`.

## Selection and copy

Drag across text, table cells, alerts and fenced code. Shift-click extends the
selection. Ctrl+A selects the document and Escape clears the selection.
Ctrl+C supplies Unicode text, an HTML fragment and UTF-8 `text/markdown`.
The receiving application chooses a format. Tables use tabs in plain text.
Images are represented by their descriptions and formulas by LaTeX.

Ctrl+Shift+C places Markdown in the plain-text slot. Selecting the whole
document returns the original source. Partial selections reconstruct common
inline styles, headings and code fences from rendered text. They can lose
source details such as image destinations, table alignment and alert markers.

`SelectAll()`, `ClearSelection()`, `SelectedText()`, `SelectedMarkdown()` and
`CopySelection(bool asMarkdown = false)` are also available on MarkdownView.
A standalone CodeBlock supports dragging, Ctrl+A and Ctrl+C. Its toolbar
button always copies the whole literal code, independent of selection.

## Links and navigation

Inside a `MarkdownView`, `[Install](#install)` and `<a href="#install">Install</a>`
scroll the nearest enclosing `ScrollView`. Dragging across a link selects text.
Heading IDs use the visible text, lowercase ASCII letters, spaces converted to
hyphens, and letters, digits, hyphens and underscores retained. Repeated IDs
get `-1`, `-2` and so on. Put `<a id="install"></a>` on its own line before a
block for a stable target across translations. An inline ID points to the
containing block. A table or alert counts as one block.

`FindAnchor(id)` returns a borrowed block pointer or null. Look it up again
after replacing the document. `ScrollToAnchor(id, glide = true)` accepts an
optional leading `#` and returns false for unknown IDs or a missing scroll
view. An empty ID targets the top of the document. The last accepted request
runs at the next layout, so it can follow `SetMarkdown` immediately. Replacing
the document cancels pending jumps. Scrolling respects Micula's animation
setting. Pass `false` for an immediate move at layout.

Other destinations such as `[Install](guide.md#install)` are inert unless
the application sets `onLink`. It receives the complete destination, including
the fragment. The application decides which targets to accept, how to load
the document and whether to change pages. No file or URL is opened by Micula.

```cpp
// guide is a MarkdownView inside a ScrollView on the guide page.
auto showInstall = [nav, guidePage, guide] {
    nav->Select(guidePage);
    guide->ScrollToAnchor(L"install");
};
button->onClick = showInstall;
indexDoc->onLink = [showInstall](std::wstring target) {
    if (target == L"guide.md#install") showInstall();
};
```

When loading asynchronously, call `SetMarkdown` and then `ScrollToAnchor`
on the UI thread once the destination document is ready.

## HTML subset

Lowercase inline tags `<b>`, `<strong>`, `<i>`, `<em>`, `<s>`, `<del>`,
`<u>`, `<br>`, `<code>` and `<kbd>` map to native text runs and breaks.
Decimal and hexadecimal entities and `amp`, `lt`, `gt`, `quot`, `apos` and
`nbsp` are decoded. Backtick spans and fenced blocks stay literal.
Attributes must be quoted. No scripting, CSS or browser navigation is provided.

An `<img>` uses its `src` as an image key and `alt` as its description.
Standalone images also accept a numeric width in DIPs. A standalone
`<picture>` can supply one dark variant. Both use the same image map and
loader as Markdown images. Match their aspect ratios for a consistent layout.

```html
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/screenshot-dark.png">
  <img src="img/screenshot-light.png" width="780" alt="Settings">
</picture>
```

## Code layout and line height

Code blocks preserve the source lines by default. A horizontal scrollbar
appears only when needed. Drag the thumb, click the track, use horizontal
wheel input or Shift + wheel, or focus the block and press Left, Right,
Home or End. Vertical scrolling stays with the page. The header stays
fixed while code scrolls. Resizing, changing text or enabling wrapping
clamps the offset to the current range.

```cpp
doc->SetCodeWrap(true);        // All current and future blocks, including alerts
doc->SetCodeLineHeight(1.6f);  // Multiple of the mono font size
block->SetWrap(false);         // An independent CodeBlock
block->SetLineHeight(1.5f);
```

MarkdownView uses a default line height of 1.5 times the font size in
prose and code. Paragraphs of the same size share a nominal baseline
across Latin and CJK font fallback. Tall glyphs and inline objects such
as fractions can enlarge the uniform spacing of their paragraph. Plain
labels keep their native spacing. To opt in on a standalone RichLabel,
call `SetLineHeight(1.5f)`. Zero restores native line metrics.

## Tables

```markdown
| Control | Input | Width |
| :--- | :---: | ---: |
| `Slider` | Drag | 240 |
| **Button** | Click | 100 |
```

The separator row must have one entry per heading. Outer pipes are optional.
Colons choose left, center or right alignment. Short columns keep their
natural width when possible. Longer cells wrap to fit the column and the
tallest cell sets the row height. A missing trailing cell stays blank and
extra cells are ignored. Write `\|` for a literal pipe in prose. Pipes in
backtick spans are preserved. Cells accept inline formatting, images and
formulas. Each source row occupies one line.

## Alerts

A quoted marker on its own line starts a GitHub-style alert. The space
after `>` is optional. Prefix every body line with `>`, including blank lines
between paragraphs. The next unquoted line or adjacent alert ends the block.

```markdown
>[!NOTE]
>This is a notice.

> [!TIP]
> Press **Enter** to run `build`.
```

The five markers are `[!NOTE]`, `[!TIP]`, `[!IMPORTANT]`, `[!WARNING]` and
`[!CAUTION]`. Alert bodies can contain images, formulas and fenced code.
Nesting alerts is unsupported. Use `MarkdownAlert(AlertKind::Warning)` as
a standalone stack to add other widgets below its title.

## Images

Use `![description](key)`. Bind exact, case-sensitive destinations to decoded
pixels. The keys can be names or the relative paths already in a document.
Micula never opens a Markdown destination on its own.

```cpp
// The application resource script contains 101 RCDATA "settings.png".
micula::MarkdownImages images{
    {L"settings", micula::DecodeImageResource(nullptr, 101)}
};
auto *help = page->Add(new micula::MarkdownView(
    L"![Settings](settings)\n\nClick ![gear](settings) to continue.", micula::MarkdownMath{}, images));
micula::SetMarkdownInline(*hint, L"Open ![gear](settings)", {}, images);
```

An image alone on a line is centered and shrinks to fit the column.
Inline images fit the surrounding font size. Unresolved references show
their description, or the destination if the description is empty.
See [ImageView](image-view.md) for resource, memory and file decoding.

For dynamic images, install a loader on the document. This reparses its
current source. Each document revision requests each unmapped key once.
A mapped entry takes precedence even if decoding failed.

```cpp
help->SetImageLoader([](std::wstring key, micula::MarkdownImageReady ready) {
    if (key == L"gear") ready(micula::DecodeImageResource(nullptr, 102));
    else ready(nullptr);
});
```

The loader runs on the UI thread. For asynchronous work, move the key and
callback into your job, decode on a COM-initialized worker, then post the
callback with the pixels back to the UI thread. Choose which paths or URLs
your application accepts. Pending or failed requests keep their fallback
text. Late callbacks after replacement or destruction are ignored. Updating a
slot reflows the document without rebuilding unrelated controls.

## Optional formulas

By default, `MarkdownView` and `SetMarkdownInline` treat dollar signs as ordinary
text. Passing a `MarkdownMath` callback enables inline and display formulas.
The callback receives the source without its delimiters and a display flag.
It returns a `RichLabel::InlineFactory`. Return an empty factory to preserve
the original formula as text. A renderer can wrap a detached widget with
`micula::MakeInlineWidget`, supplying its width, height and baseline in DIPs.
Keep any borrowed renderer resources alive while the document uses them.

```cpp
micula::MarkdownMath render = [](std::wstring source, bool display) {
    return MakeFormulaFactory(std::move(source), display); // Application code
};
page->Add(new micula::MarkdownView(L"Inline $x^2$ and display math.\n\n$$x^2$$", render));
micula::SetMarkdownInline(*hint, L"Ratio $a/b$", render);
```

A display formula may also use separate opening and closing `$$` lines.
Micula provides no formula renderer or fonts.

[All controls](controls.md)
