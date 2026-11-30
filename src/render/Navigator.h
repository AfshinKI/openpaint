// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "CanvasItem.h"
#include <QQuickPaintedItem>
class Navigator : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(CanvasItem* canvas READ canvas WRITE setCanvas NOTIFY canvasChanged)
  public:
    explicit Navigator(QQuickItem* parent = nullptr);
    CanvasItem* canvas() const {
        return canvas_;
    }
    void setCanvas(CanvasItem* canvas);
    void paint(QPainter* painter) override;
  signals:
    void canvasChanged();

  protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

  private:
    QRectF imageRect() const;
    void observeEditor();
    void navigate(QPointF position);
    QPointer<CanvasItem> canvas_;
    QPointer<Editor> observedEditor_;
};
