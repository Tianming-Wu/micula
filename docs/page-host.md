# PageHost

Use `PageHost` as the content area of a window or inside an existing page. The host
fills the space its parent gives it. Add each page once with `AddPage`, then show it by
passing the returned pointer to `Show`.
The first page appears immediately. Pages retain their widgets and state between visits.

```cpp
auto *pages = root->Add(new micula::PageHost());
auto *settings = pages->AddPage(new micula::ScrollView());
auto *advanced = pages->AddPage(new micula::ScrollView());
pages->Show(settings);

// Bind these to the corresponding navigation buttons.
auto openAdvanced = [=] { pages->Show(advanced); };
auto goBack = [=] {
    pages->Show(settings, micula::PageTransition::Slide,
                micula::PageHost::FromLeft);
};
```

| `PageTransition` | Behavior |
| --- | --- |
| `None` | Switch immediately. |
| `Fade` | Fade in the new page. |
| `Entrance` | Fade in the new page as it rises 24 DIPs. |
| `Slide` | Fade out the old page as it accelerates away. Bring in the new page from the opposite side and decelerate it into place. |

`Show` defaults to `Slide` from the right. A forward or back action can explicitly pass
`FromLeft`, `FromRight`, `FromTop`, or `FromBottom`. A custom `PointF` gives the entering
side and angle, with positive X to the right and positive Y down. The vector is scaled until
the page starts outside the viewport. For example, `{1.0f, -1.0f}` enters diagonally from the
upper right. A zero or non-finite direction switches immediately.

Page content is clipped to the viewport while stationary and during transitions.
Slides last 300 ms. The outgoing page is drawn during its exit and
cannot receive input. An interrupted slide starts a new transition from the most recently
selected page. `Show(nullptr)` clears the host immediately. Selecting the current page again
leaves its transition in progress. With animations disabled, all switches are immediate.

For a `NavigationView`, set `nav->transition = micula::PageTransition::Slide`
to use its pane order. Selecting a later row brings the page in from below. Selecting an
earlier row brings it in from above. Footer rows follow the main rows. The default
`NavigationView` effect is `Entrance`. In `micula-tabs-demo` choose **标签设置 → 页面切换 → 滑动**
and switch between the two navigation rows.

[All controls](controls.md)
