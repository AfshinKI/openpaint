// SPDX-License-Identifier: GPL-3.0-or-later
#include "CapturePreview.h"
#include <QPainter>
void CapturePreview::setController(ScreenshotController* controller) {
    if (controller_ == controller)
        return;
    if (controller_)
        disconnect(controller_, nullptr, this, nullptr);
    controller_ = controller;
    if (controller_) {
        connect(controller_, &ScreenshotController::framesChanged, this, &CapturePreview::refresh);
        connect(controller_, &QObject::destroyed, this, &CapturePreview::refresh);
    }
    refresh();
    emit controllerChanged();
}
void CapturePreview::refresh() {
    frames_ = controller_ ? controller_->frames() : QList<openpaint::CaptureFrame>();
    bounds_ = openpaint::captureBounds(frames_);
    update();
}
void CapturePreview::paint(QPainter* painter) {
    if (bounds_.isEmpty())
        return;
    painter->save();
    painter->scale(width() / bounds_.width(), height() / bounds_.height());
    painter->translate(-bounds_.topLeft());
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    for (const auto& frame : frames_)
        painter->drawImage(frame.geometry, frame.pixels, frame.pixels.rect());
    painter->restore();
}
