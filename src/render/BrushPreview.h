// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QQuickPaintedItem>
#include <QtQml/qqmlregistration.h>
class BrushPreview : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int style MEMBER style NOTIFY changed)
    Q_PROPERTY(QColor color MEMBER color NOTIFY changed)
    Q_PROPERTY(int tipSize MEMBER tipSize NOTIFY changed)
    Q_PROPERTY(int strokeOpacity MEMBER strokeOpacity NOTIFY changed)
    Q_PROPERTY(int hardness MEMBER hardness NOTIFY changed)
    Q_PROPERTY(int spacing MEMBER spacing NOTIFY changed)
    Q_PROPERTY(int flow MEMBER flow NOTIFY changed)
    Q_PROPERTY(int stabilization MEMBER stabilization NOTIFY changed)
  public:
    explicit BrushPreview(QQuickItem* parent = nullptr);
    void paint(QPainter* painter) override;
    int style = 0;
    QColor color = Qt::black;
    int tipSize = 14, strokeOpacity = 100, hardness = 100, spacing = 15, flow = 100,
        stabilization = 0;
  signals:
    void changed();
};
