# Text styling

Include `<micula/micula.h>` for controls. Add `<micula/syntax_cpp.h>` for
C++ alone or `<micula/syntax.h>` for all built-in rules and language lookup.

## Labels

```cpp
using namespace micula;
RichLabel status(L"");
RichText value;
value.Append(L"File ").Bold(filename);
value.Color(L" saved", TextColorRole::Success);
status.SetRichText(std::move(value));

status.SetMarkup(L"<b>Build</b> <span color='error'>failed</span><br/>"
                 L"See <code>build.log</code>");
```

Each builder operation returns the same `RichText&`. Append variable text
directly, or use `EscapeMarkup` when inserting it into markup. `SetText`
takes literal or localized text and retains manual spans and inline objects.
For a complete replacement use `SetRichText` or `SetMarkup`. Rebuild spans
after translating a string whose offsets changed.

Markup accepts lowercase paired `b/strong`, `i/em`, `u`, `s/del`, `mark`,
`code`, `span` and standalone `br`. A span accepts quoted `color`, `background`,
`font` (family name) and `size` (integer DIP, 1 through 10000). Colors are
`#RRGGBB`, `#RRGGBBAA`, `primary`, `secondary`, `disabled`, `accent`, `error`,
`warning` or `success`. Entities include `&amp;`, `&lt;`, `&gt;`, `&quot;`,
`&apos;`, `&nbsp;` and numeric references. Unknown tags, mismatched pairs and
invalid nonempty color values leave the entire input literal. Unrecognized
attributes are ignored. Markup performs no navigation or resource loading.

## Spans and migration

Use `text_style.h` in place of `text_run.h`. Change `Run` to `TextSpan`,
`SetRuns` to `SetSpans`, `Runs()` to `Spans()`, `TextBox::runs` to `spans`
and `formatRuns` to `formatSpans`. Replace `hasColor` and `color` with
`foreground`. Check optional flags with `.value_or(false)` when reading.

```cpp
TextStyle emphasis = TextStyle::Bold();
emphasis.foreground = TextColorRole::Accent;
emphasis.underline = true;
status.SetText(L"Open build.log");
status.SetSpans({{0, 4, emphasis}, TextSpan::Code(5, 9)});
```

Offsets and lengths count UTF-16 units. Later spans override supplied
attributes. An unset decoration inherits, and an explicit false clears it.
A full `Font` sets family, size, weight and slope together. Use individual
properties to preserve other attributes. Background fills draw in order
before selection. Syntax tokens override foreground only. Inline code
spacing and shading belong to RichLabel. TextBox keeps its editable text
literal, including during IME composition. Maintain manual offsets yourself
or implement `formatSpans` for full-document styling on edits.

## Shared rules and per-control palettes

```cpp
SyntaxTheme theme;
theme.Set(SyntaxToken::Keyword, Rgb(0x662299), Rgb(0xda95ff))
     .Set(SyntaxToken::Comment, Rgb(0x598858));
TextBox editor;
editor.SetMode(TextMode::Multiline);
editor.SetHighlighter(Syntax::Cpp());
editor.SetSyntaxTheme(theme);

MarkdownView doc(L"```cpp\nreturn 1;\n```");
doc.SetCodeHighlighter(Syntax::ForLanguage);
doc.SetSyntaxTheme(theme);
```

A single color applies to both themes. Two colors specify light then dark.
Other token kinds keep their defaults. RichLabel and CodeBlock have the same
highlighter and theme setters. Pass `nullptr` to remove highlighting. Markdown
applies its lookup to existing and future code blocks, including alert bodies.
Lookup uses the first word, ignoring ASCII case. C++, cpp, cxx and hpp share
one immutable rule object. JSON has its own. Unknown languages stay plain.
The scanners provide lexical hints. They do not validate syntax, resolve types
or fully parse C++ raw strings and line continuations.

```cpp
auto logs = std::make_shared<RuleHighlighter>([](SyntaxBlock &line) {
    if (line.text.substr(0, 7) == L"[ERROR]")
        line.SetToken(0, 7, SyntaxToken::Invalid);
});
editor.SetHighlighter(logs);
```

For a class implementation override `SyntaxHighlighter::HighlightBlock(SyntaxBlock&) const`.
The line view excludes CR, LF or CRLF. Ranges are line-relative. The first
line starts with state zero. Read `line.state` on entry and write the state
for the next line before returning. Rules must be deterministic given text
and incoming state. Reinstall a rule to discard its cache after changing
external settings. Changing the palette alone leaves the token cache intact.

## Cost

Each highlighted control retains a text snapshot and a line table with
relative token ranges. Edits compare unchanged prefixes and suffixes, then
analyze changed lines until the incoming state agrees again. `SyntaxCache::Update`
returns the number of lines analyzed. Comparisons, snapshot copying, shifting
line offsets and reapplying effects to a new layout can still take linear time.
TextBox and CodeBlock reuse token brushes on palette changes. TextBox still
rebuilds a full DirectWrite layout after editing. RichLabel builds its layout
on demand. These controls do not virtualize paragraphs.
