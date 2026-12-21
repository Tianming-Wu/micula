#include <micula/translation.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <iostream>

using namespace micula;
using namespace micula::literals;

namespace sample {
struct Date { int year, month, day; };
std::wstring FormatArgument(Date d, const Language &lang) {
    auto y = std::to_wstring(d.year), m = std::to_wstring(d.month), day = std::to_wstring(d.day);
    if (lang.locale == "zh-CN") return y + L"年" + m + L"月" + day + L"日";
    return m + L"/" + day + L"/" + y;
}
}

constexpr TranslationEntry chinese[] = {
#include "zh-CN.lang"
};
constexpr TranslationEntry base[] = {
    {"ui.date", L"Due {0}"}, {"ui.title", L"Settings"}, {"ui.extra", L"Extra"},
    {"ui.progress", L"{{{0}%}} {1}"}, {"micula.common.save", L"Wrong domain"}
};
constexpr TranslationEntry framework[] = {{"micula.common.save", L"保存"}};
constexpr TranslationEntry overrides[] = {{"micula.common.save", L"保存更改"}};
constexpr TranslationEntry duplicate[] = {{"ui.title", L"One"}, {"ui.title", L"Two"}};
constexpr TranslationMessage save{TranslationKey("micula.common.save"), 0, L"Save"};
static_assert(TranslationCatalog(chinese).Unique() && TranslationCatalog(base).Unique());
static_assert(!TranslationCatalog(duplicate).Unique());
static_assert("ui.title"_tr.key.id == chinese[0].key.id);
static_assert(MakeTranslationId("a") == 0xaf63dc4c8601ec8cULL);

constexpr bool CheckProbing() {
    TranslationEntry entries[] = {{"a", L""}, {"b", L""}, {"c", L""}};
    // All three IDs start in the last slot and probe across the array boundary.
    entries[0].key.id = 128;
    entries[1].key.id = 257;
    entries[2].key.id = 386;
    if (!TranslationCatalog(entries).Unique()) return false;
    entries[2].key.id = entries[1].key.id;
    return !TranslationCatalog(entries).Unique();
}
static_assert(CheckProbing() && TranslationCatalog{}.Unique());

int main() {
    std::vector<TranslationEntry> large(16386, base[0]);
    for (size_t i = 0; i < large.size(); ++i) large[i].key.id = i;
    TranslationCatalog catalog;
    catalog.data = large.data();
    catalog.count = large.size();
    assert(catalog.Unique());
    large.back().key.id = 0;
    assert(!catalog.Unique());
    large.back().key.id = large[16384].key.id;
    assert(!catalog.Unique());

    Language zh{chinese, framework, base, "zh-CN"};
    Language en{{}, {}, base};
    sample::Date date{2026, 12, 19};
    Text due = "ui.date"_tr(date);
    date.day = 20;
    assert(due.Resolve(zh) == L"截止于 2026年12月19日");
    assert(due.Resolve(en) == L"Due 12/19/2026");
    Language mixed = en;
    mixed.locale = "zh-CN";
    assert(due.Resolve(mixed) == L"Due 2026年12月19日");
    Text title = "ui.title"_tr;
    assert(title.Resolve(zh) == L"设置" && title.Resolve(en) == L"Settings");
    assert(Text("ui.extra"_tr).Resolve(zh) == L"Extra");
    assert(Text(save).Resolve() == L"Save");
    assert(Text(save).Resolve(en) == L"Save");
    assert(Text(save).Resolve(zh) == L"保存");
    assert(Text(save).Resolve({overrides, framework, base}) == L"保存更改");
    std::wstring name = L"Task";
    Text plain = name.c_str(), view = std::wstring_view(name), borrowed = Text::Borrow(name);
    auto progress = "ui.progress"_tr(80, name);
    name[0] = L'M';
    assert(plain.Resolve() == L"Task" && view.Resolve() == L"Task");
    assert(borrowed.Resolve() == L"Mask");
    assert(progress.Resolve(zh) == L"Task 已完成 80%");
    assert(progress.Resolve(en) == L"{80%} Task");
    assert(Text("ui.actions"_tr[1]).Resolve(zh) == L"暂停");
    assert(Text("ui.actions"_tr[2]).Resolve(zh).empty());
    assert("ui.files"_tr[1](L"{0}").Resolve(zh) == L"保存 {0}");
    try { (void)"ui.actions"_tr[3].Pattern(zh); assert(false); }
    catch (const std::out_of_range &) {}
    TranslationKey collision("ui.other");
    collision.id = chinese[0].key.id;
    try { TranslationCatalog(chinese).Find(collision); assert(false); }
    catch (const std::logic_error &e) {
        assert(std::string(e.what()) == "Translation ID collision: ui.other / ui.title");
    }
    static int diagnostics = 0;
    zh.report = [](const char *) noexcept { ++diagnostics; };
    assert(Text(TranslationMessage{collision}).Resolve(zh) == L"ui.other");
    assert(Text("ui.actions"_tr[4]).Resolve(zh) == L"ui.actions");
    assert("ui.progress"_tr(1).Resolve(zh) == L"ui.progress");
    assert(diagnostics == 3);
    std::cout << "OK: bytes for Text, TranslationMessage, TranslationEntry = " << sizeof(Text) << ", "
              << sizeof(TranslationMessage) << ", " << sizeof(TranslationEntry) << '\n';
}
