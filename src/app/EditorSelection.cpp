// SPDX-License-Identifier: GPL-3.0-or-later
#include "Editor.h"
#include <QBuffer>
#include <QClipboard>
#include <QColorSpace>
#include <QGuiApplication>
#include <QMimeData>
#include <QPainter>
#include <QtConcurrent>
#include <algorithm>

namespace {
QImage colorKeyImage(QImage image, QRgb key) {
    for (int y = 0; y < image.height(); ++y) {
        auto* pixels = reinterpret_cast<QRgb*>(image.scanLine(y));
        if (!pixels)
            return {};
        for (int x = 0; x < image.width(); ++x)
            if (pixels[x] == key)
                pixels[x] = 0;
    }
    return image;
}
} // namespace
void Editor::startColorSelection(QPoint seed) {
    if (busy_)
        return;
    finish();
    colorSelectionRevision_ = document.revision();
    const auto snapshot = image();
    cancellation_ = std::make_shared<std::atomic_bool>(false);
    busy_ = loading_ = true;
    emit changed();
    colorSelectionWatcher_.setFuture(QtConcurrent::run([snapshot, seed, token = cancellation_] {
        return openpaint::selectColor(snapshot, seed, token);
    }));
}
void Editor::finishColorSelection() {
    const auto result = colorSelectionWatcher_.result();
    busy_ = loading_ = false;
    if (!cancellation_->load() && document.revision() == colorSelectionRevision_) {
        if (result.failed)
            fail(tr("This color selection is too complex. Try a smaller image."));
        else if (!result.region.isEmpty()) {
            document.setSelection(result.region);
            emit pixelsChanged({});
        }
    }
    emit changed();
}
void Editor::finishSelection() {
    if (!selecting_)
        return;
    bool tooComplex = false;
    if (!selectionPoints_.isEmpty()) {
        const bool bounded =
            qint64(selectionPoints_.size()) * selectionPoints_.boundingRect().height() <= 4000000;
        const auto region =
            bounded && selectionPoints_.size() >= 3
                ? QRegion(selectionPoints_, Qt::OddEvenFill).intersected(image().rect())
                : QRegion();
        const bool complex = !bounded || region.rectCount() > 16384;
        document.setSelection(region.isEmpty() || complex ? previousSelection_ : region);
        tooComplex = complex;
    }
    selecting_ = false;
    selectionPoints_.clear();
    previousSelection_ = {};
    if (tooComplex)
        fail(tr("This selection path is too complex. Try a simpler outline."));
    emit pixelsChanged({});
    emit changed();
}
void Editor::invertSelection() {
    if (!canSelect() || !hasSelection())
        return;
    finish();
    document.setSelection(QRegion(image().rect()).subtracted(document.selection()));
    emit pixelsChanged({});
    emit changed();
}
QImage Editor::selectedImage(bool merged) const {
    if (!hasSelection() || previewActive())
        return {};
    const auto rect = selectionRect();
    QImage selected(rect.size(), image().format());
    if (selected.isNull())
        return {};
    selected.fill(Qt::transparent);
    selected.setColorSpace(image().colorSpace());
    QPainter painter(&selected);
    painter.setClipRegion(selection().translated(-rect.topLeft()));
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.drawImage(-rect.topLeft(), merged ? document.composite() : image());
    return selected;
}
bool Editor::copySelection() {
    return startCopy(false);
}
bool Editor::copyVisibleLayers() {
    return startCopy(false, true);
}
void Editor::cutSelection() {
    startCopy(true);
}
bool Editor::startCopy(bool cut, bool merged) {
    if (!canSelect() || !hasSelection() || busy_)
        return false;
    finish();
    const auto selected = selectedImage(merged);
    if (selected.isNull()) {
        fail(tr("The selection could not be copied. The drawing is unchanged."));
        return false;
    }
    cutAfterCopy_ = cut;
    busy_ = loading_ = clipboardBusy_ = true;
    cancellation_ = std::make_shared<std::atomic_bool>(false);
    emit changed();
    copyWatcher_.setFuture(
        QtConcurrent::run([selected, token = cancellation_, transparent = transparentSelection,
                           key = qPremultiply(secondary.rgba())] {
            QByteArray png;
            QBuffer buffer(&png);
            buffer.open(QIODevice::WriteOnly);
            if (token->load())
                return QByteArray();
            const auto pixels = transparent ? colorKeyImage(selected, key) : selected;
            if (!openpaint::writePng(buffer, pixels) || token->load())
                return QByteArray();
            return png;
        }));
    return true;
}
void Editor::finishCopy() {
    const auto png = copyWatcher_.result();
    busy_ = loading_ = clipboardBusy_ = false;
    if (!cancellation_->load()) {
        if (png.isEmpty()) {
            fail(tr("The selection could not be copied. The drawing is unchanged."));
        } else {
            auto* mime = new QMimeData;
            mime->setData(QStringLiteral("image/png"), png);
            QGuiApplication::clipboard()->setMimeData(mime, QClipboard::Clipboard);
            if (cutAfterCopy_)
                deleteSelection();
        }
    }
    cutAfterCopy_ = false;
    emit changed();
}
void Editor::pasteClipboard(QPoint origin, bool newLayer) {
    if (!canSelect() || busy_)
        return;
    const auto* mime = QGuiApplication::clipboard()->mimeData(QClipboard::Clipboard);
    QByteArray bytes;
    QImage native;
    const auto pngFormat = mime && mime->hasFormat(QStringLiteral("image/png"))
                               ? QStringLiteral("image/png")
                               : QStringLiteral("application/x-qt-windows-mime;value=\"PNG\"");
    if (mime && mime->hasFormat(pngFormat)) {
        bytes = mime->data(pngFormat);
        if (bytes.size() > openpaint::maxEncodedImageBytes) {
            fail(tr("The encoded clipboard image is too large to read."));
            return;
        }
    }
    if (bytes.isEmpty() && mime && mime->hasImage()) {
        // Qt's platform clipboard converts native Windows bitmaps on the GUI thread.
        native = QGuiApplication::clipboard()->image(QClipboard::Clipboard);
        if (!native.isNull() && !openpaint::Document::validSize(native.size())) {
            fail(tr("The clipboard image exceeds the supported canvas size."));
            return;
        }
    }
    if (bytes.isEmpty() && native.isNull()) {
        fail(tr("The clipboard has no supported image. Copy an image, then try again."));
        return;
    }
    finish();
    pasteOrigin_ = origin;
    pasteNewLayer_ = newLayer;
    pasteRevision_ = document.revision();
    busy_ = loading_ = pasting_ = clipboardBusy_ = true;
    cancellation_ = std::make_shared<std::atomic_bool>(false);
    emit changed();
    watcher_.setFuture(QtConcurrent::run([bytes, native, token = cancellation_] {
        if (!bytes.isEmpty())
            return openpaint::decodePng(bytes, token);
        openpaint::ImageResult result;
        if (!token->load())
            result.image = openpaint::cleanImage(native);
        result.cancelled = token->load();
        if (!result.cancelled && result.image.isNull())
            result.error = tr("There is not enough memory to read the clipboard image.");
        return result;
    }));
}
bool Editor::pasteImage(const QImage& source, QPoint origin, bool newLayer) {
    return startImagePaste(source, origin, newLayer, true);
}
bool Editor::pasteScreenshot(const QImage& source, QPoint origin, bool newLayer) {
    return startImagePaste(source, origin, newLayer, false) && finishDocumentPreview();
}
bool Editor::startImagePaste(const QImage& source, QPoint origin, bool newLayer,
                             bool allowColorKey) {
    if (!canSelect() || source.isNull() || !openpaint::Document::validSize(source.size()))
        return false;
    finish();
    floatingComposite_ = {};
    floatingImage_ = source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (floatingImage_.isNull()) {
        fail(tr("There is not enough memory to paste this image."));
        return false;
    }
    floatingImage_.setDevicePixelRatio(1);
    floatingOriginalSelection_ = document.selection();
    const auto size = imageSize();
    origin = {std::clamp(origin.x(), 0, size.width() - 1),
              std::clamp(origin.y(), 0, size.height() - 1)};
    const auto needed =
        size.expandedTo({origin.x() + source.width(), origin.y() + source.height()});
    document.setSelection({});
    if (!document.beginPastePreview(needed, secondary, newLayer)) {
        document.setSelection(floatingOriginalSelection_);
        floatingImage_ = {};
        if (!openpaint::Document::validSize(needed))
            fail(tr("The pasted image at this position would exceed the supported canvas size."));
        else if (!newLayer && !document.canMovePixels())
            fail(tr("Choose a visible, unlocked layer or use Paste as New Layer."));
        else if (newLayer && !document.layers()[activeLayer()].groupVisible)
            fail(tr("Show the active layer group before pasting into it."));
        else if (needed != size && std::ranges::any_of(document.layers(), [](const auto& layer) {
                     return layer.pixelsLocked || layer.positionLocked || layer.alphaLocked;
                 }))
            fail(tr("Unlock the layers before expanding the canvas for this paste."));
        else
            fail(tr("Paste exceeds the available layer or undo capacity."));
        return false;
    }
    const bool toolChanged = tool_ != Tool::Select;
    tool_ = Tool::Select;
    floatingAllowsColorKey_ = allowColorKey;
    floatingActive_ = true;
    floatingMove_ = floatingDragging_ = false;
    floatingPosition_ = origin;
    floatingRegion_ = floatingImage_.rect();
    if (toolChanged)
        emit settingsChanged();
    else
        refreshFloating();
    return floatingActive_;
}
void Editor::beginMove(QPoint point) {
    floatingAllowsColorKey_ = true;
    floatingComposite_ = {};
    floatingImage_ = selectedImage();
    if (floatingImage_.isNull())
        return;
    floatingOriginalSelection_ = document.selection();
    floatingPosition_ = floatingOriginalSelection_.boundingRect().topLeft();
    floatingRegion_ = floatingOriginalSelection_.translated(-floatingPosition_);
    floatingDragOffset_ = point - floatingPosition_;
    document.setSelection({});
    if (!document.beginPreview(true)) {
        document.setSelection(floatingOriginalSelection_);
        floatingImage_ = {};
        return;
    }
    floatingActive_ = floatingMove_ = floatingDragging_ = true;
    liftedRasterKey_ = floatingImage_.cacheKey();
    refreshFloating();
}
void Editor::nudgeSelection(int dx, int dy) {
    if (dx < -openpaint::Document::maxDimension || dx > openpaint::Document::maxDimension ||
        dy < -openpaint::Document::maxDimension || dy > openpaint::Document::maxDimension ||
        loading() || (previewActive() && !floatingActive_) || !hasSelection())
        return;
    if (!floatingActive_) {
        setTool(Tool::Select);
        beginMove(selectionRect().topLeft());
        floatingDragging_ = false;
    }
    moveFloating(floatingPosition_.x() + dx, floatingPosition_.y() + dy);
}
void Editor::moveFloating(int x, int y) {
    if (!floatingActive_ || x <= -floatingImage_.width() || y <= -floatingImage_.height() ||
        x >= image().width() || y >= image().height())
        return;
    if (!selectionTransformSource_.isNull())
        selectionPose_ *=
            QTransform::fromTranslate(x - floatingPosition_.x(), y - floatingPosition_.y());
    floatingPosition_ = {x, y};
    refreshFloating();
}
void Editor::refreshFloating() {
    if (!floatingActive_)
        return;
    const auto key = qPremultiply(secondary.rgba());
    const bool keyed = floatingAllowsColorKey_ && transparentSelection;
    if (floatingComposite_.isNull() || floatingTransparent_ != keyed ||
        (keyed && key != floatingColorKey_)) {
        floatingComposite_ = keyed ? colorKeyImage(floatingImage_, key) : floatingImage_;
        if (floatingComposite_.isNull()) {
            cancel();
            fail(tr("There is not enough memory to preview this selection."));
            return;
        }
        floatingTransparent_ = keyed;
        floatingColorKey_ = key;
    }
    const auto destination = selection().intersected(image().rect());
    if (floatingMove_ && !transparentSelection && floatingImage_.cacheKey() == liftedRasterKey_ &&
        destination == floatingOriginalSelection_) {
        // Moving back onto the original mask restores even partially transparent
        // pixels exactly, without compositing them a second time.
        document.updatePreview({}, {});
        emit pixelsChanged({});
        emit changed();
        return;
    }
    const auto affected =
        floatingMove_ ? destination.united(floatingOriginalSelection_) : destination;
    const auto rect = affected.boundingRect();
    QImage patch;
    if (!rect.isEmpty()) {
        patch = document.previewBase().copy(rect);
        if (patch.isNull()) {
            cancel();
            fail(tr("There is not enough memory to preview this selection."));
            return;
        }
        QPainter painter(&patch);
        painter.translate(-rect.topLeft());
        auto over = destination;
        if (floatingMove_) {
            const bool layered = needsProject();
            painter.setCompositionMode(QPainter::CompositionMode_Source);
            const auto vacated = floatingOriginalSelection_.subtracted(destination);
            if (!vacated.isEmpty()) {
                painter.setClipRegion(vacated);
                painter.fillRect(vacated.boundingRect(),
                                 layered ? QColor(Qt::transparent) : secondary);
            }
            const auto overlap = floatingOriginalSelection_.intersected(destination);
            if (!overlap.isEmpty()) {
                painter.setClipRegion(overlap);
                // These pixels were lifted from the destination. Replace them
                // directly to retain alpha. On a flat image a keyed source pixel
                // reveals the vacated background, which is the exact key color.
                painter.drawImage(floatingPosition_, layered ? floatingComposite_ : floatingImage_);
                over -= overlap;
            }
        }
        if (!over.isEmpty()) {
            painter.setClipRegion(over);
            painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
            painter.drawImage(floatingPosition_, floatingComposite_);
        }
    }
    if (!document.updatePreview(patch, rect)) {
        cancel();
        fail(tr("The selection preview could not be applied."));
        return;
    }
    emit pixelsChanged({});
    emit changed();
}
