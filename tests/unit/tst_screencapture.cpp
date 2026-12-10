// SPDX-License-Identifier: GPL-3.0-or-later
#include "platform/ScreenCapture.h"
#include <QPainter>
#include <QRasterWindow>
#include <QScreen>
#include <QtTest>
#include <memory>
#include <vector>

using namespace openpaint;

namespace {
QImage generatedScreen(QSize size, QColor color) {
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(color);
    return image;
}

class FixtureWindow : public QRasterWindow {
  public:
    QColor leftColor = QColor(109, 45, 23);
    bool painted = false;

  protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.fillRect(QRect(QPoint(), size()), QColor(17, 60, 155));
        painter.fillRect(QRect(0, 0, width() / 2, height()), leftColor);
        painted = true;
    }
};
} // namespace

class ScreenCaptureTest : public QObject {
    Q_OBJECT
  private slots:
    void monitorAndFractionalCrop() {
        auto image = generatedScreen({6, 6}, Qt::red);
        image.setDevicePixelRatio(1.5);
        image.setText(QStringLiteral("fixture"), QStringLiteral("generated"));
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                image.setPixelColor(x, y, QColor(35 * x, 40 * y, 55, 180));
        const QList<CaptureFrame> frames{{"Display", {-4, -2, 4, 4}, image}};
        QString error;
        const auto monitor = composeScreenCapture(frames, captureBounds(frames), &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(monitor.size(), QSize(6, 6));
        QCOMPARE(monitor.devicePixelRatio(), 1.0);
        QVERIFY(monitor.textKeys().isEmpty());
        QCOMPARE(monitor.pixel(5, 5), image.pixel(5, 5));
        const auto crop = composeScreenCapture(frames, {-3, -1, 2, 2}, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(crop.size(), QSize(3, 3));
        for (int y = 0; y < crop.height(); ++y)
            for (int x = 0; x < crop.width(); ++x)
                QCOMPARE(crop.pixel(x, y), image.pixel(x + 2, y + 2));
    }
    void mixedDensityAndMonitorGap() {
        auto left = generatedScreen({4, 2}, Qt::red);
        left.setPixelColor(3, 0, Qt::yellow);
        auto right = generatedScreen({8, 4}, QColor(0, 0, 255, 128));
        right.setDevicePixelRatio(2);
        const QList<CaptureFrame> frames{{"Left", {-5, 0, 4, 2}, left},
                                         {"Right", {0, -1, 4, 2}, right}};
        QString error;
        QCOMPARE(captureBounds(frames), QRect(-5, -1, 9, 3));
        const auto all = composeScreenCapture(frames, captureBounds(frames), &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(all.size(), QSize(18, 6));
        QCOMPARE(all.pixelColor(0, 2), QColor(Qt::red));
        QCOMPARE(all.pixelColor(7, 3), QColor(Qt::yellow));
        QCOMPARE(all.pixelColor(8, 2), QColor(Qt::transparent));
        QCOMPARE(all.pixel(10, 0), right.pixel(0, 0));
        QCOMPARE(all.pixel(17, 3), right.pixel(7, 3));
        QCOMPARE(all.pixelColor(17, 4), QColor(Qt::transparent));
        const auto strip = composeScreenCapture(frames, {-2, 0, 3, 1}, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(strip.size(), QSize(6, 2));
        QCOMPARE(strip.pixelColor(0, 0), QColor(Qt::yellow));
        QCOMPARE(strip.pixelColor(2, 0), QColor(Qt::transparent));
        QCOMPARE(strip.pixel(5, 1), right.pixel(1, 3));
        // Selecting just the lower-density monitor must preserve its native resolution.
        const auto justLeft = composeScreenCapture(frames, frames[0].geometry, &error);
        QCOMPARE(justLeft.size(), left.size());
        QCOMPARE(justLeft.pixel(3, 0), left.pixel(3, 0));
    }
    void rejectEmptyAndOversizedOutput() {
        const auto red = generatedScreen({2, 2}, Qt::red);
        const QList<CaptureFrame> frames{{"Left", {0, 0, 2, 2}, red},
                                         {"Right", {33000, 0, 2, 2}, red}};
        QString error;
        QVERIFY(composeScreenCapture({}, QRect(0, 0, 2, 2), &error).isNull());
        QVERIFY(!error.isEmpty());
        QVERIFY(composeScreenCapture(frames, QRect(15, 0, 2, 2), &error).isNull());
        QVERIFY(!error.isEmpty());
        QVERIFY(composeScreenCapture(frames, captureBounds(frames), &error).isNull());
        QVERIFY(!error.isEmpty());
        QCOMPARE(composeScreenCapture(frames, {33000, 0, 1, 1}, &error).size(), QSize(1, 1));
        QVERIFY(error.isEmpty());
    }
    void isolatedX11Grab() {
        const int screenCount = qEnvironmentVariableIntValue("OPENPAINT_TEST_ISOLATED_SCREEN");
        if (screenCount <= 0 || QGuiApplication::platformName() != QStringLiteral("xcb"))
            QSKIP("Set the screen count only on a private Xvfb display for the generated fixture.");
        auto* screen = QGuiApplication::primaryScreen();
        QVERIFY(screen);
        std::vector<std::unique_ptr<FixtureWindow>> windows;
        const auto screens = QGuiApplication::screens();
        QCOMPARE(screens.size(), screenCount);
        for (auto* display : screens) {
            auto fixture = std::make_unique<FixtureWindow>();
            fixture->leftColor = QColor(109, 45 + int(windows.size()), 23);
            fixture->setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
            fixture->setScreen(display);
            fixture->setGeometry(display->geometry());
            fixture->show();
            QVERIFY(QTest::qWaitForWindowExposed(fixture.get()));
            QTRY_VERIFY(fixture->painted);
            windows.push_back(std::move(fixture));
        }
        QGuiApplication::sync();
        QString error;
        const auto frames = grabDesktopFrames(&error, screen);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(frames.size(), 1);
        QCOMPARE(frames.first().geometry.topLeft(), screen->geometry().topLeft());
        QCOMPARE(frames.first().geometry.size(), frames.first().pixels.size());
        QCOMPARE(frames.first().geometry.size(),
                 screen->geometry().size() * screen->devicePixelRatio());
        const auto image = composeScreenCapture(frames, captureBounds(frames), &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(image.pixelColor(image.width() / 4, image.height() / 2), QColor(109, 45, 23));
        QCOMPARE(image.pixelColor(3 * image.width() / 4, image.height() / 2), QColor(17, 60, 155));
        const auto allFrames = grabDesktopFrames(&error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(allFrames.size(), screens.size());
        const auto bounds = captureBounds(allFrames);
        const auto all = composeScreenCapture(allFrames, bounds, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        for (qsizetype i = 0; i < allFrames.size(); ++i) {
            const QRect rect = allFrames[i].geometry.translated(-bounds.topLeft());
            const QPoint sample = rect.topLeft() + QPoint(rect.width() / 4, rect.height() / 2);
            QCOMPARE(all.pixelColor(sample), windows[i]->leftColor);
        }
    }
    void isolatedWindowsGrab() {
        if (qEnvironmentVariableIntValue("OPENPAINT_TEST_CI_WINDOWS_SCREEN") != 1 ||
            QGuiApplication::platformName() != QStringLiteral("windows"))
            QSKIP("Enable only on a Windows test desktop with the generated fullscreen fixture.");
        auto* screen = QGuiApplication::primaryScreen();
        QVERIFY(screen);
        FixtureWindow fixture;
        fixture.setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        fixture.setScreen(screen);
        fixture.setGeometry(screen->geometry());
        fixture.showFullScreen();
        fixture.raise();
        fixture.requestActivate();
        QVERIFY(QTest::qWaitForWindowExposed(&fixture));
        QTRY_VERIFY(fixture.painted);
        QGuiApplication::sync();
        QString error;
        // An exposed window may still be waiting for its first frame in DWM.
        const auto fixtureVisibleInCapture = [&] {
            const auto frames = grabDesktopFrames(&error, screen);
            if (frames.size() != 1)
                return false;
            const auto image = composeScreenCapture(frames, frames.first().geometry, &error);
            return !image.isNull() && frames.first().name == screen->name() &&
                   frames.first().geometry.size() == image.size() &&
                   image.pixelColor(image.width() / 4, image.height() / 2) == fixture.leftColor &&
                   image.pixelColor(3 * image.width() / 4, image.height() / 2) ==
                       QColor(17, 60, 155);
        };
        QTRY_VERIFY2_WITH_TIMEOUT(fixtureVisibleInCapture(), qPrintable(error), 5000);
    }
};
QTEST_MAIN(ScreenCaptureTest)
#include "tst_screencapture.moc"
