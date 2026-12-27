#pragma once
#include "../translation.h"

namespace micula::lang {
inline constexpr TranslationEntry zh_CN[] = {
    {"micula.viewport.left", L"\u5de6"},
    {"micula.viewport.right", L"\u53f3"},
    {"micula.viewport.bottom", L"\u4e0b"},
    {"micula.viewport.top", L"\u4e0a"},
    {"micula.viewport.front", L"\u524d"},
    {"micula.viewport.back", L"\u540e"},
    {"micula.viewport.camera", L"\u76f8\u673a"},
    {"micula.shortcut.title", L"\u5feb\u6377\u952e"},
    {"micula.shortcut.prompt", L"\u8bf7\u6309\u4e0b\u4e00\u4e2a\u952e\u6216\u7ec4\u5408\u952e\u3002"},
    {"micula.common.reset", L"\u6062\u590d\u9ed8\u8ba4"},
    {"micula.common.clear", L"\u6e05\u7a7a"},
    {"micula.common.cancel", L"\u53d6\u6d88"},
    {"micula.common.save", L"\u4fdd\u5b58"},
    {"micula.shortcut.edit", L"\u7f16\u8f91\u5feb\u6377\u952e"},
    {"micula.shortcut.none", L"\u672a\u8bbe\u7f6e\u5feb\u6377\u952e"},
    {"micula.shortcut.invalid", L"\u8bf7\u9009\u62e9\u6709\u6548\u7684\u6309\u952e\u3002"},
    {"micula.shortcut.modifiers", L"\u8bf7\u81f3\u5c11\u5305\u542b\u4e00\u4e2a\u4fee\u9970\u952e\uff1a{0}"},
    {"micula.shortcut.invalid_binding", L"\u65e0\u6548\u7684\u5feb\u6377\u952e\u3002"},
    {"micula.shortcut.unavailable", L"\u65e0\u6cd5\u68c0\u67e5\u5feb\u6377\u952e\u662f\u5426\u53ef\u7528\u3002"},
    {"micula.shortcut.conflict", L"\u8be5\u5feb\u6377\u952e\u5df2\u88ab\u5360\u7528\u3002"},
    {"micula.shortcut.registration_failed", L"Windows \u65e0\u6cd5\u6ce8\u518c\u6b64\u5feb\u6377\u952e\u3002"},
};
static_assert(TranslationCatalog(zh_CN).Unique(), "Duplicate or colliding Micula translation IDs");
} // namespace micula::lang
