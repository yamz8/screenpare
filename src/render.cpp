#include "render.h"

#include <QPainter>
#include <QtMath>
#include <algorithm>
#include <array>

bool Adjustments::neutral() const {
    return qFuzzyCompare(brightness, 1.0) && qFuzzyCompare(gamma, 2.2) && temperature == 6500 && !grayscale;
}

QRectF Render::placement(QSize media, QSize screen, FitMode mode) {
    if (media.isEmpty() || screen.isEmpty())
        return {};
    if (mode == FitMode::Stretch)
        return QRectF(0, 0, screen.width(), screen.height());
    const double sx = double(screen.width()) / media.width();
    const double sy = double(screen.height()) / media.height();
    const double s = mode == FitMode::Fit ? std::min(sx, sy) : std::max(sx, sy);
    const QSizeF size(media.width() * s, media.height() * s);
    return QRectF((screen.width() - size.width()) / 2, (screen.height() - size.height()) / 2, size.width(),
                  size.height());
}

double Render::magnification(QSize media, QSize screen, FitMode mode) {
    if (media.isEmpty() || screen.isEmpty())
        return 0;
    const double sx = double(screen.width()) / media.width();
    const double sy = double(screen.height()) / media.height();
    return mode == FitMode::Fit ? std::min(sx, sy) : std::max(sx, sy);
}

double Render::bars(QSize media, QSize screen) {
    const QRectF shown = placement(media, screen, FitMode::Fit);
    if (shown.isEmpty())
        return 0;
    return 1 - (shown.width() * shown.height()) / (double(screen.width()) * screen.height());
}

double Render::cropped(QSize media, QSize screen) {
    const QRectF shown = placement(media, screen, FitMode::Fill);
    if (shown.isEmpty())
        return 0;
    return 1 - (double(screen.width()) * screen.height()) / (shown.width() * shown.height());
}

void Render::whitePoint(int kelvin, double *red, double *green, double *blue) {
    // Tanner Helland's fit of the blackbody curve, normalized so 6500 K is
    // white. Good to a few percent between 1000 K and 10000 K, which is all a
    // night light needs.
    auto rgb = [](double k, double *r, double *g, double *b) {
        const double t = k / 100;
        *r = t <= 66 ? 255 : 329.698727446 * qPow(t - 60, -0.1332047592);
        *g = t <= 66 ? 99.4708025861 * qLn(t) - 161.1195681661 : 288.1221695283 * qPow(t - 60, -0.0755148492);
        *b = t >= 66 ? 255 : t <= 19 ? 0 : 138.5177312231 * qLn(t - 10) - 305.0447927307;
    };
    double r, g, b, wr, wg, wb;
    rgb(std::clamp(kelvin, 1000, 10000), &r, &g, &b);
    rgb(6500, &wr, &wg, &wb);
    *red = std::clamp(r / wr, 0.0, 1.0);
    *green = std::clamp(g / wg, 0.0, 1.0);
    *blue = std::clamp(b / wb, 0.0, 1.0);
}

void Render::adjust(QImage *image, const Adjustments &a) {
    if (a.neutral() || image->isNull())
        return;
    if (image->format() != QImage::Format_RGB32 && image->format() != QImage::Format_ARGB32)
        *image = image->convertToFormat(QImage::Format_RGB32);

    // A lookup table per channel. Content is encoded for a 2.2 display: the
    // light this display gives off is v^gamma, dimmed by the backlight and
    // tinted by the white point, then re-encoded for 2.2 so it reads right on
    // the screen it's being compared on. The neutral settings are the identity.
    double tint[3];
    whitePoint(a.temperature, &tint[0], &tint[1], &tint[2]);
    std::array<std::array<uchar, 256>, 3> lut;
    for (int c = 0; c < 3; ++c) {
        for (int v = 0; v < 256; ++v) {
            const double light = qPow(v / 255.0, a.gamma) * a.brightness * tint[c];
            lut[c][v] = uchar(qRound(255 * qPow(std::clamp(light, 0.0, 1.0), 1 / 2.2)));
        }
    }

    for (int y = 0; y < image->height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(image->scanLine(y));
        for (int x = 0; x < image->width(); ++x) {
            const QRgb p = line[x];
            int r = lut[0][qRed(p)], g = lut[1][qGreen(p)], b = lut[2][qBlue(p)];
            if (a.grayscale)
                r = g = b = qRound(0.2126 * r + 0.7152 * g + 0.0722 * b);
            line[x] = qRgba(r, g, b, qAlpha(p));
        }
    }
}

void Render::draw(QPainter *painter, const QImage &media, const QRectF &rect) {
    if (media.isNull() || rect.isEmpty())
        return;
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    const QSize size(qCeil(rect.width()), qCeil(rect.height()));
    if (size.width() < media.width() || size.height() < media.height())
        painter->drawImage(rect, media.scaled(size.boundedTo(media.size()).expandedTo(QSize(1, 1)),
                                              Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    else
        painter->drawImage(rect, media);
}

QImage Render::screen(const QImage &media, QSize size, FitMode mode, const Adjustments &a) {
    if (size.isEmpty())
        return {};
    QImage out(size, QImage::Format_RGB32);
    out.fill(Qt::black);
    if (!media.isNull()) {
        QPainter painter(&out);
        draw(&painter, media, placement(media.size(), size, mode));
    }
    adjust(&out, a);
    return out;
}
