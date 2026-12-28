# Text styling

Include `<micula/micula.h>` for controls. Add `<micula/syntax_cpp.h>` for
C++ alone, `<micula/syntax_c.h>` for C, or `<micula/syntax.h>` for all built-in rules and language lookup.

## Interactive example

Build [micula-text-styling](../examples/text_styling/demo.cpp) on Windows
with `MICULA_BUILD_EXAMPLES=ON`. In a Visual Studio multi-config build run

```powershell
cmake --build out --config Release --target micula-text-styling
out/Release/micula-text-styling.exe
```

Edit a regex, compare the same C++ snippet across standards, try the
10,000-line Markdown preview, or edit the markup at the bottom. Switching
between C++, C and JSON preserves the edits for each language. Reset
restores the samples and the C++26 selection.

Use `--check` to exercise the callbacks and scroll geometry without showing a
window. Use `--render preview.png` to render the same control tree offscreen.
`--dark --compare` selects dark mode, the alternate palette and C++17.
`--light --long` shows the long example and scrolls to 90% for the capture.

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
`code`, `span` and standalone `br` and `sep`. A span accepts quoted `color`, `background`,
`font` (family name) and `size` (integer DIP, 1 through 10000). Colors are
`#RRGGBB`, `#RRGGBBAA`, `primary`, `secondary`, `disabled`, `accent`, `error`,
`warning` or `success`. Entities include `&amp;`, `&lt;`, `&gt;`, `&quot;`,
`&apos;`, `&nbsp;` and numeric references. Unknown tags, mismatched pairs and
invalid nonempty color values leave the entire input literal. Unrecognized
attributes are ignored. Markup performs no navigation or resource loading.

### Short vertical separators

Use a `TextSeparator` between controls in a horizontal row. Within a
`RichLabel`, use a builder or markup for an explicit separator.

```cpp
RichLabel status(L"");
status.SetRichText(RichText().Bold(L"Build").Separator().Append(L"Passed"));
status.SetMarkup(L"<b>Build</b><sep/>Passed");

Label info(L"12 files · 4 MB");
Label formula(L"a · b", TextRole::Body, MiddleDotMode::Literal);
```

The Windows renderer draws a 1 DIP rule about 70% of the base font size
tall, with a lighter tint in both themes. Explicit separators include
side spacing and use a single middle dot (U+00B7) in plain text.

Choose the default by the kind of text being displayed.

| Control | Default | Intended use |
| --- | --- | --- |
| `Label` | `Spaced` | UI captions and status summaries |
| `RichLabel`, `MarkdownView` | `Literal` | Authored content and documents |
| `TextBox`, `CodeBlock` | Original text | Editing and code rendering always preserve punctuation |

Use `SetMiddleDotMode` on a label or Markdown view to change the policy.
`Spaced` requires horizontal whitespace on both sides of the dot and
content on both sides on the same line. Names like `A·B` and leading
list markers stay intact. Select `Literal` for formulas such as `a · b`
or any user-supplied text requiring exact punctuation. `All` includes
unspaced dots. Both automatic modes skip inline code spans and fenced
code blocks. They leave the source, selection offsets, copied text and
accessible names unchanged.

The example's
separator switch affects the statistics and Markdown preview. Explicit
`<sep/>` tags remain visible in either mode.

## Spans and migration

Use `text_style.h` in place of `text_run.h`. Change `Run` to `TextSpan`,
`SetRuns` to `SetSpans`, `Runs()` to `Spans()`, `TextBox::runs` to `spans`
and `formatRuns` to `formatSpans`. Replace `hasColor` and `color` with
`foreground`. For legacy `runs.push_back({at, len, {}, true, ink})` use
`spans.emplace_back(at, len, TextStyle::Color(ink))`. Check optional flags with `.value_or(false)` when reading.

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
Lookup uses the first word, ignoring ASCII case. The language header is
optional. Unknown languages and unsupported versions stay plain.

### Editor integrations

An IDE can own parsing and name resolution. For an external parser or language
server, keep the document revision with each analysis result. Drop stale results,
convert positions to UTF-16 offsets in the current TextBox string, then install
the spans on the UI thread. Set the highlighter to `nullptr` if the application
owns all foreground colors. Built-in syntax colors otherwise take precedence.
For example, a parser can resolve a type without relying on capitalization.

```cpp
const auto ink = theme.Resolve(SyntaxToken::TypeName, CurrentPalette().dark);
editor.SetHighlighter(nullptr);
editor.SetSpans({{start, length, TextStyle::Color(ink)}});
```

Submit all current ranges together. Refresh these resolved colors on theme
changes and clear or remap stale spans as edits arrive. For a synchronous
line grammar, use `SyntaxHighlighter` instead. TextBox does not own a language
server, a document versioning model or a virtualized editor layout.

### Built-in palettes

```cpp
SyntaxTheme colors(SyntaxPreset::VSCodeModern);
colors.Set(SyntaxToken::Comment, Rgb(0x387635), Rgb(0x91bd78));
editor.SetSyntaxTheme(colors);
doc.SetSyntaxTheme(SyntaxTheme(SyntaxPreset::VisualStudio));
```

Each preset contains both light and dark foregrounds. The host palette
selects the variant. The control still owns its surface, selection and
caret. A theme is a value, so overriding one category leaves other editors
unchanged. Switching themes updates bound brushes without rescanning text.

Use `micula::SyntaxPresets` to build a chooser. Each entry has a `preset`,
display `name` and stable `id`. Save the ID in application settings and
look it up when restoring. The demo accepts `--preset <id>` together with
`--light` or `--dark`.

| SyntaxPreset | ID | Palette |
| --- | --- | --- |
| Micula | `micula` | Default purple keywords and teal types |
| VSCodeModern | `vscode-modern` | VS Code Light Modern and Dark Modern |
| VisualStudio | `visual-studio` | VS Code's built-in Visual Studio Light and Dark |
| Ocean | `ocean` | Blue and teal |
| Ember | `ember` | Rust and amber |
| Iris | `iris` | Violet and rose |

The two Microsoft mappings follow the [VS Code theme registry](https://github.com/microsoft/vscode/blob/main/extensions/theme-defaults/package.json).
[Dark Modern](https://github.com/microsoft/vscode/blob/main/extensions/theme-defaults/themes/dark_modern.json)
inherits [Dark+](https://github.com/microsoft/vscode/blob/main/extensions/theme-defaults/themes/dark_plus.json)
and [Visual Studio Dark](https://github.com/microsoft/vscode/blob/main/extensions/theme-defaults/themes/dark_vs.json).
[Light Modern](https://github.com/microsoft/vscode/blob/main/extensions/theme-defaults/themes/light_modern.json)
uses [Light+](https://github.com/microsoft/vscode/blob/main/extensions/theme-defaults/themes/light_plus.json)
and [Visual Studio Light](https://github.com/microsoft/vscode/blob/main/extensions/theme-defaults/themes/light_vs.json).

Micula maps the nearest token categories. The C and C++ scanners distinguish
`Type` for built-ins, `TypeName` for likely named types and namespaces,
`Identifier`, `Constant` for uppercase macro-like names with underscores, and
`ControlFlow` for control words and selected C++ keywords such as `using`.
These are local lexical hints. A capitalized variable may look like a type.
JSON keys use `Property` when the colon follows on the same line.
VS Code extensions, semantic analysis, bracket pair colors and UI backgrounds
are outside this mapping. Some regex categories share a foreground.

### Selecting the language standard

```cpp
using namespace micula::Syntax;
editor.SetHighlighter(Cpp(CppStandard::Cpp17));
editor.SetHighlighter(Cpp()); // Latest aliases Cpp26
editor.SetHighlighter(C(CStandard::C11));
editor.SetHighlighter(C());   // Latest aliases C23
```

| Language | Explicit standards | Fence examples |
| --- | --- | --- |
| C++ | Cpp11, Cpp14, Cpp17, Cpp20, Cpp23, Cpp26 | `cpp17`, `c++23`, `cxx26`, `cpp`, `hpp` |
| C | C90, C99, C11, C17, C23 | `c89`, `c99`, `c11`, `c17`, `c18`, `c23`, `c` |
| JSON | unversioned | `json` |
| Regex | common pattern syntax | `regex`, `regexp` |

Each standard has one immutable rule object. Pin a version for reproducible
colors across library upgrades. Switching rules discards that control's lexical
cache and keeps its theme. The selected revision is independent of the compiler
used to build the app. C17 shares C11's keyword set. C++23 adds recognized
directives such as `#elifdef`. C++26 recognizes `contract_assert`, contextual
`pre` and `post`, and `#embed`. See the [C++ keyword table](https://eel.is/c++draft/lex.key),
[contextual names](https://eel.is/c++draft/lex.name) and
[C keyword history](https://en.cppreference.com/c/keyword).

The scanners color lexical categories, including prefixed literals, multiline
C++ raw strings with custom delimiters and continued line comments. Contextual
names and calls use local heuristics. No macro expansion, conditional compilation,
symbol lookup, full translation-phase splicing or literal validation is performed.
For example, C17 `bool` from a header macro is an ordinary identifier here.

### Single-line regular expressions

Include `<micula/syntax_regex.h>` for just this scanner. The default
single-line TextBox highlights the pattern as it is typed.

```cpp
TextBox pattern;
pattern.SetHighlighter(Syntax::Regex());
pattern.SetText(LR"(^(?<word>\w{2,8}?)-\k<word>$)");
SyntaxTheme colors;
colors.Set(SyntaxToken::GroupName, Rgb(0x00766b))
      .Set(SyntaxToken::Escape, Rgb(0x005aba))
      .Set(SyntaxToken::Quantifier, Rgb(0xb14300));
pattern.SetSyntaxTheme(colors);
```

| Token | Examples |
| --- | --- |
| Escape | `\w`, `\d`, `\p{L}`, `\x41`, escaped punctuation |
| Group | `(`, `)`, `(?:`, `(?<=`, `(?i:` |
| GroupName | the name inside `(?<word>...)`, `(?P<word>...)` or `(?'word'...)` |
| Backreference | `\1`, `\k<word>`, `(?P=word)` |
| Quantifier | `+`, `*?`, `{2}`, `{2,}`, `{2,8}?`, `{2,8}+` |
| CharacterClass | `[a-z]`, with escapes colored separately |
| Anchor | `^`, `$`, `\b`, `\A` |
| Operator | dot and alternation |

The scanner reads raw pattern text, one independent logical line at a time.
It never compiles or runs the pattern. It recognizes common constructs from
several dialects. Colors do not certify validity for any particular engine.
An unfinished count stays literal, and a dangling backslash is marked Invalid.

To highlight only part of a line, delegate a UTF-16 range to another scanner.
The fragment starts in state zero and its final state is discarded. Token
offsets are translated back to the enclosing line automatically.

```cpp
auto filter = std::make_shared<RuleHighlighter>([](SyntaxBlock &line) {
    constexpr std::wstring_view prefix = L"pattern=";
    if (line.text.substr(0, prefix.size()) == prefix)
        line.HighlightRange(prefix.size(), line.text.size()-prefix.size(), Syntax::Regex());
});
editor.SetHighlighter(filter);
```

### Custom rules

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
and incoming state. The optional immutable `continuation` string also participates in cache comparisons. Reinstall a rule to discard its cache after changing
external settings. Changing the palette alone leaves the token cache intact.

## Cost

Each highlighted control retains a text snapshot and a line table with
relative token ranges. Edits compare unchanged prefixes and suffixes, then
analyze changed lines until the incoming state agrees again. `SyntaxCache::Update`
returns the number of lines analyzed. Comparisons, snapshot copying, shifting
line offsets and reapplying effects to a new layout can still take linear time.
TextBox and CodeBlock reuse token brushes on palette changes. TextBox still
rebuilds a full DirectWrite layout after editing. RichLabel builds its layout
on demand.

### CodeBlock layout

CodeBlock groups up to 32 complete logical lines per DirectWrite layout.
The first measure computes exact extents for every group. A change to font,
line spacing or wrapping width also remeasures all groups. With unchanged
metrics, replacing the code reuses matching prefix and suffix groups even
when an insertion shifts later offsets. Switching language rules clears old
color effects and keeps layout measurements.

The control retains at most eight group layouts and stores the dimensions
and offsets of the others. For a translation-only transform, painting finds
the first visible group by binary search and binds token colors just for
the intersecting groups. A rotated or scaled transform falls back to
visiting all groups. Hit testing recreates an evicted group on demand.
Selection, copying and highlighting use the original UTF-16 offsets,
including CRLF boundaries.

This bounds resident DirectWrite layouts, not document storage or first
measurement time. A single very long logical line stays in one group.
Fallback glyphs may increase line spacing locally within their group.
The editable TextBox still uses one layout per document and a separate
one during IME composition.
