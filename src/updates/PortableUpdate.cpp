// SPDX-License-Identifier: GPL-3.0-or-later
#include "PortableUpdate.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QVersionNumber>
#include <QtConcurrentRun>
#include <archive.h>
#include <archive_entry.h>
#include <cmath>
#ifdef Q_OS_UNIX
#include <unistd.h>
#endif
#ifdef Q_OS_LINUX
#include <sys/file.h>
#endif

namespace {
constexpr qint64 MaxExpanded = 2LL * 1024 * 1024 * 1024;
const QRegularExpression
    Version("^(0|[1-9][0-9]{0,8})\\.(0|[1-9][0-9]{0,8})\\.(0|[1-9][0-9]{0,8})$");
const QRegularExpression
    Slot("^v(0|[1-9][0-9]{0,8})\\.(0|[1-9][0-9]{0,8})\\.(0|[1-9][0-9]{0,8})-[0-9a-f]{16}$");
QString readPointer(const QString& path) {
    QFile file(path);
    if (QFileInfo(path).isSymLink() || !file.open(QIODevice::ReadOnly) || file.size() > 128)
        return {};
    const auto value = QString::fromLatin1(file.readAll()).trimmed();
    return Slot.match(value).hasMatch() ? value : QString();
}
bool atomicText(const QString& path, const QByteArray& data) {
    if (QFileInfo(path).isSymLink())
        return false;
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    return file.open(QIODevice::WriteOnly) &&
           file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) &&
           file.write(data) == data.size() && file.commit();
}
bool safeParents(const QString& root, const QString& relative) {
    const auto parts = relative.split('/');
    QString path = root;
    for (qsizetype i = 0; i + 1 < parts.size(); ++i) {
        path += '/' + parts[i];
        const QFileInfo info(path);
        if (info.isSymLink() || (info.exists() && !info.isDir()))
            return false;
        if (!info.exists() && !QDir().mkdir(path))
            return false;
    }
    return true;
}
bool safeMember(const QString& path) {
    if (path.isEmpty() || path.startsWith('/') || path.contains('\\') || path.size() > 4096)
        return false;
    for (const auto& part : path.split('/'))
        if (part.isEmpty() || part == "." || part == ".." || part.contains(QChar::Null))
            return false;
    return true;
}
} // namespace

PortableAsset PortableUpdate::asset(const QJsonObject& release, const QString& version) {
    if (!Version.match(version).hasMatch())
        return {};
    const auto expected = "OpenPaint-" + version + "-linux-x86_64.tar.gz";
    const QUrl expectedUrl("https://github.com/AfshinKI/openpaint/releases/download/v" + version +
                           '/' + expected);
    PortableAsset result;
    for (const auto& entry : release.value("assets").toArray()) {
        const auto object = entry.toObject();
        if (object.value("name").toString() != expected)
            continue;
        if (result.valid())
            return {}; // Ambiguous duplicate assets never select arbitrarily.
        const auto size = object.value("size").toDouble(-1);
        const auto digest = object.value("digest").toString();
        const QRegularExpression digestPattern("^sha256:[0-9a-f]{64}$");
        const QUrl url(object.value("browser_download_url").toString());
        if (!object.value("size").isDouble() || size <= 0 || size > MaxDownload ||
            std::floor(size) != size || !digestPattern.match(digest).hasMatch() ||
            url != expectedUrl || object.value("state").toString() != "uploaded")
            return {};
        result = {version, url, QByteArray::fromHex(digest.mid(7).toLatin1()), qint64(size)};
    }
    return result;
}
bool PortableUpdate::allowedDownloadUrl(const QUrl& url) {
    return url.isValid() && url.scheme() == "https" && url.userInfo().isEmpty() &&
           !url.hasFragment() && (url.port() == -1 || url.port() == 443) &&
           (url.host() == "github.com" || url.host() == "release-assets.githubusercontent.com" ||
            url.host() == "objects.githubusercontent.com");
}
bool PortableUpdate::safeRoot(const QString& root) {
#ifdef Q_OS_UNIX
    const QFileInfo info(root);
    if (!info.isAbsolute() || !info.isDir() || info.isSymLink() || !info.isWritable() ||
        info.canonicalFilePath() != QDir::cleanPath(root) || info.ownerId() != getuid() ||
        (info.permissions() & (QFile::WriteGroup | QFile::WriteOther)))
        return false;
    const QFileInfo marker(root + "/openpaint-portable.json");
    if (!marker.isFile() || marker.isSymLink() || marker.size() > 1024 ||
        marker.ownerId() != getuid() ||
        (marker.permissions() & (QFile::WriteGroup | QFile::WriteOther)))
        return false;
    QFile file(marker.filePath());
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const auto json = QJsonDocument::fromJson(file.readAll()).object();
    return json.value("schema").toInt() == 1 && json.value("architecture").toString() == "x86_64" &&
           Version.match(json.value("version").toString()).hasMatch();
#else
    Q_UNUSED(root)
    return false;
#endif
}
QString PortableUpdate::runtimeRoot(const QString& executable, QString* slot) {
    if (slot)
        slot->clear();
    const auto path = QFileInfo(executable).canonicalFilePath();
    const QString suffix("/usr/bin/openpaint");
    if (!path.endsWith(suffix))
        return {};
    const auto base = path.left(path.size() - suffix.size());
    const auto name = QFileInfo(base).fileName();
    if (Slot.match(name).hasMatch() && QFileInfo(base).dir().dirName() == ".openpaint-updates") {
        const auto updates = QFileInfo(base).path();
        const auto root = QFileInfo(updates).path();
        if (slot)
            *slot = name;
        if (!safeRoot(root) || QFileInfo(updates).isSymLink() || QFileInfo(base).isSymLink())
            return {};
        return root;
    }
    return safeRoot(base) ? base : QString();
}
QString PortableUpdate::installationRoot() {
#ifdef Q_OS_LINUX
    return runtimeRoot(QFileInfo("/proc/self/exe").canonicalFilePath());
#else
    return {};
#endif
}
UpdateRuntimeLease PortableUpdate::runtimeLease(const QString& executable) {
    QString slot;
    const auto root = runtimeRoot(executable, &slot);
    if (slot.isEmpty())
        return {};
    UpdateRuntimeLease result{true, {}};
    if (root.isEmpty())
        return result;
#ifdef Q_OS_LINUX
    const auto directory = root + "/.openpaint-updates";
    QLockFile lock(directory + "/install.lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock(3000))
        return result;
    const auto path = directory + '/' + slot + "/.use.lock";
    if (QFileInfo(path).isSymLink() || runtimeRoot(executable) != root)
        return result;
    auto lease = std::make_shared<QFile>(path);
    if (lease->open(QIODevice::ReadWrite) && flock(lease->handle(), LOCK_SH | LOCK_NB) == 0)
        result.guard = lease;
#endif
    return result;
}
bool PortableUpdate::initializeProcess() {
#ifdef Q_OS_LINUX
    static const auto lease = runtimeLease(QFileInfo("/proc/self/exe").canonicalFilePath());
    return lease.ready();
#else
    return true;
#endif
}
bool PortableUpdate::ready(const QString& root, const QString& version) {
    return safeRoot(root) &&
           readPointer(root + "/.openpaint-updates/current").startsWith('v' + version + '-');
}
PortableStageResult PortableUpdate::stage(const QString& archiveFile, const PortableAsset& asset,
                                          const QString& root,
                                          const std::shared_ptr<std::atomic_bool>& cancelled) {
    const auto fail = [](const char* text) {
        return PortableStageResult{false, QString::fromLatin1(text)};
    };
    if (!asset.valid() || !Version.match(asset.version).hasMatch() || !safeRoot(root))
        return fail("This installation cannot be updated automatically.");
    QFile baseline(root + "/openpaint-portable.json");
    if (!baseline.open(QIODevice::ReadOnly))
        return fail("The baseline version could not be read.");
    const auto baselineVersion =
        QJsonDocument::fromJson(baseline.readAll()).object().value("version").toString();
    if (!Version.match(baselineVersion).hasMatch() ||
        QVersionNumber::fromString(asset.version) <= QVersionNumber::fromString(baselineVersion))
        return fail("The candidate is not newer than the baseline installation.");
    const QString updates = root + "/.openpaint-updates";
    if (QFileInfo(updates).isSymLink() || !QDir().mkpath(updates) ||
        !QFile::setPermissions(updates, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner))
        return fail("Could not create the private update directory.");
    QLockFile lock(updates + "/install.lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock())
        return fail("Another OpenPaint process is installing an update.");
    qint64 retainedBytes = 0;
    QDirIterator existing(updates, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (existing.hasNext()) {
        existing.next();
        retainedBytes += existing.fileInfo().size();
        if (retainedBytes > 4LL * 1024 * 1024 * 1024)
            return fail("Older updates are still in use or exceed the update storage budget. Close "
                        "other OpenPaint windows and launch the latest version before retrying.");
    }
    const auto previous = readPointer(updates + "/current");
    if (!previous.isEmpty()) {
        const auto version = previous.mid(1, previous.indexOf('-') - 1);
        if (QVersionNumber::fromString(version) >= QVersionNumber::fromString(asset.version))
            return {version == asset.version,
                    version == asset.version
                        ? QString()
                        : QStringLiteral("A newer update is already installed.")};
    }
    const QFileInfo archiveInfo(archiveFile);
    if (!archiveInfo.isFile() || archiveInfo.isSymLink() || archiveInfo.size() != asset.size)
        return fail("The update download has the wrong size.");
    QFile download(archiveFile);
    if (!download.open(QIODevice::ReadOnly) || download.size() != asset.size)
        return fail("The update download could not be read.");
    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 hashed = 0;
    while (!download.atEnd()) {
        if (cancelled && cancelled->load())
            return fail("Update cancelled.");
        const auto data = download.read(1024 * 1024);
        if ((data.isEmpty() && download.error() != QFile::NoError) ||
            data.size() > asset.size - hashed)
            return fail("The update download could not be read.");
        hashed += data.size();
        hash.addData(data);
    }
    if (hashed != asset.size || hash.result() != asset.sha256)
        return fail("The update checksum did not match GitHub's release metadata.");
    if (!download.seek(0))
        return fail("The verified update could not be rewound.");
    QStorageInfo storage(root);
    if (storage.isValid() && storage.bytesAvailable() < asset.size * 3 + 64 * 1024 * 1024)
        return fail("There is not enough free space to stage the update.");
    QTemporaryDir staging(updates + "/staging-XXXXXX");
    if (!staging.isValid())
        return fail("Could not create a staging directory.");
    const auto prefix = "OpenPaint-" + asset.version + "-linux-x86_64";
    struct ArchiveDelete {
        void operator()(struct archive* value) const {
            archive_read_free(value);
        }
    };
    std::unique_ptr<struct archive, ArchiveDelete> reader(archive_read_new());
    archive_read_support_filter_gzip(reader.get());
    archive_read_support_format_tar(reader.get());
    if (archive_read_open_fd(reader.get(), download.handle(), 64 * 1024) != ARCHIVE_OK)
        return fail("The update archive could not be opened.");
    QSet<QString> paths;
    QList<QPair<QString, QString>> links;
    qint64 expanded = 0;
    int entries = 0, code = 0;
    struct archive_entry* entry = nullptr;
    while ((code = archive_read_next_header(reader.get(), &entry)) == ARCHIVE_OK) {
        if ((cancelled && cancelled->load()) || ++entries > 50000)
            return fail("Update cancelled or archive entry limit exceeded.");
        const auto name = QString::fromUtf8(archive_entry_pathname(entry));
        auto normalized = name;
        if (normalized.endsWith('/'))
            normalized.chop(1);
        if (!safeMember(normalized) ||
            (normalized != prefix && !normalized.startsWith(prefix + '/')))
            return fail("The update archive contains an unsafe path.");
        if (normalized == prefix) {
            if (archive_entry_filetype(entry) != AE_IFDIR)
                return fail("The update archive has an invalid root.");
            continue;
        }
        const QString relative = normalized.mid(prefix.size() + 1);
        if (relative.section('/', 0, 0) == ".use.lock" ||
            relative.section('/', 0, 0) == ".openpaint-updates")
            return fail("The update archive contains reserved updater state.");
        if (paths.contains(relative) || !safeParents(staging.path(), relative) ||
            archive_entry_hardlink(entry))
            return fail("The update archive contains conflicting paths or hard links.");
        paths.insert(relative);
        const QString output = staging.filePath(relative);
        const auto type = archive_entry_filetype(entry);
        if (type == AE_IFDIR) {
            if (!QDir().mkpath(output))
                return fail("Could not create an update directory.");
            continue;
        }
        if (type == AE_IFLNK) {
            const auto target = QString::fromUtf8(archive_entry_symlink(entry));
            const auto resolved = QDir::cleanPath(QFileInfo(output).path() + '/' + target);
            if (target.isEmpty() || target.size() > 4096 || QDir::isAbsolutePath(target) ||
                target.contains('\\') || !resolved.startsWith(staging.path() + '/'))
                return fail("The update archive contains an unsafe symbolic link.");
            links.append({output, target});
            continue;
        }
        const qint64 size = archive_entry_size(entry);
        if (type != AE_IFREG || size < 0 || size > MaxDownload || expanded > MaxExpanded - size)
            return fail("The update archive contains an unsupported or excessive file.");
        expanded += size;
        QSaveFile file(output);
        file.setDirectWriteFallback(false);
        if (!file.open(QIODevice::WriteOnly))
            return fail("An update file could not be written.");
        qint64 bytes = 0;
        char buffer[64 * 1024];
        while (true) {
            if (cancelled && cancelled->load())
                return fail("Update cancelled.");
            const auto count = archive_read_data(reader.get(), buffer, sizeof buffer);
            if (count == 0)
                break;
            if (count < 0 || count > size - bytes || file.write(buffer, count) != count)
                return fail("An update file was truncated or could not be written.");
            bytes += count;
        }
        const auto permissions = QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup |
                                 QFile::ReadOther |
                                 ((archive_entry_perm(entry) & 0111)
                                      ? QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther
                                      : QFile::Permissions{});
        if (bytes != size || !file.setPermissions(permissions) || !file.commit())
            return fail("An update file was incomplete or could not be committed.");
    }
    if (code != ARCHIVE_EOF)
        return fail("The update archive is incomplete.");
    for (const auto& link : links) {
        if (!QFile::link(link.second, link.first))
            return fail("An update library link could not be created.");
    }
    for (const auto& link : links) {
        const auto resolved = QFileInfo(link.first).canonicalFilePath();
        if (resolved.isEmpty() || !resolved.startsWith(staging.path() + '/'))
            return fail("An update library link escapes its package.");
    }
    const QFileInfo executable(staging.filePath("usr/bin/openpaint"));
    if (!safeRoot(staging.path()) || !executable.isFile() || executable.isSymLink() ||
        !executable.isExecutable())
        return fail("The update is not a complete portable package.");
    QFile marker(staging.filePath("openpaint-portable.json"));
    if (!marker.open(QIODevice::ReadOnly) ||
        QJsonDocument::fromJson(marker.readAll()).object().value("version").toString() !=
            asset.version)
        return fail("The package version does not match the release.");
    if (cancelled && cancelled->load())
        return fail("Update cancelled.");
    const QString slot =
        'v' + asset.version + '-' + QString::fromLatin1(asset.sha256.toHex().left(16));
    const QString destination = updates + '/' + slot;
    if (QFileInfo::exists(destination) || QFileInfo(destination).isSymLink() ||
        !QDir().rename(staging.path(), destination))
        return fail("The update destination is already present or unavailable.");
    staging.setAutoRemove(false);
    // Commit only after every byte has been validated; earlier versions remain intact.
    if (!atomicText(updates + "/previous", previous.toLatin1() + '\n') ||
        !atomicText(updates + "/current", slot.toLatin1() + '\n')) {
        QDir(destination).removeRecursively();
        return fail("The update could not be activated. The current version is unchanged.");
    }
    return {true, {}};
}
void PortableUpdate::acknowledgeStartup() {
    const auto root = installationRoot();
    const auto marker = qEnvironmentVariable("OPENPAINT_UPDATE_HEALTH");
    if (root.isEmpty() || marker.isEmpty())
        return;
    const QFileInfo info(marker);
    const auto directory = root + "/.openpaint-updates";
    if (info.absolutePath() != directory || !info.fileName().startsWith("health-") ||
        !info.isFile() || info.isSymLink() || info.size() != 0)
        return;
    atomicText(marker, "ready\n");
    (void)QtConcurrent::run([root] { cleanup(root); });
}
void PortableUpdate::cleanup(const QString& root) {
#ifdef Q_OS_LINUX
    if (!safeRoot(root))
        return;
    const auto directory = root + "/.openpaint-updates";
    if (QFileInfo(directory).isSymLink())
        return;
    QLockFile lock(directory + "/install.lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock())
        return;
    const auto current = readPointer(directory + "/current");
    const auto previous = readPointer(directory + "/previous");
    for (const auto& slot :
         QDir(directory).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
        if (!Slot.match(slot).hasMatch() || slot == current || slot == previous)
            continue;
        const auto path = directory + '/' + slot;
        const auto leasePath = path + "/.use.lock";
        if (QFileInfo(leasePath).isSymLink())
            continue;
        QFile lease(leasePath);
        if (!lease.open(QIODevice::ReadWrite) || flock(lease.handle(), LOCK_EX | LOCK_NB) != 0)
            continue;
        // AppRun holds a shared lease for the entire process lifetime. Never
        // remove libraries that another open version may still load lazily.
        QDir(path).removeRecursively();
    }
#else
    Q_UNUSED(root)
#endif
}
bool PortableUpdate::rollback(const QString& failedSlot, const QString& installation) {
    const auto root = installation.isEmpty() ? installationRoot() : installation;
    if (!safeRoot(root) || !Slot.match(failedSlot).hasMatch())
        return false;
    const auto directory = root + "/.openpaint-updates";
    QLockFile lock(directory + "/install.lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock(3000) || readPointer(directory + "/current") != failedSlot)
        return false;
    const auto previous = readPointer(directory + "/previous");
    // Clear the rollback chain first: a second failed candidate falls back to
    // the original portable installation rather than alternating versions.
    const auto version = failedSlot.mid(1, failedSlot.indexOf('-') - 1);
    const bool restored = atomicText(directory + "/failed-version", version.toLatin1() + '\n') &&
                          atomicText(directory + "/previous", "\n") &&
                          atomicText(directory + "/current", previous.toLatin1() + '\n');
    lock.unlock();
    if (restored)
        cleanup(root);
    return restored;
}
QString PortableUpdate::failedVersion(const QString& root) {
    const auto path = root + "/.openpaint-updates/failed-version";
    QFile file(path);
    if (!safeRoot(root) || QFileInfo(path).isSymLink() || !file.open(QIODevice::ReadOnly) ||
        file.size() > 64)
        return {};
    const auto version = QString::fromLatin1(file.readAll()).trimmed();
    return Version.match(version).hasMatch() ? version : QString();
}
bool PortableUpdate::clearFailure(const QString& root) {
    if (!safeRoot(root))
        return false;
    const auto directory = root + "/.openpaint-updates";
    if (!QFileInfo::exists(directory))
        return true;
    QLockFile lock(directory + "/install.lock");
    lock.setStaleLockTime(0);
    return lock.tryLock() && atomicText(directory + "/failed-version", "\n");
}
