# Drag and drop

Windows drag and drop uses OLE and works between controls in a window, between Micula windows,
and with applications that accept the offered data formats. Include `micula/drag_controls.h`
or `micula/micula.h`. A source-only application can include `micula/drag_drop.h` for `StartDrag`.

The OLE headers and widget hooks are available only on Windows. Guard calls to
`StartDrag`, `ArmOleDrag` and `SetDropHandler` with `_WIN32` in shared sources.
`local_drag.h` exposes the in-process drag data types independently of OLE.

OLE sources and targets are opt-in. Use [local drag and drop](local-drag.md) for interactions
such as rearranging items within a surface. Moving a local drag outside the window keeps its
local session. The application can define its own gesture or window-boundary policy and call
`StartDrag` explicitly.

## Receive files

Add a `DropZone` to the normal widget tree. After `Window::Create` succeeds, call
`window.EnableDropTarget()` on that window's UI thread and check its `HRESULT`. It needs a
UI thread that pumps messages and supports an STA. Micula revokes the registration when the
HWND is destroyed. `EnableDropTarget(false)` revokes it earlier.

```cpp
using namespace micula;

auto *zone = parent.Add(new DropZone(L"Drop files or folders here",
    [&](const DropEvent &event, DropAction) {
        auto paths = event.data.Files();
        if (paths.empty()) return false;
        usePaths(std::move(paths));
        return true;
    }));
zone->chooseAction = [](const DropEvent &event) {
    return event.data.HasFiles() && AllowsDrop(event.allowed, DropAction::Copy)
        ? DropAction::Copy : DropAction::None;
};
```

The default zone accepts files and Unicode text with Copy, and declines Shift requests.
`chooseAction` can filter formats and choose a different allowed action. It runs during hover
and again at the drop location. Use `HasFiles`, `HasText`, or `HasFormat` there. Read the
actual payload with `Files`, `Text`, or `Format` in the drop callback. The callback must
return `true` only when it has accepted the operation. Copy out any data needed after the callback.

To attach a receiver to an existing control instance, call
`widget->SetDropHandler({receive, chooseAction, hoverChanged})`. Only the receive callback
is required. With the default action selector, the handler offers Copy when the source
allows it and Shift is up. Supply a selector to filter payloads at hover time. Pass
`{}` to clear the handler. The hover callback can draw or request a custom indicator.

A subclass can opt in through `Widget::AcceptsDrops`, choose the action in
`OnDropOver`, receive changes to accepted hover in `OnDropHoverChanged`, and handle
`OnDrop`. Micula uses the same hit testing, clipping, and coordinate convention as pointer
input, walking from the hit widget toward its ancestors within the active layer. Callbacks
run on the UI thread. Ctrl proposes Copy, Shift proposes Move, and Ctrl+Shift proposes Link.
Without modifiers, Micula uses the source preference if available and otherwise tries Copy,
Move, and Link in that order.

## Drag files out

```cpp
auto *handle = parent.Add(new DragHandle(L"Drag link source", [&]() -> std::optional<DragData> {
    if (path.empty()) return std::nullopt;
    DragData data;
    data.files.push_back(path);
    data.formats[L"application/x-symlink-source"] = sourceBytes;
    return data;
}));
handle->allowed = DropAction::Link;
handle->preferred = DropAction::Link;
handle->onFinished = [](const DragResult &result) {
    if (result.action == DropAction::Link) recordLinkDrop();
};
```

`DragHandle` uses `Widget::ArmOleDrag` from `OnPress`. An existing custom control can
use the same entry point with an `OleDrag` configuration. The gesture uses the local drag
recognizer, with a default threshold of 6 DIPs. Crossing that threshold schedules the
explicit OLE session and cancels the ordinary press. A gesture already armed through
`ArmDrag` belongs to the local drag path.

To implement a custom gesture, finish any local drag and release pointer capture, then
call `StartDrag` on the UI thread while the left button is still down. If called from a
pointer callback, post the handoff so it runs after that dispatch returns. OLE pumps a
nested message loop until the operation finishes. Keep the window object alive while it runs.

Pass absolute Windows paths for files and directories, Unicode text in `text`, and
nonempty byte buffers for named formats. Windows exposes these as `CF_HDROP`,
`CF_UNICODETEXT`, and registered clipboard formats backed by `HGLOBAL`. The preferred
action is sent as the Shell's `Preferred DropEffect`. Link is a negotiated action. The
receiving application decides what kind of link to create, including any Explorer shortcut.
If the source offers Move, it owns the source-side file policy. `DragResult::performedAction`
exposes the Shell's separate report when available, including None for an optimized move.
Micula never deletes or moves source files itself. [Microsoft Shell clipboard formats](https://learn.microsoft.com/en-us/windows/win32/shell/clipboard)

The current API uses the system drag cursor and handles real filesystem paths, Unicode
text, and named memory formats. Touch and pen initiation, custom drag images, virtual
files delivered as streams, and automatic scrolling during an OLE drag are outside this
implementation.

## TextBox text drag and drop

Text boxes default to `TextDragDrop::Disabled`. Enable drag and drop per field.
Pick up text by pressing the left mouse button inside an existing selection and
crossing the drag threshold. A short press places the caret. Press and drag outside the
selection to select more text.

For OLE, set the field's mode. To accept incoming drops, register the window once
after `Create()` succeeds.

```cpp
field->textDragDrop = micula::TextDragDrop::Ole;
const HRESULT status = window.EnableDropTarget();
if (FAILED(status)) {
    // Report that this window could not register for incoming drops.
}
```

The field setting alone enables dragging out. Window registration allows incoming
drops only on controls that accept them.

- `TextDragDrop::Local` moves text within the same field. Hold Ctrl for a same-field
  copy. A drop in another participating field on the same surface copies the selection.
- OLE transfers plain Unicode text. A writable Micula field prefers Move, and Ctrl requests
  Copy. A read-only source offers Copy. A drop shows an insertion caret during
  hover and inserts at the pointer. An explicitly installed `SetDropHandler()` takes
  precedence over the field's built-in OLE receiver.

Both modes apply the field's text limits at the insertion point. Move accepts the entire
selection or refuses the drop. An OLE source removes the original range only after a
confirmed Move and while the original text still matches. A move back into the same field
edits it once.

### Test across windows

Build the [text drag demo](../examples/text-drag/text_drag.cpp) from the repository root
in PowerShell and start two separate processes.

```powershell
cmake -S . -B build -DMICULA_BUILD_EXAMPLES=ON
cmake --build build --config Debug --target micula-text-drag
Start-Process .\build\Debug\micula-text-drag.exe A
Start-Process .\build\Debug\micula-text-drag.exe B
```

With a single-configuration generator such as Ninja, use `build\micula-text-drag.exe`.

1. Place the A and B windows side by side. In A, select part of the sample text.
2. Release the mouse, then press again inside the highlighted selection and drag to the
   middle of a line in B. The insertion caret should follow the pointer in B. Release
   to move the selected text from A to B. Repeat while holding Ctrl to copy it.
3. Test both actions within a single text field. Then repeat both directions with a blank Notepad document or
   another editor that supports OLE text drag and drop. Use the same privilege level for
   both applications. Include Chinese characters, the emoji, and a line break in one
   of the selections to check Unicode and multiline handling.

## Android follow-up

Android provides standard cross-app drag and drop from API 24 through
`View.startDragAndDrop`, `DragEvent`, `ClipData`, and `DRAG_FLAG_GLOBAL`.
The Micula Android branch already targets API 26 or later. A future implementation can
bridge `MiculaView` drag events to the retained widget tree, starting with text and
`content://` URIs. Import through the content resolver while the Activity's drag URI
grant is held. Export with a content provider and the appropriate URI grant flags.
Validate both directions between visible apps on stock split screen and on target vendor
devices, since the available drop destinations depend on the other app and window mode.
[Android multi-window drag and drop](https://developer.android.com/develop/ui/views/touch-and-input/drag-drop/multi-window)
