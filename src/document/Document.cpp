#include "Document.h"
#include "tools/Opacity.h"
#include <QColorSpace>
#include <QPainter>
#include <QPolygonF>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace openpaint {
QString blendModeName(BlendMode mode) {
    switch (mode) {
    case BlendMode::Normal:
        return QStringLiteral("svg:src-over");
    case BlendMode::Multiply:
        return QStringLiteral("svg:multiply");
    case BlendMode::Screen:
        return QStringLiteral("svg:screen");
    case BlendMode::Overlay:
        return QStringLiteral("svg:overlay");
    case BlendMode::Darken:
        return QStringLiteral("svg:darken");
    case BlendMode::Lighten:
        return QStringLiteral("svg:lighten");
    }
    return {};
}
bool parseBlendMode(const QString& name, BlendMode& mode) {
    for (int i = 0; i <= int(BlendMode::Lighten); ++i)
        if (name == blendModeName(BlendMode(i))) {
            mode = BlendMode(i);
            return true;
        }
    return false;
}
namespace {
QPainter::CompositionMode compositionMode(BlendMode mode) {
    switch (mode) {
    case BlendMode::Multiply:
        return QPainter::CompositionMode_Multiply;
    case BlendMode::Screen:
        return QPainter::CompositionMode_Screen;
    case BlendMode::Overlay:
        return QPainter::CompositionMode_Overlay;
    case BlendMode::Darken:
        return QPainter::CompositionMode_Darken;
    case BlendMode::Lighten:
        return QPainter::CompositionMode_Lighten;
    default:
        return QPainter::CompositionMode_SourceOver;
    }
}
bool resizeLayerCanvas(const Layer& source, Layer& output, QSize size, QColor extension) {
    auto pixels = Document::transparentRaster(size);
    if (pixels.isNull())
        return false;
    pixels.setColorSpace(source.pixels.colorSpace());
    const QRect occupied = source.contentBounds().intersected(pixels.rect());
    QRect bounds = occupied;
    {
        QPainter painter(&pixels);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        if (extension.alpha() > 0) {
            for (const auto rect : QRegion(pixels.rect()).subtracted(source.pixels.rect())) {
                painter.fillRect(rect, extension);
                bounds |= rect;
            }
        }
        if (!occupied.isEmpty())
            painter.drawImage(occupied, source.pixels, occupied);
    }
    output.pixels = std::move(pixels);
    output.recordBounds(bounds);
    return true;
}
} // namespace
bool Document::canPaint() const {
    const auto& layer = layers_[activeLayer_];
    return layer.visible && layer.groupVisible && !layer.pixelsLocked;
}
bool Document::canMovePixels() const {
    return canPaint() && !layers_[activeLayer_].positionLocked;
}
void Document::preserveAlpha(QRect rect) {
    if (!layers_[activeLayer_].alphaLocked || original_.isNull())
        return;
    preserveAlpha(raster(), original_, rect);
}
void Document::preserveAlpha(QImage& after, const QImage& original, QRect rect) {
    rect = rect.intersected(original.rect()).intersected(after.rect());
    for (int y = rect.top(); y <= rect.bottom(); ++y) {
        auto* output = reinterpret_cast<QRgb*>(after.scanLine(y));
        const auto* before = reinterpret_cast<const QRgb*>(original.constScanLine(y));
        for (int x = rect.left(); x <= rect.right(); ++x) {
            if (qAlpha(output[x]) == 0 || qAlpha(before[x]) == 0)
                output[x] = before[x];
            else {
                const auto color = qUnpremultiply(output[x]);
                output[x] = qPremultiply(
                    qRgba(qRed(color), qGreen(color), qBlue(color), qAlpha(before[x])));
            }
        }
    }
}

bool Document::validSize(QSize size) {
    // Stay inside the signed 16-bit coordinate range of the Qt raster paint engine.
    return size.width() > 0 && size.height() > 0 && size.width() <= maxDimension &&
           size.height() <= maxDimension && qint64(size.width()) * size.height() <= 100000000;
}
QImage Document::transparentRaster(QSize size) {
    if (!validSize(size))
        return {};
    // calloc supplies demand-zero pages on the desktop targets. A new layer uses
    // its full logical dimensions without writing every transparent pixel.
    auto* pixels = static_cast<uchar*>(std::calloc(size_t(size.width()) * size.height(), 4));
    if (!pixels)
        return {};
    QImage image(pixels, size.width(), size.height(), size.width() * 4,
                 QImage::Format_ARGB32_Premultiplied, std::free, pixels);
    image.setColorSpace(QColorSpace::SRgb);
    return image;
}

Document::Document(QSize size, qsizetype budget) : budget_(std::max(qsizetype(0), budget)) {
    if (!validSize(size))
        throw std::invalid_argument("Invalid document dimensions");
    layers_.push_back({nextLayerId_++, QStringLiteral("Background"), {}});
    raster() = QImage(size, QImage::Format_ARGB32_Premultiplied);
    raster().fill(Qt::white);
    raster().setColorSpace(QColorSpace::SRgb);
}
bool Document::reset(const QImage& image) {
    if (image.isNull() || !validSize(image.size()))
        return false;
    auto converted = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (converted.isNull())
        return false;
    if (converted.colorSpace() != QColorSpace(QColorSpace::SRgb))
        converted.setColorSpace(QColorSpace::SRgb);
    layers_ = {{nextLayerId_++, QStringLiteral("Background"), std::move(converted)}};
    activeLayer_ = 0;
    compositeCache_ = {};
    compositeValid_ = false;
    original_ = {};
    previewLayers_.clear();
    opacityRaster_ = {};
    selection_ = {};
    brush_.clear();
    active_ = false;
    previewMode_ = false;
    history_.clear();
    cursor_ = 0;
    historyBytes_ = 0;
    revision_ = nextRevision_++;
    savedRevision_ = revision_;
    return true;
}
bool Document::retainOriginalForEdit() {
    auto& layer = layers_[activeLayer_];
    original_ = layer.pixels;
    originalBounds_ = layer.contentBounds();
    // Copy the occupied rectangle only. A first short stroke on a blank large
    // layer must not make an entire second dense image resident.
    if (original_.sizeInBytes() < 8 * 1024 * 1024 ||
        qint64(originalBounds_.width()) * originalBounds_.height() * 8 > original_.sizeInBytes())
        return true;
    auto working = transparentRaster(original_.size());
    if (working.isNull()) {
        original_ = {};
        return false;
    }
    if (!originalBounds_.isEmpty()) {
        QPainter painter(&working);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.drawImage(originalBounds_, original_, originalBounds_);
    }
    raster() = std::move(working);
    return true;
}
bool Document::beginStroke(QPointF point, QColor color, qreal width, bool clearAlpha,
                           int brushStyle, int opacity, const BrushSettings& brushSettings,
                           bool squareTip) {
    if (!canPaint() || (clearAlpha && layers_[activeLayer_].alphaLocked) || active_ ||
        !std::isfinite(point.x()) || !std::isfinite(point.y()) || std::abs(point.x()) > 1000000 ||
        std::abs(point.y()) > 1000000 || !std::isfinite(width) || width <= 0 || width > 256 ||
        !color.isValid())
        return false;
    if (brushStyle < -1 || brushStyle > 8 || opacity < 0 || opacity > 100)
        return false;
    previewMode_ = false;
    brushed_ = brushStyle >= 0;
    if (brushed_ && !brush_.begin(raster().size(), point, color, width, brushStyle, opacity,
                                  selection_, brushSettings))
        return false;
    if (!retainOriginalForEdit()) {
        brush_.clear();
        return false;
    }
    strokeOpacity_ = opacity;
    opacityRaster_ = !brushed_ && opacity < 100 ? original_ : QImage();
    active_ = true;
    color_ = color;
    width_ = width;
    clearAlpha_ = clearAlpha;
    squareTip_ = squareTip;
    previous_ = point;
    dirtyRect_ = {};
    extendStroke(point);
    return active_;
}
QRect Document::extendStroke(QPointF point) {
    if (!active_ || !std::isfinite(point.x()) || !std::isfinite(point.y()) ||
        std::abs(point.x()) > 1000000 || std::abs(point.y()) > 1000000)
        return {};
    if (brushed_) {
        const auto rect = brush_.extend(raster(), original_, point);
        if (brush_.failed()) {
            cancelStroke();
            return raster().rect();
        }
        preserveAlpha(rect);
        dirtyRect_ = dirtyRect_.united(rect);
        previous_ = point;
        return rect;
    }
    const qreal margin = width_ / 2 + 2;
    QRect rect = QRectF(previous_, point)
                     .normalized()
                     .adjusted(-margin, -margin, margin, margin)
                     .toAlignedRect()
                     .intersected(raster().rect());
    if (!rect.isEmpty()) {
        QPainter painter(opacityRaster_.isNull() ? &raster() : &opacityRaster_);
        painter.setRenderHint(QPainter::Antialiasing);
        if (!selection_.isEmpty())
            painter.setClipRegion(selection_);
        if (clearAlpha_)
            painter.setCompositionMode(QPainter::CompositionMode_Clear);
        if (squareTip_) {
            // Sweep an axis-aligned square along the segment. A SquareCap pen
            // rotates its cap with the line, changing the advertised tip shape.
            const qreal x = (point.x() < previous_.x() ? -1 : 1) * width_ / 2;
            const qreal y = (point.y() < previous_.y() ? -1 : 1) * width_ / 2;
            const QPolygonF outline{previous_ + QPointF(-x, -y), previous_ + QPointF(x, -y),
                                    point + QPointF(x, -y),      point + QPointF(x, y),
                                    point + QPointF(-x, y),      previous_ + QPointF(-x, y)};
            painter.setPen(Qt::NoPen);
            painter.setBrush(color_);
            painter.drawPolygon(outline);
        } else {
            painter.setPen(QPen(color_, width_, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            if (point == previous_)
                painter.drawPoint(point);
            else
                painter.drawLine(previous_, point);
        }
        painter.end();
        if (!opacityRaster_.isNull()) {
            for (int y = rect.top(); y <= rect.bottom(); ++y) {
                auto* output = reinterpret_cast<QRgb*>(raster().scanLine(y));
                const auto* before = reinterpret_cast<const QRgb*>(original_.constScanLine(y));
                const auto* after = reinterpret_cast<const QRgb*>(opacityRaster_.constScanLine(y));
                for (int x = rect.left(); x <= rect.right(); ++x)
                    output[x] = operationOpacity(before[x], after[x], strokeOpacity_);
            }
        }
        dirtyRect_ = dirtyRect_.united(rect);
    }
    preserveAlpha(rect);
    previous_ = point;
    return rect;
}
bool Document::commitStroke(bool* historyFailed) {
    if (historyFailed)
        *historyFailed = false;
    if (!active_)
        return false;
    active_ = false;
    previewMode_ = false;
    brush_.clear();
    if (!previewLayers_.empty()) {
        layers_[activeLayer_].recordBounds(originalBounds_ | dirtyRect_);
        Patch patch;
        patch.from = revision_;
        patch.to = nextRevision_++;
        patch.layersBefore = previewLayers_;
        patch.layersAfter = layers_;
        patch.activeBefore = previewActiveBefore_;
        patch.activeAfter = activeLayer_;
        const auto oldSize = previewLayers_.front().pixels.size();
        if (oldSize != image().size()) {
            patch.pasteOriginalSize = oldSize;
            patch.pasteExtension = previewExtension_;
        }
        if (layers_.size() > previewLayers_.size())
            patch.blankLayerId = layers_[activeLayer_].id;
        patch.blankSize = image().size();
        patch.rect = dirtyRect_;
        if (!patch.rect.isEmpty()) {
            patch.after = image().copy(patch.rect);
            const auto& previous = previewLayers_[previewActiveBefore_].pixels;
            const auto overlap = dirtyRect_.intersected(previous.rect());
            const bool needsBefore = !patch.blankLayerId && !overlap.isEmpty();
            if (needsBefore)
                patch.before = previous.copy(overlap);
            if (patch.after.isNull() || (needsBefore && patch.before.isNull())) {
                if (historyFailed)
                    *historyFailed = true;
                cancelStroke();
                return false;
            }
        }
        patch.omitSharedLayerPixels();
        if (patch.bytes() > budget_) {
            if (historyFailed)
                *historyFailed = true;
            cancelStroke();
            return false;
        }
        previewLayers_.clear();
        original_ = {};
        opacityRaster_ = {};
        append(std::move(patch));
        return true;
    }
    Patch patch{dirtyRect_, {}, {}, revision_, nextRevision_};
    bool changed = false;
    bool failed = false;
    if (!dirtyRect_.isEmpty()) {
        if (qint64(dirtyRect_.width()) * dirtyRect_.height() * 8 > budget_) {
            try {
                auto delta = std::make_shared<PixelDelta>();
                failed = !buildDelta(*delta, original_, raster(), dirtyRect_, budget_, nullptr);
                changed = !delta->tiles.empty();
                patch.delta = std::move(delta);
            } catch (const std::bad_alloc&) {
                failed = true;
            }
        } else {
            patch.before = original_.copy(dirtyRect_);
            patch.after = raster().copy(dirtyRect_);
            failed = patch.before.isNull() || patch.after.isNull();
            changed = patch.before != patch.after;
        }
    }
    if (!changed || failed) {
        raster() = original_;
        layers_[activeLayer_].recordBounds(originalBounds_);
        original_ = {};
        opacityRaster_ = {};
        if (historyFailed)
            *historyFailed = failed;
        return false;
    }
    layers_[activeLayer_].recordBounds(originalBounds_ | dirtyRect_);
    ++nextRevision_;
    original_ = {};
    opacityRaster_ = {};
    append(std::move(patch));
    return true;
}
qsizetype Document::measuredHistoryBytes() const {
    // QImage snapshots share immutable allocations until an edit detaches them.
    // Count each retained buffer once, including buffers shared across commands.
    QSet<const uchar*> allocations;
    qsizetype bytes = 0;
    const auto addImage = [&](const QImage& image) {
        if (!image.isNull() && !allocations.contains(image.constBits())) {
            allocations.insert(image.constBits());
            bytes += image.sizeInBytes();
        }
    };
    for (const auto& patch : history_) {
        if (patch.delta)
            bytes += patch.delta->bytes;
        addImage(patch.before);
        addImage(patch.after);
        for (const auto* stack : {&patch.layersBefore, &patch.layersAfter})
            for (const auto& layer : *stack) {
                addImage(layer.pixels);
                bytes += qsizetype(sizeof(Layer)) + (layer.name.size() + layer.group.size()) * 2;
            }
    }
    return bytes;
}
void Document::append(Patch patch) {
    if (patch.layersBefore.empty())
        patch.layerId = layers_[activeLayer_].id;
    while (history_.size() > cursor_)
        history_.pop_back();
    revision_ = patch.to;
    history_.push_back(std::move(patch));
    cursor_ = history_.size();
    historyBytes_ = measuredHistoryBytes();
    // Also bound tiny metadata-only edits independently of raster sharing.
    while (!history_.empty() && (historyBytes_ > budget_ || history_.size() > 4096)) {
        history_.erase(history_.begin());
        --cursor_;
        historyBytes_ = measuredHistoryBytes();
    }
}
bool Document::replaceImage(const QImage& candidate, quint64 sourceRevision) {
    if (layers_.size() != 1 || !canMovePixels() || layers_[0].alphaLocked || active_ ||
        sourceRevision != revision_ || candidate.isNull() || !validSize(candidate.size()) ||
        candidate.format() != raster().format() ||
        candidate.colorSpace() != raster().colorSpace() ||
        candidate.sizeInBytes() + raster().sizeInBytes() > budget_ || candidate == raster())
        return false;
    Patch patch{{}, raster(), candidate, revision_, nextRevision_++, true};
    raster() = candidate;
    selection_ = {};
    append(std::move(patch));
    return true;
}
bool Document::beginPreview(bool movingPixels) {
    if (active_ || !canPaint() || (movingPixels && !canMovePixels()))
        return false;
    if (!retainOriginalForEdit())
        return false;
    active_ = true;
    brushed_ = false;
    previewMode_ = true;
    dirtyRect_ = {};
    return true;
}
bool Document::beginPastePreview(QSize size, QColor background, bool newLayer) {
    if (active_ || !validSize(size) || size.width() < image().width() ||
        size.height() < image().height() || (!newLayer && !canMovePixels()))
        return false;
    const bool grow = size != image().size();
    if (!grow && !newLayer)
        return beginPreview(true);
    if (newLayer && (layers_.size() >= 32 || !layers_[activeLayer_].groupVisible))
        return false;
    const qint64 bytes =
        qint64(size.width()) * size.height() * 4 * (qint64(layers_.size()) + int(newLayer));
    if (bytes > maxLayerBytes)
        return false;
    auto result = layers_;
    if (grow) {
        for (const auto& layer : layers_)
            if (layer.pixelsLocked || layer.positionLocked || layer.alphaLocked)
                return false;
        for (size_t i = 0; i < result.size(); ++i)
            if (!resizeLayerCanvas(layers_[i], result[i], size,
                                   i == 0 ? background : QColor(Qt::transparent)))
                return false;
    }
    if (newLayer) {
        auto pixels = transparentRaster(size);
        if (pixels.isNull())
            return false;
        Layer layer{nextLayerId_, QStringLiteral("Pasted image"), std::move(pixels)};
        layer.recordBounds({});
        layer.group = layers_[activeLayer_].group;
        result.insert(result.begin() + activeLayer_ + 1, std::move(layer));
    }
    Patch pending;
    pending.layersBefore = layers_;
    pending.layersAfter = result;
    if (grow)
        pending.pasteOriginalSize = image().size();
    if (newLayer)
        pending.blankLayerId = nextLayerId_;
    pending.omitSharedLayerPixels();
    previewStackBytes_ = pending.bytes();
    if (previewStackBytes_ > budget_)
        return false;
    previewActiveBefore_ = activeLayer_;
    previewExtension_ = background;
    previewLayers_ = layers_;
    layers_ = std::move(result);
    if (newLayer) {
        ++nextLayerId_;
        ++activeLayer_;
    }
    if (!beginPreview(true)) {
        cancelStroke();
        return false;
    }
    return true;
}
bool Document::updatePreview(const QImage& patch, QRect rect) {
    if (!active_ || !previewMode_ ||
        (!rect.isEmpty() && (!raster().rect().contains(rect) || patch.size() != rect.size() ||
                             patch.format() != raster().format())))
        return false;
    if (!previewLayers_.empty()) {
        const auto before = layers_.size() == previewLayers_.size()
                                ? rect.intersected(previewLayers_.front().pixels.rect())
                                : QRect();
        const auto payload =
            (qint64(rect.width()) * rect.height() + qint64(before.width()) * before.height()) * 4;
        if (previewStackBytes_ + payload > budget_)
            return false;
    }
    QPainter painter(&raster());
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    if (!dirtyRect_.isEmpty())
        painter.drawImage(dirtyRect_, original_, dirtyRect_);
    if (!selection_.isEmpty())
        painter.setClipRegion(selection_);
    if (!rect.isEmpty())
        painter.drawImage(rect.topLeft(), patch);
    painter.end();
    preserveAlpha(rect);
    // The old preview was just restored from original_. Only this patch still differs.
    dirtyRect_ = rect;
    return true;
}
bool Document::buildDelta(PixelDelta& delta, const QImage& before, const QImage& after, QRect rect,
                          qsizetype budget, const std::atomic_bool* cancelled) {
    if (before.size() != after.size() || !before.rect().contains(rect) ||
        before.format() != QImage::Format_ARGB32_Premultiplied || before.format() != after.format())
        return false;
    constexpr int tileSide = 128;
    for (int y = rect.top(); y <= rect.bottom(); y += tileSide) {
        for (int x = rect.left(); x <= rect.right(); x += tileSide) {
            if (cancelled && cancelled->load())
                return false;
            const QRect tile = rect.intersected(QRect(x, y, tileSide, tileSide));
            QByteArray differences(tile.width() * tile.height() * 4, Qt::Uninitialized);
            auto* out = reinterpret_cast<QRgb*>(differences.data());
            bool uniform = true;
            QRgb first = 0;
            for (int row = 0; row < tile.height(); ++row) {
                const auto* old = reinterpret_cast<const QRgb*>(before.constScanLine(y + row)) + x;
                const auto* next = reinterpret_cast<const QRgb*>(after.constScanLine(y + row)) + x;
                if (!row)
                    first = old[0] ^ next[0];
                for (int col = 0; col < tile.width(); ++col) {
                    const QRgb difference = old[col] ^ next[col];
                    *out++ = difference;
                    uniform &= difference == first;
                }
            }
            if (uniform && !first)
                continue;
            DeltaTile change{tile, first, {}};
            if (!uniform) {
                change.compressed = qCompress(differences, 1);
                if (change.compressed.isEmpty())
                    return false;
                change.compressed.squeeze();
            }
            delta.bytes += sizeof(DeltaTile) + change.compressed.capacity();
            if (delta.bytes > budget)
                return false;
            delta.tiles.push_back(std::move(change));
        }
    }
    return true;
}
bool Document::applyWorkerDelta(const QImage& candidate, std::shared_ptr<const PixelDelta> delta,
                                quint64 sourceRevision) {
    if (!canPaint() || active_ || sourceRevision != revision_ || !delta || delta->tiles.empty() ||
        delta->bytes > budget_ || candidate.size() != raster().size() ||
        candidate.format() != raster().format())
        return false;
    Patch patch{{}, {}, {}, revision_, nextRevision_++};
    patch.delta = std::move(delta);
    raster() = candidate;
    append(std::move(patch));
    return true;
}
bool Document::applyPatch(const QImage& candidate, QRect rect, quint64 sourceRevision) {
    if (!canPaint() || active_ || sourceRevision != revision_ ||
        candidate.size() != raster().size() || candidate.format() != raster().format() ||
        rect.isEmpty() || !raster().rect().contains(rect) ||
        qint64(rect.width()) * rect.height() * 8 > budget_)
        return false;
    if (!retainOriginalForEdit())
        return false;
    active_ = true;
    dirtyRect_ = rect;
    {
        QPainter painter(&raster());
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.drawImage(rect, candidate, rect);
    }
    preserveAlpha(rect);
    return commitStroke();
}
bool Document::setSelection(const QRegion& region) {
    if (active_ || (!region.isEmpty() && !raster().rect().contains(region.boundingRect())))
        return false;
    selection_ = region;
    return true;
}
bool Document::deleteSelection(QColor background) {
    if (selection_.isEmpty() || !beginPreview())
        return false;
    const auto rect = selection_.boundingRect();
    QImage patch(rect.size(), raster().format());
    patch.fill(background);
    updatePreview(patch, rect);
    return commitStroke();
}
void Document::cancelStroke() {
    brush_.clear();
    if (!previewLayers_.empty()) {
        layers_ = std::move(previewLayers_);
        activeLayer_ = previewActiveBefore_;
        previewLayers_.clear();
        compositeValid_ = false;
    } else if (active_) {
        raster() = original_;
        layers_[activeLayer_].recordBounds(originalBounds_);
    }
    original_ = {};
    opacityRaster_ = {};
    active_ = false;
    previewMode_ = false;
}
bool Document::apply(const Patch& patch, bool forward) {
    if (!patch.layersBefore.empty()) {
        compositeValid_ = false;
        auto restored = forward ? patch.layersAfter : patch.layersBefore;
        const auto& pixels = forward ? patch.after : patch.before;
        const bool resize = patch.pasteOriginalSize.isValid();
        for (auto& layer : restored) {
            if (!layer.pixels.isNull())
                continue;
            const auto current =
                std::find_if(layers_.begin(), layers_.end(),
                             [&](const Layer& other) { return other.id == layer.id; });
            if (current != layers_.end()) {
                if (resize) {
                    const auto size = forward ? patch.blankSize : patch.pasteOriginalSize;
                    const auto fill = layer.id == restored.front().id ? patch.pasteExtension
                                                                      : QColor(Qt::transparent);
                    if (!resizeLayerCanvas(*current, layer, size, fill))
                        return false;
                } else {
                    layer.pixels = current->pixels;
                }
            } else if (layer.id == patch.blankLayerId) {
                layer.pixels = transparentRaster(patch.blankSize);
                layer.recordBounds({});
            }
            if (layer.pixels.isNull())
                return false;
            if (layer.id == patch.layersAfter[patch.activeAfter].id && !pixels.isNull()) {
                const auto bounds =
                    layer.contentBounds() | patch.rect.intersected(layer.pixels.rect());
                QPainter painter(&layer.pixels);
                painter.setCompositionMode(QPainter::CompositionMode_Source);
                painter.drawImage(patch.rect.topLeft(), pixels);
                painter.end();
                layer.recordBounds(bounds);
            }
        }
        layers_ = std::move(restored);
        activeLayer_ = forward ? patch.activeAfter : patch.activeBefore;
        selection_ = {};
        revision_ = forward ? patch.to : patch.from;
        return true;
    }
    const auto target = std::find_if(layers_.begin(), layers_.end(),
                                     [&](const Layer& l) { return l.id == patch.layerId; });
    if (target == layers_.end())
        return false;
    const int index = int(target - layers_.begin());
    if (patch.delta) {
        // Build a complete destination before switching the layer or its revision.
        QImage next = target->pixels.copy();
        if (next.isNull())
            return false;
        for (const auto& tile : patch.delta->tiles) {
            QByteArray differences;
            if (!tile.compressed.isEmpty()) {
                differences = qUncompress(tile.compressed);
                if (differences.size() != tile.rect.width() * tile.rect.height() * 4)
                    return false;
            }
            const auto* delta = reinterpret_cast<const QRgb*>(differences.constData());
            for (int y = tile.rect.top(); y <= tile.rect.bottom(); ++y) {
                auto* line = reinterpret_cast<QRgb*>(next.scanLine(y)) + tile.rect.left();
                for (int x = 0; x < tile.rect.width(); ++x)
                    line[x] ^= differences.isEmpty() ? tile.uniform : *delta++;
            }
        }
        activeLayer_ = index;
        raster() = std::move(next);
    } else if (patch.replacement) {
        activeLayer_ = index;
        raster() = forward ? patch.after : patch.before;
        selection_ = {};
    } else {
        activeLayer_ = index;
        const QRect bounds = target->contentBounds() | patch.rect;
        QPainter painter(&raster());
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.drawImage(patch.rect.topLeft(), forward ? patch.after : patch.before);
        painter.end();
        target->recordBounds(bounds);
    }
    revision_ = forward ? patch.to : patch.from;
    return true;
}
bool Document::undo() {
    if (active_ || !canUndo())
        return false;
    if (!apply(history_[cursor_ - 1], false))
        return false;
    --cursor_;
    return true;
}
bool Document::redo() {
    if (active_ || !canRedo())
        return false;
    if (!apply(history_[cursor_], true))
        return false;
    ++cursor_;
    return true;
}
bool Document::validLayers(const Layers& layers) {
    if (layers.empty() || layers.size() > 32 || !validSize(layers.front().pixels.size()))
        return false;
    const auto size = layers.front().pixels.size();
    // Bound the worst case after all shared or demand-zero rasters are painted.
    if (qint64(size.width()) * size.height() * 4 * qint64(layers.size()) > maxLayerBytes)
        return false;
    QSet<QString> groups;
    QString previousGroup;
    bool previousVisibility = true;
    if (!layers.front().group.isEmpty())
        return false;
    for (const auto& l : layers) {
        if (l.group != previousGroup && !l.group.isEmpty()) {
            if (groups.contains(l.group))
                return false;
            groups.insert(l.group);
        }
        if ((!l.group.isEmpty() && l.group == previousGroup &&
             l.groupVisible != previousVisibility) ||
            (l.group.isEmpty() && !l.groupVisible))
            return false;
        previousGroup = l.group;
        previousVisibility = l.groupVisible;
        if (l.group.size() > 128 || l.group != l.group.trimmed() ||
            blendModeName(l.blendMode).isEmpty() || l.pixels.isNull() || l.pixels.size() != size ||
            l.pixels.format() != QImage::Format_ARGB32_Premultiplied || !std::isfinite(l.opacity) ||
            l.opacity < 0 || l.opacity > 1 || l.name.size() > 128)
            return false;
    }
    return true;
}
bool Document::resetLayers(Layers layers) {
    if (!validLayers(layers))
        return false;
    if (!reset(layers.front().pixels))
        return false;
    for (auto& l : layers) {
        l.id = nextLayerId_++;
        if (l.pixels.colorSpace() != QColorSpace(QColorSpace::SRgb))
            l.pixels.setColorSpace(QColorSpace::SRgb);
    }
    compositeValid_ = false;
    layers_ = std::move(layers);
    activeLayer_ = int(layers_.size()) - 1;
    return true;
}
bool Document::selectLayer(int index) {
    if (active_ || index < 0 || index >= int(layers_.size()) || index == activeLayer_)
        return false;
    compositeValid_ = false;
    activeLayer_ = index;
    selection_ = {};
    return true;
}
bool Document::changeLayers(Layers layers, int active, quint64 blankLayerId) {
    if (active_ || !validLayers(layers) || active < 0 || active >= int(layers.size()))
        return false;
    Patch patch;
    patch.from = revision_;
    patch.to = nextRevision_++;
    patch.layersBefore = layers_;
    patch.layersAfter = layers;
    patch.activeBefore = activeLayer_;
    patch.activeAfter = active;
    patch.blankLayerId = blankLayerId;
    patch.blankSize = raster().size();
    patch.omitSharedLayerPixels();
    if (patch.bytes() > budget_)
        return false;
    compositeValid_ = false;
    layers_ = std::move(layers);
    activeLayer_ = active;
    selection_ = {};
    append(std::move(patch));
    return true;
}
void Document::Patch::omitSharedLayerPixels() {
    if (pasteOriginalSize.isValid()) {
        // The geometry and background color reconstruct the padded (or cropped) stack.
        // Only the active layer's changed pixels need to be kept in history.
        for (auto* stack : {&layersBefore, &layersAfter})
            for (auto& layer : *stack)
                layer.pixels = {};
        return;
    }
    // Restore unchanged pixels by stable ID rather than retaining full photo allocations.
    for (auto& next : layersAfter) {
        if (next.id == blankLayerId) {
            next.pixels = {};
            continue;
        }
        for (auto& old : layersBefore)
            if (old.id == next.id && old.pixels.constBits() == next.pixels.constBits()) {
                old.pixels = {};
                next.pixels = {};
                break;
            }
    }
}
bool Document::replaceLayers(Layers layers, quint64 sourceRevision) {
    // Whole-document transforms cannot bypass layer protection.
    if (layers.size() != layers_.size())
        return false;
    for (size_t i = 0; i < layers.size(); ++i)
        if ((layers_[i].pixelsLocked || layers_[i].positionLocked || layers_[i].alphaLocked) &&
            layers[i].pixels != layers_[i].pixels)
            return false;
    return sourceRevision == revision_ && changeLayers(std::move(layers), activeLayer_);
}
bool Document::addLayer(bool duplicate) {
    if (active_ || layers_.size() >= 32 ||
        qint64(raster().sizeInBytes()) * qint64(layers_.size() + 1) > maxLayerBytes)
        return false;
    auto result = layers_;
    Layer layer{nextLayerId_++, QStringLiteral("Layer %1").arg(nextLayerId_ - 1), raster()};
    if (duplicate) {
        layer = layers_[activeLayer_];
        layer.id = nextLayerId_ - 1;
        layer.name = (layer.name + QStringLiteral(" copy")).left(128);
    } else {
        layer.pixels = transparentRaster(raster().size());
        if (layer.pixels.isNull())
            return false;
        layer.recordBounds({});
        layer.group = layers_[activeLayer_].group;
        layer.groupVisible = layers_[activeLayer_].groupVisible;
    }
    result.insert(result.begin() + activeLayer_ + 1, layer);
    return changeLayers(std::move(result), activeLayer_ + 1, duplicate ? 0 : layer.id);
}
bool Document::deleteLayer() {
    if (layers_.size() <= 1 || activeLayer_ == 0 || layers_[activeLayer_].pixelsLocked)
        return false;
    auto result = layers_;
    result.erase(result.begin() + activeLayer_);
    return changeLayers(std::move(result), std::min(activeLayer_, int(layers_.size()) - 2));
}
bool Document::moveLayer(int index) {
    if (activeLayer_ == 0 || layers_[activeLayer_].positionLocked || index < 1 ||
        index >= int(layers_.size()) || index == activeLayer_)
        return false;
    auto result = layers_;
    auto layer = result[activeLayer_];
    // Dragging into another group adopts its membership; groups remain contiguous.
    layer.group = result[index].group;
    layer.groupVisible = result[index].groupVisible;
    result.erase(result.begin() + activeLayer_);
    result.insert(result.begin() + index, layer);
    return changeLayers(std::move(result), index);
}
bool Document::renameLayer(const QString& name) {
    const auto clean = name.trimmed();
    if (clean.isEmpty() || clean.size() > 128 || clean == layers_[activeLayer_].name)
        return false;
    auto result = layers_;
    result[activeLayer_].name = clean;
    return changeLayers(std::move(result), activeLayer_);
}
bool Document::setLayerVisible(bool visible) {
    return setLayerVisibility(activeLayer_, visible);
}
bool Document::setLayerVisibility(int index, bool visible) {
    if (index < 0 || index >= int(layers_.size()) || layers_[index].visible == visible)
        return false;
    auto result = layers_;
    result[index].visible = visible;
    return changeLayers(std::move(result), activeLayer_);
}
bool Document::setLayerOpacity(qreal opacity) {
    if (!std::isfinite(opacity) || opacity < 0 || opacity > 1 ||
        layers_[activeLayer_].opacity == opacity)
        return false;
    auto result = layers_;
    result[activeLayer_].opacity = opacity;
    return changeLayers(std::move(result), activeLayer_);
}
bool Document::setLayerBlendMode(BlendMode mode) {
    if (blendModeName(mode).isEmpty() || layers_[activeLayer_].blendMode == mode)
        return false;
    auto result = layers_;
    result[activeLayer_].blendMode = mode;
    return changeLayers(std::move(result), activeLayer_);
}
bool Document::setLayerLocks(bool pixels, bool position, bool alpha) {
    auto result = layers_;
    auto& layer = result[activeLayer_];
    if (layer.pixelsLocked == pixels && layer.positionLocked == position &&
        layer.alphaLocked == alpha)
        return false;
    layer.pixelsLocked = pixels;
    layer.positionLocked = position;
    layer.alphaLocked = alpha;
    return changeLayers(std::move(result), activeLayer_);
}
bool Document::setLayerGroup(const QString& group) {
    const auto name = group.trimmed();
    if (activeLayer_ == 0 || layers_[activeLayer_].positionLocked || name.size() > 128 ||
        name == layers_[activeLayer_].group)
        return false;
    auto result = layers_;
    auto layer = result[activeLayer_];
    result.erase(result.begin() + activeLayer_);
    layer.group = name;
    layer.groupVisible = true;
    int target = std::min(activeLayer_, int(result.size()));
    // Leave the old group without dividing its remaining members.
    while (target < int(result.size()) && target > 0 && !result[target - 1].group.isEmpty() &&
           result[target - 1].group == result[target].group)
        ++target;
    if (!name.isEmpty())
        for (int i = 1; i < int(result.size()); ++i)
            if (result[i].group == name) {
                target = i + 1;
                layer.groupVisible = result[i].groupVisible;
            }
    result.insert(result.begin() + target, layer);
    return changeLayers(std::move(result), target);
}
bool Document::setGroupVisible(bool visible) {
    const auto group = layers_[activeLayer_].group;
    if (group.isEmpty() || layers_[activeLayer_].groupVisible == visible)
        return false;
    auto result = layers_;
    for (auto& layer : result)
        if (layer.group == group)
            layer.groupVisible = visible;
    return changeLayers(std::move(result), activeLayer_);
}
bool Document::moveGroup(int direction) {
    const auto group = layers_[activeLayer_].group;
    if (group.isEmpty() || (direction != -1 && direction != 1))
        return false;
    int first = activeLayer_, last = activeLayer_ + 1;
    while (first > 1 && layers_[first - 1].group == group)
        --first;
    while (last < int(layers_.size()) && layers_[last].group == group)
        ++last;
    for (int i = first; i < last; ++i)
        if (layers_[i].positionLocked)
            return false;
    auto result = layers_;
    int target = first;
    if (direction < 0) {
        if (first == 1)
            return false;
        target = first - 1;
        const auto neighbor = layers_[target].group;
        while (target > 1 && !neighbor.isEmpty() && layers_[target - 1].group == neighbor)
            --target;
        std::rotate(result.begin() + target, result.begin() + first, result.begin() + last);
    } else {
        if (last == int(layers_.size()))
            return false;
        int end = last + 1;
        const auto neighbor = layers_[last].group;
        while (end < int(layers_.size()) && !neighbor.isEmpty() && layers_[end].group == neighbor)
            ++end;
        std::rotate(result.begin() + first, result.begin() + last, result.begin() + end);
        target = end - (last - first);
    }
    return changeLayers(std::move(result), target + activeLayer_ - first);
}
namespace {
QImage compositeRegion(const Layers& layers, QRect region) {
    QImage result(region.size(), QImage::Format_ARGB32_Premultiplied);
    if (result.isNull())
        return {};
    result.setColorSpace(QColorSpace::SRgb);
    result.fill(Qt::transparent);
    QPainter painter(&result);
    for (const auto& l : layers)
        if (l.visible && l.groupVisible && l.opacity > 0) {
            const auto src = region.intersected(l.contentBounds());
            if (src.isEmpty())
                continue;
            painter.setCompositionMode(compositionMode(l.blendMode));
            painter.setOpacity(l.opacity);
            painter.drawImage(src.topLeft() - region.topLeft(), l.pixels, src);
        }
    return result;
}
} // namespace
QImage Document::composite(const Layers& layers) {
    return layers.empty() ? QImage() : compositeRegion(layers, layers.front().pixels.rect());
}
void Document::drawRegion(QPainter& painter, QRectF target, QRect source, bool previewBase) const {
    auto layers = layers_;
    if (previewBase && active_)
        layers[activeLayer_].pixels = original_;
    const Layer* only = nullptr;
    for (const auto& layer : layers) {
        if (!layer.visible || !layer.groupVisible || layer.opacity == 0 ||
            !source.intersects(layer.contentBounds()))
            continue;
        if (only) {
            painter.drawImage(target, compositeRegion(layers, source));
            return;
        }
        only = &layer;
    }
    if (only) {
        painter.save();
        painter.setOpacity(painter.opacity() * only->opacity);
        painter.drawImage(target, only->pixels, source);
        painter.restore();
    }
}
QColor Document::compositeColor(QPoint point) const {
    if (!raster().rect().contains(point))
        return {};
    return compositeRegion(layers_, QRect(point, QSize(1, 1))).pixelColor(0, 0);
}
QImage Document::composite(bool previewBase) const {
    if (layers_.size() == 1 && layers_[0].visible && layers_[0].groupVisible &&
        layers_[0].opacity == 1.0)
        return previewBase && active_ ? original_ : raster();
    if (!compositeValid_ || compositePreview_ != previewBase) {
        auto layers = layers_;
        if (previewBase && active_)
            layers[activeLayer_].pixels = original_;
        compositeCache_ = composite(layers);
        compositeValid_ = true;
        compositePreview_ = previewBase;
    }
    return compositeCache_;
}
bool Document::needsProject() const {
    return layers_.size() > 1 || !layers_[0].visible || layers_[0].opacity != 1.0 ||
           layers_[0].name != QStringLiteral("Background") ||
           layers_[0].blendMode != BlendMode::Normal || layers_[0].pixelsLocked ||
           layers_[0].positionLocked || layers_[0].alphaLocked;
}
bool Document::mergeDown() {
    if (activeLayer_ == 0 || !canPaint() || layers_[activeLayer_].alphaLocked ||
        layers_[activeLayer_].positionLocked || !layers_[activeLayer_ - 1].visible ||
        layers_[activeLayer_ - 1].pixelsLocked || layers_[activeLayer_ - 1].alphaLocked ||
        layers_[activeLayer_ - 1].positionLocked ||
        layers_[activeLayer_].group != layers_[activeLayer_ - 1].group ||
        (activeLayer_ > 1 && (layers_[activeLayer_].blendMode != BlendMode::Normal ||
                              layers_[activeLayer_ - 1].blendMode != BlendMode::Normal)))
        return false;
    auto result = layers_;
    result[activeLayer_ - 1].pixels =
        composite(Layers{result[activeLayer_ - 1], result[activeLayer_]});
    result[activeLayer_ - 1].opacity = 1;
    result[activeLayer_ - 1].blendMode = BlendMode::Normal;
    result.erase(result.begin() + activeLayer_);
    return changeLayers(std::move(result), activeLayer_ - 1);
}
} // namespace openpaint
