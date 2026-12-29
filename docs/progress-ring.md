# ProgressRing

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="img/progress-dark.png">
  <img src="img/progress-light.png" width="360" alt="A ring and a bar showing 68 percent progress">
</picture>

```cpp
ProgressRing();
```

| Member | Description |
|---|---|
| `float value` | Progress from 0 to 1, when it is not indeterminate. |
| `bool indeterminate` | The waiting ring, instead of `value`. Keeps the frame loop running while visible. |
| `RingStyle style` | `Accent` (the default) or `Subtle`, which is grey -- for a ring that is a detail of somebody else's panel rather than a control of its own. |
| `RingDirection direction` | `Clockwise` (the default) or `Counterclockwise`. Applies to the fill direction and to the indeterminate animation. |
| `std::optional<float> startAngle` | Degrees clockwise from the top. `0` is top, `90` is right, and `-90` is left. For an indeterminate ring this is the position at phase zero. Leave it empty for the original start of each mode, or call `reset()` to restore it. |

Square, and as large as the smaller side of `rect` allows. The stroke and the ring's radius
are the source's own ratios of an 80 DIP box -- 7.5 and 35 -- so it is the same ring at any size.

Indeterminate is WinUI's animation, taken from the visual the control actually draws rather
than from a reading of how it looks. A cycle is two seconds, and it is two things at once: the
whole shape turns a steady 450 degrees a second -- two and a half turns, with no easing at all,
because the curve the source turns on is `cubic-bezier(0.167, 0.167, 0.833, 0.833)`, whose
control points all lie on the diagonal and which is therefore the identity -- and an arc with
round ends grows from a dot to half the circle over the first second, its head running away from
a fixed tail, then shrinks back to a dot over the second, its tail catching up with a head that
has stopped. The source does that with two arcs and an opacity cross-fade between them, so that
a trimmed path's end never has to move; what an eye sees is one arc with one moving end.

Like `ProgressBar`, the phase is read from `MonotonicSeconds()` rather than counted per frame,
so a control the page has rebuilt does not restart the animation.

By default, a determinate ring draws a track and fills it clockwise from the top.
The indeterminate cycle starts at three o'clock. To fill counterclockwise from the
right, set `direction = RingDirection::Counterclockwise` and `startAngle = 90.0f`.
Call the ring's `Invalidate()` after changing these fields on an idle window.

The determinate track is drawn
whatever `value` is, nought included: an empty track is what a ring at the start of its value
looks like, and the alternative is a control that has gone missing.

[All controls](controls.md)
