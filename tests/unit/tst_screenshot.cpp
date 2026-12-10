// SPDX-License-Identifier: GPL-3.0-or-later
#include "platform/ScreenshotController.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QtTest>

class ScreenshotTest : public QObject {
    Q_OBJECT
    static QList<openpaint::CaptureFrame> screens(QString*) {
        QImage left(4, 3, QImage::Format_ARGB32_Premultiplied);
        left.fill(Qt::cyan);
        left.setPixelColor(3, 0, Qt::white);
        QImage right(left.size(), left.format());
        right.fill(Qt::black);
        return {{QStringLiteral("Left"), {-4, 0, 4, 3}, left},
                {QStringLiteral("Right"), {0, 0, 4, 3}, right}};
    }
  private slots:
    void initTestCase() {
        if (QGuiApplication::platformName() != QStringLiteral("offscreen"))
            QSKIP("Run this suite with the offscreen Qt clipboard.");
    }
    void pasteAndUndo_data() {
        QTest::addColumn<bool>("newLayer");
        QTest::newRow("canvas") << false;
        QTest::newRow("new-layer") << true;
    }
    void pasteAndUndo() {
        QFETCH(bool, newLayer);
        Editor editor;
        editor.transparentSelection = true;
        editor.secondary = Qt::white;
        const auto before = editor.image();
        const QPoint origin(before.width() - 1, before.height() - 1);
        ScreenshotController service;
        service.setDesktopGrabber(screens);
        QSignalSpy select(&service, &ScreenshotController::selectionReady);
        QSignalSpy done(&service, &ScreenshotController::finished);
        service.capture(&editor, origin, service.Area, newLayer ? service.NewLayer : service.Canvas,
                        0);
        QTRY_COMPARE(select.count(), 1);
        QCOMPARE(service.desktopBounds(), QRect(-4, 0, 8, 3));
        service.acceptRegion({-2, 0, 4, 2});
        QCOMPARE(done.count(), 1);
        QCOMPARE(done.first().first().toBool(), newLayer);
        const auto copy = QGuiApplication::clipboard()->image();
        QCOMPARE(copy.size(), QSize(4, 2));
        QCOMPARE(copy.pixelColor(0, 0), QColor(Qt::cyan));
        QCOMPARE(copy.pixelColor(1, 0), QColor(Qt::white));
        QCOMPARE(copy.pixelColor(2, 0), QColor(Qt::black));
        QCOMPARE(editor.imageSize(), QSize(before.width() + 3, before.height() + 1));
        QCOMPARE(editor.layers().size(), newLayer ? 2 : 1);
        QCOMPARE(editor.image().pixelColor(origin + QPoint(1, 0)), QColor(Qt::white));
        QCOMPARE(editor.image().pixelColor(origin + QPoint(2, 0)), QColor(Qt::black));
        QVERIFY(!editor.floatingActive());
        editor.undo();
        QCOMPARE(editor.image(), before);
        QCOMPARE(editor.layers().size(), 1);
        QVERIFY(!editor.canUndo());
        editor.redo();
        QCOMPARE(editor.image().pixelColor(origin), QColor(Qt::cyan));
    }
    void cancellationAndGrabFailure() {
        Editor editor;
        ScreenshotController service;
        service.setDesktopGrabber(screens);
        auto* clipboard = QGuiApplication::clipboard();
        clipboard->setText(QStringLiteral("Generated test marker"));
        QSignalSpy select(&service, &ScreenshotController::selectionReady);
        QSignalSpy cancelled(&service, &ScreenshotController::cancelled);
        QSignalSpy failed(&service, &ScreenshotController::failed);
        service.capture(&editor, {}, service.Monitor, service.NewLayer, 0);
        QTRY_COMPARE(select.count(), 1);
        service.cancel();
        QCOMPARE(cancelled.count(), 1);
        QVERIFY(service.frames().isEmpty());
        service.setDesktopGrabber([](QString* message) {
            *message = QStringLiteral("Permission denied");
            return QList<openpaint::CaptureFrame>();
        });
        service.capture(&editor, {}, service.All, service.Canvas, 0);
        QTRY_COMPARE(failed.count(), 1);
        QCOMPARE(failed.first().first().toString(), QStringLiteral("Permission denied"));
        QCOMPARE(clipboard->text(), QStringLiteral("Generated test marker"));
        QVERIFY(!editor.dirty());
        QCOMPARE(editor.layers().size(), 1);
    }
    void changedDrawingKeepsClipboard() {
        Editor editor;
        ScreenshotController service;
        service.setDesktopGrabber(screens);
        QSignalSpy select(&service, &ScreenshotController::selectionReady);
        QSignalSpy failed(&service, &ScreenshotController::failed);
        service.capture(&editor, {}, service.Monitor, service.Canvas, 0);
        QTRY_COMPARE(select.count(), 1);
        editor.newDocument();
        service.acceptMonitor(1);
        QCOMPARE(failed.count(), 1);
        QCOMPARE(QGuiApplication::clipboard()->image().pixelColor(0, 0), QColor(Qt::black));
        QVERIFY(!editor.dirty());
    }
};
QTEST_MAIN(ScreenshotTest)
#include "tst_screenshot.moc"
