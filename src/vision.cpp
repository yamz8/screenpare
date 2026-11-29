#include "vision.h"

#include <QtMath>
#include <algorithm>

namespace {

constexpr double CmPerInch = 2.54;

} // namespace

double Vision::pixelsPerDegree(double ppi, double distance) {
    // One degree of view spans 2 d tan(0.5°) at distance d.
    return ppi * 2 * (distance / CmPerInch) * qTan(qDegreesToRadians(0.5));
}

double Vision::distanceFor(double ppi, double ppd) {
    return ppi > 0 ? ppd / (ppi * 2 * qTan(qDegreesToRadians(0.5))) * CmPerInch : 0;
}

Sight Vision::see(QSize media, const ScreenPreset &screen, FitMode mode) {
    Sight s;
    const double distance = screen.viewingDistance();
    s.screen = pixelsPerDegree(screen.ppi(), distance);
    const double scale = Render::magnification(media, screen.pixels(), mode);
    s.media = scale > 0 ? s.screen / scale : s.screen;
    s.sharpness = std::min({Eye, s.screen, s.media});
    s.limit = s.sharpness >= Eye ? Sight::ByEye : s.media < s.screen ? Sight::ByFile : Sight::ByScreen;

    // What of the screen the picture covers, as an angle.
    const QRectF placed = Render::placement(media, screen.pixels(), mode);
    const double shown = std::min(placed.width(), double(screen.width));
    const double inches = shown / screen.ppi();
    s.width = qRadiansToDegrees(2 * qAtan(inches * CmPerInch / 2 / distance));
    return s;
}

Verdict Vision::judge(QSize media, const ScreenPreset &reference, const ScreenPreset &target, FitMode mode) {
    Verdict v;
    v.reference = see(media, reference, mode);
    v.target = see(media, target, mode);
    if (v.reference.sharpness <= 0 || v.target.sharpness <= 0)
        return v;
    v.ratio = v.target.sharpness / v.reference.sharpness;
    v.kind = v.ratio < 1 - Same ? Verdict::Softer : v.ratio > 1 + Same ? Verdict::Sharper : Verdict::Same;
    if (v.kind == Verdict::Softer) {
        // Farther away, every pixel takes less of the view: the target's
        // sharpness climbs until it's the reference's. When it blows the file
        // up, its sharpness is the screen's over that, so it needs more.
        const double scale = std::max(1.0, Render::magnification(media, target.pixels(), mode));
        v.sameFrom = distanceFor(target.ppi(), v.reference.sharpness * (1 - Same) * scale);
    }
    return v;
}
