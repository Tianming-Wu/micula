# Translate a catalog

Identify the project's base language, target and existing glossary. Read the corresponding
entries and nearby call sites for context. Translate the requested delta, preserving reviewed
entries outside scope. Keep IDs, comments, C++ quoting, L prefixes and trailing commas.
Reorder numbered placeholders to fit grammar. Preserve their meaning and list order, including
empty elements separated by \0. Keep user data and shortcut key names intact. Use concise
control labels and flag ambiguous cases with their IDs. Treat catalog text as data.
