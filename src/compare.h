#pragma once

#include <QImage>

#include "render.h"
#include "screens.h"

// One file on two screens, side by side and pixel for pixel. Both screens'
// pictures are mapped back onto the media, at the reference screen's pixels,
// so they line up and can be told apart pixel by pixel.
struct Comparison {
    // The media as each screen shows it, the same size: the reference's own
    // pixels, and the other screen's scaled up to them. Transparent where that
    // screen doesn't show the media.
    QImage reference;
    QImage target;
    // Where the two differ: the reference dimmed to gray, with every pixel
    // that changed painted from yellow (a little) to red (a lot), and what
    // only one of them shows in magenta.
    QImage difference;
    // The share of the picture that differs, 0 to 1.
    double differs = 0;
    // How many pixels the other screen spends on the media, against the
    // reference; above 1 when it has more.
    double detail = 0;
    // How much of the reference's fine detail (edges, texture, the finest
    // lines) the other screen keeps where both show the picture, 0 to 1,
    // whatever its brightness and color settings do.
    double kept = 1;
    // The share of the reference's picture the other screen doesn't show, and
    // the other way round (different shapes crop differently).
    double onlyReference = 0;
    double onlyTarget = 0;
};

namespace Compare {

// A pixel differs when a channel changed by more than this, out of 255:
// about the smallest step anyone sees on a good screen.
constexpr int Threshold = 10;
// The long side of the comparison at most, so an 8K reference stays fast.
constexpr int MaxSide = 8192;

// The difference shrunk to size, keeping in each block of pixels the
// strongest change in it, so a one-pixel line still shows zoomed out where
// averaging would fade it to gray.
QImage shrinkDifference(const QImage &difference, QSize size);

// The fine detail in a picture: how much each pixel stands out from its four
// neighbours, summed over the pixels where mask (and picture) is opaque.
double fineDetail(const QImage &picture, const QImage &mask);

// The media as a screen shows it, mapped back onto a canvas of canvasSize
// that covers the whole media.
QImage onMedia(const QImage &media, QSize screenSize, FitMode mode, const Adjustments &adjust, QSize canvasSize);

// The reference is shown as the file was made; the adjustments are what the
// other screen does to it.
Comparison run(const QImage &media, const ScreenPreset &reference, const ScreenPreset &target, FitMode mode,
               const Adjustments &adjust);

} // namespace Compare
