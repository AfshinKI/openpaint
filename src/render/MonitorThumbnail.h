// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QImage>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QtQml/qqmlregistration.h>

class MonitorThumbnail : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QObject* source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(int monitorIndex READ monitorIndex WRITE setMonitorIndex NOTIFY monitorIndexChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
  public:
    using QQuickPaintedItem::QQuickPaintedItem;
    QObject* source() const {
        return source_;
    }
    int monitorIndex() const {
        return monitorIndex_;
    }
    bool ready() const {
        return !image_.isNull();
    }
    void setSource(QObject* source);
    void setMonitorIndex(int index);
    void paint(QPainter* painter) override;

  signals:
    void sourceChanged();
    void monitorIndexChanged();
    void readyChanged();

  private slots:
    void refresh();

  private:
    QPointer<QObject> source_;
    int monitorIndex_ = -1;
    QImage image_;
};
