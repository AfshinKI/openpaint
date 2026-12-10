// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/Editor.h"
#include "io/ImageIo.h"
#include "tools/BackgroundRemoval.h"
#include "tools/Fill.h"
#include "tools/Shape.h"
#include <QColorSpace>
#include <QFileInfo>
#include <QScopeGuard>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>
#include <limits>
class SampleEditor : public Editor {
  public:
    void reset(const QImage& image) {
        document.reset(image);
    }
};
class EditorTest : public QObject {
    Q_OBJECT
  private slots:
    void gradientUndoCancelAndSelection() {
        SampleEditor editor;
        QImage base(20, 20, QImage::Format_ARGB32_Premultiplied);
        base.fill(Qt::white);
        editor.reset(base);
        base = editor.image();
        editor.setTool(Editor::Tool::Select);
        editor.begin({2, 2}, false);
        editor.extend({11, 11});
        editor.endGesture();
        editor.setTool(Editor::Tool::Gradient);
        QCOMPARE(editor.selectionRect(), QRect(2, 2, 10, 10));
        editor.primary = Qt::black;
        editor.secondary = Qt::red;
        editor.begin({2, 2}, false);
        editor.extend({11, 2});
        QVERIFY(editor.gradientActive());
        QCOMPARE(editor.image(), base);
        QCOMPARE(editor.image().pixel(15, 15), base.pixel(15, 15));
        editor.cancel();
        QCOMPARE(editor.image(), base);
        QCOMPARE(editor.selectionRect(), QRect(2, 2, 10, 10));
        editor.begin({2, 2}, false);
        editor.extend({11, 2});
        editor.endGesture();
        QTRY_VERIFY(!editor.busy());
        const auto applied = editor.image();
        QVERIFY(applied != base);
        QCOMPARE(applied.pixel(15, 15), base.pixel(15, 15));
        editor.undo();
        QCOMPARE(editor.image(), base);
        editor.redo();
        QCOMPARE(editor.image(), applied);
    }
    void fillModesRespectSelectionHoles() {
        SampleEditor editor;
        QImage base(20, 20, QImage::Format_ARGB32_Premultiplied);
        base.fill(Qt::white);
        editor.reset(base);
        base = editor.image();
        editor.setTool(Editor::Tool::Select);
        editor.begin({5, 5}, false);
        editor.extend({10, 10});
        editor.endGesture();
        editor.invertSelection();
        const auto mask = editor.selection();
        editor.fillAllMatching = true;
        editor.primary = Qt::red;
        editor.setTool(Editor::Tool::Fill);
        editor.begin({2, 2}, false);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image().pixelColor(19, 19), QColor(Qt::red));
        QCOMPARE(editor.image().pixelColor(7, 7), QColor(Qt::white));
        editor.undo();
        editor.setTool(Editor::Tool::Gradient);
        QCOMPARE(editor.selection(), mask);
        editor.gradientRadial = true;
        editor.gradientConnectedOnly = false;
        editor.secondary = Qt::blue;
        editor.begin({2, 2}, false);
        editor.extend({15, 15});
        editor.endGesture();
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image().pixelColor(19, 19), QColor(Qt::blue));
        QCOMPARE(editor.image().pixelColor(7, 7), QColor(Qt::white));
        editor.undo();
        QCOMPARE(editor.image(), base);
    }
    void enteringFillCommitsFloatingPasteAndKeepsItsMask() {
        Editor editor;
        const auto base = editor.image();
        QImage snip(10, 12, QImage::Format_ARGB32_Premultiplied);
        snip.fill(Qt::white);
        snip.setPixelColor(1, 1, Qt::blue);
        QVERIFY(editor.pasteImage(snip, {20, 10}));
        editor.primary = Qt::red;
        editor.fillAllMatching = true;
        editor.setTool(Editor::Tool::Fill);
        QVERIFY(!editor.floatingActive());
        QCOMPARE(editor.selectionRect(), QRect(20, 10, 10, 12));
        editor.begin({20, 10}, false);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image().pixelColor(20, 10), QColor(Qt::red));
        QCOMPARE(editor.image().pixelColor(21, 11), QColor(Qt::blue));
        QCOMPARE(editor.image().pixelColor(1, 1), QColor(Qt::white));
        editor.undo();
        QCOMPARE(editor.image().pixelColor(20, 10), QColor(Qt::white));
        QCOMPARE(editor.image().pixelColor(21, 11), QColor(Qt::blue));
        editor.undo();
        QCOMPARE(editor.image(), base);
    }
    void persistentBrushPresets() {
        QSettings original(QSettings::IniFormat, QSettings::UserScope, "OpenPaint", "OpenPaint");
        const auto oldRoot =
            QFileInfo(QFileInfo(original.fileName()).absolutePath()).absolutePath();
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temporary.path());
        const auto restore = qScopeGuard(
            [&] { QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, oldRoot); });
        Editor first;
        const auto before = first.image();
        first.brushStyle = 3;
        first.brushSize = 17;
        first.opacity = 63;
        first.brushHardness = 23;
        first.brushSpacing = 9;
        first.brushFlow = 42;
        first.brushStabilization = 77;
        QVERIFY(first.saveBrushPreset("Soft ink"));
        QCOMPARE(first.brushPresets(), QStringList{"Soft ink"});
        Editor reopened;
        QVERIFY(reopened.loadBrushPreset("Soft ink"));
        QCOMPARE(reopened.brushStyle, 3);
        QCOMPARE(reopened.brushSize, 17);
        QCOMPARE(reopened.opacity, 63);
        QCOMPARE(reopened.brushHardness, 23);
        QCOMPARE(reopened.brushSpacing, 9);
        QCOMPARE(reopened.brushFlow, 42);
        QCOMPARE(reopened.brushStabilization, 77);
        reopened.brushFlow = 11;
        QVERIFY(reopened.saveBrushPreset("Soft ink"));
        QCOMPARE(reopened.brushPresets().size(), 1);
        QVERIFY(first.loadBrushPreset("Soft ink"));
        QCOMPARE(first.brushFlow, 11);
        QVERIFY(!first.saveBrushPreset("\n"));
        first.brushFlow = 101;
        QVERIFY(!first.saveBrushPreset("Invalid"));
        QVERIFY(!first.loadBrushPreset("Missing"));
        QVERIFY(first.removeBrushPreset("Soft ink"));
        QVERIFY(reopened.brushPresets().isEmpty());
        QCOMPARE(first.image(), before);
        QVERIFY(!first.dirty());
        QVERIFY(!first.canUndo());
    }

    void gradientFileLifecycleWaits() {
        QTemporaryDir directory;
        for (int action = 0; action < 3; ++action) {
            SampleEditor editor;
            QImage base(20, 20, QImage::Format_ARGB32_Premultiplied);
            base.fill(Qt::white);
            editor.reset(base);
            base = editor.image();
            editor.setTool(Editor::Tool::Gradient);
            editor.primary = Qt::black;
            editor.secondary = Qt::red;
            editor.begin({0, 0}, false);
            editor.extend({19, 0});
            QSignalSpy saved(&editor, &Editor::saved);
            const auto path = QUrl::fromLocalFile(
                directory.filePath(QStringLiteral("gradient%1.png").arg(action)));
            if (action == 0)
                editor.newDocument();
            else if (action == 1)
                editor.openFile(path);
            else
                editor.saveFile(path);
            // Finishing the gesture starts a worker. Never reset/open/save its old snapshot.
            QVERIFY(editor.busy());
            QCOMPARE(editor.imageSize(), QSize(20, 20));
            QVERIFY(!QFileInfo::exists(path.toLocalFile()));
            if (action == 2) {
                QCOMPARE(saved.count(), 1);
                QVERIFY(!saved.takeFirst()[0].toBool());
            }
            QTRY_VERIFY(!editor.busy());
            QVERIFY(editor.image() != base);
            QVERIFY(editor.dirty());
            editor.saveFile(path);
            QTRY_VERIFY(!editor.busy());
            QVERIFY(QFileInfo::exists(path.toLocalFile()));
            QVERIFY(!editor.dirty());
        }
    }
    void backgroundRemovalPreservesEnclosedAndUndo() {
        SampleEditor editor;
        QImage base(20, 20, QImage::Format_ARGB32_Premultiplied);
        base.fill(Qt::white);
        for (int y = 5; y < 15; ++y)
            for (int x = 5; x < 15; ++x)
                base.setPixelColor(x, y, Qt::black);
        base.setPixelColor(10, 10, Qt::white);
        editor.reset(base);
        base = editor.image();
        editor.removeBackground(0);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image().pixelColor(0, 0).alpha(), 0);
        QCOMPARE(editor.image().pixelColor(10, 10), QColor(Qt::white));
        QCOMPARE(editor.image().pixelColor(5, 5), QColor(Qt::black));
        editor.undo();
        QCOMPARE(editor.image(), base);
        const auto token = std::make_shared<std::atomic_bool>(true);
        const auto cancelled = openpaint::removeBackground(base, 24, token);
        QVERIFY(cancelled.image.isNull());
        token->store(false);
        const auto invalid = openpaint::removeBackground(base, 256, token);
        QVERIFY(invalid.failed);
        const auto clipped = openpaint::removeBackground(base, 0, token, QRegion(0, 0, 2, 2));
        QCOMPARE(clipped.image.pixelColor(3, 0), QColor(Qt::white));
        QCOMPARE(clipped.image.pixelColor(0, 0).alpha(), 0);
    }
    void dashedShapePreviewHistory() {
        Editor editor;
        const auto base = editor.image();
        editor.setTool(Editor::Tool::Shape);
        editor.shapeKind = 0;
        editor.brushSize = 2;
        editor.begin({20, 30}, false);
        editor.extend({200, 30});
        editor.endGesture();
        const auto solid = editor.image();
        editor.setProperty("shapeDashed", true);
        const auto dashed = editor.image();
        QVERIFY(dashed != solid);
        int gaps = 0, strokes = 0;
        for (int x = 25; x < 195; ++x) {
            if (dashed.pixel(x, 30) == base.pixel(x, 30))
                ++gaps;
            else
                ++strokes;
            QVERIFY(solid.pixel(x, 30) != base.pixel(x, 30));
        }
        QVERIFY(gaps > 10);
        QVERIFY(strokes > 10);
        editor.setProperty("shapeDashed", false);
        QCOMPARE(editor.image(), solid);
        editor.setProperty("shapeDashed", true);
        QCOMPARE(editor.image(), dashed);
        editor.finish();
        editor.undo();
        QCOMPARE(editor.image(), base);
        editor.redo();
        QCOMPARE(editor.image(), dashed);
    }

    void extensionlessDocumentRoundTrip() {
        for (int format : {0, 5}) {
            QTemporaryDir dir;
            Editor editor;
            editor.begin({20, 20}, false);
            editor.finish();
            if (format == 5)
                editor.addLayer();
            const auto expected = editor.image();
            const auto url = QUrl::fromLocalFile(dir.filePath("drawing"));
            QSignalSpy errors(&editor, &Editor::errorChanged);
            editor.saveFile(url, format);
            QTRY_VERIFY(!editor.busy());
            QCOMPARE(errors.size(), 0);
            QVERIFY(!editor.dirty());
            QCOMPARE(editor.fileUrl(), url);
            QCOMPARE(editor.needsProject(), format == 5);
            editor.newDocument();
            editor.openFile(url);
            QTRY_VERIFY(!editor.busy());
            QCOMPARE(errors.size(), 0);
            QCOMPARE(editor.image(), expected);
            QCOMPARE(editor.needsProject(), format == 5);
            QCOMPARE(editor.fileUrl(), url);
            editor.begin({40, 40}, false);
            editor.finish();
            const auto changed = editor.image();
            editor.saveFile(url);
            QTRY_VERIFY(!editor.busy());
            QCOMPARE(errors.size(), 0);
            QVERIFY(!editor.dirty());
            editor.newDocument();
            editor.openFile(url);
            QTRY_VERIFY(!editor.busy());
            QCOMPARE(editor.image(), changed);
        }
    }
    void extensionlessExportsAreQuiet() {
        QTemporaryDir dir;
        Editor editor;
        editor.begin({20, 20}, false);
        editor.finish();
        const auto original = editor.image();
        QSignalSpy notices(&editor, &Editor::noticeChanged);
        QSignalSpy errors(&editor, &Editor::errorChanged);
        QSignalSpy exports(&editor, &Editor::exported);
        for (int format = 0; format < 5; ++format) {
            const auto path = dir.filePath(QString("copy%1").arg(format));
            editor.exportFile(QUrl::fromLocalFile(path), format, 90, true, true, Qt::white);
            QTRY_VERIFY(!editor.busy());
            QCOMPARE(errors.size(), 0);
            QVERIFY(exports.last().first().toBool());
            QVERIFY(openpaint::loadImage(path).ok());
            QVERIFY(editor.dirty());
            QCOMPARE(editor.image(), original);
        }
        QCOMPARE(notices.size(), 0);
        const auto wrong = QUrl::fromLocalFile(dir.filePath("drawing.jpg"));
        editor.saveFile(wrong, 0);
        QCOMPARE(errors.size(), 1);
        QVERIFY(editor.dirty());
        QVERIFY(!QFileInfo::exists(wrong.toLocalFile()));
    }

    void shapeRotationMoveResizeAndHistory() {
        Editor editor;
        editor.setTool(Editor::Tool::Shape);
        editor.shapeKind = 1;
        editor.shapeFill = true;
        editor.secondary = Qt::red;
        const auto base = editor.image();
        editor.begin({100, 100}, false);
        editor.extend({180, 140});
        editor.endGesture();
        const auto unrotated = editor.image();
        const auto center = editor.resizeBounds().center();
        editor.setShapeRotation(90);
        QCOMPARE(editor.resizeBounds().center(), center);
        QCOMPARE(editor.resizeBounds().size(), QSizeF(40, 80));
        QCOMPARE(editor.image().pixelColor(140, 90), QColor(Qt::red));
        QCOMPARE(editor.image().pixelColor(110, 120), base.pixelColor(110, 120));
        const auto rotated = editor.image();
        editor.setShapeRotation(std::numeric_limits<qreal>::quiet_NaN());
        QCOMPARE(editor.image(), rotated);
        editor.setShapeRotation(0);
        QCOMPARE(editor.image(), unrotated);
        editor.setShapeRotation(90);
        editor.moveActiveBounds(220, 180);
        QCOMPARE(editor.resizeBounds(), QRectF(220, 180, 40, 80));
        editor.resizeActiveBounds(220, 180, 80, 160);
        QCOMPARE(editor.resizeBounds(), QRectF(220, 180, 80, 160));
        QCOMPARE(editor.shapeRotation(), 90.0);
        const auto result = editor.image();
        editor.finish();
        editor.undo();
        QCOMPARE(editor.image(), base);
        QVERIFY(!editor.canUndo());
        editor.redo();
        QCOMPARE(editor.image(), result);
        QTemporaryDir dir;
        const auto url = QUrl::fromLocalFile(dir.filePath("rotated.png"));
        editor.saveFile(url);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(openpaint::loadPng(url.toLocalFile()).image, result);
        editor.begin({20, 20}, false);
        editor.extend({80, 80});
        editor.endGesture();
        QCOMPARE(editor.shapeRotation(), 0.0);
        editor.setShapeRotation(35);
        editor.cancel();
        QCOMPARE(editor.image(), result);
    }
    void rotateAllShapeTypes() {
        for (int kind = 0; kind < openpaint::ShapeCount; ++kind) {
            Editor editor;
            editor.setTool(Editor::Tool::Shape);
            editor.shapeKind = kind;
            editor.shapeFill = true;
            editor.selectRect(100, 100, 60, 60);
            const auto base = editor.image();
            editor.begin({105, 110}, false);
            editor.extend({180, 140});
            editor.endGesture();
            if (openpaint::isPointShape(kind)) {
                editor.begin({120, 190}, false);
                editor.endGesture();
            }
            const auto originalPreview = editor.image();
            editor.setShapeRotation(37);
            const auto rotated = editor.image();
            QCOMPARE(rotated.pixelColor(180, 140), base.pixelColor(180, 140));
            editor.setShapeRotation(397);
            QCOMPARE(editor.image(), rotated);
            editor.setShapeRotation(0);
            QCOMPARE(editor.image(), originalPreview);
            editor.cancel();
            QCOMPARE(editor.image(), base);
        }
    }

    void matchingFillMode() {
        SampleEditor editor;
        QImage fixture(12, 8, QImage::Format_ARGB32_Premultiplied);
        fixture.fill(Qt::white);
        for (int y = 0; y < 8; ++y)
            fixture.setPixelColor(5, y, Qt::black);
        fixture.setColorSpace(QColorSpace::SRgb);
        editor.reset(fixture);
        auto token = std::make_shared<std::atomic_bool>(true);
        QVERIFY(openpaint::fillRegion(fixture, {1, 1}, Qt::red, 0, token, {}, false, 100, true)
                    .image.isNull());
        token->store(false);
        QVERIFY(openpaint::fillRegion(fixture, {1, 1}, Qt::white, 0, token, {}, false, 100, true)
                    .image.isNull());
        editor.primary = Qt::red;
        editor.setTool(Editor::Tool::Fill);
        QVERIFY(!editor.fillAllMatching);
        editor.begin({1, 1}, false);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image().pixelColor(10, 1), QColor(Qt::white));
        editor.undo();
        editor.fillAllMatching = true;
        editor.begin({1, 1}, false);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image().pixelColor(1, 1), QColor(Qt::red));
        QCOMPARE(editor.image().pixelColor(10, 1), QColor(Qt::red));
        QCOMPARE(editor.image().pixelColor(5, 1), QColor(Qt::black));
        const auto filled = editor.image();
        editor.undo();
        QCOMPARE(editor.image(), fixture);
        editor.redo();
        QCOMPARE(editor.image(), filled);
        editor.undo();
        editor.selectRect(0, 0, 12, 4);
        editor.secondary = Qt::transparent;
        editor.begin({1, 1}, true);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image().pixelColor(10, 1), QColor(Qt::transparent));
        QCOMPARE(editor.image().pixelColor(10, 6), QColor(Qt::white));
        editor.undo();
        QCOMPARE(editor.image(), fixture);
    }
    void drawingToolOpacity() {
        for (auto tool : {Editor::Tool::Pencil, Editor::Tool::Fill, Editor::Tool::Shape}) {
            SampleEditor editor;
            QImage image(64, 64, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::white);
            editor.reset(image);
            const auto base = editor.image();
            editor.setTool(tool);
            editor.opacity = 50;
            editor.brushSize = 12;
            editor.begin({20, 20}, false);
            editor.extend({40, 20});
            editor.endGesture();
            QTRY_VERIFY(!editor.busy());
            QCOMPARE(editor.image().pixelColor(30, 20), QColor(128, 128, 128));
            if (tool == Editor::Tool::Shape) {
                editor.opacity = 25;
                emit editor.settingsChanged();
                QCOMPARE(editor.image().pixelColor(30, 20), QColor(191, 191, 191));
                editor.opacity = 0;
                emit editor.settingsChanged();
                QCOMPARE(editor.image(), base);
                editor.opacity = 50;
                emit editor.settingsChanged();
            }
            editor.commitPreview();
            const auto painted = editor.image();
            editor.undo();
            QCOMPARE(editor.image(), base);
            editor.redo();
            QCOMPARE(editor.image(), painted);
        }
    }
    void smartGuideMoves() {
        SampleEditor editor;
        QImage base(100, 80, QImage::Format_ARGB32_Premultiplied);
        base.fill(Qt::white);
        base.setColorSpace(QColorSpace::SRgb);
        editor.reset(base);
        QImage patch(20, 20, base.format());
        patch.fill(Qt::red);
        editor.pasteImage(patch);
        QVERIFY(!editor.smartGuides());
        editor.moveActiveBounds(38, 28, 6);
        QCOMPARE(editor.floatingPosition(), QPoint(38, 28));
        editor.setSmartGuides(true);
        editor.moveActiveBounds(38, 28, 6);
        QCOMPARE(editor.floatingPosition(), QPoint(40, 30));
        QCOMPARE(editor.guidePosition(), QPointF(50, 40));
        editor.moveActiveBounds(38, 28, 0);
        QCOMPARE(editor.floatingPosition(), QPoint(38, 28));
        QCOMPARE(editor.guidePosition(), QPointF(-1, -1));
        editor.moveActiveBounds(78, 58, 6);
        QCOMPARE(editor.floatingPosition(), QPoint(80, 60));
        QCOMPARE(editor.guidePosition(), QPointF(100, 80));
        editor.endGesture();
        QCOMPARE(editor.guidePosition(), QPointF(-1, -1));
        const auto moved = editor.image();
        editor.commitPreview();
        editor.undo();
        QCOMPARE(editor.image(), base);
        editor.redo();
        QCOMPARE(editor.image(), moved);
        editor.pasteImage(patch);
        editor.moveActiveBounds(2, 2, 6);
        QCOMPARE(editor.floatingPosition(), QPoint(0, 0));
        editor.setSmartGuides(false);
        QCOMPARE(editor.guidePosition(), QPointF(-1, -1));
        editor.cancel();
        QCOMPARE(editor.image(), moved);
        editor.selectRect(80, 60, 20, 20);
        editor.setSmartGuides(true);
        editor.moveActiveBounds(2, 2, 6);
        QCOMPARE(editor.floatingPosition(), QPoint(0, 0));
        QCOMPARE(editor.image().pixelColor(1, 1), QColor(Qt::red));
        QVERIFY(editor.image().pixelColor(81, 61) != QColor(Qt::red));
        editor.cancel();
        QCOMPARE(editor.image(), moved);
        QImage oddPatch(21, 21, patch.format());
        oddPatch.fill(Qt::red);
        editor.pasteImage(oddPatch);
        editor.moveActiveBounds(38, 28, 6);
        QCOMPARE(editor.floatingPosition(), QPoint(38, 28));
        QCOMPARE(editor.guidePosition(), QPointF(-1, -1));
        editor.cancel();
    }
    void smartGuideShapeMoves() {
        SampleEditor editor;
        QImage base(100, 80, QImage::Format_ARGB32_Premultiplied);
        base.fill(Qt::white);
        base.setColorSpace(QColorSpace::SRgb);
        editor.reset(base);
        editor.setSmartGuides(true);
        editor.setTool(Editor::Tool::Shape);
        editor.begin({10, 10}, false);
        editor.extend({30, 30});
        editor.endGesture();
        const auto size = editor.resizeBounds().size();
        editor.moveActiveBounds(2, 2, 6);
        QCOMPARE(editor.resizeBounds().topLeft(), QPointF(0, 0));
        QCOMPARE(editor.resizeBounds().size(), size);
        editor.cancel();
        QCOMPARE(editor.image(), base);
        QCOMPARE(editor.guidePosition(), QPointF(-1, -1));
    }
    void eraserUsesPaperOrTransparency() {
        SampleEditor editor;
        QImage fixture(24, 24, QImage::Format_ARGB32_Premultiplied);
        fixture.fill(Qt::red);
        fixture.setColorSpace(QColorSpace::SRgb);
        editor.reset(fixture);
        editor.secondary = Qt::green;
        editor.brushSize = 5;
        editor.setTool(Editor::Tool::Eraser);
        for (const bool transparent : {false, true}) {
            editor.transparentEraser = transparent;
            for (const bool rightButton : {false, true}) {
                editor.begin({12, 12}, rightButton);
                editor.endGesture();
                const auto erased = editor.image();
                QCOMPARE(erased.pixelColor(12, 12),
                         transparent ? QColor(Qt::transparent) : QColor(Qt::white));
                QCOMPARE(erased.pixelColor(0, 0), QColor(Qt::red));
                editor.undo();
                QCOMPARE(editor.image(), fixture);
                editor.redo();
                QCOMPARE(editor.image(), erased);
                editor.undo();
                editor.begin({12, 12}, rightButton);
                editor.cancel();
                QCOMPARE(editor.image(), fixture);
            }
        }
    }
    void eraserShapeSettingsAndStrokeCapture() {
        SampleEditor editor;
        QImage fixture(48, 32, QImage::Format_ARGB32_Premultiplied);
        fixture.fill(Qt::red);
        fixture.setColorSpace(QColorSpace::SRgb);
        editor.reset(fixture);
        QVERIFY(!editor.eraserSquare());
        QSignalSpy settings(&editor, &Editor::settingsChanged);
        QSignalSpy shape(&editor, &Editor::eraserSquareChanged);
        QVERIFY(editor.setProperty("eraserSquare", true));
        QVERIFY(editor.eraserSquare());
        QCOMPARE(settings.count(), 1);
        QCOMPARE(shape.count(), 1);
        editor.setEraserSquare(true);
        QCOMPARE(settings.count(), 1);
        QCOMPARE(editor.image(), fixture);
        QVERIFY(!editor.dirty());
        QVERIFY(!editor.canUndo());
        editor.setTool(Editor::Tool::Eraser);
        for (const bool square : {false, true}) {
            for (const bool transparent : {false, true}) {
                editor.setEraserSquare(square);
                editor.transparentEraser = transparent;
                editor.brushSize = 10;
                editor.begin({12, 12}, false);
                // Settings remain available, but a running stroke retains its tip,
                // width and paper/transparent mode until release or cancellation.
                editor.setEraserSquare(!square);
                editor.transparentEraser = !transparent;
                editor.brushSize = 2;
                editor.extend({26, 12});
                editor.endGesture();
                const auto erased = editor.image();
                const auto target = transparent ? QColor(Qt::transparent) : QColor(Qt::white);
                QCOMPARE(erased.pixelColor(26, 12), target);
                QCOMPARE(erased.pixelColor(30, 16), square ? target : QColor(Qt::red));
                QCOMPARE(erased.pixelColor(31, 16), QColor(Qt::red));
                editor.undo();
                QCOMPARE(editor.image(), fixture);
                QVERIFY(!editor.canUndo());
                editor.redo();
                QCOMPARE(editor.image(), erased);
                editor.undo();
                editor.begin({12, 12}, false);
                editor.extend({26, 12});
                editor.cancel();
                QCOMPARE(editor.image(), fixture);
                QVERIFY(!editor.canUndo());
            }
        }
    }
    void fillAlwaysSmoothAndExact() {
        SampleEditor editor;
        QImage fixture(12, 8, QImage::Format_ARGB32_Premultiplied);
        fixture.fill(Qt::white);
        for (int y = 0; y < fixture.height(); ++y) {
            fixture.setPixelColor(5, y, QColor(128, 128, 128));
            fixture.setPixelColor(6, y, Qt::black);
        }
        fixture.setPixelColor(2, 2, QColor(255, 254, 255));
        fixture.setColorSpace(QColorSpace::SRgb);
        editor.reset(fixture);
        editor.primary = Qt::black;
        editor.setTool(Editor::Tool::Fill);
        editor.begin({0, 0}, false);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image().pixelColor(5, 3), QColor(Qt::black));
        QCOMPARE(editor.image().pixelColor(10, 3), QColor(Qt::white));
        QCOMPARE(editor.image().pixelColor(2, 2), QColor(255, 254, 255));
        editor.undo();
        QCOMPARE(editor.image(), fixture);
    }
    void switchingToolsClearsSelection() {
        Editor editor;
        editor.selectRect(10, 10, 30, 30);
        const auto original = editor.image();
        editor.setTool(Editor::Tool::Brush);
        QVERIFY(!editor.hasSelection());
        QCOMPARE(editor.image(), original);
        QVERIFY(!editor.canUndo());
        QImage paste(10, 10, QImage::Format_ARGB32_Premultiplied);
        paste.fill(Qt::red);
        editor.pasteImage(paste);
        QVERIFY(editor.floatingActive());
        const auto preview = editor.image();
        editor.setTool(Editor::Tool::Pencil);
        QVERIFY(!editor.floatingActive());
        QVERIFY(!editor.hasSelection());
        QCOMPARE(editor.image(), preview);
        editor.undo();
        QCOMPARE(editor.image(), original);
        QVERIFY(!editor.canUndo());
    }
    void fixedColorRoles() {
        Editor editor;
        const auto original = editor.image();
        editor.primary = QColor(200, 10, 20, 100);
        editor.secondary = Qt::blue;
        const auto foreground = editor.primary;
        editor.setEditingSecondary(true);
        QCOMPARE(editor.primary, foreground);
        QCOMPARE(editor.secondary, QColor(Qt::blue));
        QCOMPARE(editor.selectedColor(), QColor(Qt::blue));
        QVERIFY(!editor.dirty());
        editor.setSelectedColor(Qt::green);
        QCOMPARE(editor.secondary, QColor(Qt::green));
        QCOMPARE(editor.primary, foreground);
        editor.setEditingSecondary(false);
        editor.setSelectedColor(Qt::red);
        editor.setEditingSecondary(true);
        editor.begin({40, 40}, false);
        editor.finish();
        QCOMPARE(editor.image().pixelColor(40, 40), QColor(Qt::red));
        editor.undo();
        editor.begin({40, 40}, true);
        editor.finish();
        QCOMPARE(editor.image().pixelColor(40, 40), QColor(Qt::green));
        editor.undo();
        editor.setTool(Editor::Tool::Fill);
        editor.begin({50, 50}, false);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image().pixelColor(50, 50), QColor(Qt::red));
        editor.undo();
        editor.setTool(Editor::Tool::Shape);
        editor.shapeKind = 1;
        editor.shapeFill = true;
        editor.begin({20, 20}, false);
        editor.extend({80, 80});
        QCOMPARE(editor.image().pixelColor(50, 50), QColor(Qt::green));
        editor.cancel();
        QCOMPARE(editor.image(), original);
    }
    void rectangularSelectionLifecycle() {
        Editor editor;
        const auto base = editor.image();
        editor.setTool(Editor::Tool::Select);
        editor.begin({50, 50}, false);
        editor.extend({20, 30});
        editor.endGesture();
        QCOMPARE(editor.selectionRect(), QRect(20, 30, 31, 21));
        QVERIFY(!editor.dirty());
        QVERIFY(!editor.canUndo());
        editor.begin({80, 80}, false);
        editor.extend({100, 100});
        editor.endGesture();
        QVERIFY(!editor.hasSelection());
        editor.begin({20, 30}, false);
        editor.extend({50, 50});
        editor.endGesture();
        QCOMPARE(editor.selectionRect(), QRect(20, 30, 31, 21));
        editor.selectRect(-1, 0, 20, 20);
        QCOMPARE(editor.selectionRect(), QRect(20, 30, 31, 21));
        editor.setTool(Editor::Tool::Fill);
        QCOMPARE(editor.selectionRect(), QRect(20, 30, 31, 21));
        editor.primary = Qt::red;
        editor.begin({30, 40}, false);
        QVERIFY(editor.filling());
        editor.deselect();
        QVERIFY(editor.hasSelection());
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image().pixelColor(30, 40), QColor(Qt::red));
        QCOMPARE(editor.image().pixelColor(10, 40), QColor(Qt::white));
        editor.undo();
        QCOMPARE(editor.image(), base);
        editor.setTool(Editor::Tool::Shape);
        QVERIFY(!editor.hasSelection());
        editor.selectRect(20, 30, 31, 21);
        editor.shapeKind = 1;
        editor.shapeFill = true;
        editor.begin({0, 0}, false);
        editor.extend({80, 80});
        editor.selectAll();
        QCOMPARE(editor.selectionRect(), base.rect());
        QVERIFY(!editor.previewActive());
        editor.undo();
        QCOMPARE(editor.image(), base);
        editor.selectRect(20, 30, 31, 21);
        editor.deleteSelection();
        QCOMPARE(editor.image().pixelColor(30, 40), editor.secondary);
        editor.undo();
        QCOMPARE(editor.image(), base);
        editor.deselect();
        QVERIFY(!editor.hasSelection());
        editor.selectAll();
        QCOMPARE(editor.selectionRect(), base.rect());
        editor.newDocument();
        QVERIFY(!editor.hasSelection());
        QVERIFY(!editor.dirty());
    }
    void shapeHandleGeometry() {
        Editor editor;
        const auto original = editor.image();
        editor.setTool(Editor::Tool::Shape);
        editor.shapeKind = 15;
        editor.begin({20, 20}, false);
        editor.extend({100, 20});
        editor.endGesture();
        editor.begin({100, 100}, false);
        editor.endGesture();
        editor.begin({20, 100}, false);
        editor.endGesture();
        editor.resizeActiveBounds(40, 30, 160, 120);
        QCOMPARE(editor.resizeBounds(), QRectF(40, 30, 160, 120));
        QCOMPARE(editor.shapeStart(), QPointF(40, 30));
        QCOMPARE(editor.shapeEnd(), QPointF(40, 150));
        editor.removeShapePoint();
        QCOMPARE(editor.shapeEnd(), QPointF(200, 150));
        const auto resized = editor.image();
        editor.commitPreview();
        editor.undo();
        QCOMPARE(editor.image(), original);
        editor.redo();
        QCOMPARE(editor.image(), resized);
    }
    void splineEditingAndPersistence() {
        Editor editor;
        const auto original = editor.image();
        editor.setTool(Editor::Tool::Shape);
        editor.shapeKind = openpaint::SplineShape;
        editor.brushSize = 3;
        editor.begin({20, 80}, false);
        editor.extend({70, 30});
        editor.endGesture();
        editor.begin({120, 100}, false);
        editor.endGesture();
        const auto threePoints = editor.image();
        for (const auto point : {QPoint(20, 80), QPoint(70, 30), QPoint(120, 100)})
            QVERIFY(threePoints.pixelColor(point) != original.pixelColor(point));
        QVERIFY(editor.previewActive());
        editor.begin({170, 40}, false);
        editor.endGesture();
        QVERIFY(editor.image() != threePoints);
        editor.removeShapePoint();
        QCOMPARE(editor.image(), threePoints);
        editor.cancel();
        QCOMPARE(editor.image(), original);
        QVERIFY(!editor.canUndo());
        editor.begin({20, 80}, false);
        editor.endGesture();
        editor.begin({70, 30}, false);
        editor.endGesture();
        editor.begin({120, 100}, false);
        editor.endGesture();
        editor.finish();
        QCOMPARE(editor.image(), threePoints);
        editor.undo();
        QCOMPARE(editor.image(), original);
        editor.redo();
        QCOMPARE(editor.image(), threePoints);
        QTemporaryDir dir;
        const auto url = QUrl::fromLocalFile(dir.filePath("spline.png"));
        editor.saveFile(url);
        QTRY_VERIFY(!editor.busy());
        QVERIFY(!editor.dirty());
        Editor reopened;
        reopened.openFile(url);
        QTRY_VERIFY(!reopened.busy());
        QCOMPARE(reopened.image(), threePoints);
    }
    void splineSelectionClipping() {
        Editor editor;
        editor.setTool(Editor::Tool::Shape);
        editor.shapeKind = openpaint::SplineShape;
        editor.brushSize = 5;
        const auto original = editor.image();
        editor.selectRect(10, 10, 30, 30);
        editor.begin({0, 0}, false);
        editor.extend({25, 25});
        editor.endGesture();
        editor.begin({60, 15}, false);
        editor.endGesture();
        editor.finish();
        QVERIFY(editor.image().pixelColor(25, 25) != original.pixelColor(25, 25));
        for (int y = 0; y < 80; ++y)
            for (int x = 0; x < 80; ++x)
                if (!QRect(10, 10, 30, 30).contains(x, y))
                    QCOMPARE(editor.image().pixelColor(x, y), original.pixelColor(x, y));
        editor.undo();
        QCOMPARE(editor.image(), original);
    }

    void polygonAndConstraints() {
        Editor editor;
        const auto original = editor.image();
        editor.setTool(Editor::Tool::Shape);
        editor.shapeKind = 15;
        editor.begin({20, 20}, false);
        editor.extend({100, 20});
        editor.endGesture();
        editor.finish();
        QCOMPARE(editor.image(), original);
        QVERIFY(!editor.canUndo());
        editor.begin({20, 20}, false);
        editor.extend({100, 20});
        editor.endGesture();
        editor.begin({100, 100}, false);
        editor.endGesture();
        const auto triangle = editor.image();
        editor.begin({20, 100}, false);
        editor.endGesture();
        QVERIFY(editor.image() != triangle);
        editor.removeShapePoint();
        QCOMPARE(editor.image(), triangle);
        editor.finish();
        editor.undo();
        QCOMPARE(editor.image(), original);
        editor.redo();
        QCOMPARE(editor.image(), triangle);
        editor.shapeKind = 1;
        editor.begin({200, 200}, false);
        editor.extend({230, 220}, true);
        QCOMPARE(editor.shapeEnd(), QPointF(230, 230));
        editor.undo();
        QCOMPARE(editor.image(), triangle); // Cancels only the draft.
        editor.shapeKind = 0;
        editor.begin({200, 200}, false);
        editor.extend({230, 204}, true);
        QCOMPARE(editor.shapeEnd().y(), 200.0);
        editor.cancel();
    }

    void shapeSaveCommitsPreview() {
        Editor editor;
        editor.setTool(Editor::Tool::Shape);
        editor.shapeKind = 2;
        editor.begin({20, 20}, false);
        editor.extend({150, 100});
        editor.endGesture();
        QVERIFY(editor.previewActive());
        editor.setShapeGeometry(30, 30, 160, 110);
        const auto candidate = editor.image();
        QTemporaryDir dir;
        const auto url = QUrl::fromLocalFile(dir.filePath("shape.png"));
        editor.saveFile(url);
        QTRY_VERIFY(!editor.busy());
        QVERIFY(!editor.previewActive());
        QVERIFY(!editor.dirty());
        QCOMPARE(openpaint::loadPng(url.toLocalFile()).image, candidate);
        editor.undo();
        QVERIFY(editor.dirty());
        editor.redo();
        QVERIFY(!editor.dirty());
    }

    void secondaryBrushOpacityAndSave() {
        Editor editor;
        editor.setTool(Editor::Tool::Brush);
        editor.brushSize = 18;
        editor.opacity = 50;
        editor.secondary = Qt::blue;
        const auto original = editor.image();
        editor.begin({50, 50}, true);
        QCOMPARE(editor.image().pixelColor(50, 50), QColor(127, 127, 255));
        editor.cancel();
        QCOMPARE(editor.image(), original);
        editor.begin({50, 50}, true);
        editor.extend({100, 50});
        editor.finish();
        const auto painted = editor.image();
        editor.undo();
        QCOMPARE(editor.image(), original);
        editor.redo();
        QCOMPARE(editor.image(), painted);
        QTemporaryDir dir;
        const auto url = QUrl::fromLocalFile(dir.filePath("brush.png"));
        editor.saveFile(url);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(openpaint::loadPng(url.toLocalFile()).image, painted);
    }

    void fillCancelAndSave() {
        Editor editor;
        editor.setTool(Editor::Tool::Fill);
        const auto original = editor.image();
        editor.begin({0, 0}, false);
        QVERIFY(editor.filling());
        editor.cancel();
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image(), original);
        QVERIFY(!editor.dirty());
        editor.begin({0, 0}, false);
        editor.setTool(Editor::Tool::Pencil);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image(), original);
        editor.setTool(Editor::Tool::Fill);
        editor.secondary = Qt::red;
        editor.begin({0, 0}, true);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image().pixelColor(500, 500), QColor(Qt::red));
        const auto filled = editor.image();
        editor.undo();
        QCOMPARE(editor.image(), original);
        editor.redo();
        QCOMPARE(editor.image(), filled);
        QTemporaryDir dir;
        const auto url = QUrl::fromLocalFile(dir.filePath("fill.png"));
        editor.saveFile(url);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(openpaint::loadPng(url.toLocalFile()).image, filled);
        QVERIFY(!editor.dirty());
    }

    void pickerSamplesWithoutEditing() {
        SampleEditor editor;
        QImage fixture(3, 2, QImage::Format_ARGB32_Premultiplied);
        fixture.fill(Qt::white);
        fixture.setColorSpace(QColorSpace::SRgb);
        fixture.setPixelColor(0, 0, QColor(40, 80, 120, 128));
        fixture.setPixelColor(2, 1, Qt::transparent);
        editor.reset(fixture);
        editor.begin({1, 1}, false);
        editor.finish();
        editor.undo();
        QVERIFY(editor.canRedo());
        editor.setTool(Editor::Tool::ColorPicker);
        editor.begin({0.75, 0.75}, false);
        QCOMPARE(editor.primary, fixture.pixelColor(0, 0));
        editor.begin({2.99, 1.99}, true);
        QCOMPARE(editor.secondary, QColor(Qt::transparent));
        editor.extend({1, 1});
        editor.finish();
        editor.cancel();
        QCOMPARE(editor.image(), fixture);
        QVERIFY(!editor.dirty());
        QVERIFY(!editor.canUndo());
        QVERIFY(editor.canRedo());
        const auto primary = editor.primary;
        for (const auto point : {QPointF(-0.01, 0), QPointF(3, 0), QPointF(0, 2),
                                 QPointF(std::numeric_limits<double>::quiet_NaN(), 0),
                                 QPointF(0, std::numeric_limits<double>::infinity())})
            editor.begin(point, false);
        QCOMPARE(editor.primary, primary);
        editor.redo();
        QVERIFY(editor.dirty());
        const auto changed = editor.image();
        editor.begin({0, 0}, false);
        QCOMPARE(editor.image(), changed);
        QVERIFY(editor.dirty());
        editor.undo();
        QCOMPARE(editor.image(), fixture);
    }
    void pickerDuringLoadIsIgnored() {
        QTemporaryDir dir;
        const auto url = QUrl::fromLocalFile(dir.filePath("sample.png"));
        Editor editor;
        QVERIFY(openpaint::savePng(url.toLocalFile(), editor.image()).ok());
        editor.setTool(Editor::Tool::ColorPicker);
        editor.openFile(url);
        QVERIFY(editor.loading());
        editor.begin({0, 0}, false);
        QCOMPARE(editor.primary, QColor(Qt::black));
        QTRY_VERIFY(!editor.busy());
        editor.begin({0, 0}, false);
        QCOMPARE(editor.primary, QColor(Qt::white));
        QVERIFY(!editor.dirty());
    }
    void snapshotSaveAndReopen() {
        QTemporaryDir dir;
        const auto url = QUrl::fromLocalFile(dir.filePath("drawing.png"));
        Editor editor;
        editor.begin({50, 50}, false);
        editor.extend({100, 100});
        editor.finish();
        const auto snapshot = editor.image();
        QSignalSpy saved(&editor, &Editor::saved);
        editor.saveFile(url);
        QVERIFY(editor.busy());
        editor.begin({200, 200}, false);
        editor.finish();
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(saved.size(), 1);
        QVERIFY(saved.first().first().toBool());
        QVERIFY(editor.dirty());
        QCOMPARE(openpaint::loadPng(url.toLocalFile()).image, snapshot);
        editor.undo();
        QVERIFY(!editor.dirty());
        editor.redo();
        const auto final = editor.image();
        editor.saveFile(url);
        QTRY_VERIFY(!editor.busy());
        QVERIFY(!editor.dirty());
        editor.newDocument();
        QVERIFY(editor.fileUrl().isEmpty());
        editor.openFile(url);
        QVERIFY(editor.loading());
        editor.begin({10, 10}, false); // Opening freezes edits until replacement completes.
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image(), final);
        QVERIFY(!editor.dirty());
        QVERIFY(!editor.canUndo());
    }
    void failedOperationsPreserveDocument() {
        QTemporaryDir dir;
        Editor editor;
        editor.begin({20, 20}, false);
        editor.finish();
        const auto original = editor.image();
        QSignalSpy errors(&editor, &Editor::errorChanged);
        editor.saveFile(QUrl::fromLocalFile(dir.filePath("missing/drawing.png")));
        QTRY_VERIFY(!editor.busy());
        QVERIFY(editor.dirty());
        QVERIFY(editor.fileUrl().isEmpty());
        QCOMPARE(editor.image(), original);
        QCOMPARE(errors.size(), 1);
        editor.openFile(QUrl::fromLocalFile(dir.filePath("missing.png")));
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image(), original);
        QVERIFY(editor.dirty());
        QCOMPARE(errors.size(), 2);
        editor.openFile(QUrl("https://example.com/image.png"));
        QVERIFY(!editor.busy());
        QCOMPARE(errors.size(), 3);
    }
};
QTEST_GUILESS_MAIN(EditorTest)
#include "tst_editor.moc"
