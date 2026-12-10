// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "document/Document.h"
#include "io/PngIo.h"
#include "tools/ColorSelect.h"
#include "tools/Fill.h"
#include "tools/Transform.h"
#include <QFutureWatcher>
#include <QObject>
#include <QPointer>
#include <QPolygon>
#include <QQuickTextDocument>
#include <QStringList>
#include <QTransform>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
#include <optional>

class Editor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantList layers READ layers NOTIFY changed)
    Q_PROPERTY(int activeLayer READ activeLayer NOTIFY changed)
    Q_PROPERTY(bool canInvertColors READ canInvertColors NOTIFY changed)
    Q_PROPERTY(bool canEditLayers READ canEditLayers NOTIFY changed)
    Q_PROPERTY(bool needsProject READ needsProject NOTIFY changed)
    Q_PROPERTY(bool sampleMerged MEMBER sampleMerged NOTIFY settingsChanged)
    Q_PROPERTY(bool exporting READ exporting NOTIFY changed)
    Q_PROPERTY(bool transforming READ transforming NOTIFY changed)
    Q_PROPERTY(bool colorSelection MEMBER colorSelection NOTIFY settingsChanged)
    Q_PROPERTY(bool freeFormSelection MEMBER freeFormSelection NOTIFY settingsChanged)
    Q_PROPERTY(bool transparentSelection MEMBER transparentSelection NOTIFY settingsChanged)
    Q_PROPERTY(bool clipboardBusy READ clipboardBusy NOTIFY changed)
    Q_PROPERTY(bool smartGuides READ smartGuides WRITE setSmartGuides NOTIFY guidesChanged)
    Q_PROPERTY(QPointF guidePosition READ guidePosition NOTIFY guidesChanged)
    Q_PROPERTY(bool floatingActive READ floatingActive NOTIFY changed)
    Q_PROPERTY(QPoint floatingPosition READ floatingPosition NOTIFY changed)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY changed)
    Q_PROPERTY(QRect selectionRect READ selectionRect NOTIFY changed)
    Q_PROPERTY(bool canSelect READ canSelect NOTIFY changed)
    Q_PROPERTY(bool textActive READ textActive NOTIFY changed)
    Q_PROPERTY(bool textReady READ textReady NOTIFY changed)
    Q_PROPERTY(QRect textRect READ textRect NOTIFY changed)
    Q_PROPERTY(QString textDraft READ textDraft NOTIFY textDraftChanged)
    Q_PROPERTY(QColor textColor READ textColor NOTIFY changed)
    Q_PROPERTY(QColor textBackgroundColor READ textBackgroundColor NOTIFY changed)
    Q_PROPERTY(QString textFamily MEMBER textFamily WRITE setTextFamily NOTIFY settingsChanged)
    Q_PROPERTY(int textSize MEMBER textSize WRITE setTextSize NOTIFY settingsChanged)
    Q_PROPERTY(int textAlignment MEMBER textAlignment NOTIFY settingsChanged)
    Q_PROPERTY(bool textBold MEMBER textBold WRITE setTextBold NOTIFY settingsChanged)
    Q_PROPERTY(bool textItalic MEMBER textItalic WRITE setTextItalic NOTIFY settingsChanged)
    Q_PROPERTY(
        bool textUnderline MEMBER textUnderline WRITE setTextUnderline NOTIFY settingsChanged)
    Q_PROPERTY(
        bool textStrikeout MEMBER textStrikeout WRITE setTextStrikeout NOTIFY settingsChanged)
    Q_PROPERTY(bool textBackground MEMBER textBackground NOTIFY settingsChanged)
    Q_PROPERTY(int textBorderStyle MEMBER textBorderStyle NOTIFY settingsChanged)
    Q_PROPERTY(int textBorderWidth MEMBER textBorderWidth NOTIFY settingsChanged)
    Q_PROPERTY(QColor textBorderColor MEMBER textBorderColor NOTIFY settingsChanged)
    Q_PROPERTY(bool rasterTextPreview READ rasterTextPreview NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool interactionActive READ interactionActive NOTIFY changed)
    Q_PROPERTY(bool filling READ filling NOTIFY changed)
    Q_PROPERTY(bool previewActive READ previewActive NOTIFY changed)
    Q_PROPERTY(QPointF shapeStart READ shapeStart NOTIFY changed)
    Q_PROPERTY(QPointF shapeEnd READ shapeEnd NOTIFY changed)
    Q_PROPERTY(int shapeKind MEMBER shapeKind NOTIFY settingsChanged)
    Q_PROPERTY(bool shapeOutline MEMBER shapeOutline NOTIFY settingsChanged)
    Q_PROPERTY(bool shapeDashed READ shapeDashed WRITE setShapeDashed NOTIFY settingsChanged)
    Q_PROPERTY(int shapeLineStyle MEMBER shapeLineStyle NOTIFY settingsChanged)
    Q_PROPERTY(int brushHardness MEMBER brushHardness NOTIFY settingsChanged)
    Q_PROPERTY(int brushSpacing MEMBER brushSpacing NOTIFY settingsChanged)
    Q_PROPERTY(int brushFlow MEMBER brushFlow NOTIFY settingsChanged)
    Q_PROPERTY(int brushStabilization MEMBER brushStabilization NOTIFY settingsChanged)
    Q_PROPERTY(QStringList brushPresets READ brushPresets NOTIFY brushPresetsChanged)
    Q_PROPERTY(bool gradientConnectedOnly MEMBER gradientConnectedOnly NOTIFY settingsChanged)
    Q_PROPERTY(bool gradientRadial MEMBER gradientRadial NOTIFY settingsChanged)
    Q_PROPERTY(bool gradientActive READ gradientActive NOTIFY changed)
    Q_PROPERTY(QPointF gradientStart READ gradientStart NOTIFY changed)
    Q_PROPERTY(QPointF gradientEnd READ gradientEnd NOTIFY changed)
    Q_PROPERTY(int curveBend1 MEMBER curveBend1 NOTIFY settingsChanged)
    Q_PROPERTY(int curveBend2 MEMBER curveBend2 NOTIFY settingsChanged)
    Q_PROPERTY(bool shapeFill MEMBER shapeFill NOTIFY settingsChanged)
    Q_PROPERTY(int brushStyle MEMBER brushStyle NOTIFY settingsChanged)
    Q_PROPERTY(bool fillAllMatching MEMBER fillAllMatching NOTIFY settingsChanged)
    Q_PROPERTY(int opacity MEMBER opacity NOTIFY settingsChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString fileName READ fileName NOTIFY changed)
    Q_PROPERTY(QUrl fileUrl READ fileUrl NOTIFY changed)
    Q_PROPERTY(QString notice READ notice NOTIFY noticeChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(QSize imageSize READ imageSize NOTIFY changed)
    Q_PROPERTY(int maxImageDimension READ maxImageDimension CONSTANT)
    Q_PROPERTY(bool editingSecondary READ editingSecondary WRITE setEditingSecondary NOTIFY
                   settingsChanged)
    Q_PROPERTY(
        QColor selectedColor READ selectedColor WRITE setSelectedColor NOTIFY settingsChanged)
    Q_PROPERTY(QRectF resizeBounds READ resizeBounds NOTIFY changed)
    Q_PROPERTY(bool shapeActive READ shapeActive NOTIFY changed)
    Q_PROPERTY(qreal shapeRotation READ shapeRotation WRITE setShapeRotation NOTIFY changed)
    Q_PROPERTY(
        qreal selectionRotation READ selectionRotation WRITE setSelectionRotation NOTIFY changed)
    Q_PROPERTY(QColor primary MEMBER primary NOTIFY settingsChanged)
    Q_PROPERTY(QColor secondary MEMBER secondary NOTIFY settingsChanged)
    Q_PROPERTY(int brushSize MEMBER brushSize NOTIFY settingsChanged)
    Q_PROPERTY(Tool tool READ tool WRITE setTool NOTIFY settingsChanged)
    Q_PROPERTY(bool transparentEraser MEMBER transparentEraser NOTIFY settingsChanged)
    Q_PROPERTY(bool eraserSquare READ eraserSquare WRITE setEraserSquare NOTIFY eraserSquareChanged)
  public:
    QVariantList layers() const;
    QImage layerImage(int index) const {
        return index >= 0 && index < int(document.layers().size())
                   ? document.layers()[size_t(index)].pixels
                   : QImage();
    }
    int activeLayer() const {
        return document.activeLayer();
    }
    bool canEditLayers() const {
        return !busy() && !interactionActive() && !selecting_;
    }
    bool needsProject() const {
        return document.needsProject() || backingProject_;
    }
    bool sampleMerged = false;
    Q_INVOKABLE bool enableLayers();
    Q_INVOKABLE void reorderLayer(const QString& id, int target);
    Q_INVOKABLE void toggleLayerVisibility(int index);
    Q_INVOKABLE void selectLayer(int index);
    Q_INVOKABLE void addLayer(bool duplicate = false);
    Q_INVOKABLE void deleteLayer();
    Q_INVOKABLE void moveLayer(int index);
    Q_INVOKABLE void renameLayer(const QString& name);
    Q_INVOKABLE void setLayerVisible(bool visible);
    Q_INVOKABLE void setLayerOpacity(int opacity);
    Q_INVOKABLE void mergeLayerDown();
    Q_INVOKABLE void setLayerBlendMode(int mode);
    Q_INVOKABLE void setLayerLocks(bool pixels, bool position, bool alpha);
    Q_INVOKABLE void setLayerGroup(const QString& group);
    Q_INVOKABLE void setGroupVisible(bool visible);
    Q_INVOKABLE void moveLayerGroup(int direction);
    enum class Tool {
        Pencil,
        Eraser,
        ColorPicker,
        Fill,
        Brush,
        Shape,
        Text,
        Select,
        Zoom,
        Gradient
    };
    Q_ENUM(Tool)
    Tool tool() const {
        return tool_;
    }
    void setTool(Tool tool);
    bool eraserSquare() const {
        return eraserSquare_;
    }
    void setEraserSquare(bool square);
    bool editingSecondary() const {
        return editingSecondary_;
    }
    void setEditingSecondary(bool active);
    QColor selectedColor() const {
        return editingSecondary_ ? secondary : primary;
    }
    void setSelectedColor(QColor color);
    explicit Editor(QObject* parent = nullptr);
    bool exporting() const {
        return exporting_;
    }
    Q_INVOKABLE void exportFile(const QUrl& url, int format, int quality, bool lossless,
                                bool flatten, QColor background);
    bool transforming() const {
        return transforming_;
    }
    Q_INVOKABLE void transformImage(int kind);
    QRectF resizeBounds() const;
    bool shapeActive() const {
        return shapeActive_;
    }
    qreal shapeRotation() const {
        return shapeActive_ ? shapeRotation_ : 0;
    }
    void setShapeRotation(qreal degrees);
    qreal selectionRotation() const {
        return selectionRotation_;
    }
    void setSelectionRotation(qreal degrees);
    Q_INVOKABLE void resizeCanvas(int x, int y, int width, int height);
    bool smartGuides() const {
        return smartGuides_;
    }
    void setSmartGuides(bool enabled);
    QPointF guidePosition() const {
        return guidePosition_;
    }
    Q_INVOKABLE void clearGuides();
    Q_INVOKABLE void moveActiveBounds(int x, int y, qreal tolerance = 0);
    Q_INVOKABLE void resizeActiveBounds(int x, int y, int width, int height);
    Q_INVOKABLE void resizeImage(int width, int height, qreal skewX, qreal skewY, bool smooth);
    bool clipboardBusy() const {
        return clipboardBusy_;
    }
    bool interactionActive() const {
        return document.active() || previewActive();
    }
    bool busy() const {
        return busy_;
    }
    bool filling() const {
        return filling_;
    }
    bool loading() const {
        return loading_ || filling_;
    }
    QString fileName() const;
    QUrl fileUrl() const {
        return fileUrl_;
    }
    QString notice() const {
        return notice_;
    }
    QString error() const {
        return error_;
    }
    Q_INVOKABLE void newDocument();
    Q_INVOKABLE void openFile(const QUrl& url);
    Q_INVOKABLE void saveFile(const QUrl& url, int format = -1);
    Q_INVOKABLE void cancelIo();
    bool dirty() const {
        return document.dirty() || document.active();
    }
    bool canUndo() const {
        return document.canUndo() || previewActive();
    }
    bool canRedo() const {
        return document.canRedo() && !previewActive();
    }
    int maxImageDimension() const {
        return openpaint::Document::maxDimension;
    }
    QSize imageSize() const {
        return document.image().size();
    }
    const QImage& image() const {
        return document.image();
    }
    QImage displayImage() const {
        return document.composite(textActive_ && !rasterTextPreview());
    }
    void drawDisplayRegion(QPainter& painter, QRectF target, QRect source) const {
        document.drawRegion(painter, target, source, textActive_ && !rasterTextPreview());
    }
    QColor compositeColor(QPoint point) const {
        return document.compositeColor(point);
    }
    bool rasterTextPreview() const {
        return hasSelection() || needsProject() || textBorderStyle >= 0;
    }
    bool hasSelection() const {
        return !selection().isEmpty();
    }
    QRect selectionRect() const {
        return selection().boundingRect();
    }
    QRegion selection() const {
        return floatingActive_ ? floatingRegion_.translated(floatingPosition_)
                               : document.selection();
    }
    bool floatingActive() const {
        return floatingActive_;
    }
    QPoint floatingPosition() const {
        return floatingPosition_;
    }
    QImage selectedImage(bool merged = false) const;
    Q_INVOKABLE bool copySelection();
    Q_INVOKABLE bool copyVisibleLayers();
    Q_INVOKABLE void cutSelection();
    Q_INVOKABLE void pasteClipboard(QPoint origin = {}, bool newLayer = false);
    bool pasteImage(const QImage& image, QPoint origin = {}, bool newLayer = false);
    bool pasteScreenshot(const QImage& image, QPoint origin, bool newLayer);
    quint64 documentRevision() const {
        return document.revision();
    }
    Q_INVOKABLE void moveFloating(int x, int y);
    void nudgeSelection(int dx, int dy);
    bool canSelect() const {
        return !loading() && !previewActive();
    }
    Q_INVOKABLE void selectRect(int x, int y, int width, int height);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void invertSelection();
    bool canInvertColors() const {
        return canEditLayers() && document.canPaint();
    }
    Q_INVOKABLE void invertColors();
    const QPolygon& selectionDraft() const {
        return selectionPoints_;
    }
    Q_INVOKABLE void deselect();
    Q_INVOKABLE void deleteSelection();
    bool textActive() const {
        return textActive_;
    }
    bool textReady() const {
        return textActive_ && !textDrawing_;
    }
    QRect textRect() const {
        return textRect_;
    }
    QString textDraft() const {
        return textDraft_;
    }
    QColor textColor() const {
        return textSecondary_ ? secondary : primary;
    }
    QColor textBackgroundColor() const {
        return textSecondary_ ? primary : secondary;
    }
    Q_INVOKABLE void attachTextDocument(QQuickTextDocument* document);
    Q_INVOKABLE void formatTextRange(const QFont& font, int start, int end);
    Q_INVOKABLE void setInsertionFont(const QFont& change, const QFont& current, int position);
    Q_INVOKABLE void clearInsertionFont();
    Q_INVOKABLE int undoText(bool redo);
    Q_INVOKABLE void syncTextCursor(int position, int start, int end);
    Q_INVOKABLE void syncTextFont(const QFont& font);
    void setTextFamily(const QString& family);
    void setTextSize(int size);
    void setTextBold(bool enabled);
    void setTextItalic(bool enabled);
    void setTextUnderline(bool enabled);
    void setTextStrikeout(bool enabled);
    Q_INVOKABLE bool setTextDraft(const QString& text);
    Q_INVOKABLE void setTextBounds(int x, int y, int width, int height);
    void begin(QPointF point, bool secondaryButton);
    void extend(QPointF point, bool constrain = false, qreal snapTolerance = 0);
    void removeShapePoint();
    void endGesture();
    bool previewActive() const {
        return shapeActive_ || textActive_ || floatingActive_ || gradientActive_;
    }
    QPointF shapeStart() const {
        return shapeTransform_.map(shapeStart_);
    }
    QPointF shapeEnd() const {
        return shapeTransform_.map(shapeEnd_);
    }
    Q_INVOKABLE void setShapeGeometry(qreal x1, qreal y1, qreal x2, qreal y2);
    Q_INVOKABLE void commitPreview();
    Q_INVOKABLE void finish();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    QColor primary = Qt::black, secondary = Qt::white;
    int brushSize = 3, brushStyle = 0, opacity = 100;
    int shapeLineStyle = 0;
    int brushHardness = 100, brushSpacing = 15, brushFlow = 100, brushStabilization = 0;
    QStringList brushPresets() const;
    Q_INVOKABLE bool saveBrushPreset(const QString& name);
    Q_INVOKABLE bool loadBrushPreset(const QString& name);
    Q_INVOKABLE bool removeBrushPreset(const QString& name);
    bool gradientRadial = false;
    bool gradientConnectedOnly = true;
    bool gradientActive() const {
        return gradientActive_;
    }
    QPointF gradientStart() const {
        return gradientStart_;
    }
    QPointF gradientEnd() const {
        return gradientEnd_;
    }
    bool shapeDashed() const {
        return shapeLineStyle == 1;
    }
    void setShapeDashed(bool enabled) {
        shapeLineStyle = enabled ? 1 : 0;
        emit settingsChanged();
    }
    Q_INVOKABLE void removeBackground(int tolerance = 24);
    bool fillAllMatching = false;
    bool colorSelection = false;
    bool freeFormSelection = false, transparentSelection = false;
    bool transparentEraser = false, shapeOutline = true, shapeFill = false;
    int shapeKind = 0, curveBend1 = 30, curveBend2 = -30;
    QString textFamily = QStringLiteral("Sans Serif");
    int textSize = 20, textAlignment = 0;
    int textBorderStyle = -1, textBorderWidth = 1;
    QColor textBorderColor = Qt::black;
    bool textBold = false, textItalic = false, textUnderline = false, textStrikeout = false,
         textBackground = false;
  signals:
    void eraserSquareChanged();
    void brushPresetsChanged();
    void guidesChanged();
    void changed();
    void textDraftChanged();
    void textFontRequested(const QFont& font);
    void textEditingReady();
    void errorChanged();
    void noticeChanged();
    void documentReplaced();
    void documentSessionChanged();
    void saved(bool success);
    void exported(bool success);
    void settingsChanged();
    void pixelsChanged(QRect rect);

  private:
    bool eraserSquare_ = false;
    bool smartGuides_ = false;
    QPointF guidePosition_{-1, -1};
    void layerChanged(bool success);
    bool layersInitialized_ = false;
    bool editingSecondary_ = false;
    void fail(const QString& message);
    void finishTransform();
    void startTransform(openpaint::TransformKind operation,
                        const openpaint::TransformOptions& options = {});
    QFutureWatcher<openpaint::TransformResult> transformWatcher_;
    quint64 transformRevision_ = 0;
    bool transformColors_ = false;
    bool transforming_ = false, transformSelection_ = false, transformFromFloating_ = false;
    QPoint transformPosition_;
    void refreshShape();
    void appendShapePoint(QPointF point);
    void applyGradient();
    bool gradientActive_ = false;
    QPointF gradientStart_, gradientEnd_;
    void refreshText();
    bool startImagePaste(const QImage& source, QPoint origin, bool newLayer, bool allowColorKey);
    bool finishDocumentPreview();
    bool startCopy(bool cut, bool merged = false);
    void finishCopy();
    QFutureWatcher<QByteArray> copyWatcher_;
    bool cutAfterCopy_ = false, clipboardBusy_ = false;
    QPoint pasteOrigin_;
    bool pasteNewLayer_ = false;
    quint64 pasteRevision_ = 0;
    void startColorSelection(QPoint seed);
    void finishColorSelection();
    QFutureWatcher<openpaint::ColorSelectionResult> colorSelectionWatcher_;
    quint64 colorSelectionRevision_ = 0;
    void finishSelection();
    QPolygon selectionPoints_;
    void beginMove(QPoint point);
    bool beginSelectionTransform();
    void transformFloating(const QTransform& adjustment, qreal degrees);
    void resetSelectionTransform();
    QImage selectionTransformSource_;
    qint64 liftedRasterKey_ = 0;
    QRegion selectionTransformMask_;
    QTransform selectionPose_;
    qreal selectionRotation_ = 0;
    std::optional<QPoint> selectionDragStart_;
    void refreshFloating();
    bool floatingActive_ = false, floatingMove_ = false, floatingDragging_ = false;
    bool floatingAllowsColorKey_ = true;
    QImage floatingImage_, floatingComposite_;
    QRgb floatingColorKey_ = 0;
    bool floatingTransparent_ = false;
    QRegion floatingRegion_, floatingOriginalSelection_;
    QPoint floatingPosition_, floatingDragOffset_;
    bool selecting_ = false;
    QPoint selectionAnchor_;
    QRegion previousSelection_;
    bool textActive_ = false, textDrawing_ = false, textSecondary_ = false;
    QRect textRect_;
    QPointF textAnchor_;
    QString textDraft_;
    QPointer<QTextDocument> inlineDocument_;
    QMetaObject::Connection inlineDocumentConnection_;
    QPointer<QObject> inlineInput_;
    QFont pendingTextFont_;
    bool pendingTextFormat_ = false, applyingTextFormat_ = false;
    int pendingTextPosition_ = 0;
    QPointF shapeStart_, shapeEnd_;
    QList<QPointF> shapePoints_;
    QTransform shapeTransform_;
    qreal shapeRotation_ = 0;
    std::optional<QPointF> shapeDragStart_;
    QPointF shapeDragOrigin_;
    bool appendPointOnRelease_ = false;
    bool shapeActive_ = false, shapeSecondary_ = false, shapeInputBlocked_ = false;
    Tool tool_ = Tool::Pencil;
    bool exporting_ = false;
    bool busy_ = false, loading_ = false, filling_ = false, pasting_ = false;
    QFutureWatcher<openpaint::FillResult> fillWatcher_;
    quint64 fillRevision_ = 0, fillLayerId_ = 0;
    QUrl fileUrl_;
    QString error_, notice_, sourceName_;
    QFutureWatcher<openpaint::ImageResult> watcher_;
    openpaint::Cancellation cancellation_;
    QUrl operationUrl_;
    bool backingProject_ = false, savingProject_ = false;
    quint64 savingRevision_ = 0;

  protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    openpaint::Document document;
};
