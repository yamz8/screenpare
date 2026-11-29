# Screenpare

![Screenpare comparing a 6K picture with a laptop screen, with the detail the laptop loses in red](docs/screenshot.png)

See one image or video on many screens at once: a phone, a tablet, laptops, monitors, an ultrawide and a television, plus the screen you're on. Each screen shows the media at its own resolution and shape, fitted, filled or stretched. Underneath it says how dense the screen is, what its desktop scaling makes it look like, how far the media is scaled (upscaled is flagged), and how much is lost to bars or cropping.

- **Pixel for pixel.** Space opens the selected screen at its real resolution, one screen pixel per pixel of your display, so you can see how soft an upscale really gets. Left and right move between screens.
- **Compare two screens.** A file opens here; Esc shows every screen, and C from there puts the selected screen next to a reference, a 6K display unless you pick another, both lined up pixel for pixel at the reference's resolution and scrolling together. It opens on where the other screen differs (D shows the picture instead): detail it hasn't the pixels for, what its shape crops off, and what its brightness and color settings change, and a score for how much of the file's fine detail it keeps (100% when the file has no more detail than that screen can show). In Compare, the display settings act only on the screen compared with, so the reference stays the file as it was made.
- **True physical size.** T draws every screen at its real size relative to the others, from ppi and diagonal.
- **Display settings.** Brightness (a dimmed backlight), display gamma, a night-light white point, and grayscale, applied to every screen.
- **Videos.** A video is shown one frame at a time, grabbed with ffmpeg. Step through it with `,` `.` and `<` `>`, or the slider.

Screenpare never changes the file it opens.

## Shortcuts

| Key | Action |
| --- | --- |
| `O` | Open an image or a video (or drop one on the window) |
| `←` `→` | Select the previous or next screen; in Compare, the screen compared with |
| `Space` / `Enter` | Show the selected screen pixel for pixel, or go back |
| `C` | Compare the selected screen with the reference, or go back |
| `D` | In Compare, switch between the difference and the picture (`Space` too) |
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
