# Screenpare

![Screenpare showing one test pattern on nine screens](docs/screenshot.png)

See one image or video on many screens at once: a phone, a tablet, laptops, monitors, an ultrawide and a television, plus the screen you're on. Each screen shows the media at its own resolution and shape, fitted, filled or stretched. Underneath it says how dense the screen is, what its desktop scaling makes it look like, how far the media is scaled (upscaled is flagged), and how much is lost to bars or cropping.

- **Pixel for pixel.** Space opens the selected screen at its real resolution, one screen pixel per pixel of your display, so you can see how soft an upscale really gets. Left and right move between screens.
- **True physical size.** T draws every screen at its real size relative to the others, from ppi and diagonal.
- **Display settings.** Brightness (a dimmed backlight), display gamma, a night-light white point, and grayscale, applied to every screen.
- **Videos.** A video is shown one frame at a time, grabbed with ffmpeg. Step through it with `,` `.` and `<` `>`, or the slider.

Screenpare never changes the file it opens.

## Shortcuts

| Key | Action |
| --- | --- |
| `O` | Open an image or a video (or drop one on the window) |
| `←` `→` | Select the previous or next screen |
| `Space` / `Enter` | Show the selected screen pixel for pixel, or go back |
| `Esc` | Back to every screen |
| `+` `−` | Bigger or smaller screens; zoom in the pixel view |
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
bin/build                              # into build/
bin/test                               # builds, then runs the tests offscreen
cmake --install build --prefix ~/.local  # into the app launcher
```

Needs Qt 6 (base, declarative, svg, wayland), CMake, and ffmpeg for videos and the tests.

## License

MIT. `src/portalfilepicker.{h,cpp}` is adapted from [Omacut](https://github.com/omacom/omacut).
