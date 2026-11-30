// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/Editor.h"
#include "platform/AppInfo.h"
#include "platform/WindowStartup.h"
#include "updates/PortableUpdate.h"
#include "updates/WindowsUpdate.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QFileInfo>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QStyleHints>
#include <QSurfaceFormat>
#include <QTimer>

int main(int argc, char* argv[]) {
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeMenuBar);
    QApplication app(argc, argv);
    if (!WindowsUpdate::initializeProcess())
        return 1;
    app.styleHints()->setTabFocusBehavior(Qt::TabFocusAllControls);
    QCoreApplication::setApplicationName(QStringLiteral("OpenPaint"));
    QCoreApplication::setApplicationVersion(AppInfo::version());
    QGuiApplication::setDesktopFileName(QStringLiteral("io.github.AfshinKI.OpenPaint"));
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/qt/qml/OpenPaint/icons/app.svg")));
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QCoreApplication::translate("main", "OpenPaint development preview. Pencil, eraser and "
                                            "undo, image import and safe PNG save."));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption rollbackOption("rollback-update",
                                            "Roll back an unconfirmed portable update.", "slot");
    parser.addOption(rollbackOption);
    parser.addPositionalArgument(QStringLiteral("image"),
                                 QCoreApplication::translate("main", "One local image to open."),
                                 QStringLiteral("[image]"));
    parser.process(app);
    if (parser.isSet(rollbackOption))
        return PortableUpdate::rollback(parser.value(rollbackOption)) ? 0 : 1;
    if (parser.positionalArguments().size() > 1)
        parser.showHelp(2);

    // Allow translucent UI backgrounds; artwork still composites over its checkerboard.
    QQuickWindow::setDefaultAlphaBuffer(true);
    auto surfaceFormat = QSurfaceFormat::defaultFormat();
    surfaceFormat.setAlphaBufferSize(8);
    QSurfaceFormat::setDefaultFormat(surfaceFormat);

    QQmlApplicationEngine engine;
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("OpenPaint", "Main");
    if (!engine.rootObjects().isEmpty()) {
        if (auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first())) {
            QObject::connect(
                window, &QQuickWindow::frameSwapped, &app,
                [] {
                    PortableUpdate::acknowledgeStartup();
                    WindowsUpdate::acknowledgeStartup();
                },
                Qt::SingleShotConnection);
            revealAfterFirstFrame(window);
        }
    }
    if (!parser.positionalArguments().isEmpty() && !engine.rootObjects().isEmpty()) {
        auto* editor = engine.rootObjects().first()->findChild<Editor*>(QStringLiteral("editor"));
        const auto url =
            QUrl::fromLocalFile(QFileInfo(parser.positionalArguments().first()).absoluteFilePath());
        if (editor)
            QTimer::singleShot(0, editor, [editor, url] { editor->openFile(url); });
    }
    return app.exec();
}
