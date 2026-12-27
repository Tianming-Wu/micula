// Standalone C++17 check for platform headers. No window backend or linker flags required.
#include <micula/drag_controls.h>
#include <micula/drag_drop.h>
#include <micula/local_drag.h>
#include <type_traits>

using namespace micula;
static_assert(std::is_same_v<decltype(Key::Left), const KeyCode>);
static_assert(Key::PageUp != Key::PageDown && Key::ContextMenu != Key::F10);
#ifdef _WIN32
static_assert(std::is_same_v<PixelRect, RECT>);
#endif

int main() {
    DragPosition position;
    if (position.desktopPreview) return 1;
    platform::InputScope outer({true, false, false});
    {
        platform::InputScope inner({false, true, true});
        if (KeyDown(Key::Shift) || !KeyDown(Key::Control) || !KeyDown(Key::Alt)) return 2;
    }
    return KeyDown(Key::Shift) && !KeyDown(Key::Control) && !KeyDown(Key::Alt) ? 0 : 3;
}
