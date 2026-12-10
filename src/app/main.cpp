// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/Editor.h"
#include "platform/AppInfo.h"
#include "platform/ScreenCapture.h"
#include "platform/WindowStartup.h"
#include "updates/MacUpdate.h"
#include "updates/PortableUpdate.h"
#include "updates/WindowsUpdate.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QFileInfo>
#include <QFileOpenEvent>
#include <QIcon>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QStyleHints>
#include <QSurfaceFormat>
#include <QTimer>

#ifdef Q_OS_MACOS
namespace {
class FinderOpenEvents : public QObject {
  public:
    using QObject::QObject;
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() != QEvent::FileOpen)
            return QObject::eventFilter(watched, event);
        const auto* request = static_cast<QFileOpenEvent*>(event);
        if (!request->url().isLocalFile())
            return false;
        // A late Finder event opens a separate editor window; it cannot replace
        // unsaved artwork already present in this process.
        QProcess::startDetached(QCoreApplication::applicationFilePath(),
                                {request->url().toLocalFile()});
        event->accept();
        return true;
    }
};
} // namespace
#endif

int main(int argc, char* argv[]) {
#ifdef Q_OS_LINUX
    openpaint::configurePortableCaptureRuntime();
#endif
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeMenuBar);
    if (!PortableUpdate::initializeProcess() || !WindowsUpdate::initializeProcess() ||
        !MacUpdate::initializeProcess())
        return 1;
    QApplication app(argc, argv);
#ifdef Q_OS_MACOS
    FinderOpenEvents finderEvents;
    app.installEventFilter(&finderEvents);
#endif
    app.styleHints()->setTabFocusBehavior(Qt::TabFocusAllControls);
    QCoreApplication::setApplicationName(QStringLiteral("OpenPaint"));
    QCoreApplication::setApplicationVersion(AppInfo::version());
    QGuiApplication::setDesktopFileName(QStringLiteral("io.github.AfshinKI.OpenPaint"));
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/qt/qml/OpenPaint/icons/app.svg")));
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QCoreApplication::translate("main", "OpenPaint. Paint, edit layered images, and import "
                                            "or export artwork."));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption rollbackOption("rollback-update",
                                            "Roll back an unconfirmed portable update.", "slot");
    parser.addOption(rollbackOption);
#ifdef Q_OS_LINUX
    QCommandLineOption screenshotPicker(QStringLiteral("openpaint-screenshot-picker"));
    screenshotPicker.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(screenshotPicker);
#endif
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
#ifdef Q_OS_LINUX
    if (parser.isSet(screenshotPicker)) {
        if (app.platformName() != "xcb" || !parser.positionalArguments().isEmpty())
            return 2;
        app.setQuitOnLastWindowClosed(false);
        engine.setInitialProperties({{"helperMode", true},
                                     {"editorWindow", QVariant::fromValue<QQuickWindow*>(nullptr)},
                                     {"editor", QVariant::fromValue<Editor*>(nullptr)}});
        engine.loadFromModule("OpenPaint", "ScreenshotTool");
        return engine.rootObjects().isEmpty() ? 1 : app.exec();
    }
#endif
    engine.loadFromModule("OpenPaint", "Main");
    if (!engine.rootObjects().isEmpty()) {
        if (auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first())) {
            QObject::connect(
                window, &QQuickWindow::frameSwapped, &app,
                [] {
                    PortableUpdate::acknowledgeStartup();
                    WindowsUpdate::acknowledgeStartup();
                    MacUpdate::acknowledgeStartup();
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
