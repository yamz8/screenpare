# Screenpare

![Screenpare swiping between a 6K display and a laptop on a mountain ridge: sharp on the 6K side, the laptop's pixels showing as squares on the other, under the verdict that the laptop looks 91% as sharp from 50 cm](docs/screenshot.png)

See one image or video on many screens at once: a phone, a tablet, laptops, monitors, an ultrawide and a television, plus the screen you're on. Each screen shows the media at its own resolution and shape, fitted, filled or stretched. Underneath it says how dense the screen is, what its desktop scaling makes it look like, how far the media is scaled (upscaled is flagged), and how much is lost to bars or cropping.

- **Pixel for pixel.** Space opens the selected screen at its real resolution, one screen pixel per pixel of your display, so you can see how soft an upscale really gets. Left and right move between screens.
- **Compare two screens.** A file opens here; Esc shows every screen, and C from there puts the selected screen next to a reference, a 6K display unless you pick another. On top it says whether you'd see the difference: how sharp the other screen looks next to the reference, each from its usual viewing distance (a phone 30 cm away, a laptop 50, a 27″ monitor 65, a television 250; change them under the settings button), in pixels per degree of your view, up to the 60 that 20/20 eyes see, and from how far away the two look the same. Below, both are lined up pixel for pixel at the reference's resolution and scroll together, the other screen's pixels shown as the squares they are. It opens on where it differs (D shows the picture instead): the stars, edges and textures it hasn't the pixels for (a photo's grain doesn't count), what its shape crops off, and what its brightness and color settings change. W goes to where it differs most, at 100%, and pressed again to the next of up to five such spots; X there flickers between the two pictures in place, twice a second, so what changes shows up as movement, which the eye catches at once, and S swipes: one picture across the window, the reference's left of a divider you drag and the other screen's right of it. In Compare, the display settings act only on the screen compared with, so the reference stays the file as it was made.
- **True physical size.** T draws every screen at its real size relative to the others, from ppi and diagonal.
- **Display settings.** Brightness (a dimmed backlight), display gamma, a night-light white point, and grayscale, applied to every screen.
- **Videos.** A video is shown one frame at a time, grabbed with ffmpeg. Step through it with `,` `.` and `<` `>`, or the slider.

Screenpare never changes the file it opens.

![A file opens in Compare; Esc shows every screen; a 1080p desktop monitor compared with the 6K looks 63% as sharp; W goes to where it differs most, X flickers, S swipes](docs/demo.gif)

## Shortcuts

| Key | Action |
| --- | --- |
| `O` | Open an image or a video (or drop one on the window) |
| `←` `→` | Select the previous or next screen; in Compare, the screen compared with |
| `Space` / `Enter` | Show the selected screen pixel for pixel, or go back |
| `C` | Compare the selected screen with the reference, or go back |
| `D` | In Compare, switch between the difference and the picture (`Space` too) |
| `W` | In Compare, go to where it differs most, then the next |
| `S` | In Compare, swipe a divider between the two screens |
| `X` | In Compare, flicker between the two screens' pictures in place |
| `V` | Fit, display and screen settings (or the ⚙ button) |
| `H` | Hide or show the top bar |
| `Esc` | Show every screen |
| `+` `−` | Bigger or smaller screens; zoom in the pixel view and Compare |
| `1` `0` | Zoom to 100%, or to fit the window |
| `F` | Fit, fill or stretch |
| `T` | True physical size on or off |
| `G` | Grayscale on or off |
| `R` | Reset brightness, gamma and night light |
| `,` `.` | A second back or forward in a video |
| `<` `>` | Ten seconds back or forward in a video |
| `?` | Show or hide the shortcuts |
| `Q` | Quit |

## Build

```sh
git clone https://github.com/yamz8/screenpare && cd screenpare
bin/build                              # into build/
bin/test                               # builds, then runs the tests offscreen
cmake --install build --prefix ~/.local  # into the app launcher
```

Needs Qt 6 (base, declarative, svg, wayland), CMake, and ffmpeg for videos and the tests.

## License

MIT. `src/portalfilepicker.{h,cpp}` is adapted from [Omacut](https://github.com/omacom/omacut).

The photo in the screenshot and the demo is by [Marek Piwnicki](https://unsplash.com/@marekpiwnicki) on [Unsplash](https://unsplash.com/photos/snow-covered-mountain-under-blue-sky-during-daytime-DgdJ_0us5SE), used under the [Unsplash License](https://unsplash.com/license).
