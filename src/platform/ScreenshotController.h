// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/Editor.h"
#include "platform/ScreenCapture.h"
#include <QPointer>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
#include <functional>

namespace openpaint {
class LinuxScreenCapture;
}

class ScreenshotController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QRect desktopBounds READ desktopBounds NOTIFY framesChanged)
    Q_PROPERTY(QVariantList monitors READ monitors NOTIFY framesChanged)
  public:
    enum Mode { Area, Monitor, All };
    Q_ENUM(Mode)
    enum Destination { Canvas, NewLayer, ClipboardOnly };
    Q_ENUM(Destination)
    explicit ScreenshotController(QObject* parent = nullptr);
    QRect desktopBounds() const {
        return openpaint::captureBounds(frames_);
    }
    QVariantList monitors() const;
    const QList<openpaint::CaptureFrame>& frames() const {
        return frames_;
    }
    using DesktopGrabber = std::function<QList<openpaint::CaptureFrame>(QString*)>;
    void setDesktopGrabber(DesktopGrabber grabber) {
        grabber_ = std::move(grabber);
    }
    Q_INVOKABLE void capture(Editor* editor, QPoint origin, int mode, int destination,
                             int delaySeconds);
    Q_INVOKABLE void acceptRegion(QRect region);
    Q_INVOKABLE void acceptMonitor(int index);
    Q_INVOKABLE void cancel();
  signals:
    void framesChanged();
    void selectionReady();
    void clipboardFocusNeeded();
    void finished(bool layerAdded);
    void cancelled();
    void failed(const QString& message);

  private:
    void grab();
    void receive(QList<openpaint::CaptureFrame> frames);
    void deliver(const QImage& pixels);
    void resumeClipboard();
    void fail(const QString& message);
    void reset();
    QTimer delay_;
    DesktopGrabber grabber_;
    QPointer<Editor> editor_;
    QPoint origin_;
    quint64 revision_ = 0;
    int layer_ = -1;
    Mode mode_ = Area;
    Destination destination_ = Canvas;
    bool active_ = false;
    QList<openpaint::CaptureFrame> frames_;
    QImage pendingClipboard_;
#ifdef Q_OS_LINUX
    openpaint::LinuxScreenCapture* portal_ = nullptr;
#endif
};
