#pragma once

#include <QImage>
#include <QList>
#include <QPointF>

#include <vector>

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
    // Where the two differ: the reference dimmed to gray, with every patch
    // that looks different painted from yellow (a little) to red (a lot), and
    // what only one of them shows in magenta.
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
    // How different each Compare::Block of pixels looks, row by row, blocks
    // across: -1 where it doesn't (or only one screen shows it), else 0 (just)
    // to 1 (wholly).
    std::vector<float> heat;
    int blocksAcross = 0;
};

namespace Compare {

// A patch of pixels differs when its average color moved by more than this
// in a channel, out of 255: about the smallest step anyone sees on a good
// screen.
constexpr int Threshold = 10;
// Or when its structure (SSIM: light, contrast and shape together) fell
// below 1 by more than this. On a night photo, 0.1 still caught grain;
// 0.15 leaves it and keeps the stars, star trails and ridges a screen loses.
constexpr double Dissimilar = 0.15;
// The difference is judged per Block of pixels, from it and the eight
// blocks around it.
constexpr int Block = 4;
// The long side of the comparison at most, so an 8K reference stays fast.
constexpr int MaxSide = 8192;

// The difference shrunk to size: each block of pixels takes the color of its
// changes as strongly as the share of it they cover, so a block with one
// changed pixel doesn't look as changed as a wholly changed one, though a
// thin line still shows.
QImage shrinkDifference(const QImage &difference, QSize size);

// The fine detail in a picture: how much each pixel stands out from its four
// neighbours, summed over the pixels where mask (and picture) is opaque.
double fineDetail(const QImage &picture, const QImage &mask);

// The media as a screen shows it, mapped back onto a canvas of canvasSize
// that covers the whole media.
// Enlarged, the screen's pixels stay hard-edged squares unless smooth.
QImage onMedia(const QImage &media, QSize screenSize, FitMode mode, const Adjustments &adjust, QSize canvasSize,
               bool smooth);

// Where the picture differs most, for a view of window pixels (the
// reference's): the middles of up to count windows, worst first, none of
// them overlapping another, as fractions of the picture across and down.
// What only one screen shows doesn't count; its edge is plain to see.
QList<QPointF> worstSpots(const Comparison &c, QSize window, int count = 5);

// The reference is shown as the file was made; the adjustments are what the
// other screen does to it.
Comparison run(const QImage &media, const ScreenPreset &reference, const ScreenPreset &target, FitMode mode,
               const Adjustments &adjust);

} // namespace Compare
