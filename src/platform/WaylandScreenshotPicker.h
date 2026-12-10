// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "platform/ScreenCapture.h"
#include "platform/ScreenshotController.h"
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

// The native editor owns desktop capture. Only downsized monitor previews and picker controls
// travel through its private pipes.
class WaylandScreenshotPicker : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QVariantList monitorPreviews READ monitorPreviews NOTIFY monitorPreviewsChanged)
  public:
    explicit WaylandScreenshotPicker(QObject* parent = nullptr);
    WaylandScreenshotPicker(QString helperProgram, QObject* parent);
    ~WaylandScreenshotPicker() override;
    bool available() const;
    QVariantList monitorPreviews() const {
        return previews_;
    }
    Q_INVOKABLE void requestMonitorPreviews();
    Q_INVOKABLE void clearMonitorPreviews();
    Q_INVOKABLE void sendMonitorPreviews(ScreenshotController* controller);
    Q_INVOKABLE void prepare();
    Q_INVOKABLE bool start(int activeMonitor, int mode, int destination, bool copy, int delayIndex,
                           bool desktopBlurAvailable);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE QVariantMap initializeHelper();
    Q_INVOKABLE void finishHelper(int mode, int destination, bool copy, QRect region,
                                  int monitorIndex, int delayIndex, bool copyCanvasOverride);
    Q_INVOKABLE void cancelHelper();
    static QList<int> matchOutputs(const QList<openpaint::CaptureFrame>& nativeLayout,
                                   const QList<openpaint::CaptureFrame>& pickerLayout);
  signals:
    void previewsRequested();
    void previewsCleared();
    void monitorPreviewsChanged();
    void selected(int mode, int destination, bool copy, QRect region, int monitorIndex,
                  int delayIndex, bool copyCanvasOverride);
    void cancelled();
    void unavailable();
    void failed(const QString& message);

  private:
    QProcess* launchHelper();
    void processReply(QProcess* process, int code, QProcess::ExitStatus status);
    void readPickerMessages(QProcess* child);
    void readPreviewMessage();
    QProcess* process_ = nullptr;
    QString helperProgram_;
    bool preparing_ = false;
    QJsonObject finalReply_;
    QByteArray previewInput_;
    QVariantList previews_;
    int previewId_ = 0;
    QList<openpaint::CaptureFrame> nativeLayout_;
    QList<int> childToNative_;
};
