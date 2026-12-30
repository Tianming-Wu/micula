#include <micula/micula.h>
#include <wrl/client.h>

#include <cmath>
#include <cstdio>
#include <cwchar>
#include <stdexcept>

using namespace micula;
using Microsoft::WRL::ComPtr;

namespace {

struct Cards : Window {
    ScrollView *page = nullptr;
    CardGroup *joined = nullptr;
    CardExpander *expander = nullptr;
    Card *first = nullptr, *middle = nullptr, *last = nullptr, *after = nullptr;
    TextBox *field = nullptr;
    ToggleSwitch *headerSwitch = nullptr;
    bool blocking = true, logs = false;
    Tips tips{ *this };

    const wchar_t *ClassName() const override { return L"MiculaCards"; }
    const wchar_t *Title() const override { return L"Micula - Grouped cards"; }

    void Build(float width = 1200, float height = 820) {
        Widget *root = EnsureContent();
        auto *stack = new StackLayout();
        stack->padX = 0;
        root->SetLayout(stack);
        page = root->Add(new ScrollView());
        // A demo choice, not a universal WinUI size token. Zero restores an unlimited column.
        auto *column = static_cast<StackLayout *>(page->content->layout.get());
        column->maxWidth = 920;
        joined = page->Add(new CardGroup);
        first = joined->Add(new Card(L"First"));
        middle = joined->Add(new Card(L"Middle"));
        last = joined->Add(new Card(L"Last"));
        expander = page->Add(new CardExpander(L"Rules"));
        headerSwitch = expander->header->Set(new ToggleSwitch(L"Enabled", true, nullptr));
        field = expander->Add(new Card(L"Path"))->Set(new TextBox);
        field->SetText(L"C:\\Vendor\\popup.exe");
        expander->Add(new Card(L"Action"))->Set(new DropDown({L"Block", L"Allow"}, 0, nullptr));
        expander->Add(new Card(L"Notes"));
        after = page->Add(new Card(L"After"));
        root->rect = {0, kCaptionH, width, height};
    }
};

void Require(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}
bool Near(float a, float b) { return std::fabs(a - b) < 0.02f; }

void NoOverlap(CardGroup *group) {
    float bottom = -10000;
    for (const auto &child : group->children) {
        const auto *slot = static_cast<CardGroupSlot *>(child.get());
        if (!slot->visible) continue;
        const auto clip = slot->ClipBox();
        const float top = (std::max)(slot->drawn.top, clip.top);
        const float end = (std::min)(slot->drawn.bottom, clip.bottom);
        if (top >= end) continue;
        Require(top >= bottom - 0.02f, "painted rows must not overlap through translucent surfaces");
        bottom = end;
    }
}

void Settle(Cards &w) {
    for (int i = 0; i < 240 && w.content->Animating(); ++i) w.content->Tick(1.0f / 60.0f);
    Require(!w.content->Animating(), "animation must stop instead of keeping the frame loop awake");
}

void Check(Fonts &fonts) {
    wchar_t windows[MAX_PATH] = {};
    Require(GetWindowsDirectoryW(windows, MAX_PATH) != 0, "Windows font directory");
    const Font custom = Font::FromFile(std::wstring(windows) + L"\\Fonts\\segoeui.ttf", 14);
    Require(!custom.Empty(), "DirectWrite file-font creation must work with this SDK");
    Require(Font::FromFile(L"Z:\\micula-missing-font-file.ttf", 14).Empty(), "unreadable font returns empty");
    Animations(true);
    Cards w;
    w.Build();
    ArrangeSubtree(w.content.get(), fonts);
    PlaceSubtree(w.content.get());
    Require(Near(Width(w.joined->rect), 920), "wide page must cap the column");
    Require(Near(w.joined->rect.left, 140), "capped column must be centred");
    Require(w.first->corners.r[0] == 4 && w.first->corners.r[2] == 0, "first row corners");
    Require(w.middle->corners.r[0] == 0 && w.middle->corners.r[2] == 0, "middle row corners");
    Require(w.last->corners.r[0] == 0 && w.last->corners.r[2] == 4, "last row corners");
    Require(Near(w.joined->Slot(w.middle)->rect.top - w.joined->Slot(w.first)->rect.bottom, 1),
            "group gutter is a clear 1 DIP, independent of borders");
    w.joined->drawn.top += 12;
    w.joined->drawn.bottom += 12;
    Require(Near(w.last->VisibleArea().bottom, 64), "UIA/visibility clips follow the moving ancestor");
    w.joined->drawn = w.joined->rect;
    w.joined->GroupLayout().spacing = 0;
    w.joined->InvalidateLayout();
    ArrangeSubtree(w.content.get(), fonts);
    Settle(w);
    Require(!(w.middle->borderEdges & edge::kTop), "zero-gap mode suppresses duplicate separators");
    w.joined->GroupLayout().spacing = 1;
    w.joined->InvalidateLayout();
    ArrangeSubtree(w.content.get(), fonts);
    Settle(w);
    w.joined->SetVisible(w.middle, false);
    Require(!w.UiaFind(w.middle->uid), "a leaving row immediately leaves UIA");
    ArrangeSubtree(w.content.get(), fonts);
    auto *middleSlot = w.joined->Slot(w.middle);
    Require(middleSlot->visible, "a leaving row paints until its clipped exit completes");
    for (int i = 0; i < 4; ++i) { w.content->Tick(1.0f / 60); NoOverlap(w.joined); }
    const float reversing = middleSlot->drawn.top;
    const auto reversingClip = middleSlot->ClipBox();
    w.joined->SetVisible(w.middle, true);
    ArrangeSubtree(w.content.get(), fonts);
    Require(Near(middleSlot->drawn.top, reversing) && Near(middleSlot->first, reversingClip.top),
            "row reversal preserves geometry and clipped pixels");
    Settle(w);
    w.joined->SetVisible(w.first, false);
    w.joined->SetVisible(w.middle, false);
    ArrangeSubtree(w.content.get(), fonts);
    for (int i = 0; i < 6; ++i) {
        w.content->Tick(1.0f / 60);
        auto *a = w.joined->Slot(w.first);
        auto *b = w.joined->Slot(w.middle);
        Require(Near(b->drawn.top - a->drawn.top, a->height + 1), "batch exit travels as one block");
        Require(Near(a->first, b->first) && Near(a->last, b->last), "batch exit shares one viewport");
        NoOverlap(w.joined);
    }
    Settle(w);
    Require(!w.joined->Slot(w.first)->visible && !middleSlot->visible, "all batch rows retire together");
    Require(w.last->corners.r[0] == 4 && w.last->corners.r[2] == 4, "singleton has four corners");
    w.joined->SetVisible(w.first, true);
    w.joined->SetVisible(w.middle, true);
    ArrangeSubtree(w.content.get(), fonts);
    Require(Near(w.joined->Slot(w.first)->first, w.joined->Slot(w.first)->last),
            "entering rows begin behind a zero-height clip");
    for (int i = 0; i < 6; ++i) { w.content->Tick(1.0f / 60); NoOverlap(w.joined); }
    Settle(w);

    // A net-zero-height batch still needs its own shared clock.
    w.joined->SetVisible(w.middle, false);
    ArrangeSubtree(w.content.get(), fonts);
    Settle(w);
    const float sameHeight = Height(w.joined->drawn);
    w.joined->SetVisible(w.first, false);
    w.joined->SetVisible(w.middle, true);
    ArrangeSubtree(w.content.get(), fonts);
    for (int i = 0; i < 6; ++i) {
        w.content->Tick(1.0f / 60);
        Require(Near(Height(w.joined->drawn), sameHeight), "equal-height changes keep page geometry stable");
        NoOverlap(w.joined);
    }
    Settle(w);
    w.joined->SetVisible(w.first, true);
    ArrangeSubtree(w.content.get(), fonts);
    Settle(w);
    // Split/recombine runs while moving, including all-hidden and net-zero-height transitions.
    for (int step = 0; step < 24; ++step) {
        const unsigned mask = static_cast<unsigned>((step * 5) & 7);
        w.joined->SetVisible(w.first, (mask & 1) != 0);
        w.joined->SetVisible(w.middle, (mask & 2) != 0);
        w.joined->SetVisible(w.last, (mask & 4) != 0);
        ArrangeSubtree(w.content.get(), fonts);
        for (int frame = 0; frame < 3; ++frame) {
            w.content->Tick(1.0f / 60);
            NoOverlap(w.joined);
        }
    }
    w.joined->SetVisible(w.first, true);
    w.joined->SetVisible(w.middle, true);
    w.joined->SetVisible(w.last, true);
    ArrangeSubtree(w.content.get(), fonts);
    Settle(w);

    const int uid = w.field->uid;
    w.field->text = L"retained draft";
    ComPtr<IRawElementProviderSimple> header;
    header.Attach(new UiaElement(&w, w.expander->header->uid));
    ComPtr<IUnknown> pattern;
    Require(SUCCEEDED(header->GetPatternProvider(UIA_ExpandCollapsePatternId, &pattern)) && pattern,
            "header must expose the existing UIA ExpandCollapse provider");
    ComPtr<IExpandCollapseProvider> expand;
    Require(SUCCEEDED(pattern.As(&expand)), "ExpandCollapse interface");
    Require(SUCCEEDED(expand->Expand()), "UIA expand");
    ArrangeSubtree(w.content.get(), fonts);
    for (int frame = 0; frame < 6; ++frame) {
        w.content->Tick(1.0f / 60.0f);
        Require(Near(w.after->drawn.top - w.expander->drawn.bottom, 4),
                "reveal and following cards must share one geometry animation");
        Require(Near(Height(w.expander->ClipBox()), Height(w.expander->drawn)), "clip follows drawn height");
    }
    // Reverse while travelling: no restart from either endpoint.
    const float before = Height(w.expander->drawn);
    Require(SUCCEEDED(expand->Collapse()), "UIA collapse");
    ArrangeSubtree(w.content.get(), fonts);
    Require(Near(Height(w.expander->drawn), before), "reversal must be continuous");
    Require(!w.UiaFind(uid), "closing content leaves UIA immediately");
    Settle(w);
    Require(!w.expander->items->visible, "closed body stops painting and ticking");
    w.expander->header->OnKey(Key::Right);
    ArrangeSubtree(w.content.get(), fonts);
    Settle(w);
    Require(w.field->uid == uid && w.field->text == L"retained draft", "collapse preserves object and edit");
    Require(w.UiaFind(uid) == w.field, "expanded body returns with the same automation identity");
    auto *oldLast = static_cast<CardGroupSlot *>(w.expander->items->children.back().get())->card;
    auto *added = w.expander->Add(new Card(L"Added at runtime"));
    ArrangeSubtree(w.content.get(), fonts);
    Settle(w);
    Require(oldLast->corners.r[2] == 0 && added->corners.r[2] == 4,
            "adding a card transfers the bottom corners");
    w.expander->items->Remove(added);
    ArrangeSubtree(w.content.get(), fonts);
    Settle(w);
    Require(oldLast->corners.r[2] == 4 && w.field->uid == uid,
            "removing a card restores the outline without rebuilding siblings");
    std::vector<Card *> batch;
    for (int i = 0; i < 3; ++i) batch.push_back(w.expander->Add(new Card(L"Batch")));
    ArrangeSubtree(w.content.get(), fonts);
    Settle(w);
    const size_t oldCount = w.expander->items->children.size();
    for (auto *card : batch) w.expander->items->Remove(card);
    ArrangeSubtree(w.content.get(), fonts);
    Require(w.expander->items->children.size() == oldCount, "batch removal keeps all painting tails");
    for (int i = 0; i < 6; ++i) {
        w.content->Tick(1.0f / 60);
        NoOverlap(w.expander->items);
        auto *a = w.expander->items->Slot(batch[0]);
        auto *b = w.expander->items->Slot(batch[1]);
        Require(a && b && Near(b->drawn.top - a->drawn.top, a->height + 1),
                "batch destruction uses one block rather than the last removal's animation");
        auto *tail = w.expander->items->Slot(batch.back());
        const float body = w.expander->Reveal() - w.expander->BodyGap();
        Require(tail && tail->visible && tail->drawn.bottom >= body - 0.02f &&
                Height(w.expander->items->ClipBox()) >= body - 0.02f,
                "the body clip must keep the sliding tail visible during batch removal");
    }
    Settle(w);
    Require(w.expander->items->children.size() == oldCount - 3, "batch is destroyed only after its exit");
    {
        View fixed;
        fixed.SetLayout(new RowLayout()); // stretch allocates more height than the group's content
        fixed.rect = { 0, 0, 400, 300 };
        auto *group = fixed.Add(new CardGroup());
        auto *row = group->Add(new Card(L"Fixed allocation"));
        group->Add(new Card(L"Still here"));
        ArrangeSubtree(&fixed, fonts);
        PlaceSubtree(&fixed);
        group->SetVisible(row, false);
        ArrangeSubtree(&fixed, fonts);
        for (int i = 0; i < 240 && fixed.Animating(); ++i) fixed.Tick(1.0f / 60);
        Require(!fixed.Animating() && !group->Slot(row)->visible,
                "a stretched group must finish using the local clock");
    }
    ComPtr<IValueProvider> cachedField;
    {
        ComPtr<IRawElementProviderSimple> element;
        element.Attach(new UiaElement(&w, uid));
        ComPtr<IUnknown> value;
        Require(SUCCEEDED(element->GetPatternProvider(UIA_ValuePatternId, &value)) && value,
                "retained field exposes Value through the real provider");
        Require(SUCCEEDED(value.As(&cachedField)), "Value interface");
    }

    std::vector<Widget *> tab;
    w.CollectTab(w.content.get(), tab);
    Require(std::find(tab.begin(), tab.end(), w.field) != tab.end(), "open body participates in Tab");
    const auto origin = w.OriginOf(w.headerSwitch);
    const auto r = w.headerSwitch->drawn;
    Require(w.HitTest(origin.x + (r.left + r.right) / 2, origin.y + (r.top + r.bottom) / 2)
            == w.headerSwitch, "header child receives its own pointer input");
    w.SetFocusTo(w.field);
    w.expander->SetExpanded(false);
    Require(w.focused == w.expander->header, "collapsing returns focus from content to header");
    BSTR hiddenText = nullptr;
    Require(cachedField->get_Value(&hiddenText) == UIA_E_ELEMENTNOTAVAILABLE,
            "a cached provider cannot read a logically collapsed descendant");
    SysFreeString(hiddenText);
    tab.clear();
    w.CollectTab(w.content.get(), tab);
    Require(std::find(tab.begin(), tab.end(), w.field) == tab.end(), "closing content leaves Tab immediately");
    ArrangeSubtree(w.content.get(), fonts);
    Settle(w);

    auto *group = w.expander;
    auto *items = group->items;
    group->animation = CardExpanderAnimation::Slide;
    group->SetExpanded(true);
    ArrangeSubtree(w.content.get(), fonts);
    w.content->Tick(0.05f);
    const float offset = items->rect.top - items->VisualBounds().top;
    Require(offset > 0 && offset < Height(items->rect) && Near(items->ClipBox().top - offset, items->rect.top),
            "opening slides behind a fixed header edge");
    const auto at = w.OriginOf(group->header);
    Require(w.HitTest(at.x + 20, at.y + group->HeaderHeight() - 4) == group->header,
            "translated rows cannot intercept header input");
    Settle(w);
    const float below = w.after->drawn.top;
    group->SetExpanded(false);
    ArrangeSubtree(w.content.get(), fonts);
    w.content->Tick(0.07f);
    const float partial = items->VisualBounds().top;
    Require(items->visible && !w.UiaFind(uid) && partial < items->rect.top &&
            partial > items->rect.top - Height(items->rect) && Near(w.after->drawn.top, below),
            "closing slides visible rows before releasing layout");
    group->SetExpanded(true);
    ArrangeSubtree(w.content.get(), fonts);
    Require(Near(items->VisualBounds().top, partial), "reopening preserves the in-flight slide");
    Settle(w);
    group->SetExpanded(false);
    ArrangeSubtree(w.content.get(), fonts);
    w.layoutDirty = false;
    w.content->Tick(0.17f);
    Require(!items->visible && w.layoutDirty && Near(w.after->drawn.top, below) && group->Animating(),
            "the slide releases layout while the chevron is still turning");
    ArrangeSubtree(w.content.get(), fonts);
    w.content->Tick(0.03f);
    Require(w.after->drawn.top < below, "following cards move once the body is hidden");
    Settle(w);

    group->SetExpanded(true);
    ArrangeSubtree(w.content.get(), fonts);
    Settle(w);
    group->SetExpanded(false);
    ArrangeSubtree(w.content.get(), fonts);
    w.content->Tick(0.04f);
    Animations(false);
    w.content->Tick(0);
    ArrangeSubtree(w.content.get(), fonts);
    Require(!items->visible && Near(Height(group->rect), group->HeaderHeight()),
            "disabling motion during a slide releases the held layout");
    group->animation = CardExpanderAnimation::Reveal;
    w.expander->SetExpanded(true);
    w.content->rect.right = 500;
    ArrangeSubtree(w.content.get(), fonts);
    w.content->Tick(0);
    Require(Near(Width(w.joined->rect), 452) && Near(w.joined->rect.left, 24), "narrow column fills its margin");
    Require(Near(Height(w.expander->drawn), Height(w.expander->rect)), "disabled motion settles immediately");
    w.expander->SetExpanded(false);
    ArrangeSubtree(w.content.get(), fonts);
    w.content->Tick(0);
    Require(!w.expander->items->visible && !w.content->Animating(), "disabled closing settles and sleeps");
    AnimationsAuto();
    std::puts("PASS: file fonts, corners, gutters, clipped reversible rows, batch exit/removal, equal-height batch, width cap, input, retained edit, UIA, reduced motion");
}

} // namespace

int main() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    try {
        Check(CurrentFonts());
    } catch (const std::exception &e) {
        std::fprintf(stderr, "FAIL: %s\n", e.what());
        return 1;
    }
    CoUninitialize();
}
