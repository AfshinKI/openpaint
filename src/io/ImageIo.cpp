// SPDX-License-Identifier: GPL-3.0-or-later
#include "ImageIo.h"
#include "document/Document.h"
#include <QBuffer>
#include <QColorSpace>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QPainter>
#include <QPdfWriter>
#include <QSaveFile>
#include <QSet>
#include <QSvgRenderer>
#include <QXmlStreamReader>
#include <QtEndian>
#include <cstdlib>

namespace openpaint {
namespace {
QString tr(const char* text) {
    return QCoreApplication::translate("ImageIo", text);
}
class EncodedBuffer : public QBuffer {
  public:
    explicit EncodedBuffer(QByteArray* bytes) : QBuffer(bytes) {}
    bool exceeded = false;

  protected:
    qint64 writeData(const char* data, qint64 size) override {
        if (size < 0 || pos() > maxEncodedImageBytes - size) {
            exceeded = true;
            return -1;
        }
        return QBuffer::writeData(data, size);
    }
};
bool validSingleTiff(const QByteArray& bytes) {
    if (bytes.size() < 8)
        return false;
    const bool little = bytes.startsWith("II");
    auto read16 = [little](const char* p) {
        return little ? qFromLittleEndian<quint16>(p) : qFromBigEndian<quint16>(p);
    };
    auto read32 = [little](const char* p) {
        return little ? qFromLittleEndian<quint32>(p) : qFromBigEndian<quint32>(p);
    };
    const quint64 offset = read32(bytes.constData() + 4);
    if (offset < 8 || offset + 2 > quint64(bytes.size()))
        return false;
    const int count = read16(bytes.constData() + offset);
    const quint64 end = offset + 2 + quint64(count) * 12;
    if (count > 4096 || end + 4 > quint64(bytes.size()) || read32(bytes.constData() + end) != 0)
        return false; // Reject additional pages and cyclic directory chains before the codec.
    for (int i = 0; i < count; ++i) {
        const auto* entry = bytes.constData() + offset + 2 + i * 12;
        if (read16(entry) == 34675) {
            const auto length = read32(entry + 4), start = read32(entry + 8);
            if (read16(entry + 2) != 7 || length > 4 * 1024 * 1024 || length <= 4 ||
                quint64(start) + length > quint64(bytes.size()) ||
                !QColorSpace::fromIccProfile(bytes.mid(start, length)).isValid())
                return false;
        }
    }
    return true;
}
// The renderer never receives external resources, CSS, entities or animated content.
// Keep this deliberately small subset explicit instead of guessing what is safe.
bool safeSvg(const QByteArray& bytes) {
    if (bytes.size() > 8 * 1024 * 1024)
        return false;
    QXmlStreamReader xml(bytes);
    const QSet<QString> elements{QStringLiteral("svg"),
                                 QStringLiteral("g"),
                                 QStringLiteral("defs"),
                                 QStringLiteral("path"),
                                 QStringLiteral("rect"),
                                 QStringLiteral("circle"),
                                 QStringLiteral("ellipse"),
                                 QStringLiteral("line"),
                                 QStringLiteral("polyline"),
                                 QStringLiteral("polygon"),
                                 QStringLiteral("text"),
                                 QStringLiteral("tspan"),
                                 QStringLiteral("title"),
                                 QStringLiteral("desc"),
                                 QStringLiteral("linearGradient"),
                                 QStringLiteral("radialGradient"),
                                 QStringLiteral("stop"),
                                 QStringLiteral("clipPath")};
    int depth = 0, count = 0;
    bool root = false;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isDTD() || xml.isEntityReference() || xml.isProcessingInstruction())
            return false;
        if (xml.isStartElement()) {
            if (++depth > 64 || ++count > 100000 || !elements.contains(xml.name().toString()) ||
                (!xml.namespaceUri().isEmpty() &&
                 xml.namespaceUri() != QStringLiteral("http://www.w3.org/2000/svg")))
                return false;
            if (!root) {
                if (xml.name() != QStringLiteral("svg"))
                    return false;
                root = true;
            }
            for (const auto& attribute : xml.attributes()) {
                const auto name = attribute.name().toString().toLower();
                const auto value = attribute.value().toString().trimmed().toLower();
                if (name.startsWith(QStringLiteral("on")) || name == QStringLiteral("style") ||
                    name == QStringLiteral("href") || name == QStringLiteral("base") ||
                    (value.contains(QStringLiteral("url(")) &&
                     (!value.startsWith(QStringLiteral("url(#")) || !value.endsWith(')') ||
                      value.count('(') != 1 || value.count(')') != 1)))
                    return false;
            }
        } else if (xml.isEndElement()) {
            --depth;
        }
    }
    return root && !xml.hasError();
}
ImageResult decodeSvg(const QByteArray& bytes, const Cancellation& token) {
    if (!safeSvg(bytes))
        return {{},
                tr("Choose a static SVG without external resources, embedded images, stylesheets "
                   "or animation.")};
    QSvgRenderer renderer;
    renderer.setOptions(QtSvg::Tiny12FeaturesOnly);
    if (!renderer.load(bytes) || renderer.animated() ||
        !Document::validSize(renderer.defaultSize()))
        return {{}, tr("The SVG is invalid or exceeds the image size limit.")};
    if (token && token->load())
        return {{}, {}, true};
    QImage raster(renderer.defaultSize(), QImage::Format_ARGB32_Premultiplied);
    if (raster.isNull())
        return {{}, tr("There is not enough memory to rasterize this SVG.")};
    raster.fill(Qt::transparent);
    QPainter painter(&raster);
    renderer.render(&painter);
    painter.end();
    if (token && token->load())
        return {{}, {}, true};
    raster.setColorSpace(QColorSpace::SRgb);
    return {raster,
            {},
            false,
            tr("SVG imported as pixels. Save a PNG or OpenRaster copy to keep your edits."),
            "svg"};
}
bool validIco(const QByteArray& bytes, int& largest) {
    if (bytes.size() < 6)
        return false;
    const int count = qFromLittleEndian<quint16>(bytes.constData() + 4);
    if (count < 1 || count > 256 || bytes.size() < 6 + count * 16)
        return false;
    int bestArea = 0;
    for (int i = 0; i < count; ++i) {
        const char* entry = bytes.constData() + 6 + i * 16;
        const int width = quint8(entry[0]) ? quint8(entry[0]) : 256;
        const int height = quint8(entry[1]) ? quint8(entry[1]) : 256;
        const auto length = qFromLittleEndian<quint32>(entry + 8);
        const auto offset = qFromLittleEndian<quint32>(entry + 12);
        if (offset < quint32(6 + count * 16) || !length ||
            quint64(offset) + length > quint64(bytes.size()))
            return false;
        if (width * height > bestArea) {
            bestArea = width * height;
            largest = i;
        }
    }
    return true;
}
bool validWebp(const QByteArray& bytes, int& orientation) {
    bool seenExif = false;
    if (bytes.size() < 20 || qFromLittleEndian<quint32>(bytes.constData() + 4) != bytes.size() - 8)
        return false;
    for (qsizetype p = 12; p < bytes.size();) {
        if (bytes.size() - p < 8)
            return false;
        const auto kind = bytes.mid(p, 4);
        const quint64 size = qFromLittleEndian<quint32>(bytes.constData() + p + 4);
        if (size + (size & 1) > quint64(bytes.size() - p - 8))
            return false;
        if (kind == "ANIM" || kind == "ANMF" ||
            (kind == "VP8X" && (size != 10 || (quint8(bytes[p + 8]) & 2))))
            return false;
        if (kind == "ICCP" &&
            (size > 4 * 1024 * 1024 ||
             !QColorSpace::fromIccProfile(bytes.mid(p + 8, qsizetype(size))).isValid()))
            return false;
        if (kind == "EXIF") {
            auto exif = bytes.mid(p + 8, qsizetype(size));
            if (exif.startsWith(QByteArray("Exif\0\0", 6)))
                exif.remove(0, 6);
            const auto parsed = exifOrientation(exif);
            if (seenExif || !parsed)
                return false;
            seenExif = true;
            orientation = *parsed;
        }
        p += qsizetype(8 + size + (size & 1));
    }
    return true;
}
bool validJpeg(const QByteArray& bytes) {
    if (!bytes.endsWith(QByteArray::fromHex("ffd9")))
        return false;
    // Bound segments and collect split ICC data in their declared order.
    QList<QByteArray> profiles;
    int count = 0;
    qsizetype profileSize = 0;
    qsizetype p = 2;
    while (p < bytes.size()) {
        if (quint8(bytes[p++]) != 0xff)
            return false;
        while (p < bytes.size() && quint8(bytes[p]) == 0xff)
            ++p;
        if (p >= bytes.size())
            return false;
        const auto marker = quint8(bytes[p++]);
        if (marker == 0xda) {
            if (!profiles.isEmpty()) {
                QByteArray profile;
                for (const auto& part : profiles) {
                    if (part.isEmpty())
                        return false;
                    profile += part;
                }
                if (!QColorSpace::fromIccProfile(profile).isValid())
                    return false;
            }
            return true; // Qt validates entropy-coded scan data.
        }
        if (p + 2 > bytes.size())
            return false;
        const auto length = qFromBigEndian<quint16>(bytes.constData() + p);
        if (length < 2 || length > bytes.size() - p)
            return false;
        if (marker == 0xe2 && bytes.mid(p + 2, 12) == QByteArray("ICC_PROFILE\0", 12)) {
            if (length < 17)
                return false;
            const int index = quint8(bytes[p + 14]), parts = quint8(bytes[p + 15]);
            if (!parts || !index || index > parts || (count && count != parts))
                return false;
            if (!count) {
                count = parts;
                profiles.resize(count);
            }
            if (!profiles[index - 1].isEmpty())
                return false;
            profileSize += length - 16;
            if (profileSize > 4 * 1024 * 1024)
                return false;
            profiles[index - 1] = bytes.mid(p + 16, length - 16);
        }
        p += length;
    }
    return false;
}
} // namespace
ImageResult loadImage(const QString& path, const Cancellation& token) {
    if (token && token->load())
        return {{}, {}, true};
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {{}, tr("Cannot open this image file.")};
    if (file.size() > maxEncodedImageBytes)
        return {{}, tr("The image exceeds the 448 MiB encoded limit.")};
    if (file.peek(8) == QByteArray::fromHex("89504e470d0a1a0a")) {
        auto result = loadPng(path, token);
        result.format = "png";
        return result;
    }
    auto bytes = file.readAll();
    if (bytes.size() != file.size())
        return {{}, tr("The image could not be read completely.")};
    if (bytes.trimmed().startsWith('<') || bytes.startsWith(QByteArray::fromHex("efbbbf")))
        return decodeSvg(bytes, token);
    QByteArray format;
    int orientation = 1, icoIndex = 0;
    if (bytes.startsWith(QByteArray::fromHex("ffd8"))) {
        if (!validJpeg(bytes))
            return {{}, tr("The JPEG container or color profile is invalid.")};
        format = "jpeg";
    } else if (bytes.startsWith("RIFF") && bytes.mid(8, 4) == "WEBP") {
        if (!validWebp(bytes, orientation))
            return {{}, tr("The WebP is damaged, animated, or has invalid metadata.")};
        // Qt 6.8 probes sizeof(WebPBitstreamFeatures) bytes even for smaller valid files.
        // Add a legal ignored RIFF chunk to the private decode buffer only.
        if (bytes.size() < 64) {
            bytes += QByteArray("JUNK", 4) + QByteArray::fromHex("40000000") + QByteArray(64, 0);
            qToLittleEndian<quint32>(quint32(bytes.size() - 8), bytes.data() + 4);
        }
        format = "webp";
    } else if (bytes.startsWith("BM")) {
        if (bytes.size() < 26 ||
            qFromLittleEndian<quint32>(bytes.constData() + 2) != bytes.size() ||
            qFromLittleEndian<quint32>(bytes.constData() + 10) >= bytes.size())
            return {{}, tr("The BMP container is invalid.")};
        // Qt does not normalize calibrated/embedded/linked BMP color profiles.
        if (qFromLittleEndian<quint32>(bytes.constData() + 14) >= 108)
            return {{}, tr("BMP V4/V5 color headers are not supported. Convert to PNG first.")};
        // Some Qt BMP readers return a partial raster for truncated pixel
        // rows. Verify the declared uncompressed storage before decoding.
        const auto headerSize = qFromLittleEndian<quint32>(bytes.constData() + 14);
        const auto pixelOffset = qFromLittleEndian<quint32>(bytes.constData() + 10);
        if (headerSize >= 40) {
            if (bytes.size() < 54 || quint64(14) + headerSize > pixelOffset)
                return {{}, tr("The BMP header is truncated.")};
            const auto width = qFromLittleEndian<qint32>(bytes.constData() + 18);
            const auto rows = std::abs(qint64(qFromLittleEndian<qint32>(bytes.constData() + 22)));
            const auto depth = qFromLittleEndian<quint16>(bytes.constData() + 28);
            const auto compression = qFromLittleEndian<quint32>(bytes.constData() + 30);
            if (width <= 0 || width > Document::maxDimension || rows > Document::maxDimension)
                return {{}, tr("The BMP dimensions exceed the image limits.")};
            if (compression == 0 || compression == 3 || compression == 6) {
                const qint64 stride = ((qint64(width) * depth + 31) / 32) * 4;
                if (rows * stride > bytes.size() - pixelOffset)
                    return {{}, tr("The BMP pixel data is truncated.")};
            }
        }
        format = "bmp";
    } else if (bytes.startsWith(QByteArray::fromHex("49492a00")) ||
               bytes.startsWith(QByteArray::fromHex("4d4d002a"))) {
        if (!validSingleTiff(bytes))
            return {{},
                    tr("The TIFF is invalid, has multiple pages or has invalid color metadata.")};
        format = "tiff";
    } else if (bytes.startsWith(QByteArray::fromHex("00000100"))) {
        if (!validIco(bytes, icoIndex))
            return {{}, tr("The icon directory is invalid or exceeds 256 images.")};
        format = "ico";
    } else {
        return {{}, tr("Choose a static PNG, JPEG, BMP, WebP, TIFF, ICO or SVG image.")};
    }
    if (token && token->load())
        return {{}, {}, true};
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    configureImageReaderBudget();
    QImageReader reader(&buffer, format);
    reader.setDecideFormatFromContent(false);
    reader.setAutoTransform(true);
    if (format == "tiff" && reader.imageCount() != 1)
        return {{}, tr("Only single-page TIFF images are supported.")};
    if (format == "ico" && icoIndex && !reader.jumpToImage(icoIndex))
        return {{}, tr("The icon image could not be selected.")};
    if (format == "ico" && (reader.size().width() > 256 || reader.size().height() > 256))
        return {{}, tr("ICO images must be at most 256 pixels per side.")};
    if (!Document::validSize(reader.size()))
        return {{}, tr("Image exceeds the limit: 32,767 pixels per side and 100 million pixels.")};
    auto image = reader.read();
    if (image.isNull() || !Document::validSize(image.size()))
        return {{}, tr("The image could not be decoded. The current drawing is unchanged.")};
    if (token && token->load())
        return {{}, {}, true};
    image = cleanImage(orientImage(std::move(image), orientation));
    if (image.isNull())
        return {{}, tr("There is not enough memory to open this image.")};
    if (token && token->load())
        return {{}, {}, true};
    return {image,
            {},
            false,
            tr("Imported image. Save creates a PNG; the original stays unchanged. Source metadata "
               "was removed and colors were normalized to sRGB."),
            format};
}
QByteArray exportCodec(ExportFormat format) {
    switch (format) {
    case ExportFormat::Png:
    case ExportFormat::MonoPng:
        return "png";
    case ExportFormat::Jpeg:
        return "jpeg";
    case ExportFormat::Bmp:
    case ExportFormat::MonoBmp:
        return "bmp";
    case ExportFormat::WebP:
        return "webp";
    case ExportFormat::Tiff:
        return "tiff";
    case ExportFormat::Ico:
        return "ico";
    case ExportFormat::Pdf:
        return "pdf";
    }
    return {};
}
bool exportSuffix(const QString& path, ExportFormat format) {
    const auto suffix = QFileInfo(path).suffix().toLower();
    return suffix.isEmpty() || suffix == QString::fromLatin1(exportCodec(format)) ||
           (format == ExportFormat::Jpeg && suffix == "jpg") ||
           (format == ExportFormat::Tiff && suffix == "tif");
}
ImageResult exportImage(const QString& path, const QImage& image, const ExportOptions& options,
                        const Cancellation& token, const std::function<bool(QSaveFile&)>& commit,
                        const std::function<qint64(QIODevice&, const QByteArray&)>& write) {
    if (token && token->load())
        return {{}, {}, true};
    const auto codec = exportCodec(options.format);
    if (codec.isEmpty() || !exportSuffix(path, options.format) || image.isNull() ||
        !Document::validSize(image.size()) || options.quality < 1 || options.quality > 99 ||
        (options.flatten && (!options.background.isValid() || options.background.alpha() != 255)) ||
        (!options.flatten &&
         (options.format == ExportFormat::Jpeg || options.format == ExportFormat::Bmp ||
          options.format == ExportFormat::MonoBmp || options.format == ExportFormat::MonoPng)))
        return {{}, tr("Choose valid export options and a matching filename extension.")};
    if (options.format == ExportFormat::Ico && (image.width() > 256 || image.height() > 256))
        return {
            {},
            tr("ICO export requires an image at most 256 pixels per side. Resize a copy first.")};
    auto raster = cleanImage(image);
    if (raster.isNull())
        return {{}, tr("There is not enough memory to export this image.")};
    if (options.flatten) {
        QImage opaque(raster.size(), QImage::Format_RGB32);
        if (opaque.isNull())
            return {{}, tr("There is not enough memory to flatten this image.")};
        opaque.fill(options.background);
        QPainter painter(&opaque);
        painter.drawImage(0, 0, raster);
        painter.end();
        opaque.setColorSpace(QColorSpace::SRgb);
        raster = opaque;
    }
    if (options.format == ExportFormat::MonoBmp || options.format == ExportFormat::MonoPng) {
        QImage mono(raster.size(), QImage::Format_Mono);
        if (mono.isNull())
            return {{}, tr("There is not enough memory to convert this image.")};
        mono.setColorTable({qRgb(0, 0, 0), qRgb(255, 255, 255)});
        mono.fill(0);
        for (int y = 0; y < raster.height(); ++y) {
            if (token && token->load())
                return {{}, {}, true};
            for (int x = 0; x < raster.width(); ++x)
                mono.setPixel(x, y, qGray(raster.pixel(x, y)) >= 128 ? 1 : 0);
        }
        raster = mono;
    }
    // Encode to memory so a failing destination never interrupts codec cleanup.
    QByteArray bytes;
    EncodedBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    bool encoded = false;
    if (options.format == ExportFormat::Pdf) {
        QPdfWriter writer(&buffer);
        writer.setCreator(QStringLiteral("OpenPaint"));
        writer.setResolution(96);
        writer.setPageSize(
            QPageSize(QSizeF(raster.width() * 25.4 / 96, raster.height() * 25.4 / 96),
                      QPageSize::Millimeter, QString(), QPageSize::ExactMatch));
        writer.setPageMargins(QMarginsF());
        QPainter painter(&writer);
        if (painter.isActive()) {
            painter.setRenderHint(QPainter::LosslessImageRendering);
            painter.fillRect(QRect(QPoint(), QSize(writer.width(), writer.height())), Qt::white);
            painter.drawImage(QRectF(0, 0, writer.width(), writer.height()), raster);
            encoded = painter.end();
        }
    } else {
        QImageWriter writer(&buffer, codec);
        writer.setQuality(
            options.format == ExportFormat::WebP && options.lossless ? 100 : options.quality);
        encoded = writer.write(raster);
    }
    if (!encoded || buffer.exceeded || bytes.size() > maxEncodedImageBytes)
        return {{}, tr("Export encoding failed or exceeds the 448 MiB file limit.")};
    if (token && token->load())
        return {{}, {}, true};
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly))
        return {{}, tr("Cannot create a safe temporary file here. Choose another destination.")};
    if ((write ? write(file, bytes) : file.write(bytes)) != bytes.size()) {
        file.cancelWriting();
        return {{}, tr("Export writing failed. The original file has been preserved.")};
    }
    if (token && token->load()) {
        file.cancelWriting();
        return {{}, {}, true};
    }
    if (!(commit ? commit(file) : file.commit()))
        return {{}, tr("File replacement failed. The original file has been preserved.")};
    return {};
}
} // namespace openpaint
