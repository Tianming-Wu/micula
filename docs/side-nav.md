# SideNav

### Play an icon once when a page is selected

```cpp
nav->AddPage(NavItem::Animated(glyph::kHome, L"Home", IconMotion::Hop()), new View);
nav->AddPage(NavItem::Animated(favorite, L"Favorites", IconMotion::Pulse()), new View);
nav->AddFooter(NavItem::Animated(glyph::kSettings, L"Settings", IconMotion::Tilt()), new View);
```

Use any `Icon` for `favorite`, including a [compiled path](drawing.md#vector-icons).
Use `IconMotion::Play(seconds)` to advance only the internal artwork. An optional
`IconShape::PaintProgress` override receives the normalized phase. See
[layered artwork](../examples/vector_icon/README.md#layered-artwork) for a path example.
The pane owns the clock. Selecting a different row through `Select`, input or accessibility
starts the new effect and restores the previous row immediately. Initial construction,
assigning `selected` directly and selecting the same row do not start playback.
`SideNav::IconPlaying()` reports the selection effect only. Continuous icons have their own clocks.

For custom motion, supply seconds and a callable sampling normalized time.
`IconPose` holds uniform scale, clockwise degrees and horizontal and vertical offsets in DIPs.
The control paints the ordinary icon at both endpoints. Use a continuous curve that returns
to the identity pose. The animated area is clipped to 32 DIPs across and the visible row height.

```cpp
IconMotion sway{.48f, [](float t) {
    const float wave = std::sin(6.2831853f * t);
    return IconPose{1.f, 12.f * wave, 2.f * wave, 0.f};
}};
nav->AddPage(NavItem::Animated(glyph::kMail, L"Inbox", sway), new View);
```

The system motion setting and `Animations(false)` suppress playback. See
[the runnable example](../examples/vector_icon/demo.cpp) for a pane with a mix of
one-shot effects and a page containing continuous indicators.

## Members

```cpp
SideNav();
```

| Member | Description |
|---|---|
| `std::vector<NavItem> items` | The pane, top to bottom: rows written `{ icon, label }`, and group headings written `NavItem::Heading(L"...")`. |
| `std::vector<NavItem> footer` | Rows pinned to the bottom, which is where Settings goes. Their place in the numbering carries on from `items`. |
| `int selected` | Which row is chosen. Headings are not counted, so adding one to `items` does not move the page's own indices. |
| `std::function<void(int)> onSelect` | Called with the new index when a row is chosen. |
| `std::function<void(bool)> onToggle` | Called when the pane opens or closes. A page in `Push` mode lays itself out again here. |
| `PaneStyle style` | `Fixed`, `Toggle` (the default), `Peek` or `Minimal`. |
| `bool animate` | Whether the width slides or arrives in one frame. Default true. |
| `bool ownToggle` | Draw the button that opens and closes the pane. Default true; `Fixed` and `Minimal` draw none whatever it says. |
| `bool scrim` | Darken the page while an overlay pane is open. Default false. |
| `bool followsFocus` | Whether Up and Down move the choice or only the focus ring. Default true. |
| `float compactW`, `openW`, `rowH` | 48, 320 and 36 DIPs: WinUI's `CompactPaneLength`, `OpenPaneLength` and the height of one of its rows. |
| `float peekIn` | `Peek`: the seconds the pointer has to rest on the rail before it opens. Default 0.2. |

Use `onSelect` to switch the adjacent content with [PageHost](page-host.md).

A pane with more in it than the window is tall scrolls, and a `footer` row is not one of the
rows that does. `Settings` pinned at the bottom has to be reachable from anywhere in a list
that runs off the pane, so the footer is drawn in a strip of its own under the band the rows
scroll in -- two clips and one loop, which is also why a row the scroll is carrying past it is
not painted over it -- and the row that is chosen is brought into view in the same frame,
without a glide: a choice that has been made and cannot be seen has not been made. The wheel
over the pane is the pane's wherever in it the pointer is, and a wheel that reaches the end of
the list is the end of the list: a pane is its own region, and the page behind it is not what
is under the pointer.

Two things mark where the list is cut, because a list that has been cut looks exactly like a
list that has ended. A one DIP line is drawn across the pane at each edge of the band, fading
in with how much of the list is hidden past it; and while the pane is a rail, an arrow sits in
each of its two end strips. Pressing an arrow scrolls a row and then repeats, 250 ms and then
every 50 -- a `ScrollBar`'s own two numbers, because it is the same gesture.

A wide pane has the bar those two stand in for: a `ScrollBar` at the pane's own right edge,
over the rows and no taller than they are, hidden until the pointer comes over the rows or the
pane scrolls, and expanded once the pointer rests on it. It is the same control the page uses
and the drop-down puts in its list, it is made only for a pane that has something to scroll,
and the rail keeps the arrows instead -- a bar over a column of icons is a bar over the icons.
The pane's own width is the bar's name for that, so a pane collapsing to the rail takes its bar
with it rather than leaving one standing where the pane used to be.

The accent bar rides its row instead of holding a place of its own: however the row it is on
moves -- a scroll, a window resized, the headings going away when the pane narrows, which takes
the height of every row below them with it -- the bar moves with it, and before rather than
after, because a bar left standing where its row used to be is a bar that is seen to catch up.
It travels between the rows as they are drawn rather than between their places in the list, so
that the way down to the pinned footer is walked at the pace of a row's step, and no move is
given longer than a fixed time however far it has to go. A bar whose row is off the pane is not
drawn at all, being clipped to the list it belongs to, and a move that would begin off the pane
is not travelled: the bar is put where it is going and grows from half its height, which is the
half of that move somebody would have been able to see.

Keep the same pane when switching pages to preserve its open state and animations.
In a custom layout, leave `Reserved()` DIPs for the pane.

Four styles, and the drawing is the same in all of them:

| Style | What it is | Where the page goes |
|---|---|---|
| `Fixed` | Part of the layout, and it never moves: `openW` is simply how wide it is. | The page is laid out past it. |
| `Toggle` | The button opens and closes it, and it stays where it was put. | The page makes room for it again on every toggle, so call `InvalidateLayout()` in `onToggle`. |
| `Peek` | Resting the pointer on the rail opens it and leaving closes it, over the page. The button pins it open instead, and a pinned pane is a `Toggle`: the page lays itself out and keeps the room until it is closed again, which is what a person asking for a pane should get from it -- a pane that covers the content *and* has to be clicked shut is a pane with no reason to exist. Only the hover covers the page, and a hover is the pointer on its way somewhere else. The pointer has to rest for `peekIn` first -- crossing a rail on the way somewhere else is not asking for a pane -- and closing has no such delay, because a pane that lingers over the page after the pointer has left is in the way. This one is not WinUI: `NavigationView` has no hover, and Task Manager does not open on hover either. It is Visual Studio's auto-hide tool window. **A touch screen cannot ask for this one**: there is no pointer to rest on the rail, so a `Peek` pane never opens from under a finger -- its button still pins it open, which is a `Toggle` -- and it is left that way because the idea itself has not settled. | The hover leaves the page where it is; once the button has pinned it, the page makes room, and goes on making it until the pane is back at the rail -- a retraction is the same pane leaving, not an overlay arriving. |
| `Minimal` | A rail of icons and nothing more: it never expands, so `SetOpen` and `Toggle` do nothing, and it draws no button of its own. | The page is laid out past the rail, and the pane never covers it. |

Nothing chooses between those two answers: a pane that stays is one the page is laid out around,
and a pane that comes and goes covers what it is over, because pushing a page around under a
pointer that is only passing through is worse than covering it. **A pane scrolls its own rows, and a
finger gets what the wheel and the bar get**: the rows are not children -- forty rows is one control
drawing forty rows -- so there is nothing in the tree that could scroll them, and the pane answers
`Pans` and takes the drag itself. What a finger gets that the wheel does not is the rule a dragged
thumb already follows, and the rows stay under the hand rather than gliding after it.
There was a `place` field here
and a rail-plus-overlay shape to match WinUI's `LeftCompact`; it came out of the example window
because a pane the user asked to open and which then covers the content is not worth the third
axis. WinUI earns that shape by picking it *for you* in a window too narrow to give up the room,
and this library has no such mode.

`Minimal` is the rail by itself. WinUI's own `PaneDisplayMode="Minimal"` keeps a pane that
overlays the content when its button is pressed; this one does not expand at all. A bar of
icons is a shape a window has on purpose -- a launcher, a tool window's tab strip -- and a pane
that has to be dismissed again before the page can be read is not that shape. `open` is not
asked, so a page can wire its own button to `SetOpen` or `Toggle` without asking which style
the pane is in.

The rail shows the icons alone, and the shape around one is the pane's own width: it is a
40-DIP square around the icon at rest and the whole row once the pane has arrived, so the
pill grows out of the icon box rather than being a second animation kept in step with the
first. The accent bar is the exception -- it travels, stretched between the row it left and
the row it is arriving at (`motion::Span`, the same two-edged follower the segmented control
draws its block with).

A heading is a label for a group of rows, and a rail has no groups to label: its gap and its
own height go with the pane's width, so the icons close up into one column as it collapses
(WinUI's compact pane does the same). And the rows start under the pane's button when there is
one, because the button is drawn over the pane's own top corner -- with no button, the top of
the pane is free and the rows go up into it.

Use `onSelect` for page changes and `onToggle` for changes to the pane.

Up and Down move the choice, which means the page follows the arrow keys. With
`followsFocus` off they move only the focus ring, and Enter or Space chooses -- for a window
whose pages are expensive to build. Open **标签设置 → 导航** in the
[tabs example](../examples/tabs/tabs.cpp) to try the pane styles and transitions.

[All controls](controls.md)
