// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/Editor.h"
#include "tools/Transform.h"
#include <QColorSpace>
#include <QTemporaryDir>
#include <QtTest>
#include <limits>
class TransformEditor : public Editor {
  public:
    void reset(const QImage& image) {
        document.reset(image);
    }
    void limitHistory(qsizetype budget) {
        const auto pixels = image();
        document = openpaint::Document(pixels.size(), budget);
        document.reset(pixels);
    }
    void select(const QRegion& region) {
        document.setSelection(region);
    }
};
class TransformTest : public QObject {
    Q_OBJECT
    QImage fixture() {
        QImage image(6, 4, QImage::Format_ARGB32_Premultiplied);
        image.setColorSpace(QColorSpace::SRgb);
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                image.setPixelColor(x, y, QColor(x * 35, y * 60, 100, 80 + x * 25));
        return image;
    }
  private slots:
    void rotateAndDragIrregularSelection() {
        TransformEditor editor;
        QImage base(48, 48, QImage::Format_ARGB32_Premultiplied);
        base.setColorSpace(QColorSpace::SRgb);
        base.fill(Qt::white);
        const QRegion mask = QRegion(QRect(5, 7, 8, 6)) - QRect(7, 9, 2, 2);
        for (const auto& rect : mask)
            for (int y = rect.top(); y <= rect.bottom(); ++y)
                for (int x = rect.left(); x <= rect.right(); ++x)
                    base.setPixelColor(x, y, QColor(10 * x, 15 * y, 35));
        editor.reset(base);
        editor.setTool(Editor::Tool::Select);
        editor.colorSelection = true;
        editor.select(mask);
        editor.begin({5, 7}, false);
        editor.endGesture();
        QVERIFY(!editor.floatingActive());
        editor.begin({5, 7}, false);
        editor.extend({15, 17});
        editor.endGesture();
        QCOMPARE(editor.selection(), mask.translated(10, 10));
        const auto beforeRotation = editor.image();
        editor.setSelectionRotation(12.5);
        QCOMPARE(editor.selectionRotation(), 12.5);
        const auto angled = editor.image();
        editor.setSelectionRotation(90);
        QCOMPARE(editor.resizeBounds(), QRectF(16, 16, 6, 8));
        QVERIFY(!editor.selection().contains(QPoint(19, 18)));
        QCOMPARE(editor.image().pixel(21, 16), base.pixel(5, 7));
        editor.setSelectionRotation(12.5);
        QCOMPARE(editor.image(), angled);
        editor.setSelectionRotation(0);
        QCOMPARE(editor.image(), beforeRotation);
        editor.cancel();
        QCOMPARE(editor.image(), base);
        QCOMPARE(editor.selection(), mask);
        QVERIFY(!editor.canUndo());
        editor.setSelectionRotation(90);
        editor.moveActiveBounds(25, 18);
        editor.resizeActiveBounds(25, 18, 12, 16);
        QCOMPARE(editor.resizeBounds(), QRectF(25, 18, 12, 16));
        QCOMPARE(editor.selectionRotation(), 90.0);
        const auto transformed = editor.image();
        editor.finish();
        editor.undo();
        QCOMPARE(editor.image(), base);
        QVERIFY(!editor.canUndo());
        editor.redo();
        QCOMPARE(editor.image(), transformed);
    }
    void rotateFloatingPasteWithoutResamplingTwice() {
        TransformEditor editor;
        const auto original = editor.image();
        QVERIFY(editor.pasteImage(fixture()));
        editor.moveFloating(40, 52);
        const auto pasted = editor.image();
        editor.setSelectionRotation(-27.5);
        editor.setSelectionRotation(0);
        QCOMPARE(editor.image(), pasted);
        editor.cancel();
        QCOMPARE(editor.image(), original);
        QVERIFY(!editor.dirty());
    }
    void undoSelectionRotationInPreviewPreservesAlpha() {
        TransformEditor editor;
        const auto base = fixture();
        editor.reset(base);
        editor.selectRect(1, 1, 3, 2);
        editor.setSelectionRotation(90);
        editor.setSelectionRotation(0);
        editor.finish();
        QCOMPARE(editor.image(), base);
        QVERIFY(!editor.dirty());
        QVERIFY(!editor.canUndo());
    }
    void committedSelectionRotationPreservesAlpha() {
        for (const int degrees : {90, 180}) {
            TransformEditor editor;
            QImage original(8, 8, QImage::Format_ARGB32_Premultiplied);
            original.fill(Qt::transparent);
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 4; ++x)
                    original.setPixelColor(x + 2, y + 2, QColor(180, 20 * y, 20 * x, 12 * (x + y)));
            editor.reset(original);
            original = editor.image();
            auto expected = original.copy();
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 4; ++x) {
                    const QPoint dest = degrees == 90 ? QPoint(3 - y, x) : QPoint(3 - x, 3 - y);
                    expected.setPixel(dest + QPoint(2, 2), original.pixel(x + 2, y + 2));
                }
            editor.secondary = Qt::white;
            editor.selectRect(2, 2, 4, 4);
            editor.setSelectionRotation(degrees);
            editor.finish();
            QCOMPARE(editor.image(), expected);
            editor.undo();
            QCOMPARE(editor.image(), original);
            editor.redo();
            QCOMPARE(editor.image(), expected);
        }
    }
    void invertColorsAlphaAndMask() {
        auto source = fixture();
        source.setPixelColor(0, 0, Qt::transparent);
        source.setPixelColor(1, 0, Qt::red);
        auto token = std::make_shared<std::atomic_bool>(false);
        const QRegion mask = QRegion(QRect(0, 0, 3, 2)) + QRegion(QRect(4, 3, 2, 1));
        const auto result =
            openpaint::transformImage(source, mask, openpaint::TransformKind::InvertColors, token);
        QVERIFY(result.error.isEmpty());
        QCOMPARE(result.mask, mask);
        QCOMPARE(result.image.colorSpace(), source.colorSpace());
        for (int y = 0; y < source.height(); ++y)
            for (int x = 0; x < source.width(); ++x) {
                const auto before = source.pixel(x, y);
                const auto after = result.image.pixel(x, y);
                if (!mask.contains({x, y})) {
                    QCOMPARE(after, before);
                    continue;
                }
                QCOMPARE(qAlpha(after), qAlpha(before));
                QCOMPARE(qRed(after), qAlpha(before) - qRed(before));
                QCOMPARE(qGreen(after), qAlpha(before) - qGreen(before));
                QCOMPARE(qBlue(after), qAlpha(before) - qBlue(before));
            }
        QCOMPARE(result.image.pixelColor(1, 0), QColor(Qt::cyan));
        QCOMPARE(result.image.pixelColor(0, 0), QColor(Qt::transparent));
        QCOMPARE(openpaint::transformImage(result.image, mask,
                                           openpaint::TransformKind::InvertColors, token)
                     .image,
                 source);
        token->store(true);
        const auto cancelled =
            openpaint::transformImage(source, {}, openpaint::TransformKind::InvertColors, token);
        QVERIFY(cancelled.cancelled);
        QVERIFY(cancelled.image.isNull());
    }
    void invertColorsLayerHistoryAndGuards() {
        TransformEditor editor;
        const auto source = fixture();
        editor.reset(source);
        editor.addLayer(true);
        const QRegion mask = QRegion(QRect(0, 0, 2, 2)) + QRegion(QRect(4, 2, 2, 2));
        editor.select(mask);
        editor.invertColors();
        QVERIFY(editor.busy());
        editor.selectLayer(0);
        QCOMPARE(editor.activeLayer(), 1);
        QTRY_VERIFY(!editor.busy());
        const auto inverted = editor.image();
        QVERIFY(inverted != source);
        QCOMPARE(editor.selection(), mask);
        QCOMPARE(inverted.pixel(3, 1), source.pixel(3, 1));
        editor.undo();
        QCOMPARE(editor.image(), source);
        editor.redo();
        QCOMPARE(editor.image(), inverted);
        editor.selectLayer(0);
        QCOMPARE(editor.image(), source);
        editor.setLayerVisible(false);
        QVERIFY(!editor.canInvertColors());
        editor.invertColors();
        QVERIFY(!editor.busy());
        QCOMPARE(editor.image(), source);
        editor.setLayerVisible(true);
        editor.invertColors();
        editor.cancelIo();
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image(), source);
        editor.begin({1, 1}, false);
        QVERIFY(!editor.canInvertColors());
        editor.invertColors();
        QVERIFY(!editor.busy());
        editor.cancel();
        editor.invertColors();
        QTRY_VERIFY(!editor.busy());
        QVERIFY(editor.image() != source);
        editor.undo();
        QCOMPARE(editor.image(), source);
    }
    void invertColorsSaveAndFailure() {
        TransformEditor editor;
        const auto source = fixture();
        editor.reset(source);
        editor.limitHistory(8);
        QSignalSpy errors(&editor, &Editor::errorChanged);
        editor.invertColors();
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image(), source);
        QVERIFY(!editor.canUndo());
        QCOMPARE(errors.count(), 1);
        editor.limitHistory(1024 * 1024);
        editor.invertColors();
        QTRY_VERIFY(!editor.busy());
        const auto inverted = editor.image();
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto url = QUrl::fromLocalFile(directory.filePath("inverted.png"));
        editor.saveFile(url);
        QTRY_VERIFY(!editor.busy());
        QVERIFY(!editor.dirty());
        editor.newDocument();
        editor.openFile(url);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image(), inverted);
    }
    void canvasResizeHistory() {
        TransformEditor editor;
        const auto original = fixture();
        editor.reset(original);
        editor.secondary = QColor(10, 20, 30, 120);
        editor.resizeCanvas(-2, -1, 9, 6);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.imageSize(), QSize(9, 6));
        QCOMPARE(editor.image().pixel(2, 1), original.pixel(0, 0));
        QCOMPARE(editor.image().pixel(7, 4), original.pixel(5, 3));
        QImage fill(1, 1, original.format());
        fill.fill(editor.secondary);
        QCOMPARE(editor.image().pixel(0, 0), fill.pixel(0, 0));
        const auto expanded = editor.image();
        editor.undo();
        QCOMPARE(editor.image(), original);
        QVERIFY(!editor.canUndo());
        editor.redo();
        QCOMPARE(editor.image(), expanded);
        editor.undo();
        editor.resizeCanvas(1, 1, 3, 2);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image(), original.copy(1, 1, 3, 2));
        editor.undo();
        editor.resizeCanvas(0, 0, 16384, 16384);
        editor.resizeCanvas(std::numeric_limits<int>::min(), 0, 10, 10);
        QCOMPARE(editor.image(), original);
        QVERIFY(!editor.busy());
    }
    void selectionHandlesKeepOnePreview() {
        TransformEditor editor;
        const auto original = fixture();
        editor.reset(original);
        editor.selectRect(1, 1, 2, 2);
        editor.resizeActiveBounds(0, 0, 4, 3);
        QTRY_VERIFY(!editor.busy());
        QVERIFY(editor.floatingActive());
        QCOMPARE(editor.resizeBounds(), QRectF(0, 0, 4, 3));
        editor.resizeActiveBounds(1, 1, 3, 2);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.resizeBounds(), QRectF(1, 1, 3, 2));
        const auto resized = editor.image();
        editor.commitPreview();
        editor.undo();
        QCOMPARE(editor.image(), original);
        QVERIFY(!editor.canUndo());
        editor.redo();
        QCOMPARE(editor.image(), resized);
        editor.undo();
        editor.selectRect(1, 1, 2, 2);
        editor.resizeActiveBounds(0, 0, 4, 3);
        QTRY_VERIFY(!editor.busy());
        editor.resizeActiveBounds(1, 1, 3, 2);
        QTRY_VERIFY(!editor.busy());
        editor.cancel();
        QCOMPARE(editor.image(), original);
        QCOMPARE(editor.selectionRect(), QRect(1, 1, 2, 2));
    }
    void pasteHandlesAndInvalidBounds() {
        TransformEditor editor;
        const auto original = editor.image();
        QVERIFY(editor.pasteImage(fixture()));
        const auto before = editor.image();
        editor.resizeActiveBounds(-1, 0, 10, 10);
        editor.resizeActiveBounds(std::numeric_limits<int>::max(), 0, 10, 10);
        editor.resizeActiveBounds(0, 0, 0, 10);
        QCOMPARE(editor.image(), before);
        QVERIFY(!editor.busy());
        editor.resizeActiveBounds(10, 10, 12, 8);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.resizeBounds(), QRectF(10, 10, 12, 8));
        editor.commitPreview();
        editor.undo();
        QCOMPARE(editor.image(), original);
        QVERIFY(!editor.canUndo());
    }
    void resizeSkewBoundsAndFiltering() {
        using namespace openpaint;
        const auto source = fixture();
        const auto token = std::make_shared<std::atomic_bool>(false);
        const QRegion mask(QRect(1, 1, 2, 2));
        auto nearest =
            transformImage(source, mask, TransformKind::ResizeSkew, token, {{12, 8}, 0, 0, false});
        QVERIFY(nearest.error.isEmpty());
        QCOMPARE(nearest.image.size(), QSize(12, 8));
        QCOMPARE(nearest.mask, QRegion(QRect(2, 2, 4, 4)));
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 12; ++x)
                QCOMPARE(nearest.image.pixel(x, y), source.pixel(x / 2, y / 2));
        auto smooth =
            transformImage(source, mask, TransformKind::ResizeSkew, token, {{12, 8}, 0, 0, true});
        QVERIFY(smooth.error.isEmpty());
        QVERIFY(smooth.image != nearest.image);
        auto skewed =
            transformImage(source, mask, TransformKind::ResizeSkew, token, {{6, 4}, 45, 0, false});
        QVERIFY(skewed.error.isEmpty());
        QCOMPARE(skewed.image.size(), QSize(10, 4));
        QCOMPARE(skewed.image.pixelColor(9, 0).alpha(), 0);
        QVERIFY(skewed.image.rect().contains(skewed.mask.boundingRect()));
        for (const auto options :
             {TransformOptions{{0, 4}, 0, 0, true}, TransformOptions{{16384, 16384}, 0, 0, true},
              TransformOptions{{Document::maxDimension, 1}, 89, 0, true},
              TransformOptions{{6, 4}, 45, 45, true},
              TransformOptions{{6, 4}, std::numeric_limits<double>::quiet_NaN(), 0, true}}) {
            const auto invalid =
                transformImage(source, mask, TransformKind::ResizeSkew, token, options);
            QVERIFY(!invalid.error.isEmpty());
            QVERIFY(invalid.image.isNull());
        }
    }
    void smoothSelectionRetainsEdgeCoverage() {
        using namespace openpaint;
        QImage source(6, 4, QImage::Format_ARGB32_Premultiplied);
        source.fill(Qt::transparent);
        source.setPixelColor(0, 0, Qt::red);
        source.setPixelColor(5, 3, QColor(0, 0, 255, 100));
        const QRegion mask = QRegion(QRect(0, 0, 1, 1)) + QRect(5, 3, 1, 1);
        const auto token = std::make_shared<std::atomic_bool>(false);
        for (const auto options :
             {TransformOptions{{24, 16}, 15, 0, true}, TransformOptions{{1, 1}, 0, 0, true}}) {
            const auto result =
                transformImage(source, mask, TransformKind::ResizeSkew, token, options);
            QVERIFY(result.error.isEmpty());
            QVERIFY(!result.mask.isEmpty());
            for (int y = 0; y < result.image.height(); ++y)
                for (int x = 0; x < result.image.width(); ++x)
                    if (qAlpha(result.image.pixel(x, y)))
                        QVERIFY(result.mask.contains(QPoint(x, y)));
        }
    }
    void resizeControllerHistory() {
        TransformEditor editor;
        editor.reset(fixture());
        const auto original = editor.image();
        editor.resizeImage(12, 8, 0, 0, false);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.imageSize(), QSize(12, 8));
        const auto resized = editor.image();
        editor.undo();
        QCOMPARE(editor.image(), original);
        editor.redo();
        QCOMPARE(editor.image(), resized);
        editor.selectRect(2, 2, 4, 4);
        editor.resizeImage(6, 3, 0, 0, true);
        QTRY_VERIFY(!editor.busy());
        QVERIFY(editor.floatingActive());
        QCOMPARE(editor.selectionRect().size(), QSize(6, 3));
        editor.cancel();
        QCOMPARE(editor.image(), resized);
        editor.deselect();
        editor.resizeImage(0, 20, 0, 0, true);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image(), resized);
        editor.resizeImage(20, 20, 10, 0, true);
        editor.cancelIo();
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image(), resized);
    }
    void exactMappingsAndMasks() {
        const auto source = fixture();
        const auto token = std::make_shared<std::atomic_bool>(false);
        const QRegion mask(QRect(1, 1, 3, 2));
        for (int kind = 0; kind < 5; ++kind) {
            const auto result =
                openpaint::transformImage(source, mask, openpaint::TransformKind(kind), token);
            QVERIFY(result.error.isEmpty());
            QVERIFY(!result.cancelled);
            QCOMPARE(result.image.size(), kind < 2 ? QSize(4, 6) : source.size());
            for (int y = 0; y < source.height(); ++y) {
                for (int x = 0; x < source.width(); ++x) {
                    const QPoint destination = kind == 0   ? QPoint(3 - y, x)
                                               : kind == 1 ? QPoint(y, 5 - x)
                                               : kind == 2 ? QPoint(5 - x, 3 - y)
                                               : kind == 3 ? QPoint(5 - x, y)
                                                           : QPoint(x, 3 - y);
                    QCOMPARE(result.image.pixel(destination), source.pixel(x, y));
                    QCOMPARE(result.mask.contains(destination), mask.contains(QPoint(x, y)));
                }
            }
        }
        QVERIFY(!openpaint::transformImage(source, {}, openpaint::TransformKind(90), token)
                     .error.isEmpty());
        token->store(true);
        QVERIFY(openpaint::transformImage(source, {}, openpaint::TransformKind::RotateRight, token)
                    .cancelled);
    }
    void replacementHistoryAndBudget() {
        openpaint::Document doc({6, 4});
        QVERIFY(doc.reset(fixture()));
        const auto original = doc.image();
        const auto saved = doc.revision();
        const auto rotated = original.transformed(QTransform().rotate(90));
        QVERIFY(!doc.replaceImage(rotated, saved + 1));
        QCOMPARE(doc.image(), original);
        QVERIFY(doc.replaceImage(rotated, saved));
        QVERIFY(doc.dirty());
        QVERIFY(doc.undo());
        QCOMPARE(doc.image(), original);
        QVERIFY(!doc.dirty());
        QVERIFY(doc.redo());
        QCOMPARE(doc.image(), rotated);
        QVERIFY(doc.undo());
        const auto crop = original.copy(1, 1, 3, 2);
        QVERIFY(doc.replaceImage(crop, doc.revision()));
        QVERIFY(!doc.canRedo());
        QVERIFY(doc.undo());
        QCOMPARE(doc.image(), original);
        openpaint::Document limited({6, 4}, 100);
        const auto base = limited.image();
        QVERIFY(
            !limited.replaceImage(base.transformed(QTransform().rotate(90)), limited.revision()));
        QCOMPARE(limited.image(), base);
        QVERIFY(!limited.canUndo());
        QVERIFY(!limited.dirty());
    }
    void controllerCropRotateAndSave() {
        TransformEditor editor;
        editor.reset(fixture());
        const auto original = editor.image();
        QSignalSpy replaced(&editor, &Editor::documentReplaced);
        editor.transformImage(0);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.imageSize(), QSize(4, 6));
        QCOMPARE(replaced.size(), 1);
        editor.undo();
        QCOMPARE(editor.image(), original);
        QCOMPARE(replaced.size(), 2);
        editor.redo();
        QCOMPARE(editor.imageSize(), QSize(4, 6));
        editor.undo();
        const QRegion mask = QRegion(QRect(1, 0, 4, 4)) - QRect(2, 1, 1, 2);
        editor.select(mask);
        const auto crop = editor.selectedImage();
        editor.transformImage(5);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image(), crop);
        QVERIFY(!editor.hasSelection());
        QTemporaryDir dir;
        const auto url = QUrl::fromLocalFile(dir.filePath("crop.png"));
        editor.saveFile(url);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(openpaint::loadPng(url.toLocalFile()).image, crop);
        editor.undo();
        QCOMPARE(editor.image(), original);
        editor.redo();
        QVERIFY(!editor.dirty());
        editor.selectAll();
        editor.transformImage(5);
        QTRY_VERIFY(!editor.busy());
        QVERIFY(!editor.hasSelection());
        QCOMPARE(editor.image(), crop);
        QVERIFY(!editor.dirty());
    }
    void selectionPreviewAndCancellation() {
        TransformEditor editor;
        editor.reset(fixture());
        const auto original = editor.image();
        editor.selectRect(1, 0, 3, 2);
        const auto selected = editor.selection();
        editor.transformImage(0);
        QTRY_VERIFY(!editor.busy());
        QVERIFY(editor.floatingActive());
        QCOMPARE(editor.selectionRect().size(), QSize(2, 3));
        editor.cancel();
        QCOMPARE(editor.image(), original);
        QCOMPARE(editor.selection(), selected);
        editor.transformImage(3);
        QTRY_VERIFY(!editor.busy());
        const auto preview = editor.image();
        editor.finish();
        editor.undo();
        QCOMPARE(editor.image(), original);
        editor.redo();
        QCOMPARE(editor.image(), preview);
        editor.deselect();
        editor.transformImage(0);
        editor.cancelIo();
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image(), preview);
        editor.transformImage(0);
        editor.reset(original); // A stale worker must not overwrite a newer revision.
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image(), original);
        QVERIFY(!editor.error().isEmpty());
    }
};
QTEST_GUILESS_MAIN(TransformTest)
#include "tst_transform.moc"
