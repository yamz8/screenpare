#pragma once

#include <QImage>
#include <QRectF>
#include <QSize>

class QPainter;

// How media that doesn't share the screen's shape is placed on it.
enum class FitMode {
    Fit,     // all of it, with bars
    Fill,    // the whole screen, cropping the overflow
    Stretch, // the whole screen, distorted
};

// What the screen itself does to the picture.
struct Adjustments {
    double brightness = 1;     // 0.2 to 1: a dimmed backlight
    double gamma = 2.2;        // the display's gamma; content is made for 2.2
    int temperature = 6500;    // white point in kelvin; lower is warmer
    bool grayscale = false;

    bool neutral() const;
};

namespace Render {

// Where media of mediaSize lands on a screen of screenSize, in the screen's
// pixels. With Fill it is larger than the screen.
QRectF placement(QSize mediaSize, QSize screenSize, FitMode mode);

// How many screen pixels one media pixel becomes, along the media's wider
// axis (the larger factor with Stretch). Above 1 means the media is upscaled.
double magnification(QSize mediaSize, QSize screenSize, FitMode mode);

// The share of the screen (Fit) or of the media (Fill) that is lost, 0 to 1.
double bars(QSize mediaSize, QSize screenSize);
double cropped(QSize mediaSize, QSize screenSize);

// Red, green and blue multipliers for a white point, 6500 K being neutral.
void whitePoint(int kelvin, double *red, double *green, double *blue);

// Draws media into rect, averaging its pixels down when it shrinks, as a
// real scaler does: plain bilinear sampling skips pixels and shimmers.
void draw(QPainter *painter, const QImage &media, const QRectF &rect);

// The picture as the screen shows it: media placed on a black screen of
// screenSize, then the screen's adjustments applied.
QImage screen(const QImage &media, QSize screenSize, FitMode mode, const Adjustments &adjust);

// Applies the adjustments in place.
void adjust(QImage *image, const Adjustments &adjust);

} // namespace Render
