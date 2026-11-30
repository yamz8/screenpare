#include "compare.h"

#include <QPainter>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace {

// The media as a screen shows it, mapped back onto a canvas that covers the
// whole media, once for each entry of smooth: enlarged, the screen's pixels
// stay hard-edged squares unless smooth; shrunk, they're always averaged, or
// they'd shimmer. The screen is rendered once, however many are asked for.
QList<QImage> mapped(const QImage &media, QSize screenSize, FitMode mode, const Adjustments &adjust, QSize canvas,
                     const QList<bool> &smooth) {
    QList<QImage> outs;
    for (qsizetype i = 0; i < smooth.size(); ++i) {
        outs.append(QImage(canvas, QImage::Format_ARGB32_Premultiplied));
        outs.last().fill(Qt::transparent);
    }
    const QRectF placed = Render::placement(media.size(), screenSize, mode);
    const QRectF visible = placed.intersected(QRectF(QPointF(0, 0), QSizeF(screenSize)));
    if (visible.isEmpty() || canvas.isEmpty())
        return outs;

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
    // showed of it.
    const double sx = canvas.width() / placed.width(), sy = canvas.height() / placed.height();
    const QRectF target((area.x() - placed.x()) * sx, (area.y() - placed.y()) * sy, area.width() * sx,
                        area.height() * sy);
    for (qsizetype i = 0; i < smooth.size(); ++i) {
        QPainter painter(&outs[i]);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, smooth[i] || sx < 1 || sy < 1);
        painter.drawImage(target, shown);
    }
    return outs;
}

} // namespace

QImage Compare::onMedia(const QImage &media, QSize screenSize, FitMode mode, const Adjustments &adjust,
                        QSize canvas, bool smooth) {
    return mapped(media, screenSize, mode, adjust, canvas, {smooth}).first();
}

QImage Compare::shrinkDifference(const QImage &difference, QSize size) {
    size = size.boundedTo(difference.size()).expandedTo(QSize(1, 1));
    if (difference.isNull() || size == difference.size())
        return difference;
    // Gray is unchanged; anything with color is a change.
    auto changed = [](QRgb p) { return !(qRed(p) == qGreen(p) && qGreen(p) == qBlue(p)); };
    QImage out(size, QImage::Format_RGB32);
    for (int oy = 0; oy < size.height(); ++oy) {
        const int y0 = int(qint64(oy) * difference.height() / size.height());
        const int y1 = std::max(y0 + 1, int(qint64(oy + 1) * difference.height() / size.height()));
        auto *line = reinterpret_cast<QRgb *>(out.scanLine(oy));
        for (int ox = 0; ox < size.width(); ++ox) {
            const int x0 = int(qint64(ox) * difference.width() / size.width());
            const int x1 = std::max(x0 + 1, int(qint64(ox + 1) * difference.width() / size.width()));
            qint64 gray = 0, still = 0, r = 0, g = 0, b = 0, hot = 0;
            for (int y = y0; y < y1; ++y) {
                const auto *src = reinterpret_cast<const QRgb *>(difference.constScanLine(y));
                for (int x = x0; x < x1; ++x) {
                    if (changed(src[x])) {
                        r += qRed(src[x]), g += qGreen(src[x]), b += qBlue(src[x]);
                        ++hot;
                    } else {
                        gray += qRed(src[x]);
                        ++still;
                    }
                }
            }
            const int base = still > 0 ? int(gray / still) : 0;
            if (hot == 0) {
                line[ox] = qRgb(base, base, base);
                continue;
            }
            // The changes' average color, as strong as the share of the block
            // they cover, though a thin line still shows: the square root
            // lifts one changed pixel in eight to over a third.
            const double share = std::sqrt(double(hot) / (hot + still));
            auto mix = [&](qint64 sum) { return int(base + (sum / hot - base) * share); };
            line[ox] = qRgb(mix(r), mix(g), mix(b));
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

    c.reference = onMedia(media, reference.pixels(), mode, Adjustments(), canvas, true);
    // What's looked at is the other screen's pixels as they are, each a
    // hard-edged square. What's measured is what they hold, so they're
    // smoothed back the way the reference smooths a smaller file: otherwise
    // the squares' own edges would count as detail and as difference.
    const QList<QImage> both = mapped(media, target.pixels(), mode, adjust, canvas, {false, true});
    c.target = both[0];
    const QImage &measured = both[1];

    // Detail kept is about pixels alone, so it's measured with the other
    // screen's settings neutral: a dim screen still has its pixels.
    const QImage sharpness =
        adjust.neutral() ? measured : onMedia(media, target.pixels(), mode, Adjustments(), canvas, true);
    const double referenceDetail = fineDetail(c.reference, sharpness);
    c.kept = referenceDetail > 0 ? std::clamp(fineDetail(sharpness, c.reference) / referenceDetail, 0.0, 1.0) : 1;

    const QRectF r = Render::placement(media.size(), reference.pixels(), mode);
    const QRectF t = Render::placement(media.size(), target.pixels(), mode);
    c.detail = (t.width() * t.height()) / (r.width() * r.height());

    // How different each Block of pixels looks, judged from it and the
    // blocks around it: -1 when it doesn't, else 0 (just) to 1 (wholly).
    // Each block's sums are taken once, and a window adds up three rows of
    // three, so every pixel is read once however wide the window.
    const int W = canvas.width(), H = canvas.height();
    const int blocksX = (W + Block - 1) / Block, blocksY = (H + Block - 1) / Block;
    std::vector<float> heat(size_t(blocksX) * blocksY, -1);
    auto light = [](QRgb p) { return 0.2126f * qRed(p) + 0.7152f * qGreen(p) + 0.0722f * qBlue(p); };
    // SSIM's constants, for 8-bit light. C1 is the usual (0.01 * 255)²; C2 is
    // (0.08 * 255)², not the usual 0.03: with 0.03, a photo's grain smoothed
    // away (contrast 9 out of 255 down to 3) counted as more change than a
    // mountain ridge's real edges going soft (20 down to 12). Contrast this
    // faint weighs less, so grain reads as a little different, not wholly.
    constexpr double C1 = 6.5025, C2 = 416.16;
    // Light and its squares, and color, over the pixels both screens show.
    struct Sums {
        float n = 0, a = 0, b = 0, aa = 0, bb = 0, ab = 0, ra = 0, ga = 0, ba = 0, rb = 0, gb = 0, bb2 = 0;
        void add(const Sums &o) {
            n += o.n, a += o.a, b += o.b, aa += o.aa, bb += o.bb, ab += o.ab;
            ra += o.ra, ga += o.ga, ba += o.ba, rb += o.rb, gb += o.gb, bb2 += o.bb2;
        }
    };
    auto blockRow = [&](int by, std::vector<Sums> &row) {
        std::fill(row.begin(), row.end(), Sums());
        if (by < 0 || by >= blocksY)
            return;
        for (int y = by * Block; y < std::min(H, by * Block + Block); ++y) {
            const auto *a = reinterpret_cast<const QRgb *>(c.reference.constScanLine(y));
            const auto *b = reinterpret_cast<const QRgb *>(measured.constScanLine(y));
            for (int x = 0; x < W; ++x) {
                if (qAlpha(a[x]) <= 127 || qAlpha(b[x]) <= 127)
                    continue;
                Sums &s = row[x / Block];
                const float la = light(a[x]), lb = light(b[x]);
                s.n += 1, s.a += la, s.b += lb, s.aa += la * la, s.bb += lb * lb, s.ab += la * lb;
                s.ra += qRed(a[x]), s.ga += qGreen(a[x]), s.ba += qBlue(a[x]);
                s.rb += qRed(b[x]), s.gb += qGreen(b[x]), s.bb2 += qBlue(b[x]);
            }
        }
    };
    std::vector<Sums> above(blocksX), here(blocksX), below(blocksX);
    blockRow(0, here);
    for (int by = 0; by < blocksY; ++by) {
        blockRow(by + 1, below);
        for (int bx = 0; bx < blocksX; ++bx) {
            if (here[bx].n < 1)
                continue;
            Sums w;
            for (const auto *row : {&above, &here, &below})
                for (int i = std::max(0, bx - 1); i <= std::min(blocksX - 1, bx + 1); ++i)
                    w.add((*row)[i]);
            const double n = w.n, ma = w.a / n, mb = w.b / n;
            const double va = std::max(0.0, w.aa / n - ma * ma), vb = std::max(0.0, w.bb / n - mb * mb);
            const double cov = w.ab / n - ma * mb;
            const double ssim = ((2 * ma * mb + C1) * (2 * cov + C2)) / ((ma * ma + mb * mb + C1) * (va + vb + C2));
            // Structure, and color too: grayscale or a night light keeps every
            // edge but changes every pixel. Averaged, so grain doesn't count.
            const Sums &o = here[bx];
            const double color =
                std::max({std::abs(o.ra - o.rb), std::abs(o.ga - o.gb), std::abs(o.ba - o.bb2)}) / o.n;
            const double lost = 1 - ssim;
            if (lost <= Dissimilar && color <= Threshold)
                continue;
            heat[size_t(by) * blocksX + bx] =
                float(std::max(std::clamp((lost - Dissimilar) / (0.5 - Dissimilar), 0.0, 1.0),
                               std::clamp((color - Threshold) / 80.0, 0.0, 1.0)));
        }
        std::swap(above, here);
        std::swap(here, below);
    }

    c.difference = QImage(canvas, QImage::Format_RGB32);
    qint64 shown = 0, differs = 0, onlyReference = 0, onlyTarget = 0, onReference = 0, onTarget = 0;
    for (int y = 0; y < H; ++y) {
        const auto *a = reinterpret_cast<const QRgb *>(c.reference.constScanLine(y));
        const auto *b = reinterpret_cast<const QRgb *>(measured.constScanLine(y));
        const float *row = heat.data() + size_t(y / Block) * blocksX;
        auto *out = reinterpret_cast<QRgb *>(c.difference.scanLine(y));
        for (int x = 0; x < W; ++x) {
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
            const int gray = qGray(a[x]);
            const float h = row[x / Block];
            if (h < 0) {
                out[x] = qRgb(gray * 35 / 100, gray * 35 / 100, gray * 35 / 100);
                continue;
            }
            ++differs;
            // Yellow for a small change, red for a large one, shaded by the
            // picture underneath so its shapes still read.
            const double shade = 0.7 + 0.3 * gray / 255.0;
            out[x] = qRgb(int(255 * shade), int((220 - 180 * h) * shade), int((40 - 20 * h) * shade));
        }
    }
    c.differs = shown > 0 ? double(differs) / shown : 0;
    c.onlyReference = onReference > 0 ? double(onlyReference) / onReference : 0;
    c.onlyTarget = onTarget > 0 ? double(onlyTarget) / onTarget : 0;
    c.heat = std::move(heat);
    c.blocksAcross = blocksX;
    return c;
}

QList<QPointF> Compare::worstSpots(const Comparison &c, QSize window, int count) {
    const int bw = c.blocksAcross, bh = bw > 0 ? int(c.heat.size()) / bw : 0;
    if (bw <= 0 || bh <= 0 || window.isEmpty())
        return {};
    // A block counts by its heat squared, so a ridge going soft (orange and
    // red) outweighs a wide sky whose grain and stars are a little different
    // (yellow): on a night photo, summing the heat alone ranked them level.
    // A little for every differing block, so faint changes still lead
    // somewhere.
    std::vector<double> score(c.heat.size());
    for (size_t i = 0; i < score.size(); ++i)
        score[i] = c.heat[i] < 0 ? 0 : 0.005 + double(c.heat[i]) * c.heat[i];
    const int ww = std::clamp((window.width() + Block - 1) / Block, 1, bw);
    const int wh = std::clamp((window.height() + Block - 1) / Block, 1, bh);
    QList<QPointF> spots;
    std::vector<double> table(size_t(bw + 1) * (bh + 1));
    auto at = [&](int x, int y) -> double & { return table[size_t(y) * (bw + 1) + x]; };
    while (spots.size() < count) {
        // Sums over every window at once, from a table of running sums.
        for (int y = 0; y < bh; ++y)
            for (int x = 0; x < bw; ++x)
                at(x + 1, y + 1) = score[size_t(y) * bw + x] + at(x, y + 1) + at(x + 1, y) - at(x, y);
        double best = 0;
        int bx = 0, by = 0;
        for (int y = 0; y + wh <= bh; ++y)
            for (int x = 0; x + ww <= bw; ++x) {
                const double sum = at(x + ww, y + wh) - at(x, y + wh) - at(x + ww, y) + at(x, y);
                if (sum > best + 1e-9)
                    best = sum, bx = x, by = y;
            }
        if (best <= 0)
            break;
        spots.append(QPointF((bx + ww / 2.0) / bw, (by + wh / 2.0) / bh));
        // What this window shows is seen; the next spot is somewhere else.
        for (int y = by; y < by + wh; ++y)
            std::fill_n(score.begin() + (size_t(y) * bw + bx), ww, 0.0);
    }
    return spots;
}
