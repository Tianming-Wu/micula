# Localization measurements on Windows x64

These measurements compare the same small application on the TreeView baseline
`34e1cc6`, the localization merge `80101c7`, and that merge with language callbacks.
They describe one build and machine. File sizes include the static runtime and application.

## Executable size

MSVC 19.44, C++17, `/O1 /MT /Gy /Gw /EHsc /utf-8`, Windows subsystem,
`/OPT:REF /OPT:ICF`. The page uses a stack layout, page title, two labels, heading
and a shortcut button that opens a shortcut dialog.

| Build | EXE (KiB) | Difference from baseline (KiB) |
| --- | ---: | ---: |
| Empty wWinMain | 97.5 | — |
| Baseline page | 348 | 0 |
| Localization with plain strings | 363.5 | +15.5 |
| Same with language callbacks | 365 | +17 |
| Callbacks and Chinese framework pack | 366.5 | +18.5 |
| Callbacks, Chinese framework pack and bilingual page | 374 | +26 |

The bilingual page registers the example English and Chinese catalogs, calls
`UseSystemLanguage()` and translates four properties including one formatted count.
The callback change adds 1.5 KiB in the plain case. File alignment affects small deltas.

After adding the language registry configuration and changing the bilingual sample
to the short registration calls, the same builds measured 365.5 KiB for plain strings,
367.5 KiB with the framework pack and 378 KiB for the bilingual page. The corresponding
deltas from the baseline are 17.5, 19.5 and 30 KiB.

## Lookup and invalidation

MSVC x64 with `/O2`. Each result is the median of seven batch averages. A single
catalog contains synthetic keys and the same five-character value. Hit queries use
a fixed pseudorandom sequence. Miss queries flip the low bit of the ID.
The uniqueness column measures one runtime call to the original pairwise implementation of `TranslationCatalog::Unique()`.

| Entries | Hit (ns) | Miss (ns) | Uniqueness (ms) |
| ---: | ---: | ---: | ---: |
| 100 | 29.4 | 24.6 | 0.003 |
| 1,000 | 131.1 | 235.3 | 0.118 |
| 10,000 | 1,316.2 | 2,968.9 | 13.622 |

A window without a native handle contains 1,000 labels and a callback observer.
Two registered environments share the same catalog. Each batch measures 200 switches,
20 switches followed by reads, or 500 cached passes. Each read pass touches all labels.
These timings exclude native window work, layout and painting.

| Entries | Switch (µs) | Switch and first read (µs) | Cached read (µs) |
| ---: | ---: | ---: | ---: |
| 100 | 6.22 | 65.77 | 5.70 |
| 1,000 | 5.90 | 166.32 | 4.59 |
| 10,000 | 6.21 | 1,331.11 | 4.53 |

Resolving a two-integer message (`Selected {0} of {1}`) in a single-entry catalog
took 112.6 ns. Inline sizes were 40 bytes for Text, 32 for TranslationEntry and
304 for Widget. These exclude memory owned through pointers.

## Compile-time check

With default constant evaluation limits, MSVC accepted a 500-entry uniqueness
assertion with the original pairwise check and exceeded the step limit at 1,000.
GCC accepted 1,000.

With the temporary index, MSVC and GCC both compiled the same
`static_assert(TranslationCatalog(data).Unique())` for 1,000, 5,000 and 10,000
distinct IDs. The probe also checks slot wraparound, equal IDs with distinct names,
and duplicates within and across blocks in a 16,386-entry runtime catalog.

Repeating the runtime benchmark with the new check gave 0.001 ms for 1,000
entries and 0.009 ms for 10,000. These measurements describe the synthetic keys
above. Clustering can increase probe counts. The index is local to Unique() and
does not change the catalog layout or lookup algorithm.
