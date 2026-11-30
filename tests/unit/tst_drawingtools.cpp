// SPDX-License-Identifier: GPL-3.0-or-later
#include "document/Document.h"
#include "tools/Brush.h"
#include "tools/Gradient.h"
#include "tools/Shape.h"
#include <QtTest>
#include <limits>
using namespace openpaint;

class DrawingToolsTest : public QObject {
    Q_OBJECT
  private slots:
    void outlineFormats() {
        QImage base(160, 80, QImage::Format_ARGB32_Premultiplied);
        base.fill(Qt::white);
        QList<QImage> outputs;
        for (int style = 0; style < 5; ++style) {
            const auto patch = renderShape(base, {10, 40}, {150, 40}, 0, Qt::black, Qt::transparent,
                                           3, true, false, 30, -30, {}, 100, style);
            QVERIFY(!patch.image.isNull());
            QVERIFY(!outputs.contains(patch.image));
            outputs.append(patch.image);
        }
        QVERIFY(renderShape(base, {10, 40}, {150, 40}, 0, Qt::black, Qt::transparent, 3, true,
                            false, 30, -30, {}, 100, 5)
                    .image.isNull());
    }

    void brushSettingsAndSampling() {
        const auto stroke = [](const BrushSettings& settings, bool subdivided) {
            QImage image(128, 64, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::white);
            const QImage original = image;
            Brush brush;
            if (!brush.begin(image.size(), {10, 32}, Qt::black, 20, 0, 60, {}, settings))
                return QImage();
            if (subdivided) {
                for (int x = 10; x <= 110; ++x)
                    brush.extend(image, original, {qreal(x), 32});
            } else {
                brush.extend(image, original, {110, 32});
            }
            return image;
        };
        const auto hard = stroke({}, false);
        const auto soft = stroke({0, 15, 100}, false);
        const auto spaced = stroke({100, 150, 100}, false);
        const auto lowFlow = stroke({100, 15, 10}, false);
        QVERIFY(!hard.isNull());
        QVERIFY(hard != soft);
        QVERIFY(hard != spaced);
        QVERIFY(hard != lowFlow);
        for (const auto settings :
             {BrushSettings{}, BrushSettings{0, 15, 100}, BrushSettings{100, 150, 100},
              BrushSettings{40, 8, 10}, BrushSettings{100, 15, 100, 70}})
            QCOMPARE(stroke(settings, false), stroke(settings, true));
        QImage original(128, 64, QImage::Format_ARGB32_Premultiplied);
        original.fill(Qt::white);
        QCOMPARE(stroke({100, 15, 0}, false), original);
        Brush brush;
        for (const auto settings : {BrushSettings{-1, 15, 100}, BrushSettings{101, 15, 100},
                                    BrushSettings{100, 0, 100}, BrushSettings{100, 201, 100},
                                    BrushSettings{100, 15, -1}, BrushSettings{100, 15, 101}})
            QVERIFY(!brush.begin({32, 32}, {10, 10}, Qt::black, 10, 0, 100, {}, settings));
    }

    void strokeStabilizationAndCancellation() {
        const auto stroke = [](int smoothing) {
            Document document({128, 64});
            const auto before = document.image();
            if (!document.beginStroke({10, 32}, Qt::black, 4, false, 0, 100,
                                      {100, 15, 100, smoothing}))
                return QImage();
            for (int x = 11; x <= 110; ++x)
                document.extendStroke({qreal(x), x % 2 ? 28.0 : 36.0});
            const auto preview = document.image();
            if (!document.commitStroke() || document.image() != preview || !document.undo() ||
                document.image() != before || !document.redo() || document.image() != preview)
                return QImage();
            if (!document.beginStroke({100, 45}, Qt::red, 4, false, 0, 100,
                                      {100, 15, 100, smoothing}))
                return QImage();
            document.extendStroke({50, 50});
            document.cancelStroke();
            return document.image() == preview ? preview : QImage();
        };
        const auto raw = stroke(0), smooth = stroke(100);
        QVERIFY(!raw.isNull());
        QVERIFY(!smooth.isNull());
        QVERIFY(raw != smooth);
        const auto height = [](const QImage& image) {
            QRect ink;
            for (int y = 0; y < image.height(); ++y)
                for (int x = 0; x < image.width(); ++x)
                    if (image.pixelColor(x, y).red() < 200)
                        ink = ink.united(QRect(x, y, 1, 1));
            return ink.height();
        };
        QVERIFY(height(smooth) < height(raw));
        Brush brush;
        QVERIFY(!brush.begin({32, 32}, {10, 10}, Qt::black, 10, 0, 100, {}, {100, 15, 100, -1}));
        QVERIFY(!brush.begin({32, 32}, {10, 10}, Qt::black, 10, 0, 100, {}, {100, 15, 100, 101}));
    }

    void gradientsAndTransparency() {
        QImage base(5, 5, QImage::Format_ARGB32_Premultiplied);
        base.fill(Qt::transparent);
        const auto linear = renderGradient(base, {0.5, 0.5}, {4.5, 0.5}, Qt::red, Qt::blue);
        QVERIFY(!linear.failed);
        QCOMPARE(linear.rect, base.rect());
        QCOMPARE(linear.image.pixelColor(0, 0), QColor(Qt::red));
        QCOMPARE(linear.image.pixelColor(4, 0), QColor(Qt::blue));
        QCOMPARE(linear.image.pixelColor(2, 0), QColor(128, 0, 128));
        const auto radial = renderGradient(base, {0.5, 0.5}, {4.5, 0.5}, Qt::red, Qt::blue, true);
        QCOMPARE(radial.image.pixelColor(0, 0), QColor(Qt::red));
        QCOMPARE(radial.image.pixelColor(0, 4), QColor(Qt::blue));
        QCOMPARE(radial.image.pixelColor(4, 4), QColor(Qt::blue));
        const auto alpha =
            renderGradient(base, {0.5, 0.5}, {4.5, 0.5}, QColor(255, 0, 0, 0), Qt::blue);
        QCOMPARE(alpha.image.pixelColor(2, 0), QColor(0, 0, 255, 128));
        base.fill(Qt::white);
        const auto translucent =
            renderGradient(base, {0.5, 0.5}, {4.5, 0.5}, Qt::black, Qt::black, false, 50);
        QCOMPARE(translucent.image.pixelColor(2, 2), QColor(127, 127, 127));
    }

    void gradientSelectionUndoAndCancel() {
        Document doc({16, 16});
        const auto before = doc.image();
        const QRegion selection = QRegion(QRect(2, 2, 4, 4)) + QRegion(QRect(10, 10, 3, 3));
        const auto patch =
            renderGradient(before, {0, 0}, {16, 16}, Qt::red, Qt::blue, false, 100, selection);
        QCOMPARE(patch.rect, selection.boundingRect());
        QCOMPARE(patch.image.pixelColor(6, 6), QColor(Qt::white));
        QVERIFY(doc.beginPreview());
        QVERIFY(doc.updatePreview(patch.image, patch.rect));
        doc.cancelStroke();
        QCOMPARE(doc.image(), before);
        QVERIFY(doc.beginPreview());
        QVERIFY(doc.updatePreview(patch.image, patch.rect));
        QVERIFY(doc.commitStroke());
        const auto after = doc.image();
        QVERIFY(after != before);
        QVERIFY(doc.undo());
        QCOMPARE(doc.image(), before);
        QVERIFY(doc.redo());
        QCOMPARE(doc.image(), after);
        const auto cancelled = std::make_shared<std::atomic_bool>(true);
        QVERIFY(
            renderGradient(before, {0, 0}, {16, 16}, Qt::red, Qt::blue, false, 100, {}, cancelled)
                .image.isNull());
        QVERIFY(renderGradient(before, {0, 0}, {0, 0}, Qt::red, Qt::blue).image.isNull());
        QVERIFY(
            renderGradient(before, {0, 0}, {16, 16}, Qt::red, Qt::blue, false, 0).image.isNull());
        QVERIFY(renderGradient(before, {std::numeric_limits<qreal>::infinity(), 0}, {16, 16},
                               Qt::red, Qt::blue)
                    .failed);
        QVERIFY(renderGradient(before, {0, 0}, {16, 16}, Qt::red, Qt::blue, false, 101).failed);
    }
};
QTEST_GUILESS_MAIN(DrawingToolsTest)
#include "tst_drawingtools.moc"
