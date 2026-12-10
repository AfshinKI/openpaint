// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "platform/ScreenCapture.h"
#include <QObject>
#include <QProcess>
#include <QRect>
#include <QtQml/qqmlregistration.h>

struct wl_registry;

class WaylandRegionChooser : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)

  public:
    explicit WaylandRegionChooser(QObject* parent = nullptr);
    ~WaylandRegionChooser() override;
    bool available() const {
        return layerShell_ != 0;
    }
    Q_INVOKABLE void select();
    Q_INVOKABLE void cancel();
    static QRect parseRegion(const QByteArray& output,
                             const QList<openpaint::CaptureFrame>& layout);

  signals:
    void availableChanged();
    void selected(QRect region);
    void failed();

  private:
    QProcess process_;
    QString executable_;
    wl_registry* registry_ = nullptr;
    quint32 layerShell_ = 0;
    bool pending_ = false;
};
