#pragma once

#include <QList>
#include <QSize>
#include <QSizeF>
#include <QString>

// A screen the media is compared on: its pixels, its physical size, and the
// scale its desktop runs at.
struct ScreenPreset {
    QString id;
    QString name;
    int width = 0;
    int height = 0;
    // Diagonal in inches. Zero when unknown, which assumes a 96 ppi screen.
    double diagonal = 0;
    double scale = 1;
    bool enabled = true;

    QSize pixels() const { return {width, height}; }
    // Pixels per inch along the diagonal.
    double ppi() const;
    // Width and height in inches.
    QSizeF physical() const;
    // What the desktop lays out at, in logical pixels.
    QSize logical() const;
};

namespace Screens {

// The built-in presets, from a phone to a television.
QList<ScreenPreset> builtIn();

} // namespace Screens
