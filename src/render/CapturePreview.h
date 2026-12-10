// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "platform/ScreenshotController.h"
#include <QQuickPaintedItem>

class CapturePreview : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(ScreenshotController* controller READ controller WRITE setController NOTIFY
                   controllerChanged)
  public:
    using QQuickPaintedItem::QQuickPaintedItem;
    ScreenshotController* controller() const {
        return controller_;
    }
    void setController(ScreenshotController* controller);
    void paint(QPainter* painter) override;
  signals:
    void controllerChanged();

  private:
    void refresh();
    QPointer<ScreenshotController> controller_;
    QList<openpaint::CaptureFrame> frames_;
    QRect bounds_;
};
