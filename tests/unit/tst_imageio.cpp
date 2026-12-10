// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/Editor.h"
#include "io/ImageIo.h"
#include <QBuffer>
#include <QColorSpace>
#include <QFile>
#include <QImageWriter>
#include <QPainter>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>

class ImageIoTest : public QObject {
    Q_OBJECT
    static QByteArray encoded(const QImage& image, const QByteArray& format) {
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        QImageWriter writer(&buffer, format);
        writer.setQuality(100);
        if (!writer.write(image))
            return {};
        return bytes;
    }
    static bool write(const QString& path, const QByteArray& bytes) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
    }
  private slots:
    void exportCopies() {
        QTemporaryDir dir;
        QImage source(48, 32, QImage::Format_ARGB32_Premultiplied);
        source.fill(QColor(80, 140, 200, 128));
        source.setText("Author", "Generated fixture");
        source.setColorSpace(QColorSpace::SRgb);
        for (const auto format : {openpaint::ExportFormat::Png, openpaint::ExportFormat::Jpeg,
                                  openpaint::ExportFormat::Bmp, openpaint::ExportFormat::WebP,
                                  openpaint::ExportFormat::Tiff, openpaint::ExportFormat::Ico}) {
            const auto path =
                dir.filePath("copy." + QString::fromLatin1(openpaint::exportCodec(format)));
            openpaint::ExportOptions options;
            options.format = format;
            options.flatten =
                format == openpaint::ExportFormat::Jpeg || format == openpaint::ExportFormat::Bmp;
            options.background = QColor(240, 220, 200);
            const auto result = openpaint::exportImage(path, source, options);
            QVERIFY2(result.ok(), qPrintable(result.error));
            const auto loaded = openpaint::loadImage(path);
            QVERIFY2(loaded.ok(), qPrintable(loaded.error));
            QVERIFY(loaded.image.textKeys().isEmpty());
            QImage expected = openpaint::cleanImage(source);
            if (options.flatten) {
                expected.fill(options.background);
                QPainter painter(&expected);
                painter.drawImage(0, 0, source);
            }
            const auto actual = loaded.image.pixelColor(12, 12);
            const auto target = expected.pixelColor(12, 12);
            QCOMPARE(actual.alpha(), target.alpha());
            QVERIFY(qAbs(actual.red() - target.red()) <= 2);
            QVERIFY(qAbs(actual.green() - target.green()) <= 2);
            QVERIFY(qAbs(actual.blue() - target.blue()) <= 2);
            if (format == openpaint::ExportFormat::Png || format == openpaint::ExportFormat::WebP)
                QCOMPARE(loaded.image, expected);
            if (options.flatten) {
                options.flatten = false;
                QVERIFY(!openpaint::exportImage(path, source, options).ok());
            }
        }
    }
    void exportFailuresPreserveFile() {
        QTemporaryDir dir;
        const auto path = dir.filePath("copy.webp");
        const QByteArray original("Existing destination");
        QImage source(32, 24, QImage::Format_ARGB32_Premultiplied);
        source.fill(Qt::red);
        openpaint::ExportOptions options;
        options.format = openpaint::ExportFormat::WebP;
        QVERIFY(write(path, original));
        auto preserved = [&] {
            QFile file(path);
            return file.open(QIODevice::ReadOnly) && file.readAll() == original;
        };
        auto token = std::make_shared<std::atomic_bool>(true);
        QVERIFY(openpaint::exportImage(path, source, options, token).cancelled);
        QVERIFY(preserved());
        token->store(false);
        QVERIFY(!openpaint::exportImage(path, source, options, {}, [](QSaveFile& file) {
                     file.cancelWriting();
                     return false;
                 }).ok());
        QVERIFY(preserved());
        QVERIFY(!openpaint::exportImage(path, source, options, {}, {},
                                        [](QIODevice& file, const QByteArray& bytes) {
                                            file.write(bytes.first(2));
                                            return qint64(2);
                                        })
                     .ok());
        QVERIFY(preserved());
        QVERIFY(openpaint::exportImage(path, source, options, token, {},
                                       [&](QIODevice& file, const QByteArray& bytes) {
                                           const auto n = file.write(bytes);
                                           token->store(true);
                                           return n;
                                       })
                    .cancelled);
        QVERIFY(preserved());
        options.quality = 101;
        QVERIFY(!openpaint::exportImage(path, source, options).ok());
        QVERIFY(preserved());
        QVERIFY(!openpaint::exportSuffix("copy.png", openpaint::ExportFormat::Jpeg));
        QVERIFY(openpaint::exportSuffix("copy.JPG", openpaint::ExportFormat::Jpeg));
    }
    void exportLeavesWorkingDocument() {
        QTemporaryDir dir;
        Editor editor;
        const auto savedPath = dir.filePath("drawing.png");
        editor.saveFile(QUrl::fromLocalFile(savedPath));
        QTRY_VERIFY(!editor.busy());
        editor.begin({10, 10}, false);
        editor.extend({100, 80});
        editor.finish();
        const auto before = editor.image();
        QSignalSpy saved(&editor, &Editor::saved), exported(&editor, &Editor::exported);
        editor.exportFile(QUrl::fromLocalFile(dir.filePath("copy.webp")), 3, 90, true, false,
                          Qt::white);
        QVERIFY(editor.exporting());
        editor.begin({200, 200}, false);
        editor.finish();
        const auto during = editor.image();
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(exported.size(), 1);
        QVERIFY(exported.first().first().toBool());
        QVERIFY(saved.isEmpty());
        QVERIFY(editor.dirty());
        QCOMPARE(editor.fileUrl(), QUrl::fromLocalFile(savedPath));
        QCOMPARE(editor.image(), during);
        QCOMPARE(openpaint::loadImage(dir.filePath("copy.webp")).image, before);
        editor.undo();
        QCOMPARE(editor.image(), before);
        editor.undo();
        QVERIFY(!editor.dirty());
    }
    void lossyQuality() {
        QTemporaryDir dir;
        QImage source(96, 80, QImage::Format_RGB32);
        for (int y = 0; y < source.height(); ++y)
            for (int x = 0; x < source.width(); ++x)
                source.setPixelColor(
                    x, y, QColor((x * 17 + y * 23) % 256, (x * 7) % 256, (y * 13) % 256));
        for (auto format : {openpaint::ExportFormat::Jpeg, openpaint::ExportFormat::WebP}) {
            openpaint::ExportOptions options;
            options.format = format;
            options.flatten = true;
            options.lossless = false;
            const auto ext = QString::fromLatin1(openpaint::exportCodec(format));
            const auto low = dir.filePath("low." + ext), high = dir.filePath("high." + ext);
            options.quality = 10;
            QVERIFY(openpaint::exportImage(low, source, options).ok());
            options.quality = 95;
            QVERIFY(openpaint::exportImage(high, source, options).ok());
            QVERIFY(QFileInfo(low).size() < QFileInfo(high).size());
            const auto result = openpaint::loadImage(high);
            QVERIFY2(result.ok(), qPrintable(result.error));
            QCOMPARE(result.image.size(), source.size());
        }
    }
    void monochromeBmp() {
        QTemporaryDir dir;
        const auto path = dir.filePath("mono.bmp");
        QImage source(13, 3, QImage::Format_ARGB32_Premultiplied);
        source.fill(Qt::transparent);
        source.setPixelColor(0, 0, QColor(127, 127, 127));
        source.setPixelColor(1, 0, QColor(128, 128, 128));
        openpaint::ExportOptions options;
        options.format = openpaint::ExportFormat::MonoBmp;
        options.flatten = true;
        QVERIFY(openpaint::exportImage(path, source, options).ok());
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto bytes = file.readAll();
        file.close();
        QVERIFY(bytes.size() > 54);
        QCOMPARE(qFromLittleEndian<quint16>(bytes.constData() + 28), quint16(1));
        const auto loaded = openpaint::loadImage(path);
        QVERIFY2(loaded.ok(), qPrintable(loaded.error));
        QCOMPARE(loaded.image.size(), source.size());
        QCOMPARE(loaded.image.pixelColor(0, 0), QColor(Qt::black));
        QCOMPARE(loaded.image.pixelColor(1, 0), QColor(Qt::white));
        QCOMPARE(loaded.image.pixelColor(12, 2), QColor(Qt::white));
        auto token = std::make_shared<std::atomic_bool>(true);
        QVERIFY(openpaint::exportImage(path, source, options, token).cancelled);
        QVERIFY(!openpaint::exportImage(path, source, options, {}, [](QSaveFile&) {
                     return false;
                 }).ok());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), bytes);
        options.flatten = false;
        QVERIFY(!openpaint::exportImage(path, source, options).ok());
    }
    void monochromePngAndPdf() {
        QTemporaryDir dir;
        QImage source(32, 24, QImage::Format_ARGB32_Premultiplied);
        source.fill(Qt::transparent);
        source.setPixelColor(0, 0, QColor(127, 127, 127));
        source.setPixelColor(1, 0, QColor(128, 128, 128));
        openpaint::ExportOptions options;
        options.format = openpaint::ExportFormat::MonoPng;
        options.flatten = true;
        const auto mono = dir.filePath("mono.png");
        QVERIFY(openpaint::exportImage(mono, source, options).ok());
        QFile file(mono);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto bytes = file.readAll();
        QCOMPARE(quint8(bytes[24]), quint8(1)); // PNG IHDR bit depth.
        const auto loaded = openpaint::loadImage(mono);
        QVERIFY2(loaded.ok(), qPrintable(loaded.error));
        QCOMPARE(loaded.image.pixelColor(0, 0), QColor(Qt::black));
        QCOMPARE(loaded.image.pixelColor(1, 0), QColor(Qt::white));
        QCOMPARE(loaded.image.pixelColor(2, 0), QColor(Qt::white));
        options.format = openpaint::ExportFormat::Pdf;
        const auto pdf = dir.filePath("drawing.pdf");
        QVERIFY(openpaint::exportImage(pdf, source, options).ok());
        QFile pdfFile(pdf);
        QVERIFY(pdfFile.open(QIODevice::ReadOnly));
        const auto pdfBytes = pdfFile.readAll();
        QVERIFY(pdfBytes.startsWith("%PDF-"));
        QVERIFY(pdfBytes.contains("/MediaBox [0 0 24.000000 18.000000]"));
        QVERIFY(pdfBytes.contains("%%EOF"));
        QVERIFY(openpaint::exportSuffix("copy.tif", openpaint::ExportFormat::Tiff));
        options.format = openpaint::ExportFormat::Ico;
        QImage large(257, 256, QImage::Format_ARGB32_Premultiplied);
        large.fill(Qt::black);
        QVERIFY(!openpaint::exportImage(dir.filePath("large.ico"), large, options).ok());
    }
    void icoLargestAndTiffDirectories() {
        QTemporaryDir dir;
        QImage small(16, 16, QImage::Format_ARGB32_Premultiplied);
        QImage large(48, 48, QImage::Format_ARGB32_Premultiplied);
        small.fill(Qt::red);
        large.fill(Qt::blue);
        auto first = encoded(small, "ico"), second = encoded(large, "ico");
        QVERIFY(first.size() > 22);
        QVERIFY(second.size() > 22);
        const auto a = qFromLittleEndian<quint32>(first.constData() + 18);
        const auto b = qFromLittleEndian<quint32>(second.constData() + 18);
        QByteArray combined =
            QByteArray::fromHex("000001000200") + first.mid(6, 16) + second.mid(6, 16);
        qToLittleEndian<quint32>(38, combined.data() + 18);
        qToLittleEndian<quint32>(38 + first.size() - a, combined.data() + 34);
        combined += first.mid(a) + second.mid(b);
        const auto path = dir.filePath("images.ico");
        QVERIFY(write(path, combined));
        const auto result = openpaint::loadImage(path);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.image.size(), large.size());
        QCOMPARE(result.image.pixelColor(0, 0), QColor(Qt::blue));
        auto tiff = encoded(small, "tiff");
        QVERIFY(tiff.startsWith("II"));
        const auto offset = qFromLittleEndian<quint32>(tiff.constData() + 4);
        const auto count = qFromLittleEndian<quint16>(tiff.constData() + offset);
        qToLittleEndian<quint32>(offset, tiff.data() + offset + 2 + 12 * count);
        QVERIFY(write(path, tiff));
        QVERIFY(
            !openpaint::loadImage(path).ok()); // Cyclic next page is rejected before codec parsing.
    }
    void newFormatFailuresPreserveFile() {
        QTemporaryDir dir;
        QImage source(32, 24, QImage::Format_ARGB32_Premultiplied);
        source.fill(Qt::red);
        for (auto format : {openpaint::ExportFormat::Tiff, openpaint::ExportFormat::Ico,
                            openpaint::ExportFormat::Pdf, openpaint::ExportFormat::MonoPng}) {
            const auto path =
                dir.filePath("copy." + QString::fromLatin1(openpaint::exportCodec(format)));
            const QByteArray original("Original bytes");
            QVERIFY(write(path, original));
            openpaint::ExportOptions options;
            options.format = format;
            options.flatten = true;
            QVERIFY(!openpaint::exportImage(path, source, options, {}, [](QSaveFile& file) {
                         file.cancelWriting();
                         return false;
                     }).ok());
            QFile file(path);
            QVERIFY(file.open(QIODevice::ReadOnly));
            QCOMPARE(file.readAll(), original);
            file.close();
            auto token = std::make_shared<std::atomic_bool>(true);
            QVERIFY(openpaint::exportImage(path, source, options, token).cancelled);
            QVERIFY(!openpaint::exportImage(path, source, options, {}, {},
                                            [](QIODevice& file, const QByteArray& bytes) {
                                                return file.write(bytes.first(2));
                                            })
                         .ok());
            QVERIFY(file.open(QIODevice::ReadOnly));
            QCOMPARE(file.readAll(), original);
        }
    }
    void svgRasterAndRejections() {
        QTemporaryDir dir;
        const auto path = dir.filePath("drawing.svg");
        const QByteArray start(
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"32\" height=\"24\">");
        QVERIFY(write(path, start + "<rect width=\"32\" height=\"24\" fill=\"#ff0000\"/></svg>"));
        const auto raster = openpaint::loadImage(path);
        QVERIFY2(raster.ok(), qPrintable(raster.error));
        QCOMPARE(raster.format, QByteArray("svg"));
        QCOMPARE(raster.image.size(), QSize(32, 24));
        QCOMPARE(raster.image.pixelColor(3, 3), QColor(Qt::red));
        for (const auto& body :
             {QByteArray("<image href=\"file:///nonexistent\"/>"),
              QByteArray("<image href=\"https://example.invalid/image.png\"/>"),
              QByteArray("<use href=\"#loop\" id=\"loop\"/>"),
              QByteArray("<script>alert(1)</script>"),
              QByteArray("<style>@import url(https://example.invalid/a.css);</style>"),
              QByteArray("<rect style=\"fill:url(https://example.invalid/a)\"/>"),
              QByteArray("<rect fill=\"url(file:///nonexistent)\"/>"),
              QByteArray("<animate attributeName=\"x\"/>"),
              QByteArray("<rect onclick=\"doSomething()\"/>")}) {
            QVERIFY(write(path, start + body + "</svg>"));
            QVERIFY(!openpaint::loadImage(path).ok());
        }
        QVERIFY(write(path, "<!DOCTYPE svg [<!ENTITY a 'x'>]>" + start + "<text>&a;</text></svg>"));
        QVERIFY(!openpaint::loadImage(path).ok());
        QVERIFY(write(path, "<svg width=\"20000\" height=\"20\"/>"));
        QCOMPARE(openpaint::loadImage(path).image.size(), QSize(20000, 20));
        QVERIFY(write(path, "<svg width=\"32768\" height=\"20\"/>"));
        QVERIFY(!openpaint::loadImage(path).ok());
        QVERIFY(write(path, start + QByteArray(65, '<') + "</svg>"));
        QVERIFY(!openpaint::loadImage(path).ok());
        QVERIFY(write(path, QByteArray::fromHex("000001000100") + QByteArray(16, char(255))));
        QVERIFY(!openpaint::loadImage(path).ok());
    }
    void import_data() {
        QTest::addColumn<QByteArray>("format");
        for (const auto& format : {"png", "jpeg", "bmp", "webp", "tiff", "ico"})
            QTest::newRow(format) << QByteArray(format);
    }
    void import() {
        QFETCH(QByteArray, format);
        QTemporaryDir dir;
        const auto path = dir.filePath("image.data");
        QImage source(40, 30, QImage::Format_ARGB32_Premultiplied);
        source.fill(QColor(80, 140, 200));
        source.setText("Author", "Generated fixture");
        source.setColorSpace(QColorSpace::SRgb);
        const auto bytes = encoded(source, format);
        QVERIFY2(!bytes.isEmpty(), format.constData());
        QVERIFY(write(path, bytes));
        const auto result = openpaint::loadImage(path);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.format, format);
        QCOMPARE(result.image.size(), source.size());
        QCOMPARE(result.image.colorSpace(), QColorSpace(QColorSpace::SRgb));
        QVERIFY(result.image.textKeys().isEmpty());
        const auto color = result.image.pixelColor(20, 20);
        QVERIFY(qAbs(color.red() - 80) <= 2);
        QVERIFY(qAbs(color.green() - 140) <= 2);
        QVERIFY(qAbs(color.blue() - 200) <= 2);
        auto token = std::make_shared<std::atomic_bool>(true);
        QVERIFY(openpaint::loadImage(path, token).cancelled);
        Editor editor;
        editor.openFile(QUrl::fromLocalFile(path));
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image(), result.image);
        QVERIFY(editor.fileUrl().isEmpty());
        QVERIFY(!editor.dirty());
        QCOMPARE(editor.fileName(), QString("image.data"));
        editor.begin({5, 5}, false);
        editor.finish();
        QVERIFY(editor.dirty());
        const auto saved = dir.filePath("copy.png");
        editor.saveFile(QUrl::fromLocalFile(saved));
        QTRY_VERIFY(!editor.busy());
        QVERIFY(!editor.dirty());
        QFile original(path);
        QVERIFY(original.open(QIODevice::ReadOnly));
        QCOMPARE(original.readAll(), bytes);
    }
    void alphaAndOrientation() {
        QTemporaryDir dir;
        auto path = dir.filePath("test.webp");
        QImage source(32, 24, QImage::Format_ARGB32_Premultiplied);
        source.fill(QColor(60, 120, 180, 128));
        QVERIFY(write(path, encoded(source, "webp")));
        const auto result = openpaint::loadImage(path);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.image.pixel(8, 8), source.pixel(8, 8));
        source.fill(Qt::red);
        auto jpeg = encoded(source, "jpeg");
        // EXIF IFD0 orientation=6 rotates 90 degrees; source metadata is not retained.
        auto exif =
            QByteArray::fromHex("45786966000049492a0008000000010012010300010000000600000000000000");
        QByteArray segment = QByteArray::fromHex("ffe10000") + exif;
        qToBigEndian<quint16>(exif.size() + 2, segment.data() + 2);
        auto webp = encoded(source, "webp");
        const auto tiff = exif.mid(6);
        QByteArray chunk = QByteArray("EXIF", 4) + QByteArray(4, 0) + tiff;
        qToLittleEndian<quint32>(tiff.size(), chunk.data() + 4);
        webp += chunk;
        qToLittleEndian<quint32>(webp.size() - 8, webp.data() + 4);
        QVERIFY(write(path, webp));
        const auto webpRotated = openpaint::loadImage(path);
        QVERIFY2(webpRotated.ok(), qPrintable(webpRotated.error));
        QCOMPARE(webpRotated.image.size(), QSize(24, 32));
        jpeg.insert(2, segment);
        QVERIFY(write(path, jpeg));
        const auto rotated = openpaint::loadImage(path);
        QVERIFY2(rotated.ok(), qPrintable(rotated.error));
        QCOMPARE(rotated.image.size(), QSize(24, 32));
        QVERIFY(rotated.image.textKeys().isEmpty());
    }
    void colorConversionAndCancel() {
        QTemporaryDir dir;
        const auto path = dir.filePath("color.jpg");
        QImage source(32, 24, QImage::Format_RGB32);
        source.fill(QColor(120, 170, 80));
        source.setColorSpace(QColorSpace::DisplayP3);
        QVERIFY(write(path, encoded(source, "jpeg")));
        const auto result = openpaint::loadImage(path);
        QVERIFY2(result.ok(), qPrintable(result.error));
        const auto expected = source.convertedToColorSpace(QColorSpace::SRgb).pixelColor(0, 0);
        const auto actual = result.image.pixelColor(0, 0);
        QVERIFY(qAbs(actual.red() - expected.red()) <= 3);
        QVERIFY(qAbs(actual.green() - expected.green()) <= 3);
        QVERIFY(qAbs(actual.blue() - expected.blue()) <= 3);
        Editor editor;
        const auto before = editor.image();
        editor.openFile(QUrl::fromLocalFile(path));
        editor.cancelIo();
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.image(), before);
        QVERIFY(editor.fileUrl().isEmpty());
    }
    void rejectedInputs() {
        QTemporaryDir dir;
        const auto path = dir.filePath("bad.png");
        QImage source(32, 24, QImage::Format_ARGB32);
        source.fill(Qt::red);
        auto jpeg = encoded(source, "jpeg");
        jpeg.chop(2);
        auto webp = encoded(source, "webp");
        QVERIFY(!webp.isEmpty());
        auto animated = webp + QByteArray("ANIM") + QByteArray(10, 0);
        qToLittleEndian<quint32>(6, animated.data() + webp.size() + 4);
        qToLittleEndian<quint32>(animated.size() - 8, animated.data() + 4);
        auto bmp = encoded(source, "bmp");
        qToLittleEndian<quint32>(20000, bmp.data() + 18);
        for (const auto& bytes : {QByteArray("<svg/>"), QByteArray("GIF89a"), jpeg,
                                  webp.first(webp.size() - 1), animated, bmp}) {
            QVERIFY(write(path, bytes));
            const auto result = openpaint::loadImage(path);
            QVERIFY(!result.ok());
            Editor editor;
            editor.begin({3, 3}, false);
            editor.finish();
            const auto before = editor.image();
            editor.openFile(QUrl::fromLocalFile(path));
            QTRY_VERIFY(!editor.busy());
            QCOMPARE(editor.image(), before);
            QVERIFY(editor.dirty());
        }
        QFile huge(path);
        QVERIFY(huge.open(QIODevice::WriteOnly));
        QVERIFY(huge.resize(openpaint::maxEncodedImageBytes + 1));
        huge.close();
        QVERIFY(!openpaint::loadImage(path).ok());
    }
};
QTEST_MAIN(ImageIoTest)
#include "tst_imageio.moc"
