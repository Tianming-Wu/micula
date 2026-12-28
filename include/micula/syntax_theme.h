#pragma once

#include "theme.h"
#include <array>
#include <string_view>

namespace micula {

enum class SyntaxToken {
    Keyword, Type, String, Number, Comment, Preprocessor, Literal, Function, Invalid,
    Escape, Group, GroupName, Backreference, Quantifier, CharacterClass, Anchor, Operator,
    ControlFlow, TypeName, Identifier, Property, Constant, Count
};

enum class SyntaxPreset { Micula, VSCodeModern, VisualStudio, Ocean, Ember, Iris, Count };

struct SyntaxPresetInfo {
    SyntaxPreset preset;
    std::wstring_view id; // Stable key for application settings.
    std::wstring_view name;
};

inline constexpr std::array<SyntaxPresetInfo, size_t(SyntaxPreset::Count)> SyntaxPresets{{
    {SyntaxPreset::Micula, L"micula", L"Micula"},
    {SyntaxPreset::VSCodeModern, L"vscode-modern", L"VS Code Modern"},
    {SyntaxPreset::VisualStudio, L"visual-studio", L"Visual Studio"},
    {SyntaxPreset::Ocean, L"ocean", L"Ocean"},
    {SyntaxPreset::Ember, L"ember", L"Ember"},
    {SyntaxPreset::Iris, L"iris", L"Iris"}
}};

struct SyntaxTheme {
    using Token = SyntaxToken;
    static constexpr size_t count = size_t(Token::Count);
    struct Pair { ColorF light, dark; };
    std::array<Pair, count> colors{};

    SyntaxTheme() : SyntaxTheme(SyntaxPreset::Micula) {}
    explicit SyntaxTheme(SyntaxPreset preset);
    SyntaxTheme &Set(Token token, ColorF light, ColorF dark) {
        colors.at(size_t(token)) = {light, dark};
        return *this;
    }
    SyntaxTheme &Set(Token token, ColorF color) { return Set(token, color, color); }
    ColorF Resolve(Token token, bool dark) const {
        const auto &pair = colors.at(size_t(token));
        return dark ? pair.dark : pair.light;
    }
};

// Each pair of columns is a light/dark variant. Themes own their copy, so
// customizing one editor never mutates a shared preset or another editor.
inline SyntaxTheme::SyntaxTheme(SyntaxPreset preset) {
    // VS Code Modern inherits Plus, which inherits Visual Studio. These are
    // foreground mappings for Micula categories, not editor chrome or TextMate scopes.
    // Source links and token mapping notes are in docs/text-styling.md.
    // Micula              VS Code Modern      Visual Studio       Ocean               Ember               Iris
    static constexpr unsigned rgb[][2 * size_t(SyntaxPreset::Count)] = {
        {0x7835a1, 0xc586c0, 0x0000ff, 0x569cd6, 0x0000ff, 0x569cd6, 0x005daf, 0x7bbfff, 0x973600, 0xff9966, 0x6e35ab, 0xca9dff}, // Keyword
        {0x006b68, 0x4ec9b0, 0x0000ff, 0x569cd6, 0x0000ff, 0x569cd6, 0xb03b30, 0xff9488, 0xa6274a, 0xff95b1, 0x8f2d71, 0xf3a9e3}, // Type
        {0xa31515, 0xce9178, 0xa31515, 0xce9178, 0xa31515, 0xce9178, 0x00785b, 0x61dfba, 0x925000, 0xffcc76, 0x396722, 0xb7df8c}, // String
        {0x135c36, 0xb5cea8, 0x098658, 0xb5cea8, 0x098658, 0xb5cea8, 0x815301, 0xffd580, 0x705700, 0xe9d980, 0xa43c00, 0xffac87}, // Number
        {0x387635, 0x80b070, 0x008000, 0x6a9955, 0x008000, 0x6a9955, 0x436a78, 0x91b4bf, 0x77624f, 0xbfa994, 0x656079, 0xaca4c8}, // Comment
        {0x77521b, 0xd7ba7d, 0x0000ff, 0x569cd6, 0x0000ff, 0x569cd6, 0x34528a, 0xa6baff, 0x854626, 0xedb58b, 0x844581, 0xe1a7de}, // Preprocessor
        {0x003dbe, 0x72b5ed, 0x0000ff, 0x569cd6, 0x0000ff, 0x569cd6, 0x0042ac, 0x9fbaff, 0x9d3848, 0xff93a8, 0x60339f, 0xd1a7ff}, // Literal
        {0x77521b, 0xdcdcaa, 0x795e26, 0xdcdcaa, 0x000000, 0xd4d4d4, 0x006d75, 0x69dbeb, 0x834420, 0xffc380, 0x275498, 0x8dbbff}, // Function
        {0xc42b1c, 0xff9999, 0xcd3131, 0xf44747, 0xcd3131, 0xf44747, 0xbe2640, 0xff8888, 0xad1a1a, 0xff8d82, 0xbe1d45, 0xff8296}, // Invalid
        {0x005aba, 0x73c5ff, 0xee0000, 0xd7ba7d, 0x811f3f, 0xd16969, 0x00785b, 0x61dfba, 0x894600, 0xffa878, 0x7d37a6, 0xd4a0ff}, // Escape
        {0x7835a1, 0xc586c0, 0xd16969, 0xce9178, 0x811f3f, 0xd16969, 0x21589a, 0x86bcff, 0x973600, 0xff9966, 0x6e35ab, 0xca9dff}, // Group
        {0x006b68, 0x4ec9b0, 0x267f99, 0x4ec9b0, 0x000000, 0xd4d4d4, 0x005daf, 0x7bbfff, 0x9e244a, 0xff99b3, 0x9e327b, 0xff9ce3}, // GroupName
        {0x125791, 0x99d5ff, 0x001080, 0x9cdcfe, 0x000000, 0xd4d4d4, 0x0042ac, 0x9fbaff, 0x805026, 0xffc477, 0x305da0, 0x94caff}, // Backreference
        {0xa13e00, 0xffac70, 0x000000, 0xd7ba7d, 0x000000, 0xd4d4d4, 0xaf3671, 0xff8abc, 0xae3415, 0xff8e67, 0x954100, 0xffba75}, // Quantifier
        {0x287238, 0x9ad894, 0x811f3f, 0xd16969, 0x811f3f, 0xd16969, 0x006570, 0x6fd8df, 0x725500, 0xf1d676, 0x416e32, 0xb7df8c}, // CharacterClass
        {0xb12060, 0xff8cbb, 0xee0000, 0xdcdcaa, 0x0000ff, 0x569cd6, 0x804700, 0xffc272, 0xa52b38, 0xff88a1, 0x9f308f, 0xf6a2ef}, // Anchor
        {0x6242ad, 0xbca4ff, 0xee0000, 0xdcdcaa, 0x000000, 0xd4d4d4, 0x314589, 0xa1b3ff, 0x954e00, 0xffb96f, 0x4437a0, 0xb3a6ff}, // Operator
        {0x7835a1, 0xc586c0, 0xaf00db, 0xc586c0, 0x0000ff, 0x569cd6, 0x6147a4, 0xbba6ff, 0xa6274a, 0xff95b1, 0x933183, 0xf49ad6}, // ControlFlow
        {0x006b68, 0x4ec9b0, 0x267f99, 0x4ec9b0, 0x000000, 0xd4d4d4, 0x007272, 0x58dcdc, 0x805300, 0xffd37c, 0x25649c, 0x91cfff}, // TypeName
        {0x202020, 0xf0f0f0, 0x001080, 0x9cdcfe, 0x000000, 0xd4d4d4, 0x164f66, 0xb5e0ed, 0x533626, 0xf4d7c6, 0x3d3858, 0xe7dbff}, // Identifier
        {0xa31515, 0xce9178, 0x0451a5, 0x9cdcfe, 0x0451a5, 0x9cdcfe, 0x005daf, 0x7bbfff, 0x973600, 0xff9966, 0x6e35ab, 0xca9dff}, // Property
        {0x003dbe, 0x72b5ed, 0x0070c1, 0x4fc1ff, 0x000000, 0xd4d4d4, 0x005daf, 0x7bbfff, 0x973600, 0xff9966, 0x6e35ab, 0xca9dff}, // Constant
    };
    static_assert(sizeof(rgb)/sizeof(rgb[0]) == count);
    const size_t column = size_t(preset) < SyntaxPresets.size() ? 2 * size_t(preset) : 0;
    for (size_t i = 0; i < count; ++i)
        colors[i] = {Rgb(rgb[i][column]), Rgb(rgb[i][column+1])};
}

} // namespace micula
