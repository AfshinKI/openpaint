// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "platform/PipeWireFrame.h"
#include "platform/ScreenCapture.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QObject>
#include <QTimer>
#include <atomic>
#include <memory>
#include <optional>

namespace openpaint {
CaptureFrame resolvePortalMonitor(const QList<CaptureFrame>& outputs,
                                  std::optional<QPoint> position, std::optional<QSize> logicalSize);
class LinuxScreenCapture : public QObject {
    Q_OBJECT
  public:
    using FrameReader = decltype(&readPortalFrames);
    explicit LinuxScreenCapture(QObject* parent = nullptr);
    LinuxScreenCapture(QDBusConnection bus, QObject* parent,
                       FrameReader readFrames = readPortalFrames);
    ~LinuxScreenCapture() override;
    void start(bool multiple);
    void startMonitorPreviews();
    void captureMonitor(const CaptureFrame& monitor);
    void cancel();
  signals:
    void captured(QList<openpaint::CaptureFrame> frames);
    void previewsReady(QList<openpaint::CaptureFrame> previews);
    void failed(QString message);
    void cancelled();
  private slots:
    void response(uint code, const QVariantMap& results, const QDBusMessage& message);
    void sessionClosed(const QVariantMap&, const QDBusMessage& message);

  private:
    enum class Stage { Idle, Create, Select, Start, Remote, Frames, ChoosingMonitor };
    void begin(bool multiple, bool previews);
    void request(Stage stage, const QString& method, QVariantList args, QVariantMap options);
    void openRemote(QList<PortalMonitor> monitors);
    void cleanup();
    void fail(const QString& detail);
    void unsubscribeRequest();
    QString path(const QString& type, const QString& token) const;

    QDBusConnection bus_;
    FrameReader readFrames_;
    QTimer timeout_;
    Stage stage_ = Stage::Idle;
    QString request_, session_;
    bool multiple_ = false;
    bool previews_ = false;
    QList<PortalMonitor> approved_;
    std::shared_ptr<std::atomic_bool> stop_;
};
} // namespace openpaint
