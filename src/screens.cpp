#include "screens.h"

#include <QtMath>
#include <cmath>

double ScreenPreset::ppi() const {
    const double pixels = qSqrt(double(width) * width + double(height) * height);
    return diagonal > 0 ? pixels / diagonal : 96;
}

QSizeF ScreenPreset::physical() const {
    const double density = ppi();
    return {width / density, height / density};
}

QSize ScreenPreset::logical() const {
    const double s = scale > 0 ? scale : 1;
    return {qRound(width / s), qRound(height / s)};
}

double ScreenPreset::viewingDistance() const {
    return distance > 0 ? distance : Screens::typicalDistance(diagonal);
}

double Screens::typicalDistance(double diagonal) {
    if (diagonal <= 0)
        return 60;
    if (diagonal <= 7)
        return 30;
    if (diagonal <= 12)
        return 40;
    if (diagonal <= 17)
        return 50;
    if (diagonal <= 25)
        return 60;
    if (diagonal <= 30)
        return 65;
    if (diagonal <= 33)
        return 70;
    if (diagonal <= 40)
        return 75;
    // A television: about 1.8 times its diagonal (4.5 cm an inch), so a 55″
    // is watched from 250 cm, rounded to 10 cm.
    return std::round(diagonal * 4.5 / 10) * 10;
}

QList<ScreenPreset> Screens::builtIn() {
    // The names here are English; the window shows each by its id in the
    // Omarchy language, so a language switch needs nothing from C++.
    return {
        {"phone", "Phone", 1179, 2556, 6.1, 3},
        {"tablet", "Tablet", 2388, 1668, 11, 2},
        {"laptop-fhd", "Laptop", 1920, 1200, 14, 1.25},
        {"laptop-hidpi", "HiDPI laptop", 2880, 1800, 14, 2},
        {"desktop-fhd", "Desktop monitor", 1920, 1080, 24, 1},
        {"desktop-qhd", "QHD monitor", 2560, 1440, 27, 1},
        {"desktop-4k", "4K monitor", 3840, 2160, 27, 1.5},
        {"6k", "6K display", 6016, 3384, 32, 2},
        {"ultrawide", "Ultrawide", 3440, 1440, 34, 1},
        {"tv", "Television", 3840, 2160, 55, 2},
    };
}
