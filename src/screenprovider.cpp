#include "screenprovider.h"

#include <QMutexLocker>
#include <QStringList>

RenderState::Snapshot RenderState::snapshot() const {
    QMutexLocker locker(&m_lock);
    return m_state;
}

void RenderState::setMedia(const QImage &media) {
    QImage preview = media;
    if (std::max(media.width(), media.height()) > PreviewSide)
        preview = media.scaled(PreviewSide, PreviewSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QMutexLocker locker(&m_lock);
    m_state.media = media;
    m_state.preview = preview;
}

void RenderState::setMode(FitMode mode) {
    QMutexLocker locker(&m_lock);
    m_state.mode = mode;
}

void RenderState::setAdjustments(const Adjustments &adjust) {
    QMutexLocker locker(&m_lock);
    m_state.adjust = adjust;
}

void RenderState::setComparison(const Comparison &comparison) {
    QMutexLocker locker(&m_lock);
    m_comparison = comparison;
}

Comparison RenderState::comparison() const {
    QMutexLocker locker(&m_lock);
    return m_comparison;
}

ScreenProvider::ScreenProvider(std::shared_ptr<RenderState> state)
    : QQuickImageProvider(QQuickImageProvider::Image, QQuickImageProvider::ForceAsynchronousImageLoading),
      m_state(std::move(state)) {}

QImage ScreenProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize) {
    const QStringList dims = id.section('/', 0, 0).split('x');
    QSize screen(dims.value(0).toInt(), dims.value(1).toInt());
    if (screen.isEmpty() || screen.width() > 16384 || screen.height() > 16384)
        return {};

    const RenderState::Snapshot state = m_state->snapshot();
    // A smaller render keeps the screen's shape inside the requested box, and
    // places the media exactly as the full one would, from the preview copy
    // when that still has more pixels than the render needs.
    QSize target = screen;
    if (requestedSize.width() > 0 || requestedSize.height() > 0) {
        QSize box = requestedSize;
        if (box.width() <= 0)
            box.setWidth(16384);
        if (box.height() <= 0)
            box.setHeight(16384);
        if (screen.width() > box.width() || screen.height() > box.height())
            target = screen.scaled(box, Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
    }
    const bool small = target != screen;
    const QImage &media = small && !state.preview.isNull()
                                  && std::max(state.preview.width(), state.preview.height())
                                         >= std::max(target.width(), target.height())
                              ? state.preview
                              : state.media;

    const QImage out = Render::screen(media, target, state.mode, state.adjust);
    if (size)
        *size = out.size();
    return out;
}

CompareProvider::CompareProvider(std::shared_ptr<RenderState> state)
    : QQuickImageProvider(QQuickImageProvider::Image, QQuickImageProvider::ForceAsynchronousImageLoading),
      m_state(std::move(state)) {}

QImage CompareProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize) {
    const Comparison c = m_state->comparison();
    const QString kind = id.section('/', 0, 0);
    QImage out = kind == "reference" ? c.reference : kind == "target" ? c.target : kind == "difference" ? c.difference
                                                                                                    : QImage();
    const QStringList dims = id.section('/', 2, 2).split('x');
    QSize wanted(dims.value(0).toInt(), dims.value(1).toInt());
    if (wanted.isEmpty())
        wanted = requestedSize;
    if (!out.isNull() && wanted.isValid() && !wanted.isEmpty()
        && (out.width() > wanted.width() || out.height() > wanted.height())) {
        const QSize fitted = out.size().scaled(wanted, Qt::KeepAspectRatio);
        out = kind == "difference" ? Compare::shrinkDifference(out, fitted)
                                   : out.scaled(fitted, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    if (size)
        *size = out.size();
    return out;
}
