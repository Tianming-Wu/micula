# Localization

Use the [optional host tool](translation-tool.md) for extraction, incremental AI translation and checks. See the [bilingual example](../examples/localization/localization.cpp) for a complete window.
The program embeds both catalogs. CMake, a generator and a runtime language directory are
optional. Compile UTF-8 sources with /utf-8 on MSVC.

```cpp
#include <micula/micula.h>
#include <micula/lang/zh_CN.h>
using namespace micula;
using namespace micula::literals;

inline constexpr TranslationEntry english[] = {
    {"ui.title", L"Settings"},
};
inline constexpr TranslationEntry chinese[] = {
    {"ui.title", L"设置"},
};
static_assert(TranslationCatalog(english).Unique());
static_assert(TranslationCatalog(chinese).Unique());

void Configure(App &app, Window &window) {
    app.AddLanguage("en-US", {english, {}, english});
    app.AddLanguage("zh-CN", {chinese, lang::zh_CN, english, "zh-CN"});
    app.SetLanguage("zh-CN");
    window.Add(new PageTitle("ui.title"_tr));
}
```

Add the window to the same App before Create and run that App. Calling window.Run() creates
a separate temporary App. For that shorthand, set the environment on the window directly.
To use just the framework's Chinese strings with no application catalog, call
`window.SetLanguage({{}, lang::zh_CN, {}, "zh-CN"})`.

## Migration

| Former public field | Read | Write |
|---|---|---|
| Label, RichLabel, Heading, PageTitle text | GetText() | SetText(value) |
| Button and ShortcutButton label | GetLabel() | SetLabel(value) |
| Dialog title and body | GetTitle(), GetBody() | SetTitle(value), SetBody(value) |
| CheckBox, ToggleSwitch label and detail | GetLabel(), GetDetail() | SetLabel(value), SetDetail(value) |
| Card text and detail | GetText(), GetDetail() | SetText(value), SetDetail(value) |
| DropZone, DragHandle label | GetLabel() | SetLabel(value) |
| TextBox placeholder and clearLabel | GetPlaceholder(), GetClearLabel() | SetPlaceholder(value), SetClearLabel(value) |
| Widget tips and accessibleName | GetTips(), GetAccessibleName() | SetTips(value), SetAccessibleName(value) |
| TabStrip At(i).title | TitleAt(i) | SetTab(i, item) |
| DropDown and Segmented options | Options() | Pass TextOptions to the constructor |
| ShortcutDialog diagnostic | Diagnostic() | Supply ShortcutRules::validate |

A Card value callback can return Text, including a parameterized message.
The getters return resolved strings. Pass the original Text to keep another control
translatable. Assigning a plain string through a setter replaces the binding. User-entered
TextBox data remains ordinary text. Use ProbeGlobalShortcutText for a diagnostic that follows
the selected language. ProbeGlobalShortcut returns a snapshot. RichLabel run offsets still
refer to the rendered text, so check their ranges after translation.

Run the [portable tests](../tests/localization/probe.cpp) directly from the repository root.

```sh
g++ -std=c++17 -O2 -Iinclude tests/localization/probe.cpp -o probe
```

## Text and arguments

Use one domain-qualified ASCII ID and one suffix. The four expressions below select a message,
supply arguments, select a list member, or combine the last two operations.

```cpp
"ui.title"_tr
"ui.progress"_tr(80, name)
"ui.actions"_tr[1]
"ui.files"_tr[1](path)
```

Ordinary pointers and views are copied. Move a wstring to transfer its storage. Text::Borrow
requires a live, stable buffer until the last resolution. Pointer constness cannot establish
storage duration. Catalog arrays, key names and English defaults use static storage.

Keep a snapshot of each argument. Copy string data immediately. Preserve arithmetic and custom
values until resolution. FormatArgument(value, language) in the value type's namespace receives
the current environment. A custom value must own the data needed later. A shallow copy of a
pointer-bearing object does not extend its referent's lifetime. Formatters can run repeatedly.

The sample Date demonstrates dispatch only. Select the message catalog by UI language and
format values by regional preferences, even when a message falls back to another language.
Keep civil dates separate from instants. A future time formatter needs a time zone policy for
instants and a clock preference for local times. Do not reparse a previously displayed date.
A cache must invalidate on changes to either catalog or formatting preferences.

## Catalogs and diagnostics

Each UTF-8 .lang file is a C++ initializer fragment included in a constexpr Entry array.
See [zh-CN.lang](../tests/localization/zh-CN.lang). No host tool runs during a target build.
Preserve list positions including empty members. Use numbered placeholders and double literal
braces in parameterized patterns. Arguments are inserted once, without rescanning their contents.

TranslationId aliases uint64_t. FNV-1a over the ID bytes excludes the terminator. Hashes can
collide. The library retains names and compares exact bytes after a hash hit. Use static_assert
on TranslationCatalog(entries).Unique() for each table. A repeated ID in one table is an error. The same
ID across languages or override layers is expected. Different names with equal hashes must
report both names. Rename one ID consistently in source and all locales. The probe injects a
collision to exercise the diagnostic. The host checker scans the supplied catalogs and call
sites, reporting both locations. Keep runtime verification when the checker is skipped.

Lookup currently uses linear search. Unique() is quadratic. Text::ResolveChecked throws
for malformed input. Text::Resolve calls the optional Language::report diagnostic callback
and falls back to built-in English or the visible ID on failure. Missing entries and
intentionally empty values are distinct.

## Framework and application layers

Framework controls carry their own static English defaults. Resolve micula.* through the
application's active override, the selected Micula pack, then the control's English default.
Other IDs use the active application catalog, then its base catalog. The probe exercises both
paths with no initialization required for built-in English.

Keep each optional pack in its own header as inline constexpr data. Pass selected packs
explicitly to the language environment. Include order must never change inline definitions
across translation units. Namespaces can be reopened but cannot enumerate their members.
Avoid static registration and any dependency on CMake, external files or SCL2.

## Live updates

SetLanguage(tag) selects a registered tag exactly. An unknown tag returns false and leaves
the environment unchanged. Before selection the built-in default is English. Language owns
its locale string and references static catalogs. SetLanguage(Language) replaces the current
immutable environment. Call InheritLanguage() on a surface or widget to remove its override.

App invalidates registered surfaces. A control consults the nearest widget override, then
the surface and App. The control caches its resolved buffer by environment identity for
layout, painting and accessibility. This includes controls attached after a switch. The
[control test](../tests/localization/controls.cpp) covers multiple windows and a populated
shortcut dialog. UI updates belong on the UI thread.

## Lists, menus and headings

```cpp
// In the English catalog
{ "ui.mode", L"Manual\0Automatic" },

// In the view
auto *mode = panel->Add(new DropDown(TextOptions("ui.mode"_tr, 2), 1, nullptr));
auto *tabs = panel->Add(new TabStrip);
tabs->AddTab("ui.title"_tr);
mode->SetTips("ui.hint"_tr);
mode->contextMenu = [](Menu &m) { m.Item("ui.configure"_tr); };
```

The count is part of the application model. Switching languages keeps each item's index.
Pass a vector of strings, a vector of Text or a list of individual messages to mix sources.
Options() returns resolved labels. Copy a string before retaining it past a language change.
NavItem and TabItem keep their bindings when copied. Use item.label.Source() or
item.title.Source() to pass the original binding to another control.

SetTitle(message) binds a window caption. DisplayTitle() provides the resolved title for
painting, immediate native synchronization, and accessibility. Existing Title() overrides
still supply the unbound title. Context menus hosted by Menus follow the opening widget.
A submenu follows its parent. A tip asks the original widget for its translated content.

Call app.UseSystemLanguage() after registering catalogs to try the Windows user locale,
then successively less specific tags, then en-US. Pass a different fallback tag if needed.
Matching uses the registered spelling. UseSystemLanguage is a one-time selection. It does
not monitor changes to Windows settings or infer a region from a generic language.

Calendar rules, time zones and plural selection are not bundled. The Date example tests
the custom formatter hook.
