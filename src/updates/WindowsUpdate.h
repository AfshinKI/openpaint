// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "PortableUpdate.h"
class WindowsUpdate {
  public:
    static PortableAsset asset(const QJsonObject& release, const QString& version);
    static QString installationRoot();
    static QString runtimeRoot(const QString& executable, QString* slot = nullptr);
    static UpdateRuntimeLease runtimeLease(const QString& executable);
    static bool safeRoot(const QString& root);
    static bool ready(const QString& root, const QString& version);
    static PortableStageResult stage(const QString& archiveFile, const PortableAsset& asset,
                                     const QString& root,
                                     const std::shared_ptr<std::atomic_bool>& cancelled = {});
    static bool initializeProcess();
    static void acknowledgeStartup();
    static QString failedVersion(const QString& root);
    static bool clearFailure(const QString& root);
    static void cleanup(const QString& root);
};
