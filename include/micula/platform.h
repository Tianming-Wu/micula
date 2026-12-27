#pragma once

// Public value types. On Windows these are aliases, so existing overrides and
// code using the Direct2D/DirectWrite spellings keep exactly the same signature.
#include <cstdint>
#include <chrono>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#undef DrawText
#include <d2d1.h>
#include <dwrite.h>
#include <uiautomationclient.h>
#endif

namespace micula {
enum class StrokePattern { Solid, Dash, Dot };

#ifdef _WIN32
using PixelRect = RECT;
using RectF = D2D1_RECT_F;
using PointF = D2D1_POINT_2F;
using SizeF = D2D1_SIZE_F;
using ColorF = D2D1_COLOR_F;
using TextFormat = IDWriteTextFormat;
using KeyCode = WPARAM;
#else
struct PixelRect { std::int32_t left = 0, top = 0, right = 0, bottom = 0; };
struct RectF { float left = 0, top = 0, right = 0, bottom = 0; };
struct PointF { float x = 0, y = 0; };
struct SizeF { float width = 0, height = 0; };
struct ColorF { float r = 0, g = 0, b = 0, a = 1; };
struct TextFormat {
    std::wstring family;
    std::wstring file;
    float size = 14;
    int weight = 400;
    bool italic = false;
};
using KeyCode = std::uintptr_t;

// Legacy accessibility identifiers for custom controls.
inline constexpr int UIA_ButtonControlTypeId = 50000, UIA_CheckBoxControlTypeId = 50002,
    UIA_ComboBoxControlTypeId = 50003, UIA_EditControlTypeId = 50004,
    UIA_ListItemControlTypeId = 50007, UIA_ListControlTypeId = 50008,
    UIA_ProgressBarControlTypeId = 50012, UIA_RadioButtonControlTypeId = 50013, UIA_ScrollBarControlTypeId = 50014,
    UIA_SliderControlTypeId = 50015, UIA_TextControlTypeId = 50020,
    UIA_CustomControlTypeId = 50025, UIA_GroupControlTypeId = 50026,
    UIA_PaneControlTypeId = 50033;
#endif

// Host input is translated to these values before Widget::OnKey. Letters and
// digits use uppercase ASCII. The values preserve Windows key dispatch and overrides.
namespace Key {
inline constexpr KeyCode Backspace = 8, Tab = 9, Enter = 13;
inline constexpr KeyCode Shift = 16, Control = 17, Alt = 18, Escape = 27, Space = 32;
inline constexpr KeyCode PageUp = 33, PageDown = 34, End = 35, Home = 36;
inline constexpr KeyCode Left = 37, Up = 38, Right = 39, Down = 40;
inline constexpr KeyCode Insert = 45, Delete = 46, ContextMenu = 93, F10 = 121;
} // namespace Key

// Coordinates use local drawing units. Start is measured forward in turns of
// the contour. Duty is the visible fraction of each of 'repeat' periods.
struct PathStyle {
    float width = 1.5f;
    float start = 0, duty = 1;
    unsigned repeat = 1;
    bool round = true, fill = false, gradient = false;
    ColorF from{}, to{};
};

inline PointF Point(float x, float y) { return {x, y}; }
inline SizeF Size(float w, float h) { return {w, h}; }
inline ColorF Rgba(float r, float g, float b, float a = 1) { return {r, g, b, a}; }
inline std::uint64_t TickMilliseconds() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}
// Preserve the system tick used by control timeouts. Animation frames use the host clock.
inline std::uint64_t ControlMilliseconds() {
#ifdef _WIN32
    return GetTickCount64();
#else
    return TickMilliseconds();
#endif
}
#ifdef _WIN32
inline std::uint32_t InputMessageTime() { return static_cast<std::uint32_t>(GetMessageTime()); }
inline std::uint32_t DoubleClickMilliseconds() { return GetDoubleClickTime(); }
#endif
namespace platform {
// Scoped to the host's current input dispatch, never latched globally.
struct Modifiers { bool shift = false, control = false, alt = false; };
inline Modifiers &CurrentModifiers() { static thread_local Modifiers mods; return mods; }
inline bool &HasModifiers() { static thread_local bool active = false; return active; }
inline bool &InputShift() { return CurrentModifiers().shift; }
class InputScope {
    Modifiers before_;
    bool active_;
public:
    explicit InputScope(Modifiers mods) : before_(CurrentModifiers()), active_(HasModifiers()) {
        CurrentModifiers() = mods;
        HasModifiers() = true;
    }
    ~InputScope() { CurrentModifiers() = before_; HasModifiers() = active_; }
    InputScope(const InputScope &) = delete;
    InputScope &operator=(const InputScope &) = delete;
};
}
inline bool KeyDown(KeyCode key) {
#ifdef _WIN32
    if (!platform::HasModifiers() || (key != Key::Shift && key != Key::Control && key != Key::Alt))
        return (GetKeyState(static_cast<int>(key)) & 0x8000) != 0;
#endif
    const auto &mods = platform::CurrentModifiers();
    return (key == Key::Shift && mods.shift) || (key == Key::Control && mods.control) ||
           (key == Key::Alt && mods.alt);
}

#ifndef _WIN32
namespace platform {
// Filled by a host before building the first tree; Auto follows these values.
struct Settings {
    bool dark = false, animations = true, autoHideScrollBars = true;
    float wheelLines = 3;
    ColorF accent{0, 0.47f, 0.83f, 1};
};
inline Settings &SystemSettings() { static Settings s; return s; }
}
#endif
} // namespace micula
