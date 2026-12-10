// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/Editor.h"
#include "io/ImageIo.h"
#include "io/OraIo.h"
#include "tools/Fill.h"
#include <QBuffer>
#include <QColorSpace>
#include <QFile>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QtTest>
#include <archive.h>
#include <archive_entry.h>
#include <limits>
using namespace openpaint;
class LayerEditor : public Editor {
  public:
    using Editor::document;
};
class LayersTest : public QObject {
    Q_OBJECT
    static QImage solid(QColor color) {
        QImage image(12, 8, QImage::Format_ARGB32_Premultiplied);
        image.fill(color);
        image.setColorSpace(QColorSpace::SRgb);
        return image;
    }
    static void zip(const QString& path, const QList<QPair<QByteArray, QByteArray>>& entries) {
        auto* a = archive_write_new();
        archive_write_set_format_zip(a);
        archive_write_open_filename(a, path.toUtf8().constData());
        for (const auto& pair : entries) {
            auto* e = archive_entry_new();
            archive_entry_set_pathname(e, pair.first.constData());
            archive_entry_set_filetype(e, AE_IFREG);
            archive_entry_set_perm(e, 0600);
            archive_entry_set_size(e, pair.second.size());
            archive_write_header(a, e);
            archive_write_data(a, pair.second.constData(), size_t(pair.second.size()));
            archive_entry_free(e);
        }
        archive_write_close(a);
        archive_write_free(a);
    }
  private slots:
    void streamedProjectRoundTrip() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QImage image(2500, 2500, QImage::Format_ARGB32_Premultiplied);
        image.setColorSpace(QColorSpace::SRgb);
        quint32 random = 42;
        for (int y = 0; y < image.height(); ++y) {
            auto* row = reinterpret_cast<QRgb*>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                random ^= random << 13;
                random ^= random >> 17;
                random ^= random << 5;
                row[x] = 0xff000000u | (random & 0xffffffu);
            }
        }
        const QString path = dir.filePath("texture.ora");
        QVERIFY(saveOra(path, {{1, "Background", image}}).ok());
        QVERIFY(QFileInfo(path).size() > 32LL * 1024 * 1024);
        const auto result = loadOra(path);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.layers.size(), size_t(1));
        QCOMPARE(result.layers.front().pixels, image);
    }

    void largePhotoWorkflow_data() {
        QTest::addColumn<QSize>("size");
        QTest::newRow("24-megapixels") << QSize(6000, 4000);
        // Exercise release-sized fixtures on demand; the ordinary CI row hits
        // the same layer, delta and codec branches at a smaller memory cost.
        if (qEnvironmentVariableIsSet("OPENPAINT_LARGE_FIXTURES")) {
            QTest::newRow("100-megapixels") << QSize(10000, 10000);
            QTest::newRow("panorama") << QSize(24000, 4000);
        }
    }
    void largeJpegImport_data() {
        largePhotoWorkflow_data();
    }
    void largeJpegImport() {
        QFETCH(QSize, size);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath("generated.jpg");
        {
            QImage image(size, QImage::Format_RGB32);
            QVERIFY(!image.isNull());
            image.fill(QColor(20, 100, 220));
            QVERIFY(image.save(path, "jpeg"));
        }
        const auto opened = loadImage(path);
        QVERIFY2(opened.ok(), qPrintable(opened.error));
        QCOMPARE(opened.image.size(), size);
        const auto color = opened.image.pixelColor(size.width() - 1, size.height() - 1);
        QVERIFY(std::abs(color.blue() - 220) < 4);
        QCOMPARE(color.alpha(), 255);
    }
    void largePhotoWorkflow() {
        QFETCH(QSize, size);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto token = std::make_shared<std::atomic_bool>(false);
        const auto png = dir.filePath("generated.png"), ora = dir.filePath("generated.ora");
        const QPoint mark(size.width() - 30, size.height() - 30);
        QElapsedTimer timer;
        timer.start();
        {
            QImage source(size, QImage::Format_ARGB32_Premultiplied);
            QVERIFY(!source.isNull());
            source.fill(Qt::white);
            source.setColorSpace(QColorSpace::SRgb);
            source.setPixelColor(0, 0, Qt::red);
            source.setPixelColor(mark, Qt::red);
            // Include a repeatable textured swatch; the fixture stays redistributable.
            for (int y = 10; y < 138; ++y)
                for (int x = 10; x < 138; ++x)
                    source.setPixelColor(
                        x, y, QColor((x * y) % 231, (x + 3 * y) % 231, (x * x + y) % 231));
            QVERIFY(savePng(png, source).ok());
        }
        {
            LayerEditor e;
            {
                auto loaded = loadImage(png);
                QVERIFY2(loaded.ok(), qPrintable(loaded.error));
                QCOMPARE(loaded.image.size(), size);
                QVERIFY(e.document.reset(loaded.image));
            }
            {
                QCOMPARE(e.image().pixelColor(mark), QColor(Qt::red));
                QCOMPARE(e.document.historyBudget(), Document::defaultHistoryBudget);
                auto fill = fillRegion(e.image(), mark, Qt::blue, 0, token, {}, false, 100, true);
                QVERIFY(!fill.failed);
                QCOMPARE(fill.rect, QRect(QPoint(), mark));
                auto sparse = prepareFillHistory(e.image(), std::move(fill),
                                                 e.document.historyBudget(), false, token.get());
                QVERIFY(!sparse.historyExceeded);
                QVERIFY(sparse.delta);
                QVERIFY(!e.document.applyWorkerDelta(sparse.image, sparse.delta,
                                                     e.document.revision() + 1));
                QVERIFY(
                    e.document.applyWorkerDelta(sparse.image, sparse.delta, e.document.revision()));
            }
            QCOMPARE(e.image().pixelColor(0, 0), QColor(Qt::blue));
            QVERIFY(e.document.undo());
            QCOMPARE(e.image().pixelColor(mark), QColor(Qt::red));
            QVERIFY(e.document.redo());
            QCOMPARE(e.image().pixelColor(mark), QColor(Qt::blue));
        }
        {
            LayerEditor e;
            {
                auto loaded = loadImage(png);
                QVERIFY2(loaded.ok(), qPrintable(loaded.error));
                QVERIFY(e.document.reset(loaded.image));
            }
            e.setTool(Editor::Tool::Fill);
            e.primary = Qt::green;
            e.fillAllMatching = true;
            e.begin({4, 4}, false);
            QVERIFY(e.filling());
            QTRY_VERIFY_WITH_TIMEOUT(!e.busy(), 90000);
            QVERIFY2(e.error().isEmpty(), qPrintable(e.error()));
            QCOMPARE(e.image().pixelColor(mark), QColor(Qt::red));
            QCOMPARE(e.image().pixelColor(3, 4), QColor(Qt::green));
            QVERIFY(e.document.undo());
            QCOMPARE(e.image().pixelColor(3, 4), QColor(Qt::white));
            QVERIFY(e.enableLayers());
            QCOMPARE(e.layers().size(), 2);
            QVERIFY(e.document.beginStroke(mark, Qt::blue, 6));
            QVERIFY(e.document.commitStroke());
            QVERIFY(e.document.undo());
            QCOMPARE(e.image().pixelColor(mark), QColor(Qt::transparent));
            QVERIFY(e.document.redo());
            QCOMPARE(e.image().pixelColor(mark), QColor(Qt::blue));
            QVERIFY(e.document.setLayerVisible(false));
            QVERIFY(e.document.undo());
            auto saved = saveOra(ora, e.document.layers());
            QVERIFY2(saved.ok(), qPrintable(saved.error));
        }
        const auto opened = loadOra(ora);
        QVERIFY2(opened.ok(), qPrintable(opened.error));
        QCOMPARE(opened.layers.size(), size_t(2));
        QCOMPARE(opened.layers.front().pixels.size(), size);
        QCOMPARE(opened.layers.front().pixels.pixelColor(mark), QColor(Qt::red));
        QCOMPARE(opened.layers.back().pixels.pixelColor(mark), QColor(Qt::blue));
        QCOMPARE(opened.layers.back().pixels.pixelColor(0, 0), QColor(Qt::transparent));
        qInfo("Generated %d x %d PNG / fill / undo / layers / ORA workflow: %lld ms", size.width(),
              size.height(), timer.elapsed());
    }
    void panelInitializationAndPinnedBackground() {
        LayerEditor e;
        const auto original = e.image();
        QVERIFY(e.enableLayers());
        QCOMPARE(e.layers().size(), 2);
        QCOMPARE(e.activeLayer(), 1);
        QCOMPARE(e.image().pixelColor(0, 0).alpha(), 0);
        QCOMPARE(e.document.layers()[0].pixels, original);
        const auto revision = e.document.revision();
        QVERIFY(e.enableLayers());
        QCOMPARE(e.document.revision(), revision);
        e.undo();
        QCOMPARE(e.layers().size(), 1);
        QVERIFY(e.enableLayers());
        QCOMPARE(e.layers().size(), 1);
        e.redo();
        QCOMPARE(e.layers().size(), 2);
        e.addLayer();
        const auto bottomId = e.document.layers()[0].id;
        const auto topId = e.layers()[0].toMap()["id"].toString();
        e.reorderLayer(topId, 0);
        QCOMPARE(e.activeLayer(), 2);
        e.reorderLayer(topId, 1);
        QCOMPARE(e.activeLayer(), 1);
        QCOMPARE(e.document.layers()[0].id, bottomId);
        e.selectLayer(0);
        QVERIFY(!e.document.moveLayer(2));
        QVERIFY(!e.document.deleteLayer());
        e.selectLayer(1);
        e.toggleLayerVisibility(0);
        QCOMPARE(e.activeLayer(), 1);
        QVERIFY(!e.document.layers()[0].visible);
        e.undo();
        QVERIFY(e.document.layers()[0].visible);
        QCOMPARE(e.activeLayer(), 1);
        e.newDocument();
        QVERIFY(e.enableLayers());
        QCOMPARE(e.layers().size(), 2);
        e.begin({20, 20}, false);
        QVERIFY(!e.enableLayers());
        e.cancel();
        QTemporaryDir dir;
        const auto path = QUrl::fromLocalFile(dir.filePath("pinned.ora"));
        e.saveFile(path);
        QTRY_VERIFY(!e.busy());
        e.newDocument();
        e.openFile(path);
        QTRY_VERIFY(!e.busy());
        QVERIFY(e.enableLayers());
        QCOMPARE(e.layers().size(), 2);
        e.selectLayer(0);
        QVERIFY(!e.document.moveLayer(1));
        QVERIFY(!e.document.deleteLayer());
    }
    void stackCommandsAndHistory() {
        Document d({12, 8});
        QVERIFY(d.addLayer());
        const auto id = d.layers()[1].id;
        QCOMPARE(d.image().pixelColor(0, 0).alpha(), 0);
        QVERIFY(d.renameLayer("Ink"));
        QVERIFY(d.setLayerOpacity(.5));
        QVERIFY(d.beginStroke({4, 4}, Qt::red, 3));
        QVERIFY(!d.selectLayer(0));
        QVERIFY(!d.deleteLayer());
        QVERIFY(d.commitStroke());
        const auto ink = d.image();
        QVERIFY(d.selectLayer(0));
        QCOMPARE(d.image(), solid(Qt::white));
        QVERIFY(d.undo());
        QCOMPARE(d.activeLayer(), 1);
        QCOMPARE(d.image().pixelColor(4, 4).alpha(), 0);
        QVERIFY(d.redo());
        QCOMPARE(d.image(), ink);
        d.markSaved(d.revision());
        QVERIFY(!d.dirty());
        QVERIFY(d.selectLayer(0));
        QVERIFY(!d.dirty());
        QVERIFY(d.selectLayer(1));
        QVERIFY(d.addLayer(true));
        QCOMPARE(d.image(), ink);
        QVERIFY(d.layers()[2].id != id);
        QVERIFY(!d.moveLayer(0));
        QVERIFY(d.moveLayer(1));
        QCOMPARE(d.layers()[1].pixels, ink);
        QVERIFY(d.undo());
        QCOMPARE(d.activeLayer(), 2);
        QVERIFY(d.deleteLayer());
        QCOMPARE(d.layers().size(), size_t(2));
        QVERIFY(d.undo());
        QCOMPARE(d.layers().size(), size_t(3));
        QVERIFY(d.redo());
        QVERIFY(d.setLayerVisible(false));
        QCOMPARE(d.composite(), solid(Qt::white));
        QVERIFY(d.undo());
        QVERIFY(d.layers()[1].visible);
        QVERIFY(d.renameLayer("Branch"));
        QVERIFY(!d.canRedo());
    }
    void compositingAndMerge() {
        Document d({12, 8});
        QVERIFY(d.reset(solid(Qt::blue)));
        QVERIFY(d.addLayer());
        QVERIFY(d.applyPatch(solid(Qt::red), d.image().rect(), d.revision()));
        QVERIFY(d.setLayerOpacity(.5));
        const auto merged = d.composite();
        const auto color = merged.pixelColor(2, 2);
        QVERIFY(qAbs(color.red() - 128) <= 1);
        QVERIFY(qAbs(color.blue() - 127) <= 1);
        QVERIFY(d.mergeDown());
        QCOMPARE(d.layers().size(), size_t(1));
        QCOMPARE(d.image(), merged);
        QVERIFY(d.undo());
        QCOMPARE(d.layers().size(), size_t(2));
        QCOMPARE(d.composite(), merged);
        QVERIFY(d.redo());
        QCOMPARE(d.composite(), merged);
        QVERIFY(!d.deleteLayer());
        QVERIFY(!d.mergeDown());
    }
    void blendModesAndHistory() {
        Document d({12, 8});
        QVERIFY(d.reset(solid(QColor(100, 150, 200))));
        QVERIFY(d.addLayer());
        QVERIFY(d.applyPatch(solid(QColor(200, 100, 50)), d.image().rect(), d.revision()));
        const QColor expected[] = {QColor(200, 100, 50),  QColor(78, 59, 39),
                                   QColor(222, 191, 211), QColor(157, 127, 167),
                                   QColor(100, 100, 50),  QColor(200, 150, 200)};
        for (int i = 0; i <= int(BlendMode::Lighten); ++i) {
            if (i != 0)
                QVERIFY(d.setLayerBlendMode(BlendMode(i)));
            const auto output = d.composite().pixelColor(2, 2);
            QVERIFY(qAbs(output.red() - expected[i].red()) <= 1);
            QVERIFY(qAbs(output.green() - expected[i].green()) <= 1);
            QVERIFY(qAbs(output.blue() - expected[i].blue()) <= 1);
            if (i != 0) {
                QVERIFY(d.undo());
                QCOMPARE(d.layers()[1].blendMode, BlendMode(i - 1));
                QVERIFY(d.redo());
                QCOMPARE(d.composite().pixelColor(2, 2), output);
            }
        }
        QVERIFY(!d.setLayerBlendMode(BlendMode(99)));
        QVERIFY(d.setLayerOpacity(.5));
        const auto before = d.composite();
        QVERIFY(d.mergeDown());
        QCOMPARE(d.composite(), before);
        QVERIFY(d.undo());
        QCOMPARE(d.composite(), before);
        // Merging blended layers above another backdrop must not silently change color.
        QVERIFY(d.addLayer(true));
        const auto revision = d.revision();
        QVERIFY(!d.mergeDown());
        QCOMPARE(d.revision(), revision);
    }
    void pixelAndPositionProtection() {
        Document d({12, 8});
        QVERIFY(d.addLayer());
        QVERIFY(d.setLayerLocks(true, false, false));
        const auto revision = d.revision();
        QVERIFY(!d.beginStroke({3, 3}, Qt::red, 4));
        QVERIFY(!d.beginPreview());
        QVERIFY(!d.applyPatch(solid(Qt::red), d.image().rect(), revision));
        QVERIFY(!d.deleteLayer());
        QVERIFY(!d.mergeDown());
        auto replacement = d.layers();
        replacement[1].pixels = solid(Qt::red);
        QVERIFY(!d.replaceLayers(replacement, revision));
        QCOMPARE(d.revision(), revision);
        QVERIFY(d.undo());
        QVERIFY(!d.layers()[1].pixelsLocked);
        QVERIFY(d.redo());
        QVERIFY(d.setLayerLocks(false, true, false));
        QVERIFY(!d.beginPreview(true));
        QVERIFY(d.beginStroke({3, 3}, Qt::red, 4));
        QVERIFY(d.commitStroke());
        QVERIFY(d.addLayer());
        QVERIFY(d.selectLayer(1));
        QVERIFY(!d.moveLayer(2));
        QVERIFY(!d.setLayerGroup("Locked"));
        LayerEditor e;
        e.document.reset(solid(Qt::blue));
        e.addLayer();
        QVERIFY(e.document.applyPatch(solid(Qt::red), e.image().rect(), e.document.revision()));
        e.setLayerLocks(false, true, false);
        e.selectRect(0, 0, 3, 3);
        e.nudgeSelection(2, 0);
        QVERIFY(!e.document.active());
        QCOMPARE(e.image(), solid(Qt::red));
    }
    void alphaProtectionAcrossMutations() {
        Document d({12, 8});
        auto source = solid(QColor(20, 40, 60, 128));
        source.setPixelColor(0, 0, Qt::transparent);
        QVERIFY(d.reset(source));
        QVERIFY(d.setLayerLocks(false, false, true));
        QVERIFY(d.beginStroke({3, 3}, Qt::red, 8));
        QVERIFY(d.commitStroke());
        QCOMPARE(d.image().pixelColor(3, 3).alpha(), 128);
        QCOMPARE(d.image().pixelColor(0, 0).alpha(), 0);
        QVERIFY(!d.beginStroke({3, 3}, Qt::transparent, 8, true));
        QVERIFY(d.applyPatch(solid(Qt::green), d.image().rect(), d.revision()));
        QCOMPARE(d.image().pixelColor(3, 3).alpha(), 128);
        QCOMPARE(d.image().pixelColor(0, 0).alpha(), 0);
        QVERIFY(d.beginPreview());
        QVERIFY(d.updatePreview(solid(Qt::blue), d.image().rect()));
        QCOMPARE(d.image().pixelColor(3, 3).alpha(), 128);
        QCOMPARE(d.image().pixelColor(0, 0).alpha(), 0);
        d.cancelStroke();
        const auto before = d.image();
        QVERIFY(d.setSelection(d.image().rect()));
        QVERIFY(!d.deleteSelection(Qt::transparent));
        QCOMPARE(d.image(), before);
        QVERIFY(d.undo());
        QCOMPARE(d.image().pixelColor(3, 3).alpha(), 128);
    }
    void groupOrganizationAndPersistence() {
        Document d({12, 8});
        QVERIFY(d.addLayer());
        QVERIFY(d.renameLayer("A"));
        QVERIFY(d.applyPatch(solid(Qt::red), d.image().rect(), d.revision()));
        QVERIFY(d.setLayerGroup("Ink"));
        QVERIFY(d.addLayer());
        QCOMPARE(d.layers()[2].group, QString("Ink"));
        QVERIFY(d.renameLayer("B"));
        QVERIFY(d.addLayer());
        QVERIFY(d.setLayerGroup("Notes"));
        const auto before = d.layers();
        QVERIFY(d.moveGroup(-1));
        QCOMPARE(d.activeLayer(), 1);
        QCOMPARE(d.layers()[1].group, QString("Notes"));
        QCOMPARE(d.layers()[2].group, QString("Ink"));
        QVERIFY(d.undo());
        QCOMPARE(d.activeLayer(), 3);
        QVERIFY(d.selectLayer(1));
        QVERIFY(d.setGroupVisible(false));
        QCOMPARE(d.composite(), solid(Qt::white));
        QVERIFY(!d.layers()[2].groupVisible);
        QVERIFY(d.undo());
        QCOMPARE(d.composite(), solid(Qt::red));
        QVERIFY(d.setLayerBlendMode(BlendMode::Multiply));
        QVERIFY(d.setLayerLocks(true, true, true));
        QVERIFY(d.setGroupVisible(false));
        QTemporaryDir dir;
        const auto path = dir.filePath("groups.ora");
        QVERIFY(saveOra(path, d.layers()).ok());
        const auto loaded = loadOra(path);
        QVERIFY2(loaded.ok(), qPrintable(loaded.error));
        QCOMPARE(loaded.layers.size(), d.layers().size());
        QCOMPARE(Document::composite(loaded.layers), d.composite());
        for (size_t i = 0; i < loaded.layers.size(); ++i) {
            QCOMPARE(loaded.layers[i].group, d.layers()[i].group);
            QCOMPARE(loaded.layers[i].groupVisible, d.layers()[i].groupVisible);
            QCOMPARE(loaded.layers[i].blendMode, d.layers()[i].blendMode);
            QCOMPARE(loaded.layers[i].pixelsLocked, d.layers()[i].pixelsLocked);
            QCOMPARE(loaded.layers[i].positionLocked, d.layers()[i].positionLocked);
            QCOMPARE(loaded.layers[i].alphaLocked, d.layers()[i].alphaLocked);
        }
        auto invalid = d.layers();
        invalid[3].group = "Ink";
        invalid[2].group = "Other";
        QVERIFY(!Document::validLayers(invalid));
        QVERIFY(!saveOra(path, invalid).ok());
        QCOMPARE(Document::composite(loadOra(path).layers), d.composite());
    }
    void sharedHistoryBudget() {
        Document d({1024, 1024}, 12 * 1024 * 1024);
        QVERIFY(d.addLayer());
        const auto stablePixels = d.image();
        d.markSaved(d.revision());
        QElapsedTimer timer;
        timer.start();
        for (int i = 0; i < 100; ++i)
            QVERIFY(d.renameLayer(QStringLiteral("Label %1").arg(i)));
        qInfo("100 layer renames with shared 1024px rasters: %lld ms; history %lld bytes",
              timer.elapsed(), qint64(d.historyBytes()));
        QVERIFY(d.historyBytes() < 9 * 1024 * 1024);
        QCOMPARE(d.image(), stablePixels);
        for (int i = 0; i < 100; ++i)
            QVERIFY(d.undo());
        QVERIFY(!d.dirty());
        QVERIFY(d.redo());
        QVERIFY(d.dirty());
        QVERIFY(d.beginStroke({30, 30}, Qt::red, 5));
        QVERIFY(d.commitStroke());
        QVERIFY(!d.canRedo());
        QVERIFY(d.undo());
        QCOMPARE(d.image(), stablePixels);
        QVERIFY(d.historyBytes() <= 12 * 1024 * 1024);
    }
    void limitsAndSavedRevision() {
        Document d({12, 8}, 1); // Even a compact layer metadata command cannot fit.
        QVERIFY(!d.addLayer());
        QVERIFY(!d.dirty());
        QCOMPARE(d.layers().size(), size_t(1));
        LayerEditor limited;
        limited.document = Document({12, 8}, 1);
        QSignalSpy errors(&limited, &Editor::errorChanged);
        QVERIFY(limited.enableLayers());
        QCOMPARE(errors.size(), 1);
        QCOMPARE(limited.layers().size(), 1);
        QVERIFY(limited.enableLayers());
        QCOMPARE(errors.size(), 1);
        QVERIFY(!limited.dirty());
        Document normal({12, 8});
        QVERIFY(!normal.setLayerOpacity(std::numeric_limits<double>::quiet_NaN()));
        QVERIFY(!normal.renameLayer(QString(129, 'a')));
        QVERIFY(normal.addLayer());
        normal.markSaved(normal.revision());
        QVERIFY(normal.renameLayer("Changed"));
        QVERIFY(normal.dirty());
        QVERIFY(normal.undo());
        QVERIFY(!normal.dirty());
        QVERIFY(normal.redo());
        QVERIFY(normal.dirty());
    }
    void roundTripAndFailedSave() {
        QTemporaryDir dir;
        const auto path = dir.filePath("painting.ora");
        Layers layers{
            {1, "Background", solid(Qt::blue)},
            {2, QString::fromUtf8("Ink & <é>"), solid(QColor(255, 0, 0, 128)), false, .37}};
        QVERIFY(saveOra(path, layers).ok());
        const auto result = loadOra(path);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.layers.size(), layers.size());
        for (size_t i = 0; i < layers.size(); ++i) {
            QCOMPARE(result.layers[i].pixels, layers[i].pixels);
            QCOMPARE(result.layers[i].name, layers[i].name);
            QCOMPARE(result.layers[i].visible, layers[i].visible);
            QCOMPARE(result.layers[i].opacity, layers[i].opacity);
        }
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto original = file.readAll();
        file.close();
        layers[0].pixels.fill(Qt::green);
        QVERIFY(!saveOra(path, layers, {}, [](QSaveFile&) { return false; }).ok());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), original);
        file.close();
        layers[1].name = QString(QChar(0));
        QVERIFY(!saveOra(path, layers).ok());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), original);
        file.close();
        auto token = std::make_shared<std::atomic_bool>(true);
        QVERIFY(saveOra(path, layers, token).cancelled);
        QVERIFY(loadOra(path, token).cancelled);
    }
    void activeLayerToolsAndSelection() {
        LayerEditor e;
        e.document.reset(solid(Qt::blue));
        e.addLayer();
        const auto background = e.document.layers()[0].pixels;
        e.setTool(Editor::Tool::Fill);
        e.primary = Qt::red;
        e.begin({2, 2}, false);
        e.selectLayer(0);
        QCOMPARE(e.activeLayer(), 1);
        QTRY_VERIFY(!e.busy());
        QCOMPARE(e.image(), solid(Qt::red));
        QCOMPARE(e.document.layers()[0].pixels, background);
        e.selectRect(0, 0, 3, 3);
        e.deleteSelection();
        QCOMPARE(e.image().pixelColor(1, 1).alpha(), 0);
        QCOMPARE(e.displayImage().pixelColor(1, 1), QColor(Qt::blue));
        QCOMPARE(e.selectedImage().pixelColor(1, 1).alpha(), 0);
        QCOMPARE(e.selectedImage(true).pixelColor(1, 1), QColor(Qt::blue));
        e.undo();
        QCOMPARE(e.image(), solid(Qt::red));
        e.setLayerOpacity(0);
        e.setTool(Editor::Tool::ColorPicker);
        e.begin({1, 1}, false);
        QCOMPARE(e.primary, QColor(Qt::red));
        e.sampleMerged = true;
        e.begin({1, 1}, false);
        QCOMPARE(e.primary, QColor(Qt::blue));
        e.setLayerVisible(false);
        e.setTool(Editor::Tool::Pencil);
        const auto revision = e.document.revision();
        e.begin({1, 1}, false);
        e.finish();
        QCOMPARE(e.document.revision(), revision);
    }
    void canvasExtensionUsesBackgroundColor() {
        for (const QColor background : {QColor(Qt::white), QColor(Qt::green),
                                        QColor(30, 60, 90, 128), QColor(Qt::transparent)}) {
            for (bool layered : {false, true}) {
                LayerEditor e;
                e.document.reset(solid(Qt::blue));
                if (layered)
                    e.addLayer();
                const auto before = e.displayImage();
                e.secondary = background;
                e.resizeCanvas(-2, -3, 16, 14);
                QTRY_VERIFY(!e.busy());
                QCOMPARE(e.imageSize(), QSize(16, 14));
                QCOMPARE(e.document.layers()[0].pixels.pixel(0, 0),
                         qPremultiply(background.rgba()));
                QCOMPARE(e.displayImage().pixel(0, 0), qPremultiply(background.rgba()));
                QCOMPARE(e.displayImage().pixelColor(2, 3), QColor(Qt::blue));
                if (layered)
                    QCOMPARE(e.document.layers()[1].pixels.pixelColor(0, 0).alpha(), 0);
                const auto expanded = e.displayImage();
                e.undo();
                QCOMPARE(e.displayImage(), before);
                e.redo();
                QCOMPARE(e.displayImage(), expanded);
            }
        }
    }
    void wholeStackCropResizeAndCancel() {
        LayerEditor e;
        e.document.reset(solid(Qt::blue));
        e.addLayer();
        QVERIFY(e.document.applyPatch(solid(Qt::red), e.image().rect(), e.document.revision()));
        const auto unchangedRevision = e.document.revision();
        e.transformImage(int(TransformKind::RotateHalf));
        QTRY_VERIFY(!e.busy());
        QCOMPARE(e.document.revision(), unchangedRevision);
        e.selectRect(2, 2, 5, 4);
        e.transformImage(int(TransformKind::Crop));
        QTRY_VERIFY(!e.busy());
        QCOMPARE(e.imageSize(), QSize(5, 4));
        QCOMPARE(e.document.layers()[0].pixels.size(), QSize(5, 4));
        e.undo();
        QCOMPARE(e.imageSize(), QSize(12, 8));
        e.resizeCanvas(-2, -2, 16, 12);
        QTRY_VERIFY(!e.busy());
        for (const auto& layer : e.document.layers()) {
            QCOMPARE(layer.pixels.size(), QSize(16, 12));
        }
        QCOMPARE(e.document.layers()[0].pixels.pixelColor(0, 0), e.secondary);
        QCOMPARE(e.document.layers()[1].pixels.pixelColor(0, 0).alpha(), 0);
        e.undo();
        e.resizeImage(6, 4, 0, 0, false);
        QTRY_VERIFY(!e.busy());
        QCOMPARE(e.imageSize(), QSize(6, 4));
        QCOMPARE(e.document.layers()[0].pixels.size(), QSize(6, 4));
        e.undo();
        const auto before = e.displayImage();
        e.transformImage(int(TransformKind::RotateRight));
        e.cancelIo();
        QTRY_VERIFY(!e.busy());
        QCOMPARE(e.displayImage(), before);
    }
    void boundedCompositing() {
        Layers layers;
        for (int i = 0; i < 8; ++i) {
            QImage raster(2048, 2048, QImage::Format_ARGB32_Premultiplied);
            raster.setColorSpace(QColorSpace::SRgb);
            raster.fill(QColor::fromHsv(i * 40, 180, 210, 160));
            layers.push_back({quint64(i + 1), QString::number(i), raster, true, .8});
        }
        QVERIFY(Document::validLayers(layers));
        std::vector<double> times;
        for (int i = 0; i < 35; ++i) {
            QElapsedTimer timer;
            timer.start();
            const auto composed = Document::composite(layers);
            const double ms = timer.nsecsElapsed() / 1000000.0;
            QCOMPARE(composed.size(), QSize(2048, 2048));
            QVERIFY(composed.pixelColor(100, 100).alpha() > 250);
            if (i >= 5)
                times.push_back(ms);
        }
        std::sort(times.begin(), times.end());
        qInfo("Eight-layer 2048px CPU composition: p50 %.2f ms; p95 %.2f ms (30 samples)",
              times[14], times[28]);
        // Logical capacity counts the full stack even when its rasters share
        // demand-zero storage and can detach later.
        Layer large{1, "Large", Document::transparentRaster({4096, 4096})};
        Layers bounded(12, large);
        QVERIFY(Document::validLayers(bounded)); // 768 MiB
        bounded.push_back(large);
        QVERIFY(!Document::validLayers(bounded)); // 832 MiB
    }
    void malformedProjects() {
        QTemporaryDir dir;
        const auto path = dir.filePath("bad.ora");
        QByteArray image;
        QBuffer buffer(&image);
        buffer.open(QIODevice::WriteOnly);
        QVERIFY(writePng(buffer, solid(Qt::red)));
        const QByteArray prefix = "<image w=\"12\" h=\"8\"><stack>";
        const QByteArray suffix = "</stack></image>";
        const QList<QByteArray> invalid{
            "<stack/>",
            "<layer src=\"data/a.png\" composite-op=\"svg:unsupported\"/>",
            "<layer src=\"../a.png\"/>",
            "<layer src=\"data/missing.png\"/>",
            "<layer src=\"data/a.png\" opacity=\"nan\"/>",
            "<layer src=\"data/a.png\" x=\"-1\"/>",
            "<layer src=\"data/a.png\" visibility=\"maybe\"/>"};
        for (const auto& xml : invalid) {
            zip(path, {{"mimetype", "image/openraster"},
                       {"stack.xml", prefix + xml + suffix},
                       {"data/a.png", image}});
            QVERIFY(!loadOra(path).ok());
        }
        zip(path, {{"mimetype", "image/openraster"}, {"../escape", "bad"}});
        QVERIFY(!loadOra(path).ok());
        zip(path, {{"mimetype", "image/openraster"}, {"mimetype", "image/openraster"}});
        QVERIFY(!loadOra(path).ok());
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("not a zip");
        f.close();
        QVERIFY(!loadOra(path).ok());
    }
    void controllerEditsSaveAndTransforms() {
        LayerEditor e;
        e.document.reset(solid(Qt::blue));
        e.addLayer();
        QCOMPARE(e.activeLayer(), 1);
        QVERIFY(e.needsProject());
        e.primary = Qt::red;
        e.brushSize = 3;
        e.begin({4, 4}, false);
        e.selectLayer(0);
        QCOMPARE(e.activeLayer(), 1);
        e.finish();
        QCOMPARE(e.document.layers()[0].pixels, solid(Qt::blue));
        QVERIFY(e.image().pixelColor(4, 4).red() > 0);
        QTemporaryDir dir;
        QSignalSpy saved(&e, &Editor::saved);
        e.saveFile(QUrl::fromLocalFile(dir.filePath("bad.png")));
        QCOMPARE(saved.count(), 1);
        QCOMPARE(saved.takeFirst()[0].toBool(), false);
        QVERIFY(e.dirty());
        const auto before = e.displayImage();
        e.saveFile(QUrl::fromLocalFile(dir.filePath("drawing.ora")));
        QTRY_VERIFY(!e.busy());
        QVERIFY(!e.dirty());
        e.transformImage(int(TransformKind::RotateRight));
        QTRY_VERIFY(!e.busy());
        QCOMPARE(e.document.layers().size(), size_t(2));
        QCOMPARE(e.imageSize(), QSize(8, 12));
        e.undo();
        QCOMPARE(e.displayImage(), before);
        QVERIFY(!e.dirty());
        e.newDocument();
        e.openFile(QUrl::fromLocalFile(dir.filePath("drawing.ora")));
        QTRY_VERIFY(!e.busy());
        QCOMPARE(e.document.layers().size(), size_t(2));
        QCOMPARE(e.displayImage(), before);
        e.openFile(QUrl::fromLocalFile(dir.filePath("missing.ora")));
        QTRY_VERIFY(!e.busy());
        QCOMPARE(e.displayImage(), before);
    }
};
QTEST_GUILESS_MAIN(LayersTest)
#include "tst_layers.moc"
