// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/Editor.h"
#include <QObject>
#include <QRectF>
#include <qqmlregistration.h>
class QPrinter;
class PrintService : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
  public:
    explicit PrintService(QObject* parent = nullptr) : QObject(parent) {}
    bool active() const {
        return active_;
    }
    Q_INVOKABLE void printImage(Editor* editor, bool preview = false);
    static QRectF fittedRect(const QSize& imageSize, const QRectF& page);
    static bool paintSnapshot(QPrinter* printer, const QImage& snapshot);
  signals:
    void activeChanged();
    void error(const QString& message);

  private:
    bool active_ = false;
};
