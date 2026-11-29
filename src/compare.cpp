#include "compare.h"

#include <QPainter>
#include <algorithm>
#include <cstdlib>

QImage Compare::onMedia(const QImage &media, QSize screenSize, FitMode mode, const Adjustments &adjust,
                        QSize canvas) {
    QImage out(canvas, QImage::Format_ARGB32);
    out.fill(Qt::transparent);
    const QRectF placed = Render::placement(media.size(), screenSize, mode);
    const QRectF visible = placed.intersected(QRectF(QPointF(0, 0), QSizeF(screenSize)));
    if (visible.isEmpty() || canvas.isEmpty())
        return out;

    // Only the part of the screen the media lands on is rendered, so a phone
    // turned against a wide video doesn't render all of its bars.
    const QRect area = visible.toAlignedRect();
    QImage shown(area.size(), QImage::Format_RGB32);
    shown.fill(Qt::black);
    {
        QPainter painter(&shown);
        painter.translate(-area.topLeft());
        Render::draw(&painter, media, placed);
    }
    Render::adjust(&shown, adjust);

    // Back onto the media: the screen's pixels stretched to cover what they
    // showed of it, as that screen's own scaler would blow them up.
    const double sx = canvas.width() / placed.width(), sy = canvas.height() / placed.height();
    const QRectF target((area.x() - placed.x()) * sx, (area.y() - placed.y()) * sy, area.width() * sx,
                        area.height() * sy);
    QPainter painter(&out);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(target, shown);
    return out;
}

Comparison Compare::run(const QImage &media, const ScreenPreset &reference, const ScreenPreset &target,
                        FitMode mode, const Adjustments &adjust) {
    Comparison c;
    if (media.isNull() || reference.pixels().isEmpty() || target.pixels().isEmpty())
        return c;

    // The canvas is the media at the size the reference shows it.
    QSizeF size = Render::placement(media.size(), reference.pixels(), mode).size();
    if (std::max(size.width(), size.height()) > MaxSide)
        size.scale(MaxSide, MaxSide, Qt::KeepAspectRatio);
    const QSize canvas = size.toSize().expandedTo(QSize(1, 1));

    c.reference = onMedia(media, reference.pixels(), mode, Adjustments(), canvas);
    c.target = onMedia(media, target.pixels(), mode, adjust, canvas);

    const QRectF r = Render::placement(media.size(), reference.pixels(), mode);
    const QRectF t = Render::placement(media.size(), target.pixels(), mode);
    c.detail = (t.width() * t.height()) / (r.width() * r.height());

    c.difference = QImage(canvas, QImage::Format_RGB32);
    qint64 shown = 0, differs = 0, onlyReference = 0, onlyTarget = 0, onReference = 0, onTarget = 0;
    for (int y = 0; y < canvas.height(); ++y) {
        const auto *a = reinterpret_cast<const QRgb *>(c.reference.constScanLine(y));
        const auto *b = reinterpret_cast<const QRgb *>(c.target.constScanLine(y));
        auto *out = reinterpret_cast<QRgb *>(c.difference.scanLine(y));
        for (int x = 0; x < canvas.width(); ++x) {
            const bool inA = qAlpha(a[x]) > 127, inB = qAlpha(b[x]) > 127;
            onReference += inA;
            onTarget += inB;
            if (!inA && !inB) {
                out[x] = qRgb(0, 0, 0);
                continue;
            }
            ++shown;
            if (inA != inB) {
                ++differs;
                ++(inA ? onlyReference : onlyTarget);
                out[x] = qRgb(230, 40, 220);
                continue;
            }
            // Premultiplied edges aside, both are opaque here.
            const int d = std::max({std::abs(qRed(a[x]) - qRed(b[x])), std::abs(qGreen(a[x]) - qGreen(b[x])),
                                    std::abs(qBlue(a[x]) - qBlue(b[x]))});
            if (d <= Threshold) {
                const int gray = qGray(a[x]) * 35 / 100;
                out[x] = qRgb(gray, gray, gray);
                continue;
            }
            ++differs;
            // Yellow for a small change, red for a large one.
            const double heat = std::clamp((d - Threshold) / 80.0, 0.0, 1.0);
            out[x] = qRgb(255, int(220 - 180 * heat), int(40 - 20 * heat));
        }
    }
    c.differs = shown > 0 ? double(differs) / shown : 0;
    c.onlyReference = onReference > 0 ? double(onlyReference) / onReference : 0;
    c.onlyTarget = onTarget > 0 ? double(onlyTarget) / onTarget : 0;
    return c;
}
