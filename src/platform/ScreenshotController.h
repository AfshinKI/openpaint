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
class QScreen;

class ScreenshotController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QRect desktopBounds READ desktopBounds NOTIFY layoutChanged)
    Q_PROPERTY(QVariantList monitors READ monitors NOTIFY layoutChanged)
    Q_PROPERTY(QVariantList monitorPreviews READ monitorPreviews NOTIFY monitorPreviewsChanged)
  public:
    enum Mode { Area, Monitor, All };
    Q_ENUM(Mode)
    enum Destination { Canvas, NewLayer, ClipboardOnly };
    Q_ENUM(Destination)
    explicit ScreenshotController(QObject* parent = nullptr);
    QRect desktopBounds() const {
        return openpaint::captureBounds(layout_);
    }
    QVariantList monitors() const;
    QVariantList monitorPreviews() const {
        return previews_;
    }
    Q_INVOKABLE void requestMonitorPreviews();
    Q_INVOKABLE void clearMonitorPreviews();
    using DesktopGrabber = std::function<QList<openpaint::CaptureFrame>(QString*)>;
    void setDesktopGrabber(DesktopGrabber grabber, QList<openpaint::CaptureFrame> layout = {});
    Q_INVOKABLE void refreshScreens();
    Q_INVOKABLE void capture(Editor* editor, QPoint origin, int mode, int destination,
                             bool copyToClipboard, QRect region, int monitorIndex);
    Q_INVOKABLE void cancel();
  signals:
    void layoutChanged();
    void monitorPreviewsChanged();
    void clipboardFocusNeeded();
    void finished(bool layerAdded);
    void cancelled();
    void failed(const QString& message);

  private:
    void watchScreen(QScreen* screen);
    void loadMonitorPreviews();
    void publishPreviews(QList<openpaint::CaptureFrame> frames);
#ifdef Q_OS_LINUX
    void openPortal();
    void closePortal();
#endif
    void grab();
    void receive(QList<openpaint::CaptureFrame> frames);
    void deliver(const QImage& pixels);
    void resumeClipboard();
    void fail(const QString& message);
    void reset();
    QTimer delay_;
    QTimer previewTimer_;
    QVariantList previews_;
    QList<openpaint::CaptureFrame> previewSources_;
    DesktopGrabber grabber_;
    QList<openpaint::CaptureFrame> layout_;
    QList<int> requestedScreens_;
    QRect region_;
    QPointer<Editor> editor_;
    QPoint origin_;
    quint64 revision_ = 0;
    int layer_ = -1;
    Destination destination_ = Canvas;
    bool copy_ = false;
    bool active_ = false;
    QImage pendingClipboard_;
#ifdef Q_OS_LINUX
    openpaint::LinuxScreenCapture* portal_ = nullptr;
    openpaint::CaptureFrame approvedMonitor_;
#endif
};
