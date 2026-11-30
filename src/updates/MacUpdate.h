// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "PortableUpdate.h"

class MacUpdate {
  public:
    static PortableAsset asset(const QJsonObject& release, const QString& version);
    static bool safeRoot(const QString& root);
    static QString installationRoot();
    static bool initializeProcess();
    static bool ready(const QString& root, const QString& version);
    static PortableStageResult stage(const QString& archiveFile, const PortableAsset& asset,
                                     const QString& root,
                                     const std::shared_ptr<std::atomic_bool>& cancelled = {});
    static void acknowledgeStartup();
    static QString failedVersion(const QString& root);
    static bool clearFailure(const QString& root);
};
