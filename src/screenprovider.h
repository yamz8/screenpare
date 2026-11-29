#pragma once

#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>
#include <memory>

#include "compare.h"
#include "render.h"

// What every render reads: the media and the settings it is shown with. The
// backend writes it on the GUI thread and the provider reads it on Qt
// Quick's loader threads, so it is copied out under the lock.
class RenderState {
public:
    struct Snapshot {
        QImage media;
        QImage preview;
        FitMode mode = FitMode::Fit;
        Adjustments adjust;
    };

    Snapshot snapshot() const;
    void setMedia(const QImage &media);
    void setMode(FitMode mode);
    void setAdjustments(const Adjustments &adjust);
    // The latest comparison, which the compare provider hands out.
    void setComparison(const Comparison &comparison);
    Comparison comparison() const;

    // The long side of the copy used for small renders, so dragging a slider
    // redraws every screen without rescaling a 24 megapixel photo nine times.
    static constexpr int PreviewSide = 1600;

private:
    mutable QMutex m_lock;
    Snapshot m_state;
    Comparison m_comparison;
};

// image://screen/<width>x<height>/<revision>: the media on a screen of that
// many pixels. With a requested size it renders at that size instead (the
// same picture, smaller, as a grid tile shows it); without one, at the
// screen's own pixels. The revision only makes the URL change when the
// picture does.
class ScreenProvider : public QQuickImageProvider {
public:
    explicit ScreenProvider(std::shared_ptr<RenderState> state);

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    std::shared_ptr<RenderState> m_state;
};

// image://compare/<reference|target|difference>/<revision>/<width>x<height>:
// a picture of the latest comparison, shrunk to fit that size, or at its
// full size when the size is 0x0 or left out.
class CompareProvider : public QQuickImageProvider {
public:
    explicit CompareProvider(std::shared_ptr<RenderState> state);

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    std::shared_ptr<RenderState> m_state;
};
