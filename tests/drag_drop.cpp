#include <micula/drag_controls.h>
#include <micula/text_box.h>

#include <cstdio>
#include <cstdlib>

using namespace micula;

static void Check(bool ok, const char *message) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

struct TestWindow : Window {
    const wchar_t *ClassName() const override { return L"MiculaDragDropTest"; }
    const wchar_t *Title() const override { return L"Drag/drop test"; }
};

struct TestZone : DropZone {
    using DropZone::DropZone;
    bool over = false;
    void OnDropHoverChanged(bool inside) override {
        DropZone::OnDropHoverChanged(inside);
        over = inside;
    }
};

static float FieldX(TextBox &field, size_t index) {
    return field.TextOrigin(field.LineH()).x + field.XOf(index);
}

static void CheckLocalTextDrag() {
    Surface surface;
    surface.content = std::make_unique<View>();
    surface.content->host = &surface;
    surface.content->rect = Rect(0, 0, 400, 140);
    auto *source = surface.content->Add(new TextBox());
    auto *target = surface.content->Add(new TextBox());
    source->rect = Rect(0, 0, 380, 32);
    target->rect = Rect(0, 54, 380, 32);
    source->textDragDrop = target->textDragDrop = TextDragDrop::Local;
    source->SetText(L"abcdef");
    auto select = [&] {
        source->anchor = 1;
        source->caret = 3;
        source->lastPressTime = 0;
        return (FieldX(*source, 1) + FieldX(*source, 2)) / 2.0f;
    };
    const auto hand = Surface::Hand::Mouse;
    surface.PressAt(select(), 16, hand);
    Check(surface.DragSource() && source->Selected() == L"bc", "selection survives the press");
    surface.ReleaseAt(hand);
    Check(!source->HasSelection() && source->text == L"abcdef", "short press remains a click");
    surface.PressAt(select(), 16, hand);
    surface.MoveTo(FieldX(*source, 6) + 10.0f, 16, hand, true);
    Check(surface.DragTarget() == source && source->text == L"abcdef", "hover leaves text unchanged");
    surface.ReleaseAt(hand);
    Check(source->text == L"adefbc" && source->Selected() == L"bc", "same-field move adjusts the insertion index");

    source->SetText(L"abcdef");
    target->SetText(L"12");
    target->anchor = 0;
    target->maxLength = 3;
    surface.PressAt(select(), 16, hand);
    surface.MoveTo(FieldX(*target, 1), 70, hand, true);
    surface.ReleaseAt(hand);
    Check(source->text == L"abcdef" && target->text == L"1b2",
          "cross-field copy honors the limit without replacing the old selection");
}

int main() {
    // Synthetic presses should be independent of keys held on the desktop.
    platform::InputScope input({});
    CheckLocalTextDrag();
    const auto actions = DropAction::Copy | DropAction::Move | DropAction::Link;
    DragData payload;
    payload.files = {L"C:\\test\\\u4e2d\u6587.txt", L"C:\\test\\folder"};
    payload.text = L"\u6d4b\u8bd5";
    const std::wstring name = L"application/x-micula-test";
    payload.formats[name] = {0, 1, 0xff};

    Microsoft::WRL::ComPtr<detail::DragDataObject> object;
    object.Attach(new detail::DragDataObject(payload, DropAction::Link));
    Check(object->hasPayload, "source has a payload");
    DropDataView view(object.Get());
    Check(view.HasFiles() && view.Files() == payload.files, "Unicode file list round trip");
    Check(view.HasText() && view.Text() == payload.text, "Unicode text round trip");
    Check(view.HasFormat(name.c_str()) && view.Format(name.c_str()) == payload.formats[name],
          "named binary format round trip");
    Check(view.PreferredAction() == DropAction::Link, "Shell preferred Link is a native DWORD");
    Microsoft::WRL::ComPtr<IEnumFORMATETC> formats;
    Check(object->EnumFormatEtc(DATADIR_GET, formats.GetAddressOf()) == S_OK,
          "source enumerates offered formats");
    FORMATETC offered[4]{};
    ULONG count = 0;
    Check(formats->Next(4, offered, &count) == S_OK && count == 4,
          "file, text, custom and preferred formats are enumerable");
    Check(detail::ProposedDrop(actions, DropAction::Link, MK_CONTROL) == DropAction::Copy
          && detail::ProposedDrop(actions, DropAction::Link, MK_SHIFT) == DropAction::Move
          && detail::ProposedDrop(DropAction::Copy, DropAction::Copy, MK_SHIFT) == DropAction::None,
          "modifiers and supported operation masks");

    TestWindow window;
    window.hwnd = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 300, 200,
                                  nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    Check(window.hwnd != nullptr, "native test window");
    window.content = std::make_unique<View>();
    window.content->rect = Rect(0, 0, 300, 200);
    window.content->host = &window;
    int drops = 0;
    auto *zone = window.content->Add(new TestZone(L"Drop", [&](const DropEvent &event, DropAction action) {
        Check(action == DropAction::Copy && event.proposed == DropAction::Link, "safe copy default");
        Check(event.position.x == 30 && event.position.y == 40, "widget drawing coordinates");
        Check(event.data.Files() == payload.files, "drop callback can read the file list");
        ++drops;
        return true;
    }));
    zone->rect = Rect(20, 30, 120, 90);
    auto *child = zone->Add(new View());
    child->rect = Rect(0, 0, 50, 50);

    window.capture = child;
    window.capturing = Surface::Hand::Mouse;
    OleDrag source;
    source.prepare = [&] { return std::optional<DragData>(payload); };
    window.captureButton = MouseButton::Right;
    Check(!child->ArmOleDrag(source), "right press stays available for local gestures");
    window.captureButton = MouseButton::Left;
    Check(child->ArmOleDrag(source) && !child->ArmDrag(LocalDrag{}),
          "explicit OLE source exclusively claims the gesture");
    Check(!window.DragState() && !window.DragSource() && !window.DragTarget(),
          "armed OLE sources are not published as local drags");
    window.CancelCapture();
    window.capture = child;
    Check(child->ArmDrag(LocalDrag{}) && !child->ArmOleDrag(source),
          "an armed local gesture cannot be taken over by the OLE source API");
    window.CancelCapture();

    Check(window.EnableDropTarget() == S_OK && window.EnableDropTarget() == S_FALSE,
          "native registration is idempotent");
    Microsoft::WRL::ComPtr<IDropTarget> target;
    target.Attach(new detail::WindowDropTarget(window));
    Check(RegisterDragDrop(window.hwnd, target.Get()) == DRAGDROP_E_ALREADYREGISTERED,
          "the Windows OLE registry owns the window target");

    POINT screen{30, 40};
    Check(ClientToScreen(window.hwnd, &screen) != FALSE, "screen coordinate conversion");
    const POINTL point{screen.x, screen.y};
    DWORD effect = static_cast<DWORD>(actions);
    Check(target->DragEnter(object.Get(), 0, point, &effect) == S_OK
          && effect == DROPEFFECT_COPY && zone->over, "child hit bubbles to the accepting parent");
    effect = static_cast<DWORD>(actions);
    Check(target->DragOver(MK_SHIFT, point, &effect) == S_OK
          && effect == DROPEFFECT_NONE && !zone->over, "unsupported modifier clears hover");
    effect = static_cast<DWORD>(actions);
    Check(target->DragOver(0, point, &effect) == S_OK
          && effect == DROPEFFECT_COPY && zone->over, "accepted drag regains hover");
    effect = static_cast<DWORD>(actions);
    Check(target->Drop(object.Get(), 0, point, &effect) == S_OK
          && effect == DROPEFFECT_COPY && drops == 1 && !zone->over, "drop commits and clears hover");

    effect = static_cast<DWORD>(actions);
    target->DragEnter(object.Get(), 0, point, &effect);
    Check(zone->over && target->DragLeave() == S_OK && !zone->over, "leave clears hover");
    zone->enabled = false;
    effect = static_cast<DWORD>(actions);
    Check(target->DragEnter(object.Get(), 0, point, &effect) == S_OK
          && effect == DROPEFFECT_NONE && !zone->over, "disabled targets reject data");
    target->DragLeave();
    zone->enabled = true;
    const int zoneId = zone->uid;
    zone->onDrop = [&](const DropEvent &, DropAction) {
        window.content->Remove(zone);
        return true;
    };
    effect = static_cast<DWORD>(actions);
    target->DragEnter(object.Get(), 0, point, &effect);
    effect = static_cast<DWORD>(actions);
    Check(target->Drop(object.Get(), 0, point, &effect) == S_OK
          && effect == DROPEFFECT_COPY && !window.FindUid(window.content.get(), zoneId),
          "a receiver can remove itself from its drop callback");

    auto *ordinary = window.content->Add(new View());
    ordinary->rect = Rect(20, 30, 120, 90);
    bool ordinaryHover = false;
    bool ordinaryDrop = false;
    ordinary->SetDropHandler({
        [&](const DropEvent &event, DropAction action) {
            ordinaryDrop = action == DropAction::Copy && event.data.Text() == payload.text;
            return ordinaryDrop;
        },
        [](const DropEvent &event) {
            return event.data.HasText() ? DropAction::Copy : DropAction::None;
        },
        [&](bool inside) { ordinaryHover = inside; },
    });
    effect = static_cast<DWORD>(actions);
    Check(target->DragEnter(object.Get(), 0, point, &effect) == S_OK
          && effect == DROPEFFECT_COPY && ordinaryHover, "instance handler gets hover");
    effect = static_cast<DWORD>(actions);
    Check(target->Drop(object.Get(), 0, point, &effect) == S_OK
          && effect == DROPEFFECT_COPY && ordinaryDrop && !ordinaryHover,
          "instance handler receives Unicode text");
    ordinary->SetDropHandler({});
    effect = static_cast<DWORD>(actions);
    Check(target->DragEnter(object.Get(), 0, point, &effect) == S_OK
          && effect == DROPEFFECT_NONE, "clearing the instance handler disables the target");
    target->DragLeave();
    auto *field = window.content->Add(new TextBox());
    field->rect = Rect(0, 100, 270, 32);
    field->SetText(L"AB");
    POINT fieldPoint{static_cast<LONG>(std::lround(FieldX(*field, 1))), 116};
    ClientToScreen(window.hwnd, &fieldPoint);
    const POINTL fieldScreen{fieldPoint.x, fieldPoint.y};
    effect = DROPEFFECT_COPY;
    Check(target->DragEnter(object.Get(), 0, fieldScreen, &effect) == S_OK
          && effect == DROPEFFECT_NONE, "window registration alone leaves the text box disabled");
    target->DragLeave();
    field->anchor = 0;
    window.PressAt((FieldX(*field, 0) + FieldX(*field, 1)) / 2.0f, 116, Surface::Hand::Mouse);
    Check(!window.localDrag, "default text selection does not arm a drag");
    window.ReleaseAt(Surface::Hand::Mouse);
    field->lastPressTime = 0;
    field->textDragDrop = TextDragDrop::Ole;
    effect = DROPEFFECT_COPY;
    Check(target->DragEnter(object.Get(), 0, fieldScreen, &effect) == S_OK
          && effect == DROPEFFECT_COPY && field->text == L"AB", "OLE hover offers Copy without editing");
    effect = DROPEFFECT_COPY;
    Check(target->Drop(object.Get(), 0, fieldScreen, &effect) == S_OK
          && effect == DROPEFFECT_COPY && field->text == L"A" + *payload.text + L"B",
          "OLE drop inserts Unicode at the pointer");
    DragData emoji;
    emoji.text = L"\U0001f642";
    Microsoft::WRL::ComPtr<detail::DragDataObject> emojiSource;
    emojiSource.Attach(new detail::DragDataObject(emoji, DropAction::Copy));
    field->maxLength = field->text.size() + 1;
    effect = DROPEFFECT_COPY;
    Check(target->Drop(emojiSource.Get(), 0, fieldScreen, &effect) == S_OK
          && effect == DROPEFFECT_NONE && field->text == L"A" + *payload.text + L"B",
          "a length limit cannot insert half a surrogate pair");
    field->maxLength = 0;
    field->readOnly = true;
    effect = DROPEFFECT_COPY;
    Check(target->DragEnter(object.Get(), 0, fieldScreen, &effect) == S_OK
          && effect == DROPEFFECT_NONE, "read-only text box declines OLE input");
    target->DragLeave();
    field->SetText(L"selected");
    field->anchor = 0;
    window.PressAt((FieldX(*field, 0) + FieldX(*field, 1)) / 2.0f, 116, Surface::Hand::Mouse);
    Check(window.localDrag && window.localDrag->ole && !window.DragSource(),
          "OLE text selection offers the system gesture");
    const auto &textSource = *window.localDrag->ole;
    Check(textSource.allowed == DropAction::Copy && textSource.prepare()->text == L"selected",
          "read-only selection exports plain text with Copy only");
    window.CancelCapture();

    field->SetReadOnly(false);
    auto *other = window.content->Add(new TextBox());
    other->rect = Rect(0, 150, 270, 32);
    other->textDragDrop = TextDragDrop::Ole;
    const DWORD textEffects = DROPEFFECT_COPY | DROPEFFECT_MOVE;
    const auto startText = [&] {
        field->SetText(L"abcdef");
        field->anchor = 1;
        field->caret = 3;
        field->lastPressTime = 0;
        window.PressAt((FieldX(*field, 1) + FieldX(*field, 2)) / 2.0f, 116, Surface::Hand::Mouse);
        Check(window.localDrag && window.localDrag->ole, "explicitly enabled field arms an OLE drag");
        auto drag = *window.localDrag->ole;
        window.CancelCapture();
        Check(drag.preferred == DropAction::Move && static_cast<DWORD>(drag.allowed) == textEffects,
              "writable source prefers Move and offers Copy");
        return drag;
    };
    const auto dropText = [&](OleDrag &drag, float x, LONG y, DWORD keys, DWORD expected) {
        auto data = drag.prepare();
        Check(data.has_value(), "source selection is still valid");
        Microsoft::WRL::ComPtr<detail::DragDataObject> offeredText;
        offeredText.Attach(new detail::DragDataObject(*data, drag.preferred));
        POINT where{static_cast<LONG>(std::lround(x)), y};
        ClientToScreen(window.hwnd, &where);
        const POINTL dropPoint{where.x, where.y};
        DWORD result = textEffects;
        Check(target->DragEnter(offeredText.Get(), keys, dropPoint, &result) == S_OK,
              "target can inspect the selection");
        result = textEffects;
        Check(target->Drop(offeredText.Get(), keys, dropPoint, &result) == S_OK && result == expected,
              "target returns the requested action only after a valid edit");
        drag.onFinished({static_cast<DropAction>(result),
                         result ? DRAGDROP_S_DROP : DRAGDROP_S_CANCEL, {}});
    };
    auto sameMove = startText();
    dropText(sameMove, FieldX(*field, 6) + 10, 116, 0, DROPEFFECT_MOVE);
    Check(field->text == L"adefbc" && field->Selected() == L"bc",
          "same-field OLE move edits once and selects the moved text");
    auto sameCopy = startText();
    dropText(sameCopy, FieldX(*field, 6) + 10, 116, MK_CONTROL, DROPEFFECT_COPY);
    Check(field->text == L"abcdefbc", "Ctrl+drag duplicates the selection");
    auto unchanged = startText();
    dropText(unchanged, FieldX(*field, 2), 116, 0, DROPEFFECT_NONE);
    Check(field->text == L"abcdef", "a move into its own selection leaves it unchanged");
    auto otherMove = startText();
    other->SetText(L"12");
    dropText(otherMove, FieldX(*other, 1), 166, 0, DROPEFFECT_MOVE);
    Check(other->text == L"1bc2" && field->text == L"adef", "cross-field move inserts then removes");
    auto rejected = startText();
    other->SetText(L"12");
    other->maxLength = 3;
    dropText(rejected, FieldX(*other, 1), 166, 0, DROPEFFECT_NONE);
    Check(other->text == L"12" && field->text == L"abcdef", "partial acceptance cannot delete the source");

    Check(window.EnableDropTarget(false) == S_OK && window.EnableDropTarget(false) == S_FALSE,
          "native unregistration is idempotent");
    Check(RegisterDragDrop(window.hwnd, target.Get()) == S_OK, "native registration was revoked");
    RevokeDragDrop(window.hwnd);
    DestroyWindow(window.hwnd);
    window.hwnd = nullptr;
    std::puts("PASS: native registration, payload formats, actions and widget routing");
}
