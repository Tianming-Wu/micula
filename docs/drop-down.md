# DropDown

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/drop-down-dark.png">
  <img src="img/drop-down-light.png" width="284" alt="Every week selected">
</picture>

The open list aligns the selected row with the closed control when space permits.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/drop-down-open-dark.png">
  <img src="img/drop-down-open-light.png" width="284" alt="Expanded list with Every week selected">
</picture>

```cpp
DropDown(TextOptions options, int selected, std::function<void(int)> onChange);
```

`SetOptions(items)` keeps the selected index. Pass `SetOptions(items, index)` to choose
a new one. The index is clamped to the new range, or set to -1 for an empty list.
Replacing options does not call `onChange`. An open list closes. Icons stay indexed by position.

| Member | Description |
|---|---|
| `Options()` | The list. |
| `std::vector<Icon> optionIcons` | Optional icons indexed by option. A nonempty vector reserves an icon column for every option. |
| `int selected` | Index of the selected option. |
| `std::function<void(int)> onChange` | Called with the new index when a different row is clicked, or on Up and Down (which step through the list while it is closed). |
| `bool open` | Whether the list is showing. Read only. |
| `bool wrapAround` | Whether the choice is a ring. Off by default: a step past either end has nowhere to go. |

Click, Space or Enter opens the list; a click on a row chooses it; Esc, a click
elsewhere or deactivating the window closes it. Space and Enter close it as well, keeping
what the keyboard has arrived at -- the row under the accent mark -- because the keyboard
is not pointing at a row and a mouse click is.

The list opens **over the control**, with the chosen row where the control's own row is:
what Windows 11's own combo boxes do, and what makes choosing read as swapping one name
for another rather than as picking from a menu. It grows out of the control over
`motion::kFast`, each edge travelling from the control's row outward, and collapses back
into it. **A panel is uncovered rather than grown**: the rows inside it do not move by a DIP,
because where the chosen row is on screen is the one thing about an open list that is not the
animation's to decide -- it is on the control from the first frame, and the two edges open outward
from it.

**A short list is shown whole.** Its panel moves to keep the choice over the control until the
page clamps an edge. When the panel is pinned there, the accent mark glides between its rows.

**A list too tall for the page grows in whole rows from the control.** Space above and below the
control is rounded down independently, stopping at the page margins. This fixes the viewport's
capacity independently of the selection; reaching either end of the list does not shrink it.
The height includes the panel's two four-DIP margins. Combining the fractional space on both
sides into one extra row would force a fractional clamp and move the choice off the control.
The scroll offset is also a whole number of rows. While it can move, the chosen row stays on
the control. At either scroll limit, the panel stays fixed and the mark glides through the
remaining visible rows. Opening places the mark immediately.

A notch of the wheel moves the choice one row. A short panel slides under the stationary mark
while the room permits it; once an edge pins the panel, the mark glides to the new row instead.
A long list also adjusts its scroll offset in whole rows to keep the choice on the control.
A step uses the same placement as opening: one is glided and the other is placed.

The list's scroll bar moves the view and leaves the choice alone: choosing is what clicking
a row is for. The accent mark goes with its row, out of the panel if the bar has taken the
row that far, and a wheel with Shift held scrolls the view the same way without touching
the choice. Whatever moved the view, the mark is on its row: a placement speaks for the mark
only for as long as the list is where the placement left it.

While the list is open the wheel belongs to the list wherever the pointer is, and a page
scrolled out from under an open list closes it rather than dragging it along.

With `wrapAround` the choice is a ring and those two ends are the same end: a step past the
last option arrives at the first, from the wheel or from Up and Down, and whether the list
is open or closed -- a control whose keys and wheel disagree about its ends has two answers.
The list's own scroll bar is not part of it, and neither is the room the popup is shown
through: both have two ends.

The accent mark is drawn on the chosen row, and it is a follower rather than something put
there: a choice that changes is a change to be *seen*, so the mark travels to its row rather
than appearing on it. Which of the two is moving is what says what it looks like. While the
*choice* is what moved, the mark holds still on the control's own row and the rows move past
it, so which option stands under the mark is the choice. While the *view* is what moved -- a
dragged scroll bar, Shift and the wheel -- the row moves and the mark goes with it, exactly,
because a mark gliding after the row it belongs to is a highlight trailing the list it belongs
to. Either way it is never half a row off the row it marks.

The keyboard can search, **while the list is open**: typing letters chooses the option that
starts with what has been typed, and the list slides to it. Only the first letter of a search
is a step, like a notch of the wheel -- the next option that starts with it, after the one
chosen now. Every letter after that refines the search from where it has arrived: the option
already chosen stays chosen for as long as it still starts with what has been typed, so
typing a name out of a long list of names does not walk down it. The prefix is kept for a
second of quiet, and pressing the same letter again steps on to the next option that starts
with it, which is the only way to reach the second "Monthly".
Typing does nothing while the list is closed, which is what Space is for -- a closed
drop-down is a button with a label on it and has no mark on screen to show a search
result on.

A gesture with nowhere to go is answered by the mark: a letter that matches nothing makes
it shrink for a moment, and the wheel or Up and Down at the end of the list makes it give
way the way it was pressed -- both edges set off together, the one being pushed towards
more briefly and a shorter distance, the other further and easing into place, so the mark
is shorter from the first frame and never longer -- and then both spring back. With
`wrapAround` there is no end for the wheel or the keys to reach, so the mark gives way for
a letter that matched nothing and for nothing else.

The panel is exactly the whole rows it is placed for and never more, so where the list is
longer it is the list that scrolls inside the panel, and what goes out of sight is the far end
of the list -- never the chosen row, which is on the control. The same room decides what a
pointer can reach: a row is only ever lit, and only ever chosen, where it is drawn and inside
the popup's own box, so neither the title bar nor the space beside the control is part of the
list. Its scroll bar appears when the list is taller than the available space.

[All controls](controls.md)
