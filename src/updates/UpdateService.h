// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "PortableUpdate.h"
#include <QFutureWatcher>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QSettings>
#include <QTemporaryFile>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
#include <functional>
#include <memory>

class UpdateService : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool automatic READ automatic WRITE setAutomatic NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool skipped READ skipped NOTIFY changed)
    Q_PROPERTY(bool supported READ supported CONSTANT)
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY changed)
    Q_PROPERTY(bool installSupported READ installSupported CONSTANT)
    Q_PROPERTY(bool downloading READ downloading NOTIFY changed)
    Q_PROPERTY(bool readyToLaunch READ readyToLaunch NOTIFY changed)
    Q_PROPERTY(int downloadProgress READ downloadProgress NOTIFY changed)
    Q_PROPERTY(bool canRetryInstall READ canRetryInstall NOTIFY changed)
  public:
    explicit UpdateService(QObject* parent = nullptr);
    UpdateService(QNetworkAccessManager* network, const QString& settingsFile,
                  std::function<qint64()> clock, QObject* parent = nullptr,
                  const QString& portableTestRoot = {});
    ~UpdateService() override;
    bool automatic() const {
        return automatic_;
    }
    bool busy() const {
        return !reply_.isNull() || downloading();
    }
    bool available() const {
        return available_;
    }
    bool skipped() const {
        return available_ && latestVersion_ == skippedVersion_;
    }
    bool supported() const;
    bool installSupported() const {
        return !installRoot_.isEmpty();
    }
    bool downloading() const {
        // The worker may finish before its queued callback publishes the result.
        // Retain operation ownership until that callback releases the download.
        return downloadFile_ || !downloadReply_.isNull() || installer_.isRunning();
    }
    bool readyToLaunch() const {
        return readyToLaunch_;
    }
    bool canRetryInstall() const {
        return installSupported() && !busy() && !readyToLaunch_ && available_ &&
               failedInstallVersion_ == latestVersion_;
    }
    int downloadProgress() const {
        return asset_.size ? int(downloadBytes_ * 100 / asset_.size) : 0;
    }
    QString summary() const;
    QString message() const {
        return message_;
    }
    QString latestVersion() const {
        return latestVersion_;
    }
    void setAutomatic(bool enabled);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void check();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE bool openRelease() const;
    Q_INVOKABLE bool skipVersion();
    Q_INVOKABLE void retryInstall();
    void checkAutomatic();
    static bool newerStable(const QString& tag, const QString& installed, bool* valid);
  signals:
    void changed();
    void updateFound();

  private:
    void request();
    void finish();
    void setMessage(const QString& message);
    void startDownload(const PortableAsset& asset);
    void downloadRequest(const QUrl& url);
    void receiveDownload();
    void finishDownload();
    void installationFailure(const QString& message);
    std::unique_ptr<QSettings> settings_;
    QNetworkAccessManager* network_;
    std::function<qint64()> clock_;
    QPointer<QNetworkReply> reply_;
    QTimer timer_, timeout_;
    QByteArray body_;
    bool automatic_ = false, available_ = false, tooLarge_ = false, timedOut_ = false;
    bool attempted_ = false, verified_ = false;
    qint64 lastAttempt_ = 0, retryAt_ = 0;
    QString latestVersion_, message_, skippedVersion_;
    QString installRoot_;
    QString failedInstallVersion_;
    PortableAsset asset_;
    QPointer<QNetworkReply> downloadReply_;
    std::unique_ptr<QTemporaryFile> downloadFile_;
    QFutureWatcher<PortableStageResult> installer_;
    std::shared_ptr<std::atomic_bool> installCancelled_;
    QTimer downloadTimeout_;
    qint64 downloadBytes_ = 0;
    int redirects_ = 0;
    bool readyToLaunch_ = false, downloadFailed_ = false;
};
