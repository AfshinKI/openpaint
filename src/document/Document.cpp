#include "Document.h"
#include "tools/Opacity.h"
#include <QColorSpace>
#include <QPainter>
#include <QPolygonF>
#include <QSet>
#include <algorithm>
#include <cmath>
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
    rect = rect.intersected(original_.rect()).intersected(raster().rect());
    for (int y = rect.top(); y <= rect.bottom(); ++y) {
        auto* output = reinterpret_cast<QRgb*>(raster().scanLine(y));
        const auto* before = reinterpret_cast<const QRgb*>(original_.constScanLine(y));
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
    // Working copies, pending saves, and history need space too: M1 caps at 32 MP.
    return size.width() > 0 && size.height() > 0 && size.width() <= 16384 &&
           size.height() <= 16384 && qint64(size.width()) * size.height() <= 32000000;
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
    layers_ = {{nextLayerId_++, QStringLiteral("Background"),
                image.convertToFormat(QImage::Format_ARGB32_Premultiplied)}};
    activeLayer_ = 0;
    raster().setColorSpace(QColorSpace::SRgb);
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
    original_ = raster();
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
    return true;
}
QRect Document::extendStroke(QPointF point) {
    if (!active_ || !std::isfinite(point.x()) || !std::isfinite(point.y()) ||
        std::abs(point.x()) > 1000000 || std::abs(point.y()) > 1000000)
        return {};
    if (brushed_) {
        const auto rect = brush_.extend(raster(), original_, point);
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
bool Document::commitStroke() {
    if (!active_)
        return false;
    active_ = false;
    previewMode_ = false;
    brush_.clear();
    if (!previewLayers_.empty()) {
        Patch patch;
        patch.from = revision_;
        patch.to = nextRevision_++;
        patch.layersBefore = std::move(previewLayers_);
        patch.layersAfter = layers_;
        patch.activeBefore = patch.activeAfter = activeLayer_;
        if (patch.bytes() > budget_) {
            layers_ = std::move(patch.layersBefore);
            compositeValid_ = false;
            original_ = {};
            opacityRaster_ = {};
            return false;
        }
        original_ = {};
        opacityRaster_ = {};
        append(std::move(patch));
        return true;
    }
    if (dirtyRect_.isEmpty() || original_.copy(dirtyRect_) == raster().copy(dirtyRect_)) {
        original_ = {};
        opacityRaster_ = {};
        return false;
    }
    if (qint64(dirtyRect_.width()) * dirtyRect_.height() * 8 > budget_) {
        raster() = original_;
        original_ = {};
        opacityRaster_ = {};
        return false;
    }
    Patch patch{dirtyRect_, original_.copy(dirtyRect_), raster().copy(dirtyRect_), revision_,
                nextRevision_++};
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
    original_ = raster();
    active_ = true;
    brushed_ = false;
    previewMode_ = true;
    dirtyRect_ = {};
    return true;
}
bool Document::expandPreview(QSize size, QColor background) {
    if (!active_ || !previewMode_ || !previewLayers_.empty() || !dirtyRect_.isEmpty() ||
        !validSize(size) || size.width() < raster().width() || size.height() < raster().height())
        return false;
    if (size == raster().size())
        return true;
    for (const auto& layer : layers_)
        if (layer.pixelsLocked || layer.positionLocked || layer.alphaLocked)
            return false;
    const qint64 bytes = qint64(size.width()) * size.height() * 4 * qint64(layers_.size());
    const qint64 oldBytes = qint64(raster().sizeInBytes()) * qint64(layers_.size());
    if (bytes > 128 * 1024 * 1024 || bytes + oldBytes > budget_)
        return false;
    auto expanded = layers_;
    for (size_t i = 0; i < expanded.size(); ++i) {
        QImage pixels(size, raster().format());
        if (pixels.isNull())
            return false;
        pixels.setColorSpace(layers_[i].pixels.colorSpace());
        pixels.fill(i == 0 ? background : QColor(Qt::transparent));
        QPainter painter(&pixels);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.drawImage(QPoint(), layers_[i].pixels);
        painter.end();
        expanded[i].pixels = std::move(pixels);
    }
    previewLayers_ = layers_;
    layers_ = std::move(expanded);
    original_ = raster();
    return true;
}
bool Document::updatePreview(const QImage& patch, QRect rect) {
    if (!active_ || !previewMode_ ||
        (!rect.isEmpty() && (!raster().rect().contains(rect) || patch.size() != rect.size() ||
                             patch.format() != raster().format())))
        return false;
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
    dirtyRect_ = dirtyRect_.united(rect);
    return true;
}
bool Document::applyPatch(const QImage& candidate, QRect rect, quint64 sourceRevision) {
    if (!canPaint() || active_ || sourceRevision != revision_ ||
        candidate.size() != raster().size() || candidate.format() != raster().format() ||
        rect.isEmpty() || !raster().rect().contains(rect) ||
        qint64(rect.width()) * rect.height() * 8 > budget_)
        return false;
    original_ = raster();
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
        previewLayers_.clear();
        compositeValid_ = false;
    } else if (active_)
        raster() = original_;
    original_ = {};
    opacityRaster_ = {};
    active_ = false;
    previewMode_ = false;
}
void Document::apply(const Patch& patch, bool forward) {
    if (!patch.layersBefore.empty()) {
        compositeValid_ = false;
        layers_ = forward ? patch.layersAfter : patch.layersBefore;
        activeLayer_ = forward ? patch.activeAfter : patch.activeBefore;
        selection_ = {};
        revision_ = forward ? patch.to : patch.from;
        return;
    }
    const auto target = std::find_if(layers_.begin(), layers_.end(),
                                     [&](const Layer& l) { return l.id == patch.layerId; });
    if (target == layers_.end())
        return;
    activeLayer_ = int(target - layers_.begin());
    if (patch.replacement) {
        raster() = forward ? patch.after : patch.before;
        selection_ = {};
    } else {
        QPainter painter(&raster());
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.drawImage(patch.rect.topLeft(), forward ? patch.after : patch.before);
    }
    revision_ = forward ? patch.to : patch.from;
}
bool Document::undo() {
    if (active_ || !canUndo())
        return false;
    apply(history_[--cursor_], false);
    return true;
}
bool Document::redo() {
    if (active_ || !canRedo())
        return false;
    apply(history_[cursor_++], true);
    return true;
}
bool Document::validLayers(const Layers& layers) {
    if (layers.empty() || layers.size() > 32 || !validSize(layers.front().pixels.size()))
        return false;
    const auto size = layers.front().pixels.size();
    // Bound resident rasters to 128 MiB, leaving room for workers/history/composite.
    if (qint64(size.width()) * size.height() * 4 * qint64(layers.size()) > 128 * 1024 * 1024)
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
bool Document::changeLayers(Layers layers, int active) {
    if (active_ || !validLayers(layers) || active < 0 || active >= int(layers.size()))
        return false;
    Patch patch;
    patch.from = revision_;
    patch.to = nextRevision_++;
    patch.layersBefore = layers_;
    patch.layersAfter = layers;
    patch.activeBefore = activeLayer_;
    patch.activeAfter = active;
    if (patch.bytes() > budget_)
        return false;
    compositeValid_ = false;
    layers_ = std::move(layers);
    activeLayer_ = active;
    selection_ = {};
    append(std::move(patch));
    return true;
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
        qint64(raster().sizeInBytes()) * qint64(layers_.size() * 2 + 1) > budget_)
        return false;
    auto result = layers_;
    Layer layer{nextLayerId_++, QStringLiteral("Layer %1").arg(nextLayerId_ - 1), raster()};
    if (duplicate) {
        layer = layers_[activeLayer_];
        layer.id = nextLayerId_ - 1;
        layer.name = (layer.name + QStringLiteral(" copy")).left(128);
    } else {
        layer.pixels.fill(Qt::transparent);
        layer.group = layers_[activeLayer_].group;
        layer.groupVisible = layers_[activeLayer_].groupVisible;
    }
    result.insert(result.begin() + activeLayer_ + 1, layer);
    return changeLayers(std::move(result), activeLayer_ + 1);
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
QImage Document::composite(const Layers& layers) {
    if (layers.empty())
        return {};
    QImage result(layers.front().pixels.size(), QImage::Format_ARGB32_Premultiplied);
    result.setColorSpace(QColorSpace::SRgb);
    result.fill(Qt::transparent);
    QPainter painter(&result);
    for (const auto& l : layers)
        if (l.visible && l.groupVisible) {
            painter.setCompositionMode(compositionMode(l.blendMode));
            painter.setOpacity(l.opacity);
            painter.drawImage(0, 0, l.pixels);
        }
    return result;
}
QImage Document::composite(bool previewBase) const {
    if (layers_.size() == 1 && layers_[0].visible && layers_[0].opacity == 1.0)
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
