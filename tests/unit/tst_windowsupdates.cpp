// SPDX-License-Identifier: GPL-3.0-or-later
#include "UpdateTestOwnership.h"
#include "updates/WindowsUpdate.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>
#include <archive.h>
#include <archive_entry.h>
#ifdef Q_OS_WIN
#include <aclapi.h>
#else
#include <sys/file.h>
#endif
namespace {
#ifdef Q_OS_WIN
bool addWriteGrant(const QString& path, WELL_KNOWN_SID_TYPE identity, DWORD inheritance) {
    BYTE sid[SECURITY_MAX_SID_SIZE];
    DWORD bytes = sizeof(sid);
    if (!CreateWellKnownSid(identity, nullptr, sid, &bytes))
        return false;
    auto native = QDir::toNativeSeparators(path).toStdWString();
    PACL oldAcl = nullptr, newAcl = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (GetNamedSecurityInfoW(native.data(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr,
                              nullptr, &oldAcl, nullptr, &descriptor) != ERROR_SUCCESS)
        return false;
    EXPLICIT_ACCESSW access{};
    access.grfAccessPermissions = FILE_GENERIC_WRITE;
    access.grfAccessMode = GRANT_ACCESS;
    access.grfInheritance = inheritance;
    access.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    access.Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    access.Trustee.ptstrName = reinterpret_cast<LPWSTR>(sid);
    const auto result = SetEntriesInAclW(1, &access, oldAcl, &newAcl);
    bool applied =
        result == ERROR_SUCCESS &&
        SetNamedSecurityInfoW(native.data(), SE_FILE_OBJECT,
                              DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                              nullptr, nullptr, newAcl, nullptr) == ERROR_SUCCESS;
    if (newAcl)
        LocalFree(newAcl);
    LocalFree(descriptor);
    return applied;
}
#endif
QString rootPath(const QTemporaryDir& root) {
    return QFileInfo(root.path()).canonicalFilePath();
}
void write(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(data), data.size());
}
QByteArray read(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
QByteArray marker(const QString& version) {
    return QJsonDocument(QJsonObject{{"schema", 1},
                                     {"version", version},
                                     {"platform", "windows"},
                                     {"architecture", "x64"}})
        .toJson();
}
struct Entry {
    QString name;
    QByteArray data;
    QString link;
};
PortableAsset zip(const QString& path, const QList<Entry>& extra = {}, bool executable = true) {
    QList<Entry> items{{"openpaint-portable.json", marker("3.1.0"), {}}};
    if (executable)
        items.append(Entry{"app/openpaint.exe", "MZ synthetic fixture", {}});
    items.append(extra);
    auto* writer = archive_write_new();
    archive_write_set_format_zip(writer);
#ifdef Q_OS_WIN
    const auto status = archive_write_open_filename_w(writer, path.toStdWString().c_str());
#else
    const auto status = archive_write_open_filename(writer, QFile::encodeName(path).constData());
#endif
    if (status != ARCHIVE_OK) {
        archive_write_free(writer);
        return {};
    }
    for (const auto& item : items) {
        auto* entry = archive_entry_new();
        archive_entry_set_pathname(
            entry, ("OpenPaint-3.1.0-windows-x64/" + item.name).toUtf8().constData());
        archive_entry_set_filetype(entry, item.link.isEmpty() ? AE_IFREG : AE_IFLNK);
        archive_entry_set_perm(entry, 0644);
        archive_entry_set_size(entry, item.link.isEmpty() ? item.data.size() : 0);
        if (!item.link.isEmpty())
            archive_entry_set_symlink(entry, item.link.toUtf8().constData());
        archive_write_header(writer, entry);
        if (item.link.isEmpty())
            archive_write_data(writer, item.data.constData(), item.data.size());
        archive_entry_free(entry);
    }
    archive_write_close(writer);
    archive_write_free(writer);
    const auto data = read(path);
    return {"3.1.0",
            QUrl("https://github.com/AfshinKI/openpaint/releases/download/v3.1.0/"
                 "OpenPaint-3.1.0-windows-x64-portable.zip"),
            QCryptographicHash::hash(data, QCryptographicHash::Sha256), data.size()};
}
} // namespace
class WindowsUpdatesTest : public QObject {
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
    void inheritableWritePermissions() {
#ifdef Q_OS_WIN
        for (const auto identity : {WinWorldSid, WinBuiltinUsersSid, WinCreatorOwnerSid}) {
            QTemporaryDir root, downloads;
            write(root.filePath("openpaint-portable.json"), marker("3.0.0"));
            QVERIFY(WindowsUpdate::safeRoot(rootPath(root)));
            QVERIFY(addWriteGrant(rootPath(root), identity,
                                  OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE | INHERIT_ONLY_ACE));
            QCOMPARE(WindowsUpdate::safeRoot(rootPath(root)), identity == WinCreatorOwnerSid);
            const auto path = downloads.filePath("candidate.zip");
            const auto asset = zip(path);
            const auto result = WindowsUpdate::stage(path, asset, rootPath(root));
            if (identity == WinCreatorOwnerSid)
                QVERIFY2(result.ready, qPrintable(result.error));
            QCOMPARE(result.ready, identity == WinCreatorOwnerSid);
        }
#else
        QSKIP("Windows inheritable ACL policy is validated on Windows.");
#endif
    }
    void rejectsExplicitStateWritePermissions() {
#ifdef Q_OS_WIN
        for (const bool directoryGrant : {true, false}) {
            QTemporaryDir root, downloads;
            write(root.filePath("openpaint-portable.json"), marker("3.0.0"));
            const auto directory = root.filePath(".openpaint-updates");
            write(directory + "/current", "\n");
            QVERIFY(addWriteGrant(directoryGrant ? directory : directory + "/current", WinWorldSid,
                                  NO_INHERITANCE));
            QVERIFY(WindowsUpdate::safeRoot(rootPath(root)));
            const auto path = downloads.filePath("candidate.zip");
            const auto asset = zip(path);
            const auto result = WindowsUpdate::stage(path, asset, rootPath(root));
            QVERIFY(!result.ready);
            QVERIFY(result.error.contains("safe update directory"));
            QCOMPARE(read(directory + "/current"), QByteArray("\n"));
        }
#else
        QSKIP("Windows state ACL policy is validated on Windows.");
#endif
    }
    void rejectsBaselineDowngrade() {
        QTemporaryDir root, downloads;
        const auto path = downloads.filePath("candidate.zip");
        const auto asset = zip(path);
        for (const auto version : {QString("3.1.0"), QString("3.2.0"), QString("invalid")}) {
            write(root.filePath("openpaint-portable.json"), marker(version));
            const auto result = WindowsUpdate::stage(path, asset, rootPath(root));
            QVERIFY(!result.ready);
            if (version != "invalid")
                QVERIFY(result.error.contains("baseline"));
            QVERIFY(!QFile::exists(root.filePath(".openpaint-updates/current")));
        }
    }
    void directRuntimeLeaseProtectsSupersededSlot() {
        QTemporaryDir root;
        write(root.filePath("openpaint-portable.json"), marker("3.0.0"));
        const QString slot("v3.1.0-aaaaaaaaaaaaaaaa");
        const auto directory = root.filePath(".openpaint-updates");
        const auto executable = directory + '/' + slot + "/app/openpaint.exe";
        write(executable, "synthetic runtime");
        write(directory + "/current", "v3.3.0-bbbbbbbbbbbbbbbb\n");
        write(directory + "/previous", "v3.2.0-cccccccccccccccc\n");
        QCOMPARE(WindowsUpdate::runtimeRoot(executable), rootPath(root));
        auto lease = WindowsUpdate::runtimeLease(executable);
        QVERIFY(lease.required);
        QVERIFY(lease.ready());
        WindowsUpdate::cleanup(rootPath(root));
        QVERIFY(QFile::exists(executable));
        lease.guard.reset();
        WindowsUpdate::cleanup(rootPath(root));
        QVERIFY(!QFile::exists(executable));
    }
    void assetSelection() {
        const QString name("OpenPaint-3.1.0-windows-x64-portable.zip");
        QJsonObject item{
            {"name", name},
            {"size", 100},
            {"state", "uploaded"},
            {"digest", "sha256:" + QString(64, 'b')},
            {"browser_download_url",
             "https://github.com/AfshinKI/openpaint/releases/download/v3.1.0/" + name}};
        QVERIFY(WindowsUpdate::asset({{"assets", QJsonArray{item}}}, "3.1.0").valid());
        QVERIFY(!WindowsUpdate::asset({{"assets", QJsonArray{item}}}, "3.2.0").valid());
        QVERIFY(!WindowsUpdate::asset({{"assets", QJsonArray{item, item}}}, "3.1.0").valid());
        item["digest"] = "sha256:bad";
        QVERIFY(!WindowsUpdate::asset({{"assets", QJsonArray{item}}}, "3.1.0").valid());
        item["digest"] = "sha256:" + QString(64, 'b');
        item["browser_download_url"] = "https://example.invalid/file.zip";
        QVERIFY(!WindowsUpdate::asset({{"assets", QJsonArray{item}}}, "3.1.0").valid());
    }
    void stageKeepsBaselineAndRejectsCorruption() {
        QTemporaryDir root, downloads;
        write(root.filePath("openpaint-portable.json"), marker("3.0.0"));
        write(root.filePath("app/openpaint.exe"), "baseline");
        QVERIFY(WindowsUpdate::safeRoot(rootPath(root)));
        const auto path = downloads.filePath("update.zip");
        auto asset = zip(path);
        auto bad = asset;
        ++bad.size;
        QVERIFY(!WindowsUpdate::stage(path, bad, rootPath(root)).ready);
        bad = asset;
        bad.sha256[0] ^= 1;
        QVERIFY(!WindowsUpdate::stage(path, bad, rootPath(root)).ready);
        QVERIFY(!WindowsUpdate::stage(path, asset, rootPath(root),
                                      std::make_shared<std::atomic_bool>(true))
                     .ready);
        const auto result = WindowsUpdate::stage(path, asset, rootPath(root));
        QVERIFY2(result.ready, qPrintable(result.error));
        QVERIFY(WindowsUpdate::ready(rootPath(root), "3.1.0"));
        QCOMPARE(read(root.filePath("app/openpaint.exe")), QByteArray("baseline"));
        const auto slot =
            QString::fromLatin1(read(root.filePath(".openpaint-updates/current"))).trimmed();
        QCOMPARE(read(root.filePath(".openpaint-updates/" + slot + "/app/openpaint.exe")),
                 QByteArray("MZ synthetic fixture"));
        QCOMPARE(read(root.filePath(".openpaint-updates/" + slot + "/openpaint-portable.json")),
                 marker("3.1.0"));
        QVERIFY(QDir(root.filePath(".openpaint-updates"))
                    .entryList({"staging-*"}, QDir::Dirs | QDir::NoDotAndDotDot)
                    .isEmpty());
        write(root.filePath(".openpaint-updates/failed-version"), "3.1.0\n");
        QCOMPARE(WindowsUpdate::failedVersion(rootPath(root)), QString("3.1.0"));
        QVERIFY(WindowsUpdate::clearFailure(rootPath(root)));
        QVERIFY(WindowsUpdate::failedVersion(rootPath(root)).isEmpty());
    }
    void unsafeZipPaths_data() {
        QTest::addColumn<QString>("path");
        for (const auto path :
             {"../escape", "app/openpaint.exe", "APP/OPENPAINT.EXE", "app/file:stream",
              "app/CON.txt", "app/Lpt1", "app/trailing.", "app/trailing ", "app/bad|name",
              "app/back\\slash", "app/C:/absolute", "app/CONIN$", "app/CONOUT$", ".use.lock",
              ".openpaint-updates/state"})
            QTest::newRow(path) << QString::fromLatin1(path);
        for (const auto digit : {0x00b9, 0x00b2, 0x00b3}) {
            QTest::newRow(qPrintable(QString("superscript-com-%1").arg(digit)))
                << QString("app/COM") + QChar(digit) + ".txt";
            QTest::newRow(qPrintable(QString("superscript-lpt-%1").arg(digit)))
                << QString("app/LPT") + QChar(digit);
        }
    }
    void unsafeZipPaths() {
        QFETCH(QString, path);
        QTemporaryDir root, downloads;
        write(root.filePath("openpaint-portable.json"), marker("3.0.0"));
        const auto archive = downloads.filePath("update.zip");
        auto storedPath = path;
        storedPath.replace('\\', '_');
        auto asset = zip(archive, {{storedPath, "unsafe", {}}});
        if (storedPath != path) {
            // libarchive's Windows ZIP writer normalizes backslashes. Insert the
            // raw hostile name after writing, preserving both ZIP header lengths.
            const auto storedName = ("OpenPaint-3.1.0-windows-x64/" + storedPath).toUtf8();
            const auto hostileName = ("OpenPaint-3.1.0-windows-x64/" + path).toUtf8();
            auto bytes = read(archive);
            QCOMPARE(storedName.size(), hostileName.size());
            QCOMPARE(bytes.count(storedName), 2);
            const auto localName = bytes.indexOf(storedName);
            const auto centralName = bytes.lastIndexOf(storedName);
            QVERIFY(localName >= 30 && centralName > localName && centralName >= 46);
            QCOMPARE(bytes.mid(localName - 30, 4), QByteArray::fromHex("504b0304"));
            QCOMPARE(bytes.mid(centralName - 46, 4), QByteArray::fromHex("504b0102"));
            QCOMPARE(qFromLittleEndian<quint16>(bytes.constData() + localName - 4),
                     quint16(storedName.size()));
            QCOMPARE(qFromLittleEndian<quint16>(bytes.constData() + centralName - 18),
                     quint16(storedName.size()));
            bytes.replace(storedName, hostileName);
            QCOMPARE(bytes.count(hostileName), 2);
            QVERIFY(!bytes.contains(storedName));
            write(archive, bytes);
            QCOMPARE(read(archive), bytes);
            asset.sha256 = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
            QCOMPARE(bytes.size(), asset.size);
        }
        const auto result = WindowsUpdate::stage(archive, asset, rootPath(root));
        QVERIFY2(!result.ready, qPrintable(path));
        if (storedPath != path)
            QVERIFY2(result.error.contains("unsafe path"), qPrintable(result.error));
        QVERIFY(!QFile::exists(root.filePath(".openpaint-updates/current")));
        QVERIFY(QDir(root.filePath(".openpaint-updates"))
                    .entryList({"staging-*"}, QDir::Dirs)
                    .isEmpty());
    }
    void linkAndIncompletePackage() {
        QTemporaryDir root, downloads;
        write(root.filePath("openpaint-portable.json"), marker("3.0.0"));
        for (bool link : {false, true}) {
            const auto file = downloads.filePath(link ? "link.zip" : "incomplete.zip");
            const auto asset =
                zip(file, link ? QList<Entry>{{"app/link", {}, "openpaint.exe"}} : QList<Entry>{},
                    link);
            QVERIFY(!WindowsUpdate::stage(file, asset, rootPath(root)).ready);
        }
    }
    void cleanupRetainsActiveLeaseAndBackups() {
        QTemporaryDir root;
        write(root.filePath("openpaint-portable.json"), marker("3.0.0"));
        const auto directory = root.filePath(".openpaint-updates");
        const QString current("v3.3.0-aaaaaaaaaaaaaaaa"), previous("v3.2.0-bbbbbbbbbbbbbbbb"),
            active("v3.1.0-cccccccccccccccc"), unused("v3.0.0-dddddddddddddddd");
        for (const auto& slot : {current, previous, active, unused})
            write(directory + '/' + slot + "/app/openpaint.exe", "fixture");
        write(directory + "/current", current.toLatin1());
        write(directory + "/previous", previous.toLatin1());
        const auto leasePath = directory + '/' + active + "/.use.lock";
#ifdef Q_OS_WIN
        const auto lease =
            CreateFileW(leasePath.toStdWString().c_str(), GENERIC_READ | GENERIC_WRITE,
                        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                        FILE_ATTRIBUTE_NORMAL, nullptr);
        QVERIFY(lease != INVALID_HANDLE_VALUE);
#else
        QFile lease(leasePath);
        QVERIFY(lease.open(QIODevice::ReadWrite));
        QCOMPARE(flock(lease.handle(), LOCK_SH | LOCK_NB), 0);
#endif
        WindowsUpdate::cleanup(rootPath(root));
        QVERIFY(QFileInfo::exists(directory + '/' + current));
        QVERIFY(QFileInfo::exists(directory + '/' + previous));
        QVERIFY(QFileInfo::exists(directory + '/' + active));
        QVERIFY(!QFileInfo::exists(directory + '/' + unused));
#ifdef Q_OS_WIN
        CloseHandle(lease);
#else
        lease.close();
#endif
        WindowsUpdate::cleanup(rootPath(root));
        QVERIFY(!QFileInfo::exists(directory + '/' + active));
    }
};
QTEST_GUILESS_MAIN(WindowsUpdatesTest)
#include "tst_windowsupdates.moc"
