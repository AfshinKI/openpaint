// SPDX-License-Identifier: GPL-3.0-or-later
#include "UpdateTestOwnership.h"
#include "updates/PortableUpdate.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QTemporaryDir>
#include <QtTest>
#include <archive.h>
#include <archive_entry.h>

namespace {
void writeFile(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(data), data.size());
}
QByteArray marker(const QString& version) {
    return QJsonDocument(
               QJsonObject{{"schema", 1}, {"version", version}, {"architecture", "x86_64"}})
        .toJson();
}
struct Entry {
    QString path;
    QByteArray data;
    QString link;
    int type = AE_IFREG;
};
PortableAsset bundle(const QString& destination, const QList<Entry>& extra = {},
                     bool markerOnly = false) {
    const QString version = "3.1.0", prefix = "OpenPaint-3.1.0-linux-x86_64/";
    QList<Entry> entries{{"openpaint-portable.json", marker(version), {}, AE_IFREG}};
    if (!markerOnly)
        entries.append({"usr/bin/openpaint", "#!/bin/sh\nexit 0\n", {}, AE_IFREG});
    entries.append(extra);
    auto* output = archive_write_new();
    archive_write_add_filter_gzip(output);
    archive_write_set_format_pax_restricted(output);
    if (archive_write_open_filename(output, QFile::encodeName(destination).constData()) !=
        ARCHIVE_OK) {
        archive_write_free(output);
        return {};
    }
    for (const auto& item : entries) {
        auto* entry = archive_entry_new();
        archive_entry_set_pathname(entry, (prefix + item.path).toUtf8().constData());
        archive_entry_set_filetype(entry, item.type);
        archive_entry_set_perm(entry, item.path == "usr/bin/openpaint" ? 0755 : 0644);
        archive_entry_set_size(entry, item.type == AE_IFREG ? item.data.size() : 0);
        if (item.type == AE_IFLNK)
            archive_entry_set_symlink(entry, item.link.toUtf8().constData());
        archive_write_header(output, entry);
        if (item.type == AE_IFREG)
            archive_write_data(output, item.data.constData(), item.data.size());
        archive_entry_free(entry);
    }
    archive_write_close(output);
    archive_write_free(output);
    QFile file(destination);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const auto data = file.readAll();
    return {version,
            QUrl("https://github.com/AfshinKI/openpaint/releases/download/v3.1.0/"
                 "OpenPaint-3.1.0-linux-x86_64.tar.gz"),
            QCryptographicHash::hash(data, QCryptographicHash::Sha256), data.size()};
}
QByteArray read(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
} // namespace
class PortableUpdatesTest : public QObject {
    Q_OBJECT
    std::unique_ptr<ScopedUpdateTestOwner> owner_;
  private slots:
    void init() {
        owner_ = std::make_unique<ScopedUpdateTestOwner>();
        QVERIFY(owner_->valid());
    }
    void cleanup() {
        owner_.reset();
    }
    void initTestCase() {
#ifndef Q_OS_LINUX
        QSKIP("The portable automatic installer is a Linux backend.");
#endif
    }
    void rejectsBaselineDowngrade() {
        QTemporaryDir root, downloads;
        const auto path = downloads.filePath("candidate.tar.gz");
        const auto asset = bundle(path);
        for (const auto version : {QString("3.1.0"), QString("3.2.0"), QString("invalid")}) {
            writeFile(root.filePath("openpaint-portable.json"), marker(version));
            const auto result = PortableUpdate::stage(path, asset, root.path());
            QVERIFY(!result.ready);
            if (version != "invalid")
                QVERIFY(result.error.contains("baseline"));
            QVERIFY(!QFile::exists(root.filePath(".openpaint-updates/current")));
        }
    }
    void directRuntimeLeaseProtectsSupersededSlot() {
        QTemporaryDir root;
        writeFile(root.filePath("openpaint-portable.json"), marker("3.0.0"));
        const QString slot("v3.1.0-aaaaaaaaaaaaaaaa");
        const auto directory = root.filePath(".openpaint-updates");
        const auto executable = directory + '/' + slot + "/usr/bin/openpaint";
        writeFile(executable, "synthetic runtime");
        writeFile(directory + "/current", "v3.3.0-bbbbbbbbbbbbbbbb\n");
        writeFile(directory + "/previous", "v3.2.0-cccccccccccccccc\n");
        QCOMPARE(PortableUpdate::runtimeRoot(executable), root.path());
        auto lease = PortableUpdate::runtimeLease(executable);
        QVERIFY(lease.required);
        QVERIFY(lease.ready());
        PortableUpdate::cleanup(root.path());
        QVERIFY(QFile::exists(executable));
        lease.guard.reset();
        PortableUpdate::cleanup(root.path());
        QVERIFY(!QFile::exists(executable));
    }
    void metadataAndRedirects() {
        const QString version = "3.1.0", name = "OpenPaint-3.1.0-linux-x86_64.tar.gz";
        QJsonObject asset{
            {"name", name},
            {"size", 100},
            {"state", "uploaded"},
            {"digest", "sha256:" + QString(64, 'a')},
            {"browser_download_url",
             "https://github.com/AfshinKI/openpaint/releases/download/v3.1.0/" + name}};
        const auto parsed = PortableUpdate::asset({{"assets", QJsonArray{asset}}}, version);
        QVERIFY(parsed.valid());
        QCOMPARE(parsed.size, 100);
        QCOMPARE(parsed.sha256, QByteArray(32, char(0xaa)));
        for (const auto field : {"name", "size", "digest", "state", "browser_download_url"}) {
            auto invalid = asset;
            invalid.remove(field);
            QVERIFY(!PortableUpdate::asset({{"assets", QJsonArray{invalid}}}, version).valid());
        }
        QVERIFY(!PortableUpdate::asset({{"assets", QJsonArray{asset, asset}}}, version).valid());
        asset["size"] = double(PortableUpdate::MaxDownload + 1);
        QVERIFY(!PortableUpdate::asset({{"assets", QJsonArray{asset}}}, version).valid());
        asset["size"] = 1.5;
        QVERIFY(!PortableUpdate::asset({{"assets", QJsonArray{asset}}}, version).valid());
        for (const auto url : {"http://github.com/file", "https://github.com.evil.invalid/file",
                               "https://example.invalid/file",
                               "https://user"
                               "@github.com/file",
                               "https://github.com:444/file", "https://github.com/file#fragment"})
            QVERIFY(!PortableUpdate::allowedDownloadUrl(QUrl(QString::fromLatin1(url))));
        QVERIFY(PortableUpdate::allowedDownloadUrl(
            QUrl("https://release-assets.githubusercontent.com/path?token=bounded")));
    }
    void stagesPreservesOriginalAndRollsBack() {
        QTemporaryDir root, downloads;
        writeFile(root.filePath("openpaint-portable.json"), marker("3.0.0"));
        writeFile(root.filePath("usr/bin/openpaint"), "original");
        const auto file = downloads.filePath("update.tar.gz");
        const auto asset = bundle(file, {{"usr/lib/real.so", "library", {}, AE_IFREG},
                                         {"usr/lib/linked.so", {}, "real.so", AE_IFLNK}});
        const auto result = PortableUpdate::stage(file, asset, root.path());
        QVERIFY2(result.ready, qPrintable(result.error));
        QVERIFY(PortableUpdate::ready(root.path(), "3.1.0"));
        QCOMPARE(read(root.filePath("usr/bin/openpaint")), QByteArray("original"));
        const auto slot =
            QString::fromLatin1(read(root.filePath(".openpaint-updates/current"))).trimmed();
        QCOMPARE(read(root.filePath(".openpaint-updates/" + slot + "/usr/lib/linked.so")),
                 QByteArray("library"));
        QVERIFY(!PortableUpdate::rollback("v3.2.0-0123456789abcdef", root.path()));
        QVERIFY(PortableUpdate::rollback(slot, root.path()));
        QVERIFY(!PortableUpdate::ready(root.path(), "3.1.0"));
        QCOMPARE(PortableUpdate::failedVersion(root.path()), QString("3.1.0"));
        QVERIFY(PortableUpdate::clearFailure(root.path()));
        QVERIFY(PortableUpdate::failedVersion(root.path()).isEmpty());
        QCOMPARE(read(root.filePath("usr/bin/openpaint")), QByteArray("original"));
    }
    void unsafeArchives_data() {
        QTest::addColumn<QString>("kind");
        for (const auto kind : {"traversal", "absolute-link", "escape-link", "reserved-lease",
                                "duplicate", "device", "incomplete", "missing-executable"})
            QTest::newRow(kind) << QString::fromLatin1(kind);
    }
    void unsafeArchives() {
        QFETCH(QString, kind);
        QTemporaryDir root, downloads;
        writeFile(root.filePath("openpaint-portable.json"), marker("3.0.0"));
        const auto file = downloads.filePath("update.tar.gz");
        QList<Entry> extra;
        if (kind == "traversal")
            extra.append({"../outside", "bad", {}, AE_IFREG});
        if (kind == "absolute-link")
            extra.append({"usr/lib/link", {}, "/etc/passwd", AE_IFLNK});
        if (kind == "escape-link")
            extra.append({"usr/lib/link", {}, "../../../outside", AE_IFLNK});
        if (kind == "reserved-lease")
            extra.append({".use.lock", {}, "usr/bin/openpaint", AE_IFLNK});
        if (kind == "duplicate")
            extra.append({"usr/bin/openpaint", "bad", {}, AE_IFREG});
        if (kind == "device")
            extra.append({"usr/device", {}, {}, AE_IFCHR});
        auto asset = bundle(file, extra, kind == "missing-executable");
        if (kind == "incomplete") {
            writeFile(file, "not an archive");
            asset.size = 14;
            asset.sha256 = QCryptographicHash::hash("not an archive", QCryptographicHash::Sha256);
        }
        const auto result = PortableUpdate::stage(file, asset, root.path());
        QVERIFY2(!result.ready, qPrintable(kind));
        QVERIFY(!QFile::exists(root.filePath(".openpaint-updates/current")));
        QCOMPARE(
            QDir(root.filePath(".openpaint-updates")).entryList({"staging-*"}, QDir::Dirs).size(),
            0);
    }
    void checksumSizeCancellationAndLock() {
        QTemporaryDir root, downloads;
        writeFile(root.filePath("openpaint-portable.json"), marker("3.0.0"));
        const auto file = downloads.filePath("update.tar.gz");
        const auto asset = bundle(file);
        auto bad = asset;
        bad.sha256[0] ^= 1;
        QVERIFY(!PortableUpdate::stage(file, bad, root.path()).ready);
        bad = asset;
        ++bad.size;
        QVERIFY(!PortableUpdate::stage(file, bad, root.path()).ready);
        QVERIFY(!PortableUpdate::stage(file, asset, root.path(),
                                       std::make_shared<std::atomic_bool>(true))
                     .ready);
        QLockFile lock(root.filePath(".openpaint-updates/install.lock"));
        QVERIFY(lock.tryLock());
        QVERIFY(!PortableUpdate::stage(file, asset, root.path()).ready);
        QVERIFY(!QFile::exists(root.filePath(".openpaint-updates/current")));
    }
    void unsafeInstallation() {
        QTemporaryDir root;
        QVERIFY(!PortableUpdate::safeRoot(root.path()));
        writeFile(root.filePath("openpaint-portable.json"), marker("3.0.0"));
        QVERIFY(PortableUpdate::safeRoot(root.path()));
        QVERIFY(QFile::setPermissions(root.path(), QFile::ReadOwner | QFile::WriteOwner |
                                                       QFile::ExeOwner | QFile::WriteOther));
        QVERIFY(!PortableUpdate::safeRoot(root.path()));
    }
};
QTEST_GUILESS_MAIN(PortableUpdatesTest)
#include "tst_portableupdates.moc"
