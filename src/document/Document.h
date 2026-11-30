#pragma once

#include "tools/Brush.h"
#include <QColor>
#include <QImage>
#include <QPointF>
#include <QRect>
#include <QRegion>
#include <QSet>
#include <vector>

namespace openpaint {
// GUI-thread owned. Consumers receive implicitly shared, immutable snapshots.
enum class BlendMode { Normal, Multiply, Screen, Overlay, Darken, Lighten };
QString blendModeName(BlendMode mode);
bool parseBlendMode(const QString& name, BlendMode& mode);

struct Layer {
    quint64 id = 0;
    QString name;
    QImage pixels;
    bool visible = true;
    qreal opacity = 1.0;
    BlendMode blendMode = BlendMode::Normal;
    bool pixelsLocked = false, positionLocked = false, alphaLocked = false;
    QString group = {};
    bool groupVisible = true;
};
using Layers = std::vector<Layer>;

class Document {
  public:
    explicit Document(QSize size = {1152, 648}, qsizetype budget = 256 * 1024 * 1024);
    static bool validSize(QSize size);
    const QImage& image() const {
        return raster();
    }
    const Layers& layers() const {
        return layers_;
    }
    int activeLayer() const {
        return activeLayer_;
    }
    bool selectLayer(int index);
    bool addLayer(bool duplicate = false);
    bool deleteLayer();
    bool moveLayer(int index);
    bool renameLayer(const QString& name);
    bool setLayerVisible(bool visible);
    bool setLayerVisibility(int index, bool visible);
    bool setLayerOpacity(qreal opacity);
    bool mergeDown();
    bool setLayerBlendMode(BlendMode mode);
    bool setLayerLocks(bool pixels, bool position, bool alpha);
    bool setLayerGroup(const QString& group);
    bool setGroupVisible(bool visible);
    bool moveGroup(int direction);
    bool canPaint() const;
    bool canMovePixels() const;
    bool replaceLayers(Layers layers, quint64 sourceRevision);
    bool resetLayers(Layers layers);
    static bool validLayers(const Layers& layers);
    bool needsProject() const;
    QImage composite(bool previewBase = false) const;
    static QImage composite(const Layers& layers);
    quint64 revision() const {
        return revision_;
    }
    bool dirty() const {
        return revision_ != savedRevision_;
    }
    bool canUndo() const {
        return cursor_ > 0;
    }
    bool canRedo() const {
        return cursor_ < history_.size();
    }
    bool active() const {
        return active_;
    }
    qsizetype historyBytes() const {
        return historyBytes_;
    }
    void markSaved(quint64 revision) {
        savedRevision_ = revision;
    }
    bool reset(const QImage& image);
    const QRegion& selection() const {
        return selection_;
    }
    bool setSelection(const QRegion& region);
    bool deleteSelection(QColor background = Qt::transparent);
    bool beginStroke(QPointF point, QColor color, qreal width, bool clearAlpha = false,
                     int brushStyle = -1, int opacity = 100,
                     const BrushSettings& brushSettings = {}, bool squareTip = false);
    QRect extendStroke(QPointF point);
    bool commitStroke();
    void cancelStroke();
    bool beginPreview(bool movingPixels = false);
    bool expandPreview(QSize size, QColor background);
    bool updatePreview(const QImage& patch, QRect rect);
    const QImage& previewBase() const {
        return active_ ? original_ : raster();
    }
    bool applyPatch(const QImage& candidate, QRect rect, quint64 sourceRevision);
    bool replaceImage(const QImage& candidate, quint64 sourceRevision);
    bool undo();
    bool redo();

  private:
    struct Patch {
        QRect rect;
        QImage before, after;
        quint64 from, to;
        bool replacement = false;
        quint64 layerId = 0;
        Layers layersBefore = {}, layersAfter = {};
        int activeBefore = 0, activeAfter = 0;
        qsizetype bytes() const {
            QSet<const uchar*> allocations;
            qsizetype result = 0;
            const auto add = [&](const QImage& image) {
                if (!image.isNull() && !allocations.contains(image.constBits())) {
                    allocations.insert(image.constBits());
                    result += image.sizeInBytes();
                }
            };
            add(before);
            add(after);
            for (const auto* stack : {&layersBefore, &layersAfter})
                for (const auto& layer : *stack) {
                    add(layer.pixels);
                    result +=
                        qsizetype(sizeof(Layer)) + (layer.name.size() + layer.group.size()) * 2;
                }
            return result;
        }
    };
    void append(Patch patch);
    qsizetype measuredHistoryBytes() const;
    void preserveAlpha(QRect rect);
    void apply(const Patch& patch, bool forward);
    QImage& raster() {
        compositeValid_ = false;
        return layers_[activeLayer_].pixels;
    }
    const QImage& raster() const {
        return layers_[activeLayer_].pixels;
    }
    bool changeLayers(Layers layers, int active);
    Layers layers_;
    Layers previewLayers_;
    int activeLayer_ = 0;
    quint64 nextLayerId_ = 1;
    QImage original_, opacityRaster_;
    int strokeOpacity_ = 100;
    mutable QImage compositeCache_;
    mutable bool compositeValid_ = false, compositePreview_ = false;
    QRegion selection_;
    Brush brush_;
    bool brushed_ = false, previewMode_ = false;
    std::vector<Patch> history_;
    size_t cursor_ = 0;
    qsizetype budget_, historyBytes_ = 0;
    quint64 revision_ = 0, savedRevision_ = 0, nextRevision_ = 1;
    bool active_ = false, clearAlpha_ = false, squareTip_ = false;
    QColor color_;
    qreal width_ = 1;
    QPointF previous_;
    QRect dirtyRect_;
};
} // namespace openpaint
