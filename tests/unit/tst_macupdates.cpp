// SPDX-License-Identifier: GPL-3.0-or-later
#include "updates/MacUpdate.h"
#include <QJsonArray>
#include <QtTest>

class MacUpdatesTest : public QObject {
    Q_OBJECT
  private slots:
    void exactAssets() {
        QJsonObject item{{"name", "OpenPaint-3.1.0-macos-arm64-update.zip"},
                         {"browser_download_url",
                          "https://github.com/AfshinKI/openpaint/releases/download/"
                          "v3.1.0/OpenPaint-3.1.0-macos-arm64-update.zip"},
                         {"size", 1024},
                         {"state", "uploaded"},
                         {"digest", "sha256:" + QString(64, 'a')}};
        QVERIFY(MacUpdate::asset({{"assets", QJsonArray{item}}}, "3.1.0").valid());
        QVERIFY(!MacUpdate::asset({{"assets", QJsonArray{item, item}}}, "3.1.0").valid());
        QVERIFY(!MacUpdate::asset({{"assets", QJsonArray{item}}}, "3.1.1").valid());
        QVERIFY(!MacUpdate::asset({{"assets", QJsonArray{item}}}, "3.1.0-rc.1").valid());
        item["size"] = double(PortableUpdate::MaxDownload) + 1;
        QVERIFY(!MacUpdate::asset({{"assets", QJsonArray{item}}}, "3.1.0").valid());
        item["size"] = 1024;
        item["browser_download_url"] = "https://example.com/update.zip";
        QVERIFY(!MacUpdate::asset({{"assets", QJsonArray{item}}}, "3.1.0").valid());
    }
};
QTEST_GUILESS_MAIN(MacUpdatesTest)
#include "tst_macupdates.moc"
