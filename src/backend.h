#pragma once

#include <QImage>
#include <QObject>
#include <QUrl>
#include <QVariantList>
#include <memory>

#include "compare.h"
#include "render.h"
#include "screens.h"
#include "vision.h"

class FilePicker;
class RenderState;

// The media being compared, the screens it is compared on, and what those
// screens do to it. Images load on a worker thread; a video is probed with
// ffprobe and shown one frame at a time, grabbed with ffmpeg.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source NOTIFY mediaChanged)
    Q_PROPERTY(QString fileName READ fileName NOTIFY mediaChanged)
    Q_PROPERTY(bool hasMedia READ hasMedia NOTIFY mediaChanged)
    Q_PROPERTY(int mediaWidth READ mediaWidth NOTIFY mediaChanged)
    Q_PROPERTY(int mediaHeight READ mediaHeight NOTIFY mediaChanged)
    Q_PROPERTY(bool video READ video NOTIFY mediaChanged)
    Q_PROPERTY(double duration READ duration NOTIFY mediaChanged)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    // What went wrong, as a kind the window words in the Omarchy language
    // ("unreadable", "noffmpeg", "noframe", "picker"), with its detail.
    Q_PROPERTY(QString errorKind READ errorKind NOTIFY errorChanged)
    Q_PROPERTY(QString errorDetail READ errorDetail NOTIFY errorChanged)
    // Changes whenever the rendered picture does, so image URLs change too.
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
    Q_PROPERTY(QVariantList screens READ screens NOTIFY screensChanged)
    Q_PROPERTY(int fitMode READ fitMode WRITE setFitMode NOTIFY settingsChanged)
    Q_PROPERTY(double brightness READ brightness WRITE setBrightness NOTIFY settingsChanged)
    Q_PROPERTY(double gamma READ gamma WRITE setGamma NOTIFY settingsChanged)
    Q_PROPERTY(int temperature READ temperature WRITE setTemperature NOTIFY settingsChanged)
    Q_PROPERTY(bool grayscale READ grayscale WRITE setGrayscale NOTIFY settingsChanged)
    Q_PROPERTY(bool adjusted READ adjusted NOTIFY settingsChanged)
    // How many device pixels this display gives one logical pixel, as the
    // compositor says (1.25), not as Qt's QScreen rounds it (2). Zero until
    // known.
    Q_PROPERTY(double displayScale READ displayScale NOTIFY displayScaleChanged)

    // Compare: the media on a reference screen and one other, pixel for
    // pixel, worked out only while comparing is on. The screens go by id, so
    // a screen added at the front of the list keeps both.
    Q_PROPERTY(bool comparing READ comparing WRITE setComparing NOTIFY comparingChanged)
    Q_PROPERTY(QString compareReference READ compareReference WRITE setCompareReference NOTIFY comparisonChanged)
    Q_PROPERTY(QString compareTarget READ compareTarget WRITE setCompareTarget NOTIFY comparisonChanged)
    Q_PROPERTY(bool compareBusy READ compareBusy NOTIFY compareBusyChanged)
    // Changes with every finished comparison, so its image URLs change too.
    Q_PROPERTY(int compareRevision READ compareRevision NOTIFY comparisonChanged)
    Q_PROPERTY(int compareWidth READ compareWidth NOTIFY comparisonChanged)
    Q_PROPERTY(int compareHeight READ compareHeight NOTIFY comparisonChanged)
    Q_PROPERTY(double differs READ differs NOTIFY comparisonChanged)
    Q_PROPERTY(double detail READ detail NOTIFY comparisonChanged)
    Q_PROPERTY(double detailKept READ detailKept NOTIFY comparisonChanged)
    Q_PROPERTY(double onlyReference READ onlyReference NOTIFY comparisonChanged)
    Q_PROPERTY(double onlyTarget READ onlyTarget NOTIFY comparisonChanged)
    // How the screen compared with looks next to the reference, to the eye,
    // each from its own viewing distance: "kind" (same, softer or sharper),
    // "ratio", "sameFrom" (cm, when softer), and for "reference" and "target"
    // their "sharpness", "screen" and "media" in pixels per degree, "width"
    // in degrees, "limit" (eye, screen or file) and "distance" in cm.
    Q_PROPERTY(QVariantMap verdict READ verdict NOTIFY verdictChanged)
    // Every screen's verdict against the reference, by id: {kind (same,
    // softer, sharper or reference), ratio}, for the grid's badges.
    Q_PROPERTY(QVariantMap verdicts READ verdicts NOTIFY verdictChanged)

public:
    explicit Backend(FilePicker *picker = nullptr, std::shared_ptr<RenderState> state = {},
                     QObject *parent = nullptr);
    ~Backend() override;

    std::shared_ptr<RenderState> renderState() const { return m_state; }
    // Puts a screen first in the list, such as the one the app runs on.
    void addScreen(const ScreenPreset &screen);
    // Adds the screen the app runs on, as Hyprland describes its focused
    // monitor: real pixels, fractional scale and millimetres. Without
    // Hyprland, or if it doesn't answer, fallback is added instead.
    void detectScreen(const QString &hyprctl, const ScreenPreset &fallback);
    double displayScale() const { return m_displayScale; }
    QList<ScreenPreset> screenPresets() const { return m_screens; }
    // The tools the video path runs; the tests point them elsewhere.
    void setTools(const QString &ffmpeg, const QString &ffprobe);
    QImage media() const { return m_media; }

    QUrl source() const { return m_source; }
    QString fileName() const;
    bool hasMedia() const { return !m_media.isNull(); }
    // The file's own size; a huge image is decoded smaller (decodeSize).
    int mediaWidth() const { return m_media.isNull() ? 0 : m_fileSize.width(); }
    int mediaHeight() const { return m_media.isNull() ? 0 : m_fileSize.height(); }
    // The size a file this big is decoded at: itself, or smaller when no
    // screen could show the difference.
    static QSize decodeSize(QSize file);
    bool video() const { return m_video; }
    double duration() const { return m_duration; }
    double position() const { return m_position; }
    bool busy() const { return m_busy; }
    QString errorKind() const { return m_errorKind; }
    QString errorDetail() const { return m_errorDetail; }
    int revision() const { return m_revision; }
    QVariantList screens() const;

    int fitMode() const { return int(m_mode); }
    void setFitMode(int mode);
    double brightness() const { return m_adjust.brightness; }
    void setBrightness(double value);
    double gamma() const { return m_adjust.gamma; }
    void setGamma(double value);
    int temperature() const { return m_adjust.temperature; }
    void setTemperature(int value);
    bool grayscale() const { return m_adjust.grayscale; }
    void setGrayscale(bool value);
    bool adjusted() const { return !m_adjust.neutral(); }

    Q_INVOKABLE void open(const QUrl &url);
    Q_INVOKABLE void openDialog();
    Q_INVOKABLE void step(double seconds);
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void cycleFit();
    Q_INVOKABLE void setScreenEnabled(int index, bool enabled);
    Q_INVOKABLE void resetAdjustments();
    Q_INVOKABLE void clearError();
    // The next or previous screen to compare with, past the reference.
    Q_INVOKABLE void stepTarget(int delta);
    // Where the comparison differs most, for a view of width x height of the
    // reference's pixels: up to five middles, worst first, each as {x, y}
    // fractions of the picture.
    Q_INVOKABLE QVariantList worstSpots(double width, double height) const;
    // How far a screen is looked at from, in cm; zero for what's usual.
    Q_INVOKABLE void setDistance(const QString &id, double distance);

    bool comparing() const { return m_comparing; }
    void setComparing(bool on);
    QString compareReference() const;
    void setCompareReference(const QString &id);
    QString compareTarget() const;
    void setCompareTarget(const QString &id);
    bool compareBusy() const { return m_compareRunning; }
    int compareRevision() const { return m_compareRevision; }
    int compareWidth() const { return m_comparison.reference.width(); }
    int compareHeight() const { return m_comparison.reference.height(); }
    double differs() const { return m_comparison.differs; }
    double detail() const { return m_comparison.detail; }
    double detailKept() const { return m_comparison.kept; }
    double onlyReference() const { return m_comparison.onlyReference; }
    double onlyTarget() const { return m_comparison.onlyTarget; }
    QVariantMap verdict() const;
    QVariantMap verdicts() const;

signals:
    void mediaChanged();
    void positionChanged();
    void busyChanged();
    void errorChanged();
    void revisionChanged();
    void screensChanged();
    void settingsChanged();
    void displayScaleChanged();
    void comparingChanged();
    void comparisonChanged();
    void compareBusyChanged();
    void verdictChanged();

private:
    void setBusy(bool busy);
    void fail(const QString &kind, const QString &detail = {});
    void showMedia(const QUrl &url, const QImage &image, bool video, double duration, QSize file = {});
    void probeVideo(const QUrl &url);
    // Shows the frame at seconds; when opening is set, as that new video's first.
    void grabFrame(double seconds, const QUrl &opening = {}, double duration = 0);
    void settingsUpdated();
    void bump();
    int screenIndex(const QString &id) const;
    // Works the comparison out again, after the one running if there is one.
    void scheduleCompare();
    void startCompare();

    FilePicker *m_picker;
    std::shared_ptr<RenderState> m_state;
    QList<ScreenPreset> m_screens;
    QString m_ffmpeg = "ffmpeg";
    QString m_ffprobe = "ffprobe";

    QUrl m_source;
    // The file a video's frames come from, which stays while a new one loads.
    QString m_videoPath;
    QImage m_media;
    QSize m_fileSize;
    bool m_video = false;
    double m_duration = 0;
    double m_position = 0;
    bool m_busy = false;
    QString m_errorKind;
    QString m_errorDetail;
    int m_revision = 0;
    // Bumped by every load and every frame grab, so a late answer for one
    // that has been replaced is dropped.
    int m_generation = 0;
    FitMode m_mode = FitMode::Fit;
    Adjustments m_adjust;
    double m_displayScale = 0;

    bool m_comparing = false;
    QString m_reference = "6k";
    QString m_target;
    bool m_compareRunning = false;
    bool m_compareDirty = false;
    int m_compareRevision = 0;
    // The numbers of the latest comparison; its pictures are in m_state.
    Comparison m_comparison;
};
