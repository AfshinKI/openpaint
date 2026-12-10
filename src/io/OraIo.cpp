// SPDX-License-Identifier: GPL-3.0-or-later
#include "OraIo.h"
#include <QBuffer>
#include <QColorSpace>
#include <QCoreApplication>
#include <QFile>
#include <QMap>
#include <QPainter>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryFile>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <archive.h>
#include <archive_entry.h>
#include <cmath>
#include <memory>
namespace openpaint {
namespace {
const QString layerNamespace = QStringLiteral("https://openpaint.app/ns/layers/1");
// Layers and the merged preview can each be a full, incompressible PNG.
constexpr qint64 archiveLimit = Document::maxLayerBytes + maxEncodedImageBytes;
bool cancelled(const Cancellation& token) {
    return token && token->load();
}
ImageResult error() {
    return {{},
            QCoreApplication::translate(
                "OraIo", "The project is invalid, unsupported, or exceeds the layer limits.")};
}
bool safePath(const QString& path) {
    if (path.isEmpty() || path.size() > 240 || path.startsWith('/') || path.contains('\\') ||
        path.contains(':'))
        return false;
    const auto parts = path.split('/');
    return !parts.contains("..") && !parts.contains(".") && !parts.contains("");
}
QByteArray png(const QImage& image) {
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    if (!writePng(buffer, image))
        return {};
    return data;
}
struct Output {
    QSaveFile* file;
    Cancellation token;
    qint64 written = 0;
};
la_ssize_t writeArchive(archive*, void* client, const void* data, size_t size) {
    auto& output = *static_cast<Output*>(client);
    if (cancelled(output.token) || size > size_t(archiveLimit - output.written))
        return -1;
    const auto written = output.file->write(static_cast<const char*>(data), qint64(size));
    if (written != qint64(size))
        return -1;
    output.written += written;
    return written;
}
} // namespace
ImageResult saveOra(const QString& path, const Layers& layers, const Cancellation& token,
                    const std::function<bool(QSaveFile&)>& commit) {
    if (!Document::validLayers(layers))
        return error();
    if (cancelled(token))
        return {{}, {}, true};
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly))
        return {{}, QCoreApplication::translate("OraIo", "Could not create the project file.")};
    std::unique_ptr<archive, decltype(&archive_write_free)> writer(archive_write_new(),
                                                                   archive_write_free);
    Output output{&file, token};
    if (!writer || archive_write_set_format_zip(writer.get()) != ARCHIVE_OK ||
        archive_write_set_format_option(writer.get(), "zip", "compression", "store") !=
            ARCHIVE_OK ||
        archive_write_open(writer.get(), &output, nullptr, writeArchive, nullptr) != ARCHIVE_OK)
        return error();
    const auto entry = [&](const char* name, const QByteArray& bytes) {
        if (bytes.isEmpty() || cancelled(token))
            return false;
        std::unique_ptr<archive_entry, decltype(&archive_entry_free)> e(archive_entry_new(),
                                                                        archive_entry_free);
        archive_entry_set_pathname(e.get(), name);
        archive_entry_set_filetype(e.get(), AE_IFREG);
        archive_entry_set_perm(e.get(), 0644);
        archive_entry_set_size(e.get(), bytes.size());
        return archive_write_header(writer.get(), e.get()) == ARCHIVE_OK &&
               archive_write_data(writer.get(), bytes.constData(), size_t(bytes.size())) ==
                   bytes.size() &&
               archive_write_finish_entry(writer.get()) == ARCHIVE_OK;
    };
    bool ok = entry("mimetype", "image/openraster");
    QByteArray xml;
    QXmlStreamWriter x(&xml);
    x.writeStartDocument();
    x.writeStartElement("image");
    x.writeNamespace(layerNamespace, "openpaint");
    x.writeAttribute("version", "0.0.6");
    x.writeAttribute("w", QString::number(layers.front().pixels.width()));
    x.writeAttribute("h", QString::number(layers.front().pixels.height()));
    x.writeStartElement("stack");
    QString openGroup;
    for (int i = int(layers.size()) - 1; i >= 0 && ok; --i) {
        const auto& layer = layers[size_t(i)];
        if (layer.group != openGroup) {
            if (!openGroup.isEmpty())
                x.writeEndElement();
            openGroup = layer.group;
            if (!openGroup.isEmpty()) {
                x.writeStartElement("stack");
                x.writeAttribute("name", openGroup);
                x.writeAttribute("isolation", "auto");
                x.writeAttribute("composite-op", "svg:src-over");
                x.writeAttribute("visibility", layer.groupVisible ? "visible" : "hidden");
            }
        }
        const auto name = QStringLiteral("data/layer%1.png").arg(i);
        const auto occupied = layer.contentBounds();
        // OpenRaster accepts offset layer PNGs. Represent an empty layer with
        // one transparent pixel so every exported layer has a valid image.
        const QRect bounds = occupied.isEmpty() ? QRect(0, 0, 1, 1) : occupied;
        x.writeStartElement("layer");
        if (!bounds.topLeft().isNull()) {
            x.writeAttribute("x", QString::number(bounds.x()));
            x.writeAttribute("y", QString::number(bounds.y()));
        }
        x.writeAttribute("name", layer.name);
        x.writeAttribute("src", name);
        x.writeAttribute("opacity", QString::number(layer.opacity, 'g', 17));
        x.writeAttribute("visibility", layer.visible ? "visible" : "hidden");
        x.writeAttribute("composite-op", blendModeName(layer.blendMode));
        x.writeAttribute(layerNamespace, "pixels-locked", layer.pixelsLocked ? "true" : "false");
        x.writeAttribute(layerNamespace, "position-locked",
                         layer.positionLocked ? "true" : "false");
        x.writeAttribute(layerNamespace, "alpha-locked", layer.alphaLocked ? "true" : "false");
        x.writeEndElement();
        ok = entry(name.toUtf8().constData(),
                   png(bounds == layer.pixels.rect() ? layer.pixels : layer.pixels.copy(bounds)));
    }
    if (!openGroup.isEmpty())
        x.writeEndElement();
    x.writeEndElement();
    x.writeEndElement();
    x.writeEndDocument();
    if (ok)
        ok = !x.hasError() && entry("stack.xml", xml);
    if (ok) {
        const auto merged = Document::composite(layers);
        ok = entry("mergedimage.png", png(merged));
        const auto thumbnail =
            merged.width() > 256 || merged.height() > 256
                ? merged.scaled(256, 256, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                : merged;
        if (ok)
            ok = entry("Thumbnails/thumbnail.png", png(thumbnail));
    }
    const bool closed = archive_write_close(writer.get()) == ARCHIVE_OK;
    writer.reset();
    if (cancelled(token)) {
        file.cancelWriting();
        return {{}, {}, true};
    }
    if (!ok || !closed || file.error() != QFileDevice::NoError ||
        !(commit ? commit(file) : file.commit())) {
        file.cancelWriting();
        return {{},
                QCoreApplication::translate(
                    "OraIo", "Project save failed. The original file was preserved.")};
    }
    return {};
}
ImageResult loadOra(const QString& path, const Cancellation& token) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() <= 0 || file.size() > archiveLimit)
        return error();
    std::unique_ptr<archive, decltype(&archive_read_free)> reader(archive_read_new(),
                                                                  archive_read_free);
    archive_read_support_format_zip(reader.get());
    if (archive_read_open_fd(reader.get(), file.handle(), 65536) != ARCHIVE_OK)
        return error();
    struct Entry {
        QByteArray data;
        qint64 offset = 0;
        qint64 size = 0;
    };
    QMap<QString, Entry> files;
    // Small projects stay in memory. Larger archives stream through a private
    // temporary file; arbitrary archive names never become filesystem paths.
    QTemporaryFile spool;
    const bool useSpool = file.size() > 32 * 1024 * 1024;
    if (useSpool && !spool.open())
        return {{},
                QCoreApplication::translate("OraIo",
                                            "Not enough temporary storage to open the project.")};
    auto readEntry = [&](const QString& name) -> QByteArray {
        const auto it = files.constFind(name);
        if (it == files.cend())
            return {};
        if (it->offset < 0)
            return it->data;
        if (!spool.seek(it->offset))
            return {};
        return spool.read(it->size);
    };
    qint64 total = 0;
    int count = 0;
    archive_entry* e = nullptr;
    int status;
    while ((status = archive_read_next_header(reader.get(), &e)) == ARCHIVE_OK) {
        if (cancelled(token))
            return {{}, {}, true};
        const auto name = QString::fromUtf8(archive_entry_pathname(e));
        const auto size = archive_entry_size(e);
        if (++count > 80 || size < 0 || size > maxEncodedImageBytes ||
            archive_entry_is_encrypted(e) || archive_entry_symlink(e) || archive_entry_hardlink(e))
            return error();
        if (archive_entry_filetype(e) == AE_IFDIR) {
            if (!safePath(name.endsWith('/') ? name.chopped(1) : name) || size != 0)
                return error();
            continue;
        }
        if (!safePath(name) || archive_entry_filetype(e) != AE_IFREG || files.contains(name))
            return error();
        total += size;
        if (total > archiveLimit || total > qMax<qint64>(1024 * 1024, file.size() * 200))
            return error();
        if ((name == "stack.xml" && size > 65536) || (name == "mimetype" && size > 64))
            return error();
        const bool spill = useSpool || total > 32 * 1024 * 1024;
        if (spill && !spool.isOpen() && !spool.open())
            return error();
        Entry entry{{}, spill ? spool.pos() : -1, size};
        if (!spill)
            entry.data.reserve(size);
        char chunk[65536];
        qint64 read = 0;
        while (read < size) {
            if (cancelled(token))
                return {{}, {}, true};
            const auto n = archive_read_data(reader.get(), chunk,
                                             size_t(qMin<qint64>(size - read, sizeof(chunk))));
            if (n <= 0)
                return error();
            if (spill) {
                if (spool.write(chunk, n) != n)
                    return {{},
                            QCoreApplication::translate(
                                "OraIo", "Not enough temporary storage to open the project.")};
            } else {
                entry.data.append(chunk, n);
            }
            read += n;
        }
        char extra;
        if (archive_read_data(reader.get(), &extra, 1) != 0)
            return error();
        files.insert(name, std::move(entry));
    }
    if (status != ARCHIVE_EOF || readEntry("mimetype") != "image/openraster" ||
        !files.contains("stack.xml"))
        return error();
    QXmlStreamReader x(readEntry("stack.xml"));
    Layers layers;
    QSize canvas;
    int depth = 0;
    bool imageSeen = false, stackSeen = false;
    QString group;
    bool groupVisible = true;
    size_t groupStart = 0;
    QSet<QString> groupNames;
    while (!x.atEnd()) {
        x.readNext();
        if (cancelled(token))
            return {{}, {}, true};
        if (x.isDTD() || x.isEntityReference())
            return error();
        if (x.isEndElement()) {
            if (depth == 3 && x.name() == "stack") {
                if (layers.size() == groupStart)
                    return error();
                group.clear();
                groupVisible = true;
            }
            --depth;
            continue;
        }
        if (!x.isStartElement())
            continue;
        ++depth;
        const auto a = x.attributes();
        if (depth == 1 && x.name() == "image" && !imageSeen) {
            imageSeen = true;
            bool w = false, h = false;
            canvas = QSize(a.value("w").toInt(&w), a.value("h").toInt(&h));
            if (!w || !h || !Document::validSize(canvas))
                return error();
        } else if (depth == 2 && x.name() == "stack" && !stackSeen) {
            stackSeen = true;
            if (!a.isEmpty())
                return error();
        } else if (depth == 3 && stackSeen && x.name() == "stack") {
            group = a.value("name").toString();
            if (group.isEmpty() || group.size() > 128 || group != group.trimmed() ||
                groupNames.contains(group) || a.value("isolation") != "auto" ||
                (a.hasAttribute("composite-op") && a.value("composite-op") != "svg:src-over"))
                return error();
            bool valid = true;
            if (a.hasAttribute("opacity") && (a.value("opacity").toDouble(&valid) != 1 || !valid))
                return error();
            for (const auto key : {"x", "y"})
                if (a.hasAttribute(key) && (a.value(key).toInt(&valid) != 0 || !valid))
                    return error();
            const auto visibility = a.value("visibility");
            if (!visibility.isEmpty() && visibility != "visible" && visibility != "hidden")
                return error();
            groupVisible = visibility != "hidden";
            groupStart = layers.size();
            groupNames.insert(group);
        } else if ((depth == 3 || (depth == 4 && !group.isEmpty())) && stackSeen &&
                   x.name() == "layer") {
            if (layers.size() >= 32 ||
                qint64(canvas.width()) * canvas.height() * 4 * qint64(layers.size() + 1) >
                    Document::maxLayerBytes)
                return error();
            const auto src = a.value("src").toString();
            BlendMode blend = BlendMode::Normal;
            if (!safePath(src) || !files.contains(src) || !src.endsWith(".png") ||
                (a.hasAttribute("composite-op") &&
                 !parseBlendMode(a.value("composite-op").toString(), blend)))
                return error();
            bool locks[3] = {};
            int lockIndex = 0;
            for (const auto key : {"pixels-locked", "position-locked", "alpha-locked"}) {
                const auto value = a.value(layerNamespace, QLatin1String(key));
                if (!value.isNull() && value != "true" && value != "false")
                    return error();
                locks[lockIndex++] = value == "true";
            }
            qreal opacity = 1;
            bool valid = true;
            if (a.hasAttribute("opacity"))
                opacity = a.value("opacity").toDouble(&valid);
            if (!valid || !std::isfinite(opacity) || opacity < 0 || opacity > 1)
                return error();
            const auto visibility = a.value("visibility");
            if (!visibility.isEmpty() && visibility != "visible" && visibility != "hidden")
                return error();
            int dx = 0, dy = 0;
            if (a.hasAttribute("x")) {
                dx = a.value("x").toInt(&valid);
                if (!valid)
                    return error();
            }
            if (a.hasAttribute("y")) {
                dy = a.value("y").toInt(&valid);
                if (!valid)
                    return error();
            }
            if (std::abs(qint64(dx)) > Document::maxDimension ||
                std::abs(qint64(dy)) > Document::maxDimension)
                return error();
            const auto name = a.value("name").toString();
            if (name.size() > 128)
                return error();
            auto decoded = decodePng(readEntry(src), token);
            if (!decoded.ok() || decoded.image.isNull())
                return decoded.ok() ? error() : decoded;
            // Reject off-canvas pixels rather than silently losing editable content.
            if (!QRect(QPoint(), canvas).contains(QRect(QPoint(dx, dy), decoded.image.size())))
                return error();
            const QRect decodedBounds({dx, dy}, decoded.image.size());
            QImage pixels;
            if (decoded.image.size() == canvas) {
                pixels = std::move(decoded.image);
            } else {
                pixels = Document::transparentRaster(canvas);
                if (pixels.isNull())
                    return error();
                QPainter painter(&pixels);
                painter.drawImage(dx, dy, decoded.image);
            }
            Layer layer{quint64(layers.size() + 1), name, pixels, visibility != "hidden", opacity};
            layer.recordBounds(decodedBounds);
            layer.blendMode = blend;
            layer.pixelsLocked = locks[0];
            layer.positionLocked = locks[1];
            layer.alphaLocked = locks[2];
            layer.group = group;
            layer.groupVisible = groupVisible;
            layers.insert(layers.begin(), std::move(layer));
        } else
            return error();
    }
    if (x.hasError() || !imageSeen || !stackSeen || !Document::validLayers(layers))
        return error();
    ImageResult result;
    result.layers = std::move(layers);
    result.format = "ora";
    return result;
}
} // namespace openpaint
