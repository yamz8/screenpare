#include "compare.h"

#include <QPainter>
#include <algorithm>
#include <cstdlib>

QImage Compare::onMedia(const QImage &media, QSize screenSize, FitMode mode, const Adjustments &adjust,
                        QSize canvas) {
    QImage out(canvas, QImage::Format_ARGB32_Premultiplied);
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

QImage Compare::shrinkDifference(const QImage &difference, QSize size) {
    size = size.boundedTo(difference.size()).expandedTo(QSize(1, 1));
    if (difference.isNull() || size == difference.size())
        return difference;
    // How much a difference pixel says: gray is unchanged, red outranks
    // yellow, and what only one screen shows outranks both.
    auto rank = [](QRgb p) {
        if (qRed(p) == qGreen(p) && qGreen(p) == qBlue(p))
            return -1;
        if (qBlue(p) > 150)
            return 1000;
        return 255 - qGreen(p);
    };
    QImage out(size, QImage::Format_RGB32);
    for (int oy = 0; oy < size.height(); ++oy) {
        const int y0 = int(qint64(oy) * difference.height() / size.height());
        const int y1 = std::max(y0 + 1, int(qint64(oy + 1) * difference.height() / size.height()));
        auto *line = reinterpret_cast<QRgb *>(out.scanLine(oy));
        for (int ox = 0; ox < size.width(); ++ox) {
            const int x0 = int(qint64(ox) * difference.width() / size.width());
            const int x1 = std::max(x0 + 1, int(qint64(ox + 1) * difference.width() / size.width()));
            QRgb best = 0;
            int bestRank = -1;
            qint64 gray = 0, count = 0;
            for (int y = y0; y < y1; ++y) {
                const auto *src = reinterpret_cast<const QRgb *>(difference.constScanLine(y));
                for (int x = x0; x < x1; ++x) {
                    const int r = rank(src[x]);
                    if (r > bestRank) {
                        bestRank = r;
                        best = src[x];
                    }
                    gray += qRed(src[x]);
                    ++count;
                }
            }
            if (bestRank < 0) {
                const int g = int(gray / std::max<qint64>(1, count));
                best = qRgb(g, g, g);
            }
            line[ox] = best;
        }
    }
    return out;
}

double Compare::fineDetail(const QImage &picture, const QImage &mask) {
    // Light, not color: detail is where brightness changes. The weights are
    // Rec. 709's, in eighths.
    auto light = [](QRgb p) { return (2 * qRed(p) + 5 * qGreen(p) + qBlue(p)) / 8; };
    // Every other row is as good a sample as all of them, at half the cost.
    qint64 sum = 0;
    for (int y = 1; y + 1 < picture.height(); y += 2) {
        const auto *up = reinterpret_cast<const QRgb *>(picture.constScanLine(y - 1));
        const auto *row = reinterpret_cast<const QRgb *>(picture.constScanLine(y));
        const auto *down = reinterpret_cast<const QRgb *>(picture.constScanLine(y + 1));
        const auto *m = reinterpret_cast<const QRgb *>(mask.constScanLine(y));
        for (int x = 1; x + 1 < picture.width(); ++x) {
            // Only inside what both show: an edge against what one of them
            // doesn't show is not detail.
            if ((qAlpha(m[x - 1]) & qAlpha(m[x + 1]) & qAlpha(up[x]) & qAlpha(down[x]) & qAlpha(row[x - 1])
                 & qAlpha(row[x + 1])) != 255)
                continue;
            sum += std::abs(4 * light(row[x]) - light(row[x - 1]) - light(row[x + 1]) - light(up[x]) - light(down[x]));
        }
    }
    return double(sum);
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

    // Detail kept is about pixels alone, so it's measured with the other
    // screen's settings neutral: a dim screen still has its pixels.
    const QImage sharpness = adjust.neutral() ? c.target : onMedia(media, target.pixels(), mode, Adjustments(), canvas);
    const double referenceDetail = fineDetail(c.reference, sharpness);
    c.kept = referenceDetail > 0 ? std::clamp(fineDetail(sharpness, c.reference) / referenceDetail, 0.0, 1.0) : 1;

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
