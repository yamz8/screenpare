#include "screens.h"

#include <QtMath>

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
