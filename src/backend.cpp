#include "backend.h"

#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QThreadPool>
#include <algorithm>
#include <cmath>

#include "filepicker.h"
#include "screenprovider.h"

namespace {

// A frame grab asks for a moment this close to the end at the latest:
// seeking to the very end decodes nothing.
constexpr double EndMargin = 0.1;

} // namespace

Backend::Backend(FilePicker *picker, std::shared_ptr<RenderState> state, QObject *parent)
    : QObject(parent), m_picker(picker), m_state(state ? std::move(state) : std::make_shared<RenderState>()),
      m_screens(Screens::builtIn()) {
    // Photos from cameras run past Qt's default 256 MB decode limit.
    QImageReader::setAllocationLimit(1024);
    if (m_picker) {
        connect(m_picker, &FilePicker::openSelected, this, &Backend::open);
        connect(m_picker, &FilePicker::failed, this, [this](const QString &message) { fail("picker", message); });
    }
    // The verdict is quick to work out, and follows the file, the screens,
    // the fit and which two are compared.
    for (auto signal : {&Backend::mediaChanged, &Backend::screensChanged, &Backend::settingsChanged,
                        &Backend::comparisonChanged})
        connect(this, signal, this, &Backend::verdictChanged);
}

Backend::~Backend() = default;

void Backend::addScreen(const ScreenPreset &screen) {
    m_screens.prepend(screen);
    emit screensChanged();
    emit comparisonChanged();
    scheduleCompare();
}

void Backend::detectScreen(const QString &hyprctl, const ScreenPreset &fallback) {
    auto useFallback = [this, fallback] {
        if (fallback.width <= 0 || fallback.height <= 0)
            return;
        addScreen(fallback);
        m_displayScale = fallback.scale;
        emit displayScaleChanged();
    };
    if (hyprctl.isEmpty()) {
        useFallback();
        return;
    }
    auto *process = new QProcess(this);
    connect(process, &QProcess::errorOccurred, this, [process, useFallback](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        useFallback();
    });
    connect(process, &QProcess::finished, this, [this, process, useFallback](int code) {
        process->deleteLater();
        const QJsonArray monitors = QJsonDocument::fromJson(process->readAllStandardOutput()).array();
        QJsonObject monitor;
        for (const QJsonValue &m : monitors)
            if (monitor.isEmpty() || m["focused"].toBool())
                monitor = m.toObject();
        const int width = monitor["width"].toInt(), height = monitor["height"].toInt();
        const double scale = monitor["scale"].toDouble();
        if (code != 0 || width <= 0 || height <= 0 || scale <= 0) {
            useFallback();
            return;
        }
        // Hyprland gives the mode, before rotation: odd transforms turn the
        // screen on its side.
        const bool turned = monitor["transform"].toInt() % 2 == 1;
        const double mmWidth = monitor["physicalWidth"].toDouble(), mmHeight = monitor["physicalHeight"].toDouble();
        ScreenPreset here;
        here.id = "this";
        here.name = monitor["name"].toString();
        here.width = turned ? height : width;
        here.height = turned ? width : height;
        here.diagonal = mmWidth > 0 && mmHeight > 0 ? std::hypot(mmWidth, mmHeight) / 25.4 : 0;
        here.scale = scale;
        addScreen(here);
        m_displayScale = scale;
        emit displayScaleChanged();
    });
    process->start(hyprctl, {"-j", "monitors"});
}

void Backend::setTools(const QString &ffmpeg, const QString &ffprobe) {
    m_ffmpeg = ffmpeg;
    m_ffprobe = ffprobe;
}

QString Backend::fileName() const {
    return m_source.isEmpty() ? QString() : QFileInfo(m_source.toLocalFile()).fileName();
}

QVariantList Backend::screens() const {
    QVariantList list;
    for (const ScreenPreset &s : m_screens) {
        const QSize logical = s.logical();
        const QSizeF physical = s.physical();
        const QSize media = m_media.size();
        list << QVariantMap{
            {"id", s.id},
            {"name", s.name},
            {"width", s.width},
            {"height", s.height},
            {"diagonal", s.diagonal},
            {"scale", s.scale},
            {"ppi", s.ppi()},
            {"logicalWidth", logical.width()},
            {"logicalHeight", logical.height()},
            {"physicalWidth", physical.width()},
            {"physicalHeight", physical.height()},
            {"enabled", s.enabled},
            {"distance", s.viewingDistance()},
            {"pixelsPerDegree", Vision::pixelsPerDegree(s.ppi(), s.viewingDistance())},
            {"magnification", Render::magnification(media, s.pixels(), m_mode)},
            {"bars", Render::bars(media, s.pixels())},
            {"cropped", Render::cropped(media, s.pixels())},
        };
    }
    return list;
}

void Backend::setDistance(const QString &id, double distance) {
    const int i = screenIndex(id);
    if (i < 0)
        return;
    distance = distance > 0 ? std::clamp(distance, 10.0, 1000.0) : 0;
    if (qFuzzyCompare(1 + m_screens[i].distance, 1 + distance))
        return;
    m_screens[i].distance = distance;
    emit screensChanged();
}

QVariantMap Backend::verdicts() const {
    QVariantMap all;
    const int reference = screenIndex(compareReference());
    if (m_media.isNull() || reference < 0)
        return all;
    for (const ScreenPreset &screen : m_screens) {
        if (screen.id == m_screens[reference].id) {
            all.insert(screen.id, QVariantMap{{"kind", "reference"}, {"ratio", 1.0}});
            continue;
        }
        const Verdict v = Vision::judge(m_media.size(), m_screens[reference], screen, m_mode);
        all.insert(screen.id, QVariantMap{
                                  {"kind", v.kind == Verdict::Same ? "same" : v.kind == Verdict::Softer ? "softer" : "sharper"},
                                  {"ratio", v.ratio},
                              });
    }
    return all;
}

QVariantMap Backend::verdict() const {
    const int reference = screenIndex(compareReference()), target = screenIndex(compareTarget());
    if (m_media.isNull() || reference < 0 || target < 0)
        return {};
    const Verdict v = Vision::judge(m_media.size(), m_screens[reference], m_screens[target], m_mode);
    auto sight = [](const Sight &s, const ScreenPreset &screen) {
        return QVariantMap{
            {"sharpness", s.sharpness},
            {"screen", s.screen},
            {"media", s.media},
            {"width", s.width},
            {"limit", s.limit == Sight::ByEye ? "eye" : s.limit == Sight::ByFile ? "file" : "screen"},
            {"distance", screen.viewingDistance()},
        };
    };
    return {
        {"kind", v.kind == Verdict::Same ? "same" : v.kind == Verdict::Softer ? "softer" : "sharper"},
        {"ratio", v.ratio},
        {"sameFrom", v.sameFrom},
        {"reference", sight(v.reference, m_screens[reference])},
        {"target", sight(v.target, m_screens[target])},
    };
}

void Backend::setScreenEnabled(int index, bool enabled) {
    if (index < 0 || index >= m_screens.size() || m_screens[index].enabled == enabled)
        return;
    m_screens[index].enabled = enabled;
    emit screensChanged();
}

void Backend::setFitMode(int mode) {
    const FitMode next = FitMode(std::clamp(mode, 0, 2));
    if (next == m_mode)
        return;
    m_mode = next;
    m_state->setMode(m_mode);
    emit screensChanged();
    settingsUpdated();
}

void Backend::cycleFit() {
    setFitMode((fitMode() + 1) % 3);
}

void Backend::setBrightness(double value) {
    value = std::clamp(value, 0.2, 1.0);
    if (qFuzzyCompare(value, m_adjust.brightness))
        return;
    m_adjust.brightness = value;
    settingsUpdated();
}

void Backend::setGamma(double value) {
    value = std::clamp(value, 1.6, 2.8);
    if (qFuzzyCompare(value, m_adjust.gamma))
        return;
    m_adjust.gamma = value;
    settingsUpdated();
}

void Backend::setTemperature(int value) {
    value = std::clamp(value, 2500, 6500);
    if (value == m_adjust.temperature)
        return;
    m_adjust.temperature = value;
    settingsUpdated();
}

void Backend::setGrayscale(bool value) {
    if (value == m_adjust.grayscale)
        return;
    m_adjust.grayscale = value;
    settingsUpdated();
}

void Backend::resetAdjustments() {
    if (m_adjust.neutral())
        return;
    m_adjust = Adjustments();
    settingsUpdated();
}

void Backend::settingsUpdated() {
    m_state->setAdjustments(m_adjust);
    emit settingsChanged();
    bump();
}

void Backend::bump() {
    ++m_revision;
    emit revisionChanged();
    scheduleCompare();
}

int Backend::screenIndex(const QString &id) const {
    for (int i = 0; i < m_screens.size(); ++i)
        if (m_screens[i].id == id)
            return i;
    return -1;
}

void Backend::setComparing(bool on) {
    if (on == m_comparing)
        return;
    m_comparing = on;
    emit comparingChanged();
    scheduleCompare();
}

QString Backend::compareReference() const {
    if (screenIndex(m_reference) >= 0)
        return m_reference;
    return m_screens.isEmpty() ? QString() : m_screens.constFirst().id;
}

void Backend::setCompareReference(const QString &id) {
    if (screenIndex(id) < 0 || id == compareReference())
        return;
    // Picking the screen compared with as the reference swaps the two.
    if (id == compareTarget())
        m_target = compareReference();
    m_reference = id;
    emit comparisonChanged();
    scheduleCompare();
}

QString Backend::compareTarget() const {
    const QString reference = compareReference();
    if (!m_target.isEmpty() && m_target != reference && screenIndex(m_target) >= 0)
        return m_target;
    // This screen when it's known, a laptop otherwise.
    for (const QString &id : {QStringLiteral("this"), QStringLiteral("laptop-fhd")})
        if (id != reference && screenIndex(id) >= 0)
            return id;
    for (const ScreenPreset &s : m_screens)
        if (s.id != reference)
            return s.id;
    return {};
}

void Backend::setCompareTarget(const QString &id) {
    if (screenIndex(id) < 0 || id == compareTarget())
        return;
    if (id == compareReference())
        m_reference = compareTarget();
    m_target = id;
    emit comparisonChanged();
    scheduleCompare();
}

QVariantList Backend::worstSpots(double width, double height) const {
    QVariantList spots;
    for (const QPointF &p : Compare::worstSpots(m_comparison, QSize(qRound(width), qRound(height))))
        spots.append(QVariantMap{{"x", p.x()}, {"y", p.y()}});
    return spots;
}

void Backend::stepTarget(int delta) {
    const int count = int(m_screens.size());
    if (count < 2)
        return;
    const int reference = screenIndex(compareReference());
    int i = screenIndex(compareTarget());
    do
        i = ((i + delta) % count + count) % count;
    while (i == reference);
    setCompareTarget(m_screens[i].id);
}

void Backend::scheduleCompare() {
    if (!m_comparing || m_media.isNull())
        return;
    if (m_compareRunning) {
        m_compareDirty = true;
        return;
    }
    startCompare();
}

void Backend::startCompare() {
    const int reference = screenIndex(compareReference()), target = screenIndex(compareTarget());
    if (reference < 0 || target < 0)
        return;
    m_compareRunning = true;
    m_compareDirty = false;
    emit compareBusyChanged();

    // A 6K comparison takes a moment, so it runs on a worker, and settings
    // that change meanwhile start one more when it's done rather than piling
    // up one per slider step.
    QPointer<Backend> self(this);
    QThreadPool::globalInstance()->start([self, media = m_media, a = m_screens[reference], b = m_screens[target],
                                          mode = m_mode, adjust = m_adjust] {
        const Comparison result = Compare::run(media, a, b, mode, adjust);
        QMetaObject::invokeMethod(
            self.data(),
            [self, result] {
                if (!self)
                    return;
                self->m_compareRunning = false;
                self->m_comparison = result;
                self->m_state->setComparison(result);
                ++self->m_compareRevision;
                emit self->comparisonChanged();
                if (self->m_compareDirty && self->m_comparing)
                    self->startCompare();
                else
                    emit self->compareBusyChanged();
            },
            Qt::QueuedConnection);
    });
}

void Backend::setBusy(bool busy) {
    if (busy == m_busy)
        return;
    m_busy = busy;
    emit busyChanged();
}

void Backend::fail(const QString &kind, const QString &detail) {
    m_errorKind = kind;
    m_errorDetail = detail;
    emit errorChanged();
}

void Backend::clearError() {
    if (m_errorKind.isEmpty())
        return;
    m_errorKind.clear();
    m_errorDetail.clear();
    emit errorChanged();
}

void Backend::openDialog() {
    if (m_picker)
        m_picker->openMedia();
}

void Backend::open(const QUrl &url) {
    const QString path = url.isLocalFile() ? url.toLocalFile() : url.toString();
    const int generation = ++m_generation;
    clearError();
    if (!QFileInfo(path).isFile()) {
        fail("unreadable", path);
        return;
    }
    setBusy(true);

    // Decoding a large photo takes long enough to stall the window, so it
    // happens on a worker; the answer comes back on the GUI thread. A file Qt
    // can't decode as an image is tried as a video.
    QPointer<Backend> self(this);
    const QUrl source = QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath());
    QThreadPool::globalInstance()->start([self, source, path, generation] {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        // A file Qt knows as an image but can't decode isn't a video either:
        // it says so, rather than leaving ffmpeg to fail at it. Asked first,
        // as a failed look at its size leaves the reader unable to tell.
        const bool isImage = reader.canRead();
        const QSize file = reader.size();
        // No screen here is sharper than 6016 pixels across, so a photo far
        // bigger than that is decoded smaller, which JPEG does cheaply, rather
        // than refused for the memory it would take whole.
        const QSize decode = Backend::decodeSize(file);
        if (decode != file)
            reader.setScaledSize(decode);
        QImage image = isImage ? reader.read() : QImage();
        if (!image.isNull())
            image = image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);
        QMetaObject::invokeMethod(
            self.data(),
            [self, source, image, generation, file, isImage] {
                if (!self || generation != self->m_generation)
                    return;
                if (!image.isNull())
                    self->showMedia(source, image, false, 0, file);
                else if (isImage) {
                    self->setBusy(false);
                    self->fail("undecodable", QFileInfo(source.toLocalFile()).fileName());
                } else
                    self->probeVideo(source);
            },
            Qt::QueuedConnection);
    });
}

void Backend::probeVideo(const QUrl &url) {
    const int generation = m_generation;
    auto *probe = new QProcess(this);
    connect(probe, &QProcess::errorOccurred, this, [this, probe, generation](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        probe->deleteLater();
        if (generation != m_generation)
            return;
        setBusy(false);
        fail("noffmpeg", m_ffprobe);
    });
    connect(probe, &QProcess::finished, this, [this, probe, url, generation](int code) {
        probe->deleteLater();
        if (generation != m_generation)
            return;
        const QJsonObject info = QJsonDocument::fromJson(probe->readAllStandardOutput()).object();
        const QJsonArray streams = info["streams"].toArray();
        const bool hasVideo = std::any_of(streams.begin(), streams.end(),
                                          [](const QJsonValue &s) { return s["codec_type"] == "video"; });
        if (code != 0 || !hasVideo) {
            setBusy(false);
            fail("unreadable", url.toLocalFile());
            return;
        }
        // A still image ffmpeg reads but Qt doesn't (AVIF without the plugin)
        // has no duration, and is shown as its one frame.
        m_videoPath = url.toLocalFile();
        grabFrame(0, url, info["format"]["duration"].toString().toDouble());
    });
    probe->start(m_ffprobe, {"-v", "error", "-show_entries", "stream=codec_type:format=duration", "-of", "json",
                             url.toLocalFile()});
}

QSize Backend::decodeSize(QSize file) {
    if (file.isEmpty())
        return file;
    // The shorter side keeps at least 6144 pixels, enough for any screen in
    // either orientation, filled or fitted; and no more than 200 megapixels
    // are decoded however long the image is.
    constexpr double keep = 6144, most = 200e6;
    const double area = double(file.width()) * file.height();
    const double scale = std::min({1.0, keep / std::min(file.width(), file.height()), std::sqrt(most / area)});
    if (scale >= 1)
        return file;
    return QSize(std::max(1, int(std::lround(file.width() * scale))), std::max(1, int(std::lround(file.height() * scale))));
}

void Backend::showMedia(const QUrl &url, const QImage &image, bool video, double duration, QSize file) {
    m_source = url;
    m_media = image;
    m_fileSize = file.isValid() && !file.isEmpty() ? file : image.size();
    m_video = video;
    m_duration = video ? duration : 0;
    m_state->setMedia(image);
    setBusy(false);
    if (!qFuzzyIsNull(m_position)) {
        m_position = 0;
        emit positionChanged();
    }
    emit mediaChanged();
    emit screensChanged();
    bump();
}

void Backend::step(double seconds) {
    if (m_video)
        seek(m_position + seconds);
}

void Backend::seek(double seconds) {
    if (!m_video || m_duration <= 0)
        return;
    seconds = std::clamp(seconds, 0.0, std::max(0.0, m_duration - EndMargin));
    if (qFuzzyCompare(seconds + 1, m_position + 1))
        return;
    m_position = seconds;
    emit positionChanged();
    grabFrame(seconds);
}

void Backend::grabFrame(double seconds, const QUrl &opening, double duration) {
    // Stepping quickly starts a grab per press; only the newest one's frame
    // is shown, and the older ones are stopped.
    const int generation = ++m_generation;
    for (QProcess *old : findChildren<QProcess *>(QString(), Qt::FindDirectChildrenOnly))
        old->kill();
    setBusy(true);
    auto *grab = new QProcess(this);
    connect(grab, &QProcess::finished, this, [this, grab, generation, opening, duration] {
        grab->deleteLater();
        if (generation != m_generation)
            return;
        QImage frame;
        frame.loadFromData(grab->readAllStandardOutput(), "PNG");
        setBusy(false);
        if (frame.isNull()) {
            fail("noframe", QString::fromUtf8(grab->readAllStandardError()).trimmed());
            return;
        }
        if (!opening.isEmpty()) {
            showMedia(opening, frame.convertToFormat(QImage::Format_RGB32), true, duration);
            return;
        }
        m_media = frame.convertToFormat(QImage::Format_RGB32);
        m_fileSize = m_media.size();
        m_state->setMedia(m_media);
        // A video can change size midway; the screens' numbers follow.
        emit mediaChanged();
        emit screensChanged();
        bump();
    });
    connect(grab, &QProcess::errorOccurred, this, [this, grab, generation](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        grab->deleteLater();
        if (generation == m_generation) {
            setBusy(false);
            fail("noffmpeg", m_ffmpeg);
        }
    });
    // Seeking before -i jumps to the nearest keyframe and decodes forward,
    // which lands on the exact frame and is fast on long files.
    grab->start(m_ffmpeg, {"-v", "error", "-nostdin", "-ss", QString::number(seconds, 'f', 3), "-i", m_videoPath,
                           "-frames:v", "1", "-an", "-sn", "-f", "image2pipe", "-c:v", "png", "-"});
}
