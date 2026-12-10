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
    void eraserTipGeometry() {
        QImage base(48, 48, QImage::Format_ARGB32_Premultiplied);
        base.fill(Qt::red);
        for (const int width : {8, 9}) {
            const qreal center = 16 + (width % 2 ? 0.5 : 0);
            const int edge = int(center - width / 2.0);
            for (const bool transparent : {false, true}) {
                for (const bool square : {false, true}) {
                    Document document(base.size());
                    QVERIFY(document.reset(base));
                    const auto before = document.image();
                    QVERIFY(document.beginStroke({center, center}, Qt::white, width, transparent,
                                                 -1, 100, {}, square));
                    QVERIFY(document.commitStroke());
                    const auto erased = document.image();
                    const auto target = transparent ? QColor(Qt::transparent) : QColor(Qt::white);
                    QCOMPARE(erased.pixelColor(16, 16), target);
                    QCOMPARE(erased.pixelColor(edge, edge), square ? target : QColor(Qt::red));
                    const QRect bounds(edge, edge, width, width);
                    for (int y = 0; y < base.height(); ++y)
                        for (int x = 0; x < base.width(); ++x) {
                            if (bounds.contains(x, y))
                                continue;
                            if (!square && bounds.adjusted(-1, -1, 1, 1).contains(x, y)) {
                                // The existing round-cap rasterizer can round coverage to
                                // 1/255 immediately outside its mathematical boundary.
                                const auto actual = erased.pixel(x, y);
                                const auto original = before.pixel(x, y);
                                QVERIFY(qAbs(qRed(actual) - qRed(original)) <= 1);
                                QVERIFY(qAbs(qGreen(actual) - qGreen(original)) <= 1);
                                QVERIFY(qAbs(qBlue(actual) - qBlue(original)) <= 1);
                                QVERIFY(qAbs(qAlpha(actual) - qAlpha(original)) <= 1);
                            } else {
                                QCOMPARE(erased.pixel(x, y), before.pixel(x, y));
                            }
                        }
                    QVERIFY(document.undo());
                    QCOMPARE(document.image(), before);
                    QVERIFY(!document.canUndo());
                    QVERIFY(document.redo());
                    QCOMPARE(document.image(), erased);
                }
            }
        }
        // A moving square remains axis-aligned, including all diagonal directions.
        for (const int dx : {-12, 12})
            for (const int dy : {-12, 12}) {
                Document document(base.size());
                QVERIFY(document.reset(base));
                QVERIFY(document.beginStroke({24, 24}, Qt::white, 8, true, -1, 100, {}, true));
                document.extendStroke({qreal(24 + dx), qreal(24 + dy)});
                QVERIFY(document.commitStroke());
                const QPoint middle(24 + dx / 2, 24 + dy / 2);
                for (int y = middle.y() - 3; y < middle.y() + 3; ++y)
                    for (int x = middle.x() - 3; x < middle.x() + 3; ++x)
                        QCOMPARE(document.image().pixelColor(x, y).alpha(), 0);
                QCOMPARE(document.image().pixelColor(0, 0), QColor(Qt::red));
            }
    }
    void eraserSelectionAndProtection() {
        QImage base(32, 32, QImage::Format_ARGB32_Premultiplied);
        base.fill(QColor(160, 40, 60, 128));
        base.setPixelColor(12, 12, Qt::transparent);
        const QRegion selection = QRegion(QRect(8, 8, 12, 16)).subtracted(QRect(12, 12, 3, 3));
        for (const bool square : {false, true}) {
            for (const bool transparent : {false, true}) {
                Document document(base.size());
                QVERIFY(document.reset(base));
                const auto before = document.image();
                QVERIFY(document.setSelection(selection));
                QVERIFY(document.beginStroke({10, 10}, Qt::white, 10, transparent, -1, 100, {},
                                             square));
                document.extendStroke({26, 26});
                for (int y = 0; y < base.height(); ++y)
                    for (int x = 0; x < base.width(); ++x)
                        if (!selection.contains(QPoint(x, y)))
                            QCOMPARE(document.image().pixel(x, y), before.pixel(x, y));
                document.cancelStroke();
                QCOMPARE(document.image(), before);
                QVERIFY(!document.canUndo());
                QVERIFY(document.setLayerLocks(true, false, false));
                const auto lockedRevision = document.revision();
                QVERIFY(!document.beginStroke({10, 10}, Qt::white, 10, transparent, -1, 100, {},
                                              square));
                QCOMPARE(document.revision(), lockedRevision);
                QCOMPARE(document.image(), before);
                QVERIFY(document.setLayerLocks(false, true, false));
                QVERIFY(document.beginStroke({10, 10}, Qt::white, 10, transparent, -1, 100, {},
                                             square));
                document.cancelStroke(); // Position protection still permits erasing pixels.
                QVERIFY(document.setLayerLocks(false, false, true));
                QCOMPARE(
                    document.beginStroke({10, 10}, Qt::white, 10, transparent, -1, 100, {}, square),
                    !transparent);
                if (!transparent) {
                    document.extendStroke({20, 20});
                    for (int y = 0; y < base.height(); ++y)
                        for (int x = 0; x < base.width(); ++x)
                            QCOMPARE(document.image().pixelColor(x, y).alpha(),
                                     before.pixelColor(x, y).alpha());
                    document.cancelStroke();
                }
                QCOMPARE(document.image(), before);
            }
        }
    }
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

    void continuousRoundBrush() {
        Document doc({100, 54});
        const auto blank = doc.image();
        QVERIFY(doc.beginStroke({12.5, 30.5}, Qt::black, 20, false, 0));
        doc.extendStroke({84.5, 30.5});
        for (int x = 12; x <= 84; ++x)
            QCOMPARE(doc.image().pixelColor(x, 20), QColor(127, 127, 127));
        doc.cancelStroke();
        QCOMPARE(doc.image(), blank);

        // A fractional final segment reaches the pointer even when shorter
        // than the distance to the next conventional stamp.
        QVERIFY(doc.beginStroke({10.5, 20.5}, Qt::black, 8, false, 0));
        doc.extendStroke({11.5, 20.5});
        QCOMPARE(doc.image().pixelColor(15, 20), QColor(127, 127, 127));
        doc.cancelStroke();
        const QList<QPointF> curve{{6.5, 12.5},  {18.5, 5.5},  {30.5, 18.5},
                                   {46.5, 37.5}, {63.5, 45.5}, {84.5, 30.5}};
        auto draw = [&](bool split) {
            if (!doc.beginStroke(curve.first(), Qt::black, 1, false, 0))
                return QImage();
            for (int i = 1; i < curve.size(); ++i) {
                if (split)
                    doc.extendStroke((curve[i - 1] + curve[i]) / 2);
                doc.extendStroke(curve[i]);
            }
            const auto painted = doc.image();
            doc.cancelStroke();
            return painted;
        };
        const auto sparse = draw(false);
        QCOMPARE(draw(true), sparse);
        for (const auto& point : curve)
            QCOMPARE(sparse.pixelColor(int(point.x()), int(point.y())), QColor(Qt::black));
    }
    void brushSettingsSample() {
        const auto normal = Brush::preview(0, Qt::black, {300, 80}, 16);
        QVERIFY(!normal.isNull());
        QVERIFY(normal != Brush::preview(0, Qt::black, {300, 80}, 4));
        QVERIFY(normal != Brush::preview(0, Qt::red, {300, 80}, 16));
        QVERIFY(normal != Brush::preview(0, Qt::black, {300, 80}, 16, 50));
        for (const BrushSettings settings :
             {BrushSettings{60, 15, 100}, BrushSettings{100, 120, 100}, BrushSettings{100, 15, 50},
              BrushSettings{100, 15, 100, 60}})
            QVERIFY(normal != Brush::preview(0, Qt::black, {300, 80}, 16, 100, settings));
    }
    void brushCoverageAcrossTileEdges() {
        QImage original(400, 264, QImage::Format_ARGB32_Premultiplied);
        original.fill(Qt::white);
        for (const int style : {0, 1, 2, 6}) {
            QImage split = original, whole = original;
            Brush first, second;
            const QPointF start(119.5, 118.5), end(259.5, 258.5);
            QVERIFY(first.begin(original.size(), start, Qt::blue, 9, style, 72));
            QVERIFY(second.begin(original.size(), start, Qt::blue, 9, style, 72));
            first.extend(whole, original, end);
            for (int i = 0; i <= 140; ++i)
                second.extend(split, original, start + QPointF(i, i));
            QCOMPARE(whole, split);
            for (int i : {8, 9, 10, 136, 137, 138})
                QVERIFY(whole.pixelColor(119 + i, 118 + i) != Qt::white);
        }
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

    void gradientsStayInSeedComponent() {
        QImage base(11, 7, QImage::Format_ARGB32_Premultiplied);
        base.fill(Qt::white);
        for (int y = 0; y < base.height(); ++y)
            base.setPixelColor(5, y, Qt::black);
        QRegion selection(base.rect());
        selection -= QRect(2, 2, 1, 1);
        for (bool radial : {false, true}) {
            const auto patch =
                renderGradient(base, {1, 1}, {9, 5}, Qt::red, Qt::blue, radial, 100, selection);
            QCOMPARE(patch.rect, QRect(0, 0, 5, 7));
            QVERIFY(patch.image.pixelColor(4, 4) != QColor(Qt::white));
            QCOMPARE(patch.image.pixelColor(2, 2), QColor(Qt::white));
            QVERIFY(renderGradient(base, {2, 2}, {9, 5}, Qt::red, Qt::blue, radial, 100, selection)
                        .rect.isEmpty());
        }
    }

    void gradientSelectionUndoAndCancel() {
        Document doc({16, 16});
        const auto before = doc.image();
        const QRegion selection = QRegion(QRect(2, 2, 4, 4)) + QRegion(QRect(10, 10, 3, 3));
        const auto patch = renderGradient(before, {0, 0}, {16, 16}, Qt::red, Qt::blue, false, 100,
                                          selection, {}, false);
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
