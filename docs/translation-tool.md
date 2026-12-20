# micula-tr

A standalone C++17 host tool for maintaining UTF-8 Micula catalogs. Build it on the machine
where you edit translations. No target build, Android toolchain or runtime package needs
this executable. The tool does not contact translation services.

## Build

From the repository root, use one of these methods.

```sh
cmake -S tools/micula-tr -B build/tr -DCMAKE_BUILD_TYPE=Release
cmake --build build/tr --config Release
```

```sh
c++ -std=c++17 -O2 -Iinclude tools/micula-tr/main.cpp -o micula-tr
```

On MinGW add `-municode -DUNICODE` for Unicode command-line paths. In an MSVC developer
shell use `cl /EHsc /std:c++17 /utf-8 /O2 /Iinclude tools/micula-tr/main.cpp /Fe:micula-tr.exe`.
To run the integration tests configure with `-DMICULA_TR_TESTS=ON` and use
`ctest --test-dir build/tr -C Release --output-on-failure`. Only tests need Python 3.

## Translate a new locale

In the [example](../examples/localization), put the host tool on PATH and run

```sh
micula-tr extract . --base en-US.lang
micula-tr check en-US.lang zh-CN.lang --source .
micula-tr export en-US.lang ja-JP.lang --source . > pending.jsonl
```

The first command prints IDs still missing from the base language. Write their original wording
in the base catalog. The second checks an existing translation. The third produces a translation
task, including all messages when the target is absent. Redirect as UTF-8. Windows PowerShell
5.1 defaults to UTF-16, so use a UTF-8 capable shell or explicit output encoding.

Each JSON line contains the ID, source, previous source, existing translation, call locations
and translator notes. Use `// tr: description` on the same or immediately preceding line of a
call site. List separators appear as `\u0000` in JSON. For incremental work supply a saved
base from the last reviewed translation with `--previous old-en-US.lang`. Without that file
the tool can identify missing and pending entries only. No hidden history is maintained.

Give the JSON lines to a translator or AI along with the glossary. Ask for a UTF-8 **.lang
fragment** containing only translated entries. For example, a one-entry patch looks like

```cpp
{ "demo.length", L"下書きの長さ：{0}" },
```

```sh
micula-tr import en-US.lang ja-JP.lang patch.lang
micula-tr import en-US.lang ja-JP.lang patch.lang --write
micula-tr check en-US.lang ja-JP.lang --source .
```

Import accepts a partial patch. Replacing already translated text requires `--replace` on
both preview and write. Check may still report missing entries after a partial import.
Review the diff and compile the target after translating.

## Other commands and guarantees

- `extract FILE_OR_DIR...` emits one JSON line per ID in deterministic order. With
  `--base BASE.lang` it omits known IDs. Directory scanning includes common C++ source
  and header extensions and skips .git, build, out and CMakeFiles. The scanner recognizes
  ordinary narrow `"domain.id"_tr` literals and skips comments and raw strings. It is
  lexical. It does not expand macros, evaluate conditional compilation, follow includes or
  infer dynamically constructed IDs. Pass only application source directories.
- `check BASE.lang [TARGET.lang ...] [--source PATH]...` compares key sets, numbered
  argument multiplicities per slot, list lengths and empty slots. It reports missing
  source IDs and allows framework overrides in the micula. domain. It cannot infer
  semantic list order or the meanings of arguments. Duplicate IDs in one table and
  different IDs with equal hashes fail with both locations.
- `sync BASE.lang TARGET.lang [--write]` adds only missing entries in source order.
  They compile with source wording and have a `/*micula:pending*/` marker before the
  literal. Check flags them until import replaces them or you remove the marker after
  manual translation. Existing entries, including obsolete ones, stay in place.
- Writes reparse a temporary sibling file before replacement. An invalid patch aborts
  the batch. Replacing a value replaces its whole literal range, including comments
  between adjacent literals. Keep permanent notes outside that range.
- The catalog grammar is a sequence of `{ "id", L"value" },` entries with optional final
  comma, comments and concatenated wide literals. Use ASCII letters, digits, underscore,
  dash and dot in IDs. Use UTF-8 text, standard escaped quotes, backslash, newline, tab,
  carriage return, Unicode escapes and `\0` list separators. Split a separator from
  following digits using adjacent literals. Double literal braces in checked patterns.
  Preprocessor directives, expressions and raw catalog strings are unsupported.
- Exit 0 means success, 1 indicates check findings, and 2 indicates command, I/O,
  parsing or validation failure. Diagnostics go to stderr. Output is local to the host.
