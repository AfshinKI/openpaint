// SPDX-License-Identifier: GPL-3.0-or-later
#include "platform/ScreenshotController.h"
#include "platform/WaylandScreenshotPicker.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QtTest>

class ScreenshotTest : public QObject {
    Q_OBJECT
    static QList<openpaint::CaptureFrame> layout() {
        return {{"Left", {-4, 0, 4, 3}, {}}, {"Right", {0, 0, 4, 3}, {}}};
    }
    static QList<openpaint::CaptureFrame> screens(QString*) {
        auto frames = layout();
        for (auto& frame : frames)
            frame.pixels = QImage(frame.geometry.size(), QImage::Format_ARGB32_Premultiplied);
        frames[0].pixels.fill(Qt::cyan);
        frames[0].pixels.setPixelColor(3, 0, Qt::white);
        frames[1].pixels.fill(Qt::black);
        return frames;
    }
  private slots:
    void initTestCase() {
        if (QGuiApplication::platformName() != QStringLiteral("offscreen"))
            QSKIP("Run this suite with the offscreen Qt clipboard.");
    }
    void pasteAndUndo_data() {
        QTest::addColumn<bool>("newLayer");
        QTest::addColumn<bool>("copy");
        QTest::newRow("canvas-only") << false << false;
        QTest::newRow("canvas-and-clipboard") << false << true;
        QTest::newRow("layer-only") << true << false;
        QTest::newRow("layer-and-clipboard") << true << true;
    }
    void externalPickerMonitorMapping() {
        using openpaint::CaptureFrame;
        const QList<CaptureFrame> native{{"Left", {-960, 0, 960, 540}, {}},
                                         {"Middle", {0, 0, 1280, 720}, {}},
                                         {"Above", {0, -1080, 1920, 1080}, {}}};
        const QList<CaptureFrame> xwayland{{"XWAYLAND0", {1920, 2160, 2560, 1440}, {}},
                                           {"XWAYLAND1", {0, 2160, 1920, 1080}, {}},
                                           {"XWAYLAND2", {1920, 0, 3840, 2160}, {}}};
        QCOMPARE(WaylandScreenshotPicker::matchOutputs(native, xwayland), QList<int>({1, 0, 2}));
        QVERIFY(WaylandScreenshotPicker::matchOutputs(native, xwayland.mid(1)).isEmpty());
        const QList<CaptureFrame> mirrored{{"A", {0, 0, 1280, 720}, {}},
                                           {"B", {0, 0, 1280, 720}, {}}};
        QCOMPARE(WaylandScreenshotPicker::matchOutputs(mirrored, mirrored), QList<int>({0, 1}));
        auto ambiguous = mirrored;
        ambiguous[0].name = QStringLiteral("XWAYLAND0");
        QVERIFY(WaylandScreenshotPicker::matchOutputs(mirrored, ambiguous).isEmpty());
    }
    void pasteAndUndo() {
        QFETCH(bool, newLayer);
        QFETCH(bool, copy);
        Editor editor;
        editor.transparentSelection = true;
        editor.secondary = Qt::white;
        const auto before = editor.image();
        const QPoint origin(before.width() - 1, before.height() - 1);
        auto* clipboard = QGuiApplication::clipboard();
        clipboard->setText(QStringLiteral("Keep prior copy"));
        ScreenshotController service;
        int grabs = 0;
        service.setDesktopGrabber(
            [&](QString* error) {
                ++grabs;
                return screens(error);
            },
            layout());
        QCOMPARE(service.desktopBounds(), QRect(-4, 0, 8, 3));
        QCOMPARE(service.monitors().size(), 2);
        QCOMPARE(grabs, 0);
        QSignalSpy done(&service, &ScreenshotController::finished);
        service.capture(&editor, origin, service.Area, newLayer ? service.NewLayer : service.Canvas,
                        copy, {-2, 0, 4, 2}, 0);
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(grabs, 1);
        QCOMPARE(done.first().first().toBool(), newLayer);
        if (copy) {
            const auto image = clipboard->image();
            QCOMPARE(image.size(), QSize(4, 2));
            QCOMPARE(image.pixelColor(0, 0), QColor(Qt::cyan));
            QCOMPARE(image.pixelColor(1, 0), QColor(Qt::white));
            QCOMPARE(image.pixelColor(2, 0), QColor(Qt::black));
        } else {
            QCOMPARE(clipboard->text(), QStringLiteral("Keep prior copy"));
        }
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
    void monitorOrAll_data() {
        QTest::addColumn<bool>("all");
        QTest::newRow("chosen-right-monitor") << false;
        QTest::newRow("corner-to-corner") << true;
    }
    void monitorOrAll() {
        QFETCH(bool, all);
        Editor editor;
        ScreenshotController service;
        service.setDesktopGrabber(screens, layout());
        QSignalSpy done(&service, &ScreenshotController::finished);
        service.capture(&editor, {}, all ? service.All : service.Monitor, service.ClipboardOnly,
                        false, {}, 1);
        QTRY_COMPARE(done.count(), 1);
        const auto image = QGuiApplication::clipboard()->image();
        QCOMPARE(image.size(), all ? QSize(8, 3) : QSize(4, 3));
        QCOMPARE(image.pixelColor(0, 0), all ? QColor(Qt::cyan) : QColor(Qt::black));
        QCOMPARE(image.pixelColor(image.width() - 1, 0), QColor(Qt::black));
        QVERIFY(!editor.dirty());
    }
    void cancellationAndMissingConsent() {
        Editor editor;
        ScreenshotController service;
        int grabs = 0;
        service.setDesktopGrabber(
            [&](QString*) {
                ++grabs;
                return QList<openpaint::CaptureFrame>{screens(nullptr).first()};
            },
            layout());
        auto* clipboard = QGuiApplication::clipboard();
        clipboard->setText(QStringLiteral("Generated test marker"));
        QSignalSpy cancelled(&service, &ScreenshotController::cancelled);
        QSignalSpy failed(&service, &ScreenshotController::failed);
        service.capture(&editor, {}, service.Monitor, service.NewLayer, true, {}, 1);
        service.cancel();
        QCOMPARE(cancelled.count(), 1);
        QCOMPARE(grabs, 0);
        service.capture(&editor, {}, service.Area, service.Canvas, true, {-1, 0, 3, 3}, 0);
        QTRY_COMPARE(failed.count(), 1);
        QCOMPARE(grabs, 1);
        QCOMPARE(clipboard->text(), QStringLiteral("Generated test marker"));
        QVERIFY(!editor.dirty());
        QCOMPARE(editor.layers().size(), 1);
    }
    void previewsLeaveDrawingAloneAndCaptureFreshPixels() {
        Editor editor;
        ScreenshotController service;
        int reads = 0;
        service.setDesktopGrabber(
            [&](QString* error) {
                auto frames = screens(error);
                if (++reads == 2)
                    frames.last().pixels.fill(Qt::magenta);
                return frames;
            },
            layout());
        auto* clipboard = QGuiApplication::clipboard();
        clipboard->setText(QStringLiteral("Keep prior copy"));
        service.requestMonitorPreviews();
        QTRY_COMPARE(service.monitorPreviews().size(), 2);
        QCOMPARE(reads, 1);
        QCOMPARE(service.monitorPreviews()[0].value<QImage>().pixelColor(0, 0), QColor(Qt::cyan));
        QCOMPARE(service.monitorPreviews()[1].value<QImage>().pixelColor(0, 0), QColor(Qt::black));
        QVERIFY(!editor.dirty());
        QCOMPARE(clipboard->text(), QStringLiteral("Keep prior copy"));
        QSignalSpy done(&service, &ScreenshotController::finished);
        service.capture(&editor, {}, service.Monitor, service.Canvas, false, {}, 1);
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(reads, 2);
        QCOMPARE(editor.image().pixelColor(0, 0), QColor(Qt::magenta));
        QVERIFY(service.monitorPreviews().isEmpty());
        QCOMPARE(clipboard->text(), QStringLiteral("Keep prior copy"));
    }
    void staleDrawing_data() {
        QTest::addColumn<bool>("copy");
        QTest::newRow("copy-disabled") << false;
        QTest::newRow("copy-enabled") << true;
    }
    void wrongMirroredMonitor() {
        Editor editor;
        ScreenshotController service;
        auto monitors = layout();
        monitors[0].geometry = monitors[1].geometry;
        service.setDesktopGrabber(
            [](QString*) { return QList<openpaint::CaptureFrame>{screens(nullptr).last()}; },
            monitors);
        QSignalSpy failed(&service, &ScreenshotController::failed);
        service.capture(&editor, {}, service.Monitor, service.Canvas, false, {}, 0);
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(!editor.dirty());
    }
    void staleDrawing() {
        QFETCH(bool, copy);
        Editor editor;
        ScreenshotController service;
        service.setDesktopGrabber(screens, layout());
        auto* clipboard = QGuiApplication::clipboard();
        clipboard->setText(QStringLiteral("Keep prior copy"));
        QSignalSpy failed(&service, &ScreenshotController::failed);
        service.capture(&editor, {}, service.Monitor, service.Canvas, copy, {}, 1);
        editor.newDocument();
        QTRY_COMPARE(failed.count(), 1);
        if (copy)
            QCOMPARE(clipboard->image().pixelColor(0, 0), QColor(Qt::black));
        else
            QCOMPARE(clipboard->text(), QStringLiteral("Keep prior copy"));
        QVERIFY(!editor.dirty());
    }
};
QTEST_MAIN(ScreenshotTest)
#include "tst_screenshot.moc"
