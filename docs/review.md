# Review findings

Reviewed at `7524f08` (v0.1.0). `bin/test` is green: 37 passed. The new window (one bar, verdict chip, swipe, retained pictures) is in good shape. The bugs below are the ones that survived that work, plus one introduced by decoding huge images smaller.

Checked and not a problem: language switch updates screen names and the error bar; Escape on the settings popup and the verdict card closes the popup and stays in Compare; CI is the shared `.github/workflows/test.yml`; Catppuccin Latte reads clearly.

## Process lifetime

### A frame grab kills every child process

`grabFrame()` kills every `QProcess` the backend owns, and it bumps the same generation an in-flight `open()` is waiting on.

```cpp
const int generation = ++m_generation;
for (QProcess *old : findChildren<QProcess *>(QString(), Qt::FindDirectChildrenOnly))
    old->kill();
```

Opening a video while `hyprctl -j monitors` is still running kills it. The finished handler then takes Qt's fallback, which is the rounded scale this app exists to avoid. Reproduced with a hyprctl that sleeps, then prints 1920×1080 at 1.25:

```text
FAIL  opening a video does not kill in-flight screen detection — scale=2 size=3072x1728 calls=[start]
```

`calls` only contains `start`. `screenpare clip.mp4` on a fractional-scale display hits this whenever the grab beats hyprctl. There is no timeout on that process (theme rounding has a 500 ms one), and nothing listens for Hyprland monitor events, so a later scale change or hotplug never updates "This screen".

The same kill drops a file opened while a video is showing. `,` and `.` stay enabled on the old video until the new file arrives, so a step during the load cancels it with no error:

```text
FAIL  an image opened while a video is showing is not dropped by a step — file=clip.mp4 pos=1 error=
```

Kill only the frame grabs, and give image loads and monitor detection their own generations.

### A missing path during a load sticks the window on "Opening…"

`open()` bumps the generation, then returns without clearing `busy` if the path is not a file. The in-flight worker sees the new generation and also does not clear it. The new `undecodable` path does clear `busy`. This one does not.

```text
FAIL  busy clears when a missing file cancels an in-flight open — busy=1 error=unreadable
```

### A failed seek moves the clock and leaves the old frame

`seek()` stores `m_position` before ffmpeg has produced a frame. On failure the position stays and the picture does not.

```text
FAIL  a failed seek does not leave the clock ahead of the frame — pos=1 error=noframe frameChanged=0
```

Commit the position only when the frame arrives, or put it back if the grab fails.

## Controls detach from their data

Sliders and switches are ordinary bindings (`value: backend.brightness`, `checked: backend.grayscale`, and the video scrubber's `value: backend.position`). A drag writes the property and Qt removes the binding, so Reset and `G` update the backend and the label, not the control. After one drag of the scrubber, `,` and `.` move the clock and not the handle.

```text
FAIL  Reset moves the brightness slider back — slider=0.45 backend=1
FAIL  G/reset updates the grayscale switch after it was toggled — checked=1 backend=0
```

Use a `Binding` that is active only while the control is not pressed.

Hiding a screen changes which screen is selected. `selected` is an index into the filtered list, not an id. Disabling the phone while the HiDPI laptop is selected leaves the index at 3 and the selection jumps:

```text
FAIL  disabling another screen keeps the selection — before=laptop-hidpi after=desktop-fhd index=3
```

Remember the selected id.

## Huge images are measured at the decoded size

`mediaWidth` and `mediaHeight` are the file. Magnification, the upscale flag, the verdict, and the comparison pictures all use `m_media`, which `decodeSize()` may already have shrunk. The new test documents the shrink and does not check the scale:

```cpp
QCOMPARE(Backend::decodeSize(QSize(28561, 14778)), QSize(11874, 6144));
QCOMPARE(Backend::decodeSize(QSize(31493, 27018)), QSize(7162, 6144));
```

On a 6K screen, fit scale of that first file is `min(6016/28561, 3384/14778)` = 21%. Of the decoded bitmap it is `min(6016/11874, 3384/6144)` = 51%. The pixel view says "media at 51%". Vision's file-pixels-per-degree is about 2.4× too low, because it divides by the decoded scale.

Relative ranking of two screens can still be fair while both are larger than the proxy. It stops being fair when the 200-megapixel cap cuts a panorama below a screen: a 200000×2000 file becomes about 100000×1414, and Fill on the ultrawide (1440 px tall) is reported as upscaled (1440/1414) when the file is not (1440/2000).

`setScaledSize` is also only cheap for JPEG. A PNG that big still has to decode whole, then fails as `undecodable`.

Either run the scale, the verdict, and the comparison against the file's size, or say in the bar that the picture was reduced.

## Layout and copy

The settings popup still runs off the minimum window. At 800×520, Night light is the last full row and Grayscale is cut by the edge. The `Flickable` is there; the still shows no scrollbar.

![Settings menu clipped at 800×520](review/settings-clipped.png)

The error bar is overlaid at `toolbar.height`, which is where the video scrubber starts, so an error during a video covers the scrubber and the page's top margin then pushes the picture down by the bar's height as well. The text is hardcoded white on `theme.colors.red` (`#f7768e` in the fallback, about 2.7:1). Pick black or white the way `accentForeground` does.

![White text on a light red error bar](review/error-bar.png)

The `?` overlay fits at 800×520, including S and I. It still omits Esc, and Space is still only "show the selected screen pixel for pixel". In Compare, Space toggles the difference, which the README already says. V in the overlay is still "Fit, display and screen settings"; the button tip was updated to "Fit, distance and display settings".

![Shortcuts overlay, no Esc](review/shortcuts.png)

The swipe divider's glyph is `theme.background` on `theme.accent`, not `theme.accentForeground`. On the picture the handle is a pale circle with a faint `‹›`.

![Swipe handle](review/swipe-handle.png)

The grid is placed with `x: 28`. Mirroring does not move an explicit `x`, so Arabic keeps the inset on the left.

## Worth doing next

- Follow monitor changes, and time out the `hyprctl` query the way theme rounding already does.
- Pan the pixel view from the keyboard, and zoom on the wheel. Arrows already change screens, so a 6K frame at 100% can only be moved with the pointer.
- Follow `omarchy display text size`. Sizes are fixed at 11–24 px. Section labels also use `Font.AllUppercase`, which breaks a few languages (Turkish İ).
- Drop the comparison bitmaps when Compare closes. A 6K run holds three images up to 8192 on a side until the next compare or quit.
- Ship the other catalogs. Only `en.json` and `da.json` exist, and the desktop file only translates `Comment[da]`. It also has no `MimeType`, so it will not show in Open With despite `Exec=screenpare %f`.
- Rebuild portal errors on a language switch. Other errors go through `errorKind` and do update. `picker` shows `errorDetail`, already translated when the portal failed.
- `requestFile()` still builds a `QDBusInterface` on the GUI thread. Close already avoids that, because the constructor blocks on Introspect.
