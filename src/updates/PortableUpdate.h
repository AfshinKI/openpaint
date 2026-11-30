// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QUrl>
#include <atomic>
#include <memory>

struct PortableAsset {
    QString version;
    QUrl url;
    QByteArray sha256;
    qint64 size = 0;
    bool valid() const {
        return size > 0 && sha256.size() == 32 && !url.isEmpty();
    }
};
struct PortableStageResult {
    bool ready = false;
    QString error;
};
struct UpdateRuntimeLease {
    bool required = false;
    std::shared_ptr<void> guard;
    bool ready() const {
        return !required || bool(guard);
    }
};
class PortableUpdate {
  public:
    static constexpr qint64 MaxDownload = 512LL * 1024 * 1024;
    static PortableAsset asset(const QJsonObject& release, const QString& version);
    static bool allowedDownloadUrl(const QUrl& url);
    static QString installationRoot();
    static QString runtimeRoot(const QString& executable, QString* slot = nullptr);
    static UpdateRuntimeLease runtimeLease(const QString& executable);
    static bool initializeProcess();
    static bool safeRoot(const QString& root);
    static bool ready(const QString& root, const QString& version);
    static PortableStageResult stage(const QString& archiveFile, const PortableAsset& asset,
                                     const QString& root,
                                     const std::shared_ptr<std::atomic_bool>& cancelled = {});
    static void acknowledgeStartup();
    static bool rollback(const QString& failedSlot, const QString& installation = {});
    static void cleanup(const QString& root);
    static QString failedVersion(const QString& root);
    static bool clearFailure(const QString& root);
};
