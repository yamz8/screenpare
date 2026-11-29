#pragma once

#include <QSize>

#include "render.h"
#include "screens.h"

// How sharp the media looks to the eye: in pixels per degree of view, the
// least of what the eye resolves, what the screen gives from where it's
// looked at, and what the file gives on that screen.
struct Sight {
    // The screen's pixels per degree of view, from its viewing distance.
    double screen = 0;
    // The file's pixels per degree, as that screen shows it: the screen's,
    // over how far it blows the file up.
    double media = 0;
    // What the eye gets: the least of Eye, screen and media.
    double sharpness = 0;
    // How wide the picture looks, in degrees of view.
    double width = 0;
    // What holds sharpness back: the eye, the screen or the file.
    enum Limit { ByEye, ByScreen, ByFile } limit = ByEye;
};

// How one screen compares with the reference, to the eye.
struct Verdict {
    Sight reference;
    Sight target;
    // target.sharpness over reference.sharpness.
    double ratio = 1;
    // Within 5% either way, nobody tells them apart.
    enum Kind { Same, Softer, Sharper } kind = Same;
    // For Softer: the distance in cm from which the target looks as sharp.
    double sameFrom = 0;
};

namespace Vision {

// 20/20 vision resolves one arcminute: 60 pixels per degree. Past that, more
// pixels can't be seen.
constexpr double Eye = 60;
// Sharpness within this share of each other looks the same.
constexpr double Same = 0.05;

// A screen's pixels per degree of view at ppi, from distance cm away.
double pixelsPerDegree(double ppi, double distance);
// The distance in cm from which a screen at ppi gives ppd pixels per degree.
double distanceFor(double ppi, double ppd);

Sight see(QSize media, const ScreenPreset &screen, FitMode mode);
Verdict judge(QSize media, const ScreenPreset &reference, const ScreenPreset &target, FitMode mode);

} // namespace Vision
