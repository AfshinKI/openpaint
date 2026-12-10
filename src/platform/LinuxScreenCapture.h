// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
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
    explicit LinuxScreenCapture(QObject* parent = nullptr);
    LinuxScreenCapture(QDBusConnection bus, QObject* parent);
    ~LinuxScreenCapture() override;
    void start(bool multiple);
    void cancel();
  signals:
    void captured(QList<openpaint::CaptureFrame> frames);
    void failed(QString message);
    void cancelled();
  private slots:
    void response(uint code, const QVariantMap& results, const QDBusMessage& message);
    void sessionClosed(const QVariantMap&, const QDBusMessage& message);

  private:
    enum class Stage { Idle, Create, Select, Start, Remote, Frames };
    void request(Stage stage, const QString& method, QVariantList args, QVariantMap options);
    void openRemote(const QVariantMap& results);
    void cleanup();
    void fail(const QString& detail);
    void unsubscribeRequest();
    QString path(const QString& type, const QString& token) const;

    QDBusConnection bus_;
    QTimer timeout_;
    Stage stage_ = Stage::Idle;
    QString request_, session_;
    bool multiple_ = false;
    std::shared_ptr<std::atomic_bool> stop_;
};
} // namespace openpaint
