// screenpare — see one image or video on many screens at once: phones,
// laptops, monitors and televisions, at their resolutions, scales and sizes.

#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScreen>
#include <QStandardPaths>
#include <QtMath>
#include <QTimer>
#include <QUrl>

#include "backend.h"
#include "portalfilepicker.h"
#include "screenprovider.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("screenpare");
    app.setApplicationVersion("0.1.0");

    // Matches the window to screenpare.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("screenpare");
    app.setWindowIcon(QIcon::fromTheme("screenpare", QIcon(":/screenpare.svg")));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    PortalFilePicker picker;
    Backend backend(&picker);

    // The screen the app runs on comes first, so the others are compared
    // with what the user is looking at. Hyprland knows its real pixels and
    // fractional scale; Qt's QScreen rounds a 1.25 scale up to 2, so it is
    // only the fallback (and counts a screen with no physical size as 96 ppi).
    if (QScreen *screen = QGuiApplication::primaryScreen(); screen && QGuiApplication::platformName() != "offscreen") {
        const double scale = screen->devicePixelRatio();
        const QSizeF mm = screen->physicalSize();
        ScreenPreset here;
        here.id = "this";
        here.name = screen->name();
        here.width = qRound(screen->size().width() * scale);
        here.height = qRound(screen->size().height() * scale);
        here.diagonal = mm.isEmpty() ? 0 : qSqrt(mm.width() * mm.width() + mm.height() * mm.height()) / 25.4;
        here.scale = scale;
        const bool hyprland = qEnvironmentVariableIsSet("HYPRLAND_INSTANCE_SIGNATURE");
        backend.detectScreen(hyprland ? QStandardPaths::findExecutable("hyprctl") : QString(), here);
    }

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    // The engine owns the provider; the render state is shared with it.
    engine.addImageProvider("screen", new ScreenProvider(backend.renderState()));
    engine.addImageProvider("compare", new CompareProvider(backend.renderState()));
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    // screenpare <file> opens it, as the launcher's %f does.
    const QStringList args = app.arguments();
    if (args.size() > 1)
        backend.open(QUrl::fromUserInput(args.at(1), QDir::currentPath(), QUrl::AssumeLocalFile));

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
