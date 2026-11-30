#include <QDir>
#include <QImage>
#include <QProcess>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMimeData>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "compare.h"
#include "vision.h"
#include "render.h"
#include "screenprovider.h"
#include "screens.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

class ScreenpareTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void screensKnowTheirDensity() {
        ScreenPreset laptop{"l", "Laptop", 2880, 1800, 14, 2};
        QVERIFY(qAbs(laptop.ppi() - 242.6) < 0.1);
        QCOMPARE(laptop.logical(), QSize(1440, 900));
        QVERIFY(qAbs(laptop.physical().width() - 11.87) < 0.01);
        // A screen that doesn't know its size counts as 96 ppi.
        ScreenPreset unknown{"u", "Unknown", 1920, 1080, 0, 1.25};
        QCOMPARE(unknown.ppi(), 96.0);
        QCOMPARE(unknown.logical(), QSize(1536, 864));
        QVERIFY(Screens::builtIn().size() >= 8);
    }

    void placementFitsFillsAndStretches() {
        const QSize media(1600, 900), screen(1600, 1000);
        QCOMPARE(Render::placement(media, screen, FitMode::Fit), QRectF(0, 50, 1600, 900));
        const QRectF fill = Render::placement(media, screen, FitMode::Fill);
        QVERIFY(qAbs(fill.height() - 1000) < 1e-9);
        QVERIFY(qAbs(fill.width() - 1777.78) < 0.01);
        QVERIFY(qAbs(fill.x() + 88.89) < 0.01);
        QCOMPARE(Render::placement(media, screen, FitMode::Stretch), QRectF(0, 0, 1600, 1000));
        QVERIFY(Render::placement({}, screen, FitMode::Fit).isEmpty());
    }

    void magnificationAndLossAreMeasured() {
        // A 720p video on a 4K screen is tripled.
        QCOMPARE(Render::magnification({1280, 720}, {3840, 2160}, FitMode::Fit), 3.0);
        QCOMPARE(Render::magnification({3840, 2160}, {1920, 1080}, FitMode::Fit), 0.5);
        // 16:9 on 16:10: a tenth of the screen is bars, or a tenth of the media is cropped.
        QVERIFY(qAbs(Render::bars({1600, 900}, {1600, 1000}) - 0.1) < 1e-9);
        QVERIFY(qAbs(Render::cropped({1600, 900}, {1600, 1000}) - 0.1) < 1e-9);
        QCOMPARE(Render::bars({1920, 1080}, {3840, 2160}), 0.0);
    }

    void neutralAdjustmentsChangeNothing() {
        QImage image(4, 1, QImage::Format_RGB32);
        image.setPixel(0, 0, qRgb(0, 0, 0));
        image.setPixel(1, 0, qRgb(10, 128, 250));
        image.setPixel(2, 0, qRgb(200, 50, 90));
        image.setPixel(3, 0, qRgb(255, 255, 255));
        QImage copy = image;
        Render::adjust(&copy, Adjustments());
        QCOMPARE(copy, image);
        double r, g, b;
        Render::whitePoint(6500, &r, &g, &b);
        QCOMPARE(r, 1.0);
        QCOMPARE(g, 1.0);
        QCOMPARE(b, 1.0);
    }

    void adjustmentsDimWarmAndGray() {
        QImage white(1, 1, QImage::Format_RGB32);
        white.fill(Qt::white);

        QImage dim = white;
        Adjustments a;
        a.brightness = 0.5;
        Render::adjust(&dim, a);
        // Half the light is about 73% of the signal on a 2.2 display.
        QVERIFY(qAbs(qRed(dim.pixel(0, 0)) - 186) <= 1);

        QImage warm = white;
        a = Adjustments();
        a.temperature = 3000;
        Render::adjust(&warm, a);
        QCOMPARE(qRed(warm.pixel(0, 0)), 255);
        QVERIFY(qBlue(warm.pixel(0, 0)) < qGreen(warm.pixel(0, 0)));
        QVERIFY(qGreen(warm.pixel(0, 0)) < 255);

        QImage gray(1, 1, QImage::Format_RGB32);
        gray.fill(QColor(255, 0, 0));
        a = Adjustments();
        a.grayscale = true;
        Render::adjust(&gray, a);
        QCOMPARE(qRed(gray.pixel(0, 0)), qGreen(gray.pixel(0, 0)));
        QCOMPARE(qGreen(gray.pixel(0, 0)), qBlue(gray.pixel(0, 0)));

        // A higher display gamma darkens the midtones and leaves the ends.
        QImage mid(2, 1, QImage::Format_RGB32);
        mid.setPixel(0, 0, qRgb(128, 128, 128));
        mid.setPixel(1, 0, qRgb(255, 255, 255));
        a = Adjustments();
        a.gamma = 2.6;
        Render::adjust(&mid, a);
        QVERIFY(qRed(mid.pixel(0, 0)) < 128);
        QCOMPARE(qRed(mid.pixel(1, 0)), 255);
    }

    void providerDrawsTheScreensShape() {
        auto state = std::make_shared<RenderState>();
        QImage red(160, 90, QImage::Format_RGB32);
        red.fill(Qt::red);
        state->setMedia(red);
        ScreenProvider provider(state);

        QSize size;
        const QImage full = provider.requestImage("1600x1000/1", &size, QSize());
        QCOMPARE(size, QSize(1600, 1000));
        QCOMPARE(full.pixelColor(800, 10), QColor(Qt::black));
        QCOMPARE(full.pixelColor(800, 500), QColor(Qt::red));

        // A grid tile asks for less, and gets the same picture in that box.
        const QImage small = provider.requestImage("1600x1000/1", &size, QSize(400, 400));
        QCOMPARE(size, QSize(400, 250));
        QCOMPARE(small.pixelColor(200, 2), QColor(Qt::black));
        QCOMPARE(small.pixelColor(200, 125), QColor(Qt::red));

        state->setMode(FitMode::Fill);
        QCOMPARE(provider.requestImage("1600x1000/2", &size, QSize()).pixelColor(800, 10), QColor(Qt::red));
        QVERIFY(provider.requestImage("nonsense", &size, QSize()).isNull());
    }

    void hugeImagesAreDecodedSmaller() {
        // Anything a screen here can show is decoded whole.
        QCOMPARE(Backend::decodeSize(QSize(800, 600)), QSize(800, 600));
        QCOMPARE(Backend::decodeSize(QSize(7680, 4320)), QSize(7680, 4320));
        QCOMPARE(Backend::decodeSize(QSize(30000, 3000)), QSize(30000, 3000));
        // Past that, the shorter side keeps 6144 pixels.
        QCOMPARE(Backend::decodeSize(QSize(28561, 14778)), QSize(11874, 6144));
        QCOMPARE(Backend::decodeSize(QSize(31493, 27018)), QSize(7162, 6144));
        // And a long one stops at 200 megapixels.
        const QSize longOne = Backend::decodeSize(QSize(100000, 7000));
        QVERIFY(double(longOne.width()) * longOne.height() <= 200e6 + 1e5);
        QCOMPARE(qRound(longOne.width() / double(longOne.height())), qRound(100000 / 7000.0));

        // Opened, the picture is the smaller one and the bar says the file's
        // own size.
        QTemporaryDir dir;
        QImage image(6600, 6400, QImage::Format_RGB32);
        image.fill(Qt::darkCyan);
        QVERIFY(image.save(dir.filePath("big.jpg")));
        image = QImage();
        Backend backend;
        backend.open(QUrl::fromLocalFile(dir.filePath("big.jpg")));
        QTRY_VERIFY(backend.hasMedia());
        QCOMPARE(backend.mediaWidth(), 6600);
        QCOMPARE(backend.mediaHeight(), 6400);
        QCOMPARE(backend.media().size(), Backend::decodeSize(QSize(6600, 6400)));
        QVERIFY(backend.media().width() < 6600);

        // An image that won't decode says so, rather than going to ffmpeg
        // as a video.
        write(dir.filePath("broken.jpg"), QByteArray("\xFF\xD8\xFF\xE0", 4) + QByteArray(64, 'x'));
        backend.open(QUrl::fromLocalFile(dir.filePath("broken.jpg")));
        QTRY_COMPARE(backend.errorKind(), QString("undecodable"));
        QCOMPARE(backend.errorDetail(), QString("broken.jpg"));
        QVERIFY(!backend.busy());
    }

    void backendOpensAnImage() {
        QTemporaryDir dir;
        QImage image(800, 600, QImage::Format_RGB32);
        image.fill(Qt::blue);
        QVERIFY(image.save(dir.filePath("photo.png")));

        Backend backend;
        QSignalSpy revisions(&backend, &Backend::revisionChanged);
        backend.open(QUrl::fromLocalFile(dir.filePath("photo.png")));
        QTRY_VERIFY(backend.hasMedia());
        QCOMPARE(backend.fileName(), QString("photo.png"));
        QCOMPARE(backend.mediaWidth(), 800);
        QVERIFY(!backend.video());
        QVERIFY(!backend.busy());
        QVERIFY(revisions.count() >= 1);
        QCOMPARE(backend.renderState()->snapshot().media.size(), QSize(800, 600));

        // 800x600 on the 3840x2160 monitor: 3.6 times, with bars at the sides.
        const QVariantMap fourK = backend.screens().at(6).toMap();
        QCOMPARE(fourK["id"].toString(), QString("desktop-4k"));
        QCOMPARE(fourK["magnification"].toDouble(), 3.6);
        QVERIFY(fourK["bars"].toDouble() > 0.2);
    }

    void backendSaysWhatItCantOpen() {
        QTemporaryDir dir;
        Backend backend;
        backend.open(QUrl::fromLocalFile(dir.filePath("missing.png")));
        QCOMPARE(backend.errorKind(), QString("unreadable"));

        QVERIFY(write(dir.filePath("notes.txt"), "not a picture\n"));
        backend.open(QUrl::fromLocalFile(dir.filePath("notes.txt")));
        QVERIFY(backend.errorKind().isEmpty());
        QTRY_COMPARE(backend.errorKind(), QString("unreadable"));
        QVERIFY(!backend.busy());
        QVERIFY(!backend.hasMedia());

        // Without ffmpeg, a file that isn't an image says so instead.
        backend.setTools(dir.filePath("no-ffmpeg"), dir.filePath("no-ffprobe"));
        backend.open(QUrl::fromLocalFile(dir.filePath("notes.txt")));
        QTRY_COMPARE(backend.errorKind(), QString("noffmpeg"));
        QCOMPARE(backend.errorDetail(), dir.filePath("no-ffprobe"));
        backend.clearError();
        QVERIFY(backend.errorKind().isEmpty());
    }

    void backendStepsThroughAVideo() {
        QTemporaryDir dir;
        const QString video = dir.filePath("clip.mp4");
        QCOMPARE(QProcess::execute("ffmpeg", {"-v", "error", "-f", "lavfi", "-i", "testsrc=duration=3:size=320x180:rate=10",
                                              "-pix_fmt", "yuv420p", video}),
                 0);

        Backend backend;
        backend.open(QUrl::fromLocalFile(video));
        QTRY_VERIFY_WITH_TIMEOUT(backend.hasMedia(), 10000);
        QVERIFY(backend.video());
        QVERIFY(qAbs(backend.duration() - 3) < 0.2);
        QCOMPARE(backend.mediaWidth(), 320);
        QCOMPARE(backend.position(), 0.0);

        const int before = backend.revision();
        backend.step(1);
        QCOMPARE(backend.position(), 1.0);
        QVERIFY(backend.busy());
        QTRY_VERIFY_WITH_TIMEOUT(!backend.busy(), 10000);
        QVERIFY(backend.revision() > before);
        QVERIFY(backend.errorKind().isEmpty());

        // Past the end stops just short of it, where there is still a frame.
        backend.step(10);
        QVERIFY(backend.position() < backend.duration());
        QVERIFY(backend.position() > 2.5);
        QTRY_VERIFY_WITH_TIMEOUT(!backend.busy(), 10000);
        QVERIFY2(backend.errorKind().isEmpty(), qPrintable(backend.errorDetail()));
        backend.step(-100);
        QCOMPARE(backend.position(), 0.0);
        QTRY_VERIFY_WITH_TIMEOUT(!backend.busy(), 10000);
    }

    void backendAsksHyprlandForThisScreen() {
        // Qt rounds a 1.25 scale up to 2; Hyprland's answer is the real one.
        QTemporaryDir hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"),
                      R"([{"name":"HDMI-A-1","width":3840,"height":2160,"scale":1.5,"physicalWidth":600,"physicalHeight":340,"transform":0,"focused":false},
                          {"name":"eDP-1","width":1920,"height":1080,"scale":1.25,"physicalWidth":310,"physicalHeight":170,"transform":0,"focused":true}])"));
        ScreenPreset qt{"this", "eDP-1", 3072, 1728, 13.9, 2};
        Backend backend;
        QSignalSpy scale(&backend, &Backend::displayScaleChanged);
        backend.detectScreen(command, qt);
        QTRY_COMPARE(scale.count(), 1);
        const ScreenPreset here = backend.screenPresets().first();
        QCOMPARE(here.id, QString("this"));
        QCOMPARE(here.name, QString("eDP-1"));
        QCOMPARE(here.pixels(), QSize(1920, 1080));
        QCOMPARE(here.scale, 1.25);
        QVERIFY(qAbs(here.diagonal - 13.92) < 0.01);
        QCOMPARE(backend.displayScale(), 1.25);

        // A monitor turned on its side swaps its mode.
        QVERIFY(write(hypr.filePath("response.json"),
                      R"([{"name":"DP-2","width":2560,"height":1440,"scale":1,"physicalWidth":0,"physicalHeight":0,"transform":1,"focused":true}])"));
        Backend turned;
        turned.detectScreen(command, qt);
        QTRY_COMPARE(turned.screenPresets().first().pixels(), QSize(1440, 2560));
        QCOMPARE(turned.screenPresets().first().diagonal, 0.0);

        // No Hyprland, or no answer from it: Qt's view is better than none.
        Backend without;
        without.detectScreen({}, qt);
        QCOMPARE(without.screenPresets().first().pixels(), QSize(3072, 1728));
        QVERIFY(write(hypr.filePath("response.json"), "not json"));
        Backend broken;
        broken.detectScreen(command, qt);
        QTRY_COMPARE(broken.screenPresets().first().id, QString("this"));
        QCOMPARE(broken.displayScale(), 2.0);
    }

    void backendKeepsSettingsInRange() {
        Backend backend;
        QVERIFY(!backend.adjusted());
        backend.setBrightness(5);
        QCOMPARE(backend.brightness(), 1.0);
        backend.setBrightness(0.5);
        backend.setGamma(0);
        QCOMPARE(backend.gamma(), 1.6);
        backend.setTemperature(100);
        QCOMPARE(backend.temperature(), 2500);
        backend.setGrayscale(true);
        QVERIFY(backend.adjusted());
        QCOMPARE(backend.renderState()->snapshot().adjust.temperature, 2500);
        backend.resetAdjustments();
        QVERIFY(!backend.adjusted());
        QVERIFY(backend.renderState()->snapshot().adjust.neutral());

        backend.cycleFit();
        QCOMPARE(backend.fitMode(), 1);
        QVERIFY(backend.renderState()->snapshot().mode == FitMode::Fill);
        backend.cycleFit();
        backend.cycleFit();
        QCOMPARE(backend.fitMode(), 0);

        backend.setScreenEnabled(0, false);
        QVERIFY(!backend.screens().at(0).toMap()["enabled"].toBool());
        ScreenPreset here{"this", "eDP-1", 2880, 1800, 14, 1.75};
        backend.addScreen(here);
        QCOMPARE(backend.screens().at(0).toMap()["id"].toString(), QString("this"));
    }

    void compareFindsTheDetailAScreenLoses() {
        // Single-pixel stripes: a 1080p screen shows them, a quarter of the
        // pixels averages them to gray.
        QImage stripes(1920, 1080, QImage::Format_RGB32);
        for (int x = 0; x < stripes.width(); ++x)
            for (int y = 0; y < stripes.height(); ++y)
                stripes.setPixel(x, y, x % 2 ? qRgb(255, 255, 255) : qRgb(0, 0, 0));
        const ScreenPreset reference{"ref", "Reference", 3840, 2160, 27, 1};
        const ScreenPreset same{"same", "Same", 1920, 1080, 24, 1};
        const ScreenPreset small{"small", "Small", 960, 540, 10, 1};

        // A 1080p file loses nothing on a 1080p screen next to a 4K one: the
        // 4K screen has no more of it to show.
        const Comparison sharp = Compare::run(stripes, reference, same, FitMode::Fit, Adjustments());
        QCOMPARE(sharp.reference.size(), QSize(3840, 2160));
        QCOMPARE(sharp.target.size(), QSize(3840, 2160));
        QVERIFY2(sharp.differs < 0.02, qPrintable(QString::number(sharp.differs)));
        QCOMPARE(sharp.detail, 0.25);
        QVERIFY2(sharp.kept > 0.95, qPrintable(QString::number(sharp.kept)));

        const Comparison blurred = Compare::run(stripes, reference, small, FitMode::Fit, Adjustments());
        QVERIFY2(blurred.differs > 0.9, qPrintable(QString::number(blurred.differs)));
        QCOMPARE(blurred.detail, 0.0625);
        QVERIFY2(blurred.kept < 0.1, qPrintable(QString::number(blurred.kept)));
        QCOMPARE(blurred.onlyReference, 0.0);
        // The difference paints the changed pixels red, not the gray of
        // unchanged ones.
        const QRgb hot = blurred.difference.pixel(1920, 1080);
        QVERIFY2(qRed(hot) > qGreen(hot) + 60 && qBlue(hot) < 60, qPrintable(QColor(hot).name()));
    }

    void compareDoesNotCountFaintGrainAsAnEdge() {
        // A flat gray file with grain nearly as strong as a night sky photo's
        // (contrast about 7 out of 255): a screen with a quarter of the
        // pixels smooths it away, which isn't a lost edge. Judged pixel by
        // pixel, a tenth of it differed.
        QImage grain(3840, 2160, QImage::Format_RGB32);
        quint32 seed = 1;
        for (int y = 0; y < grain.height(); ++y) {
            auto *line = reinterpret_cast<QRgb *>(grain.scanLine(y));
            for (int x = 0; x < grain.width(); ++x) {
                seed = seed * 1664525 + 1013904223;
                const int v = 128 + int(seed >> 24) % 25 - 12;
                line[x] = qRgb(v, v, v);
            }
        }
        const ScreenPreset reference{"ref", "Reference", 3840, 2160, 27, 1};
        const ScreenPreset half{"half", "Half", 1920, 1080, 24, 1};
        const Comparison c = Compare::run(grain, reference, half, FitMode::Fit, Adjustments());
        QVERIFY2(c.differs < 0.05, qPrintable(QString::number(c.differs)));
    }

    void worstSpotsFindWhereItDiffersMost() {
        // 100 x 50 blocks: a wholly different patch near the bottom right,
        // and a slightly different one near the top left.
        Comparison c;
        c.blocksAcross = 100;
        c.heat.assign(100 * 50, -1);
        for (int y = 40; y < 46; ++y)
            for (int x = 80; x < 86; ++x)
                c.heat[y * 100 + x] = 1;
        for (int y = 5; y < 8; ++y)
            for (int x = 10; x < 13; ++x)
                c.heat[y * 100 + x] = 0.1f;
        // A view of 40 x 40 pixels, 10 x 10 blocks.
        const QList<QPointF> spots = Compare::worstSpots(c, QSize(40, 40));
        QCOMPARE(spots.size(), 2);
        QVERIFY(qAbs(spots[0].x() * 100 - 83) <= 5 && qAbs(spots[0].y() * 50 - 43) <= 5);
        QVERIFY(qAbs(spots[1].x() * 100 - 11.5) <= 5 && qAbs(spots[1].y() * 50 - 6.5) <= 5);
        // Nothing different, nowhere to go.
        c.heat.assign(100 * 50, -1);
        QVERIFY(Compare::worstSpots(c, QSize(40, 40)).isEmpty());
    }

    void compareShowsTheOtherScreensPixelsAsSquares() {
        // A hard edge down the middle of a file as big as the small screen:
        // blown up four times to the reference, its pixels stay squares, so
        // the edge stays hard rather than smearing to gray.
        QImage edge(960, 540, QImage::Format_RGB32);
        edge.fill(Qt::black);
        for (int y = 0; y < edge.height(); ++y)
            for (int x = 480; x < edge.width(); ++x)
                edge.setPixel(x, y, qRgb(255, 255, 255));
        const ScreenPreset reference{"ref", "Reference", 3840, 2160, 27, 1};
        const ScreenPreset small{"small", "Small", 960, 540, 10, 1};
        const Comparison c = Compare::run(edge, reference, small, FitMode::Fit, Adjustments());
        QCOMPARE(qRed(c.target.pixel(1918, 1080)), 0);
        QCOMPARE(qRed(c.target.pixel(1921, 1080)), 255);
        // It loses nothing next to a 4K screen showing the same small file.
        QVERIFY2(c.differs < 0.02, qPrintable(QString::number(c.differs)));
    }

    void shrinkingKeepsAThinLineOfDifference() {
        QImage difference(400, 400, QImage::Format_RGB32);
        difference.fill(qRgb(40, 40, 40));
        for (int y = 0; y < 400; ++y)
            difference.setPixel(201, y, qRgb(255, 40, 20));
        // A block wholly changed.
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x)
                difference.setPixel(x, 392 + y, qRgb(255, 40, 20));
        const QImage small = Compare::shrinkDifference(difference, QSize(50, 50));
        QCOMPARE(small.size(), QSize(50, 50));
        // One changed pixel in eight still shows clearly...
        const QRgb line = small.pixel(25, 10);
        QVERIFY2(qRed(line) > 110 && qRed(line) > qGreen(line) + 40, qPrintable(QColor(line).name()));
        // ...but weaker than a block that's all changed.
        QCOMPARE(small.pixel(0, 49), qRgb(255, 40, 20));
        QVERIFY(qRed(line) < 255);
        QCOMPARE(small.pixel(5, 10), qRgb(40, 40, 40));
    }

    void compareIsQuickAt6K() {
        // A full 6K photo against a laptop: the comparison runs on every
        // setting change, so it has to be quick, not seconds.
        QImage photo(6016, 3384, QImage::Format_RGB32);
        for (int y = 0; y < photo.height(); ++y) {
            auto *line = reinterpret_cast<QRgb *>(photo.scanLine(y));
            for (int x = 0; x < photo.width(); ++x)
                line[x] = qRgb((x * 7 + y) & 255, (x ^ y) & 255, (y * 3) & 255);
        }
        const ScreenPreset sixK{"6k", "6K", 6016, 3384, 32, 2};
        const ScreenPreset laptop{"laptop", "Laptop", 1920, 1200, 14, 1.25};
        QElapsedTimer timer;
        timer.start();
        const Comparison c = Compare::run(photo, sixK, laptop, FitMode::Fit, Adjustments());
        const qint64 ms = timer.elapsed();
        qInfo() << "6K comparison took" << ms << "ms";
        QVERIFY(c.differs > 0.05);
        QVERIFY2(ms < 2500, qPrintable(QString::number(ms)));
    }

    void compareProviderShrinksToTheSizeInItsAddress() {
        auto state = std::make_shared<RenderState>();
        QImage flat(800, 450, QImage::Format_RGB32);
        flat.fill(Qt::gray);
        state->setComparison(Compare::run(flat, {"a", "A", 1600, 900, 24, 1}, {"b", "B", 400, 225, 5, 1},
                                          FitMode::Fit, Adjustments()));
        CompareProvider provider(state);
        QSize size;
        QVERIFY(!provider.requestImage("reference/1/0x0", &size, QSize()).isNull());
        QCOMPARE(size, QSize(1600, 900));
        provider.requestImage("difference/1/400x225", &size, QSize());
        QCOMPARE(size, QSize(400, 225));
        provider.requestImage("target/1", &size, QSize());
        QCOMPARE(size, QSize(1600, 900));
        QVERIFY(provider.requestImage("nonsense/1", &size, QSize()).isNull());
    }

    void compareFindsWhatACropCutsOff() {
        QImage flat(1600, 900, QImage::Format_RGB32);
        flat.fill(qRgb(40, 120, 200));
        const ScreenPreset wide{"wide", "Wide", 1600, 900, 24, 1};
        const ScreenPreset tall{"tall", "Tall", 900, 1600, 6, 1};

        // Filling a portrait screen keeps the middle 900/1600 of the width.
        const Comparison c = Compare::run(flat, wide, tall, FitMode::Fill, Adjustments());
        QVERIFY(qAbs(c.onlyReference - (1 - 900.0 * 900 / 1600 / 1600)) < 0.01);
        QCOMPARE(c.onlyTarget, 0.0);
        QCOMPARE(c.difference.pixel(10, 450), qRgb(230, 40, 220));
        QCOMPARE(qAlpha(c.target.pixel(10, 450)), 0);
        QCOMPARE(qAlpha(c.target.pixel(800, 450)), 255);
        // The flat middle reads the same on both.
        QVERIFY(c.difference.pixel(800, 450) != qRgb(230, 40, 220));
        QVERIFY(qRed(c.difference.pixel(800, 450)) < 100);

        // Fit shows all of it on both, with bars on the tall one.
        const Comparison fit = Compare::run(flat, wide, tall, FitMode::Fit, Adjustments());
        QCOMPARE(fit.onlyReference, 0.0);
        QVERIFY(fit.differs < 0.02);
    }

    void compareAdjustsOnlyTheOtherScreen() {
        QImage gray(400, 300, QImage::Format_RGB32);
        gray.fill(qRgb(128, 128, 128));
        const ScreenPreset screen{"s", "S", 800, 600, 15, 1};
        Adjustments dim;
        dim.brightness = 0.5;
        const Comparison c = Compare::run(gray, screen, screen, FitMode::Fit, dim);
        QCOMPARE(qRed(c.reference.pixel(400, 300)), 128);
        QVERIFY(qRed(c.target.pixel(400, 300)) < 110);
        QVERIFY(c.differs > 0.99);
        QCOMPARE(c.detail, 1.0);
        // A dim screen changes the picture, not its detail.
        QCOMPARE(c.kept, 1.0);
    }

    void visionWorksOutPixelsPerDegree() {
        // A 32-inch 6K display, 216 ppi, 70 cm away.
        QVERIFY(qAbs(Vision::pixelsPerDegree(216.0, 70) - 103.9) < 0.2);
        QVERIFY(qAbs(Vision::distanceFor(216.0, Vision::pixelsPerDegree(216.0, 70)) - 70) < 1e-9);
        QCOMPARE(Screens::typicalDistance(6.1), 30.0);
        QCOMPARE(Screens::typicalDistance(13.9), 50.0);
        QCOMPARE(Screens::typicalDistance(27), 65.0);
        QCOMPARE(Screens::typicalDistance(55), 250.0);
        QCOMPARE(Screens::typicalDistance(0), 60.0);
        ScreenPreset near{"n", "Near", 1920, 1080, 24, 1};
        QCOMPARE(near.viewingDistance(), 60.0);
        near.distance = 120;
        QCOMPARE(near.viewingDistance(), 120.0);
    }

    void visionJudgesWhatTheEyeCanTell() {
        const QSize photo(6000, 4000);
        const ScreenPreset sixK{"6k", "6K", 6016, 3384, 32, 2};
        const ScreenPreset fourK{"4k", "4K", 3840, 2160, 27, 1.5};
        const ScreenPreset fullHd{"hd", "HD", 1920, 1080, 24, 1};

        // A 27-inch 4K screen at 65 cm is already past what the eye sees, as
        // the 6K is: they look the same.
        const Verdict same = Vision::judge(photo, sixK, fourK, FitMode::Fit);
        QCOMPARE(same.kind, Verdict::Same);
        QCOMPARE(same.target.limit, Sight::ByEye);
        QCOMPARE(same.reference.sharpness, Vision::Eye);

        // A 24-inch 1080p screen at 60 cm gives under 40 pixels per degree:
        // softer, until it's looked at from about 90 cm.
        const Verdict softer = Vision::judge(photo, sixK, fullHd, FitMode::Fit);
        QCOMPARE(softer.kind, Verdict::Softer);
        QCOMPARE(softer.target.limit, Sight::ByScreen);
        QVERIFY2(qAbs(softer.ratio - 0.63) < 0.02, qPrintable(QString::number(softer.ratio)));
        QVERIFY2(qAbs(softer.sameFrom - 90) < 2, qPrintable(QString::number(softer.sameFrom)));
        ScreenPreset farther = fullHd;
        farther.distance = softer.sameFrom;
        QCOMPARE(Vision::judge(photo, sixK, farther, FitMode::Fit).kind, Verdict::Same);

        // The other way round, the 6K looks sharper.
        QCOMPARE(Vision::judge(photo, fullHd, sixK, FitMode::Fit).kind, Verdict::Sharper);

        // A 720p file blown up on both: the file, not the screens, holds them
        // back, so the 6K's pixels don't help, and the 4K, whose picture
        // takes less of the view, looks sharper.
        const Verdict small = Vision::judge(QSize(1280, 720), sixK, fourK, FitMode::Fit);
        QCOMPARE(small.reference.limit, Sight::ByFile);
        QCOMPARE(small.target.limit, Sight::ByFile);
        QCOMPARE(small.kind, Verdict::Sharper);
        QVERIFY(qAbs(small.reference.sharpness - small.reference.media) < 1e-9);
    }

    void backendComparesWhileAsked() {
        QTemporaryDir dir;
        QImage image(640, 360, QImage::Format_RGB32);
        image.fill(Qt::darkCyan);
        QVERIFY(image.save(dir.filePath("a.png")));
        Backend backend;
        backend.open(QUrl::fromLocalFile(dir.filePath("a.png")));
        QTRY_VERIFY(backend.hasMedia());

        // A 6K reference and a laptop by default, and no work until asked.
        QCOMPARE(backend.compareReference(), QString("6k"));
        QCOMPARE(backend.compareTarget(), QString("laptop-fhd"));
        QCOMPARE(backend.compareRevision(), 0);
        backend.setComparing(true);
        QTRY_COMPARE(backend.compareRevision(), 1);
        QTRY_VERIFY(!backend.compareBusy());
        QCOMPARE(backend.compareWidth(), 6016);
        QCOMPARE(backend.compareHeight(), 3384);

        // A setting change while comparing works it out again.
        backend.setBrightness(0.5);
        QTRY_VERIFY(backend.compareRevision() >= 2 && !backend.compareBusy());
        QVERIFY(backend.differs() > 0.99);

        // Stepping skips the reference; picking the reference swaps the two.
        backend.setCompareTarget("desktop-4k");
        backend.stepTarget(1);
        QCOMPARE(backend.compareTarget(), QString("ultrawide"));
        backend.stepTarget(-1);
        QCOMPARE(backend.compareTarget(), QString("desktop-4k"));
        backend.setCompareReference("desktop-4k");
        QCOMPARE(backend.compareReference(), QString("desktop-4k"));
        QCOMPARE(backend.compareTarget(), QString("6k"));

        // The verdict follows the screens and their distances: with a file
        // sharper than it, a 1080p monitor at 60 cm looks softer than the 6K,
        // and the same from far enough away.
        QImage big(3000, 2000, QImage::Format_RGB32);
        big.fill(Qt::darkCyan);
        QVERIFY(big.save(dir.filePath("big.png")));
        Backend viewer;
        viewer.open(QUrl::fromLocalFile(dir.filePath("big.png")));
        QTRY_VERIFY(viewer.hasMedia());
        viewer.setCompareTarget("desktop-fhd");
        QCOMPARE(viewer.verdict()["kind"].toString(), QString("softer"));
        QCOMPARE(viewer.verdict()["target"].toMap()["distance"].toDouble(), 60.0);
        QSignalSpy verdict(&viewer, &Backend::verdictChanged);
        viewer.setDistance("desktop-fhd", viewer.verdict()["sameFrom"].toDouble() + 1);
        QVERIFY(verdict.count() > 0);
        QCOMPARE(viewer.verdict()["kind"].toString(), QString("same"));
        viewer.setDistance("desktop-fhd", 0);
        QCOMPARE(viewer.verdict()["target"].toMap()["distance"].toDouble(), 60.0);

        // This screen, once known, is what's compared with by default.
        Backend fresh;
        fresh.addScreen({"this", "eDP-1", 1920, 1080, 14, 1.25});
        QCOMPARE(fresh.compareTarget(), QString("this"));
        backend.setComparing(false);
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend;

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.addImageProvider("screen", new ScreenProvider(backend.renderState()));
        engine.addImageProvider("compare", new CompareProvider(backend.renderState()));
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // Nothing open: the window says what to do.
        auto *empty = item(window->contentItem(), "emptyTitle");
        QVERIFY(empty && empty->isVisible());
        QCOMPARE(empty->property("text").toString(), QString("Drop an image or a video here"));

        QImage image(1280, 720, QImage::Format_RGB32);
        image.fill(Qt::green);
        // And a patch of fine detail, for Compare to find.
        for (int y = 500; y < 600; ++y)
            for (int x = 900; x < 1000; ++x)
                image.setPixel(x, y, (x + y) % 2 ? qRgb(0, 0, 0) : qRgb(255, 255, 255));
        QVERIFY(image.save(dir.filePath("frame.png")));
        backend.open(QUrl::fromLocalFile(dir.filePath("frame.png")));
        QTRY_VERIFY(backend.hasMedia());
        // A file opens in Compare; Escape goes to every screen.
        QTRY_VERIFY(item(window->contentItem(), "referencePane")->isVisible());
        QVERIFY(backend.comparing());
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(!backend.comparing());
        QTRY_VERIFY(item(window->contentItem(), "tile0") && item(window->contentItem(), "tile0")->isVisible());
        QVERIFY(!empty->isVisible());
        QCOMPARE(item(window->contentItem(), "fileName")->property("text").toString(), QString("frame.png"));

        // Every tile gets its picture from the provider.
        auto *picture = item(item(window->contentItem(), "tile0"), "picture");
        QVERIFY(picture);
        QVERIFY(picture->property("source").toString().startsWith("image://screen/1179x2556/"));
        QTRY_COMPARE(picture->property("status").toInt(), 1);
        // A 720p frame fits a portrait phone at 92%, which needs no word,
        // and is tripled on the 4K monitor, which the tile calls out.
        QVERIFY(!item(item(window->contentItem(), "tile0"), "magnification")->isVisible());
        QCOMPARE(item(item(window->contentItem(), "tile6"), "magnification")->property("text").toString(),
                 QString("upscaled 300%"));
        QVERIFY(item(item(window->contentItem(), "tile6"), "magnification")->isVisible());
        // Each tile is badged with how it compares with the 6K reference.
        auto badge = [&](int tile) {
            return item(item(window->contentItem(), "tile" + QString::number(tile)), "badgeText")->property("text").toString();
        };
        QCOMPARE(badge(7), QString("Reference"));
        QVERIFY2(badge(0) == "As sharp" || badge(0) == "Sharper" || badge(0).endsWith("%"), qPrintable(badge(0)));

        // Space shows the selected screen pixel for pixel; Escape goes back.
        QTest::keyClick(window, Qt::Key_Right);
        QTest::keyClick(window, Qt::Key_Space);
        auto *full = item(window->contentItem(), "fullPicture");
        QTRY_VERIFY(full->isVisible());
        QVERIFY(full->property("source").toString().startsWith("image://screen/2388x1668/"));
        QCOMPARE(item(window->contentItem(), "detailTitle")->property("text").toString(), QString("Tablet"));
        QVERIFY(item(window->contentItem(), "detailFacts")->property("text").toString().contains("looks like 1194 × 834 at 200%"));
        // It opens on the middle of the screen, not its top-left corner.
        auto *detail = item(window->contentItem(), "detailView");
        const qreal overflow = detail->property("contentWidth").toReal() - detail->width();
        QVERIFY(overflow > 0);
        QTRY_VERIFY(qAbs(detail->property("contentX").toReal() - overflow / 2) < 2);
        QTest::keyClick(window, Qt::Key_Plus);
        QCOMPARE(item(window->contentItem(), "zoom")->property("text").toString(), QString("125%"));
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!full->isVisible());

        // C compares the selected screen with the 6K reference.
        QTest::keyClick(window, Qt::Key_C);
        auto *referencePane = item(window->contentItem(), "referencePane");
        auto *targetPane = item(window->contentItem(), "targetPane");
        QTRY_VERIFY(referencePane->isVisible());
        QVERIFY(backend.comparing());
        QCOMPARE(item(referencePane, "paneTitle")->property("text").toString(), QString("6K display"));
        QCOMPARE(item(targetPane, "paneTitle")->property("text").toString(), QString("Tablet"));
        // It opens on the difference; D shows the picture.
        QTRY_VERIFY(item(targetPane, "picture")->property("source").toString().startsWith("image://compare/difference/"));
        QTRY_COMPARE(item(targetPane, "picture")->property("status").toInt(), 1);
        QVERIFY(item(targetPane, "legend")->isVisible());
        // The bar has the answer in a word or two; a click on it opens the
        // whole of it.
        auto *chip = item(window->contentItem(), "verdictChip");
        QTRY_VERIFY(!item(chip, "verdictShort")->property("text").toString().startsWith("Comparing"));
        QTest::mouseClick(window, Qt::LeftButton, {}, chip->mapToScene(QPointF(chip->width() / 2, chip->height() / 2)).toPoint());
        QTRY_VERIFY(item(window->contentItem(), "verdictReason"));
        QTRY_VERIFY2(item(window->contentItem(), "verdictReason")->property("text").toString().contains("of the picture differs up close"),
                     qPrintable(item(window->contentItem(), "verdictReason")->property("text").toString()));
        // The verdict says how the tablet looks next to the 6K, from 40 cm,
        // and why.
        const QString verdictText = item(window->contentItem(), "verdictLabel")->property("text").toString();
        QVERIFY2(verdictText.startsWith("Tablet looks ") && verdictText.endsWith(" from 40 cm"), qPrintable(verdictText));
        QVERIFY(!item(window->contentItem(), "verdictReason")->property("text").toString().isEmpty());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!window->findChild<QObject *>("verdictCard")->property("visible").toBool());
        QVERIFY(referencePane->isVisible());
        QTest::keyClick(window, Qt::Key_Right);
        QCOMPARE(backend.compareTarget(), QString("laptop-fhd"));
        QTRY_COMPARE(item(targetPane, "paneTitle")->property("text").toString(), QString("Laptop"));
        QTest::keyClick(window, Qt::Key_D);
        QTRY_VERIFY(item(targetPane, "picture")->property("source").toString().startsWith("image://compare/target/"));
        QTest::keyClick(window, Qt::Key_D);
        QTRY_VERIFY(item(targetPane, "picture")->property("source").toString().startsWith("image://compare/difference/"));
        // X flickers between the two screens' pictures in the same place,
        // naming the one that's up, once both are in.
        QTest::keyClick(window, Qt::Key_X);
        QTRY_VERIFY(item(targetPane, "picture")->property("source").toString().startsWith("image://compare/target/"));
        QTRY_VERIFY(item(targetPane, "altPicture")->property("source").toString().startsWith("image://compare/reference/"));
        QTRY_VERIFY(targetPane->property("ready").toBool());
        QTRY_COMPARE(item(targetPane, "paneTitle")->property("text").toString(), QString("6K display"));
        QVERIFY(item(targetPane, "altPicture")->isVisible());
        QTRY_COMPARE(item(targetPane, "paneTitle")->property("text").toString(), QString("Laptop"));
        QVERIFY(item(targetPane, "picture")->isVisible());
        // D leaves the flicker for the difference.
        QTest::keyClick(window, Qt::Key_D);
        QTRY_VERIFY(item(targetPane, "picture")->property("source").toString().startsWith("image://compare/difference/"));
        QTRY_COMPARE(item(targetPane, "altPicture")->property("source").toString(), QString());
        // S swipes: the other screen's pane takes the window, the reference's
        // picture left of a divider that dragging moves.
        QTest::keyClick(window, Qt::Key_S);
        QTRY_VERIFY(!referencePane->isVisible());
        QTRY_VERIFY(item(targetPane, "altPicture")->property("source").toString().startsWith("image://compare/reference/"));
        QVERIFY(item(targetPane, "picture")->property("source").toString().startsWith("image://compare/target/"));
        QTRY_VERIFY(targetPane->property("ready").toBool());
        QVERIFY(item(targetPane, "altPicture")->isVisible() && item(targetPane, "picture")->isVisible());
        QVERIFY(item(targetPane, "divider")->isVisible());
        QTRY_VERIFY(targetPane->width() > window->width() * 0.9);
        auto *handle = item(targetPane, "dividerHandle");
        const QPoint grab = handle->mapToScene(QPointF(handle->width() / 2, handle->height() / 2)).toPoint();
        QTest::mousePress(window, Qt::LeftButton, {}, grab);
        for (int step = 1; step <= 5; ++step)
            QTest::mouseMove(window, grab - QPoint(step * 40, 0));
        QTest::mouseRelease(window, Qt::LeftButton, {}, grab - QPoint(200, 0));
        QVERIFY2(window->property("swipeAt").toReal() < 0.45, qPrintable(QString::number(window->property("swipeAt").toReal())));
        // S again goes back to the difference, both panes again.
        QTest::keyClick(window, Qt::Key_S);
        QTRY_VERIFY(referencePane->isVisible());
        QTRY_VERIFY(item(targetPane, "picture")->property("source").toString().startsWith("image://compare/difference/"));
        QVERIFY(!item(targetPane, "divider")->isVisible());
        QTest::keyClick(window, Qt::Key_1);
        QCOMPARE(item(window->contentItem(), "compareZoom")->property("text").toString(), QString("100%"));
        // 100% opens on the middle, and both sides scroll together.
        auto *leftView = item(referencePane, "view");
        const qreal spare = leftView->property("contentWidth").toReal() - leftView->width();
        QVERIFY(spare > 0);
        QTRY_VERIFY2(qAbs(leftView->property("contentX").toReal() - spare / 2) < 2,
                     qPrintable(QString::number(leftView->property("contentX").toReal())));
        leftView->setProperty("contentX", 300);
        QCOMPARE(item(targetPane, "view")->property("contentX").toReal(), 300.0);
        // W goes to where it differs most, at 100%, and on to the next.
        auto *spotButton = item(window->contentItem(), "worstSpotButton");
        QCOMPARE(spotButton->property("text").toString(), QString());
        QTest::keyClick(window, Qt::Key_0);
        QVERIFY(!item(window->contentItem(), "compareZoom")->isVisible());
        QTest::keyClick(window, Qt::Key_W);
        QTRY_VERIFY2(spotButton->property("text").toString().startsWith("1 of "),
                     qPrintable(spotButton->property("text").toString()));
        // Showing the picture there keeps the place among the spots.
        QTest::keyClick(window, Qt::Key_D);
        QVERIFY(spotButton->property("text").toString().startsWith("1 of "));
        QTest::keyClick(window, Qt::Key_D);
        QCOMPARE(item(window->contentItem(), "compareZoom")->property("text").toString(), QString("100%"));
        const QVariantList spots = backend.worstSpots(leftView->width() * window->devicePixelRatio(),
                                                      leftView->height() * window->devicePixelRatio());
        QVERIFY(!spots.isEmpty());
        // The patch is in view: its middle is at (950, 550) of 1280 x 720.
        const qreal fx = (leftView->property("contentX").toReal() + leftView->width() / 2) / leftView->property("contentWidth").toReal();
        const qreal fy = (leftView->property("contentY").toReal() + leftView->height() / 2) / leftView->property("contentHeight").toReal();
        QVERIFY2(qAbs(fx - 950.0 / 1280) < 0.1 && qAbs(fy - 550.0 / 720) < 0.15, qPrintable(QString("%1 %2").arg(fx).arg(fy)));
        // Fit, the spots are forgotten.
        QTest::keyClick(window, Qt::Key_0);
        QTRY_COMPARE(spotButton->property("text").toString(), QString());
        // H hides the side panel for more room, and brings it back.
        auto *openButton = item(window->contentItem(), "openButton");
        QTest::keyClick(window, Qt::Key_H);
        QTRY_VERIFY(!openButton->isVisible());
        QTest::keyClick(window, Qt::Key_H);
        QTRY_VERIFY(openButton->isVisible());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!referencePane->isVisible());
        QVERIFY(!backend.comparing());

        QTest::keyClick(window, Qt::Key_F);
        QCOMPARE(backend.fitMode(), 1);
        QTest::keyClick(window, Qt::Key_G);
        QVERIFY(backend.grayscale());
        QTest::keyClick(window, Qt::Key_R);
        QVERIFY(!backend.grayscale());
        QTest::keyClick(window, Qt::Key_T);
        QVERIFY(window->property("trueScale").toBool());

        // The sidebar answers the mouse.
        auto click = [&](const QString &name) {
            auto *control = item(window->contentItem(), name);
            QVERIFY2(control, qPrintable(name));
            QTest::mouseClick(window, Qt::LeftButton, {},
                              control->mapToScene(QPointF(control->width() / 2, control->height() / 2)).toPoint());
        };
        // The settings live in a menu off the top bar: the gear opens it.
        auto *menu = window->findChild<QObject *>("viewMenu");
        click("viewButton");
        QTRY_VERIFY(menu->property("opened").toBool());
        click("fit2");
        QCOMPARE(backend.fitMode(), 2);
        click("trueScale");
        QVERIFY(!item(window->contentItem(), "trueScale")->property("checked").toBool());
        click("screenCheck0");
        QVERIFY(!backend.screens().at(0).toMap()["enabled"].toBool());
        QTRY_VERIFY(item(window->contentItem(), "tile0")->property("screen").toMap()["id"] == "tablet");
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("visible").toBool());
        // V opens it from the keyboard.
        QTest::keyClick(window, Qt::Key_V);
        QTRY_VERIFY(menu->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("visible").toBool());

        // A file dropped on the window opens.
        QImage dropped(640, 480, QImage::Format_RGB32);
        dropped.fill(Qt::magenta);
        QVERIFY(dropped.save(dir.filePath("dropped.png")));
        QMimeData mime;
        mime.setUrls({QUrl::fromLocalFile(dir.filePath("dropped.png"))});
        const QPoint middle(window->width() / 2, window->height() / 2);
        QDragEnterEvent enter(QPointF(middle), Qt::CopyAction, &mime, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(window, &enter);
        QDragMoveEvent move(QPointF(middle), Qt::CopyAction, &mime, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(window, &move);
        QDropEvent drop(QPointF(middle), Qt::CopyAction, &mime, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(window, &drop);
        QTRY_COMPARE(backend.fileName(), QString("dropped.png"));
        QCOMPARE(backend.mediaWidth(), 640);

        // A file that can't be opened says so in the window.
        backend.open(QUrl::fromLocalFile(dir.filePath("gone.png")));
        QVERIFY(item(window->contentItem(), "errorBar")->isVisible());

        auto *help = window->findChild<QObject *>("help");
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(ScreenpareTests)
#include "screenpare_tests.moc"
