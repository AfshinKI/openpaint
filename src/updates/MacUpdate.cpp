// SPDX-License-Identifier: GPL-3.0-or-later
#include "MacUpdate.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QTimer>
#include <QVersionNumber>
#include <QtConcurrentRun>
#include <cmath>
#ifdef Q_OS_MACOS
#include "MacUpdateState.h"
#include <archive.h>
#include <archive_entry.h>
#include <sys/stat.h>
#include <unistd.h>
namespace native = openpaint::macupdate;
#endif

namespace {
const QRegularExpression
    Version("^(0|[1-9][0-9]{0,8})\\.(0|[1-9][0-9]{0,8})\\.(0|[1-9][0-9]{0,8})$");
#ifdef Q_OS_MACOS
bool member(const QString& name) {
    if (!name.startsWith("OpenPaint.app/") || name.size() > 4096 || name.contains('\\'))
        return false;
    for (const auto& part : name.split('/'))
        if (part.isEmpty() || part == "." || part == ".." || part.contains(QChar::Null) ||
            part.contains(':'))
            return false;
    return true;
}
bool parents(const QString& staging, const QString& name) {
    auto path = staging;
    const auto components = name.split('/');
    for (qsizetype i = 0; i + 1 < components.size(); ++i) {
        path += '/' + components[i];
        const QFileInfo info(path);
        if (info.isSymLink() || (info.exists() && !info.isDir()) ||
            (!info.exists() &&
             (!QDir().mkdir(path) ||
              !QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                                               QFile::ReadGroup | QFile::ExeGroup |
                                               QFile::ReadOther | QFile::ExeOther))))
            return false;
    }
    return true;
}
std::string state(const QString& root) {
    return native::stateDirectory(root.toStdString());
}
#endif
} // namespace

PortableAsset MacUpdate::asset(const QJsonObject& release, const QString& version) {
    if (!Version.match(version).hasMatch())
        return {};
    const QString name = "OpenPaint-" + version + "-macos-arm64-update.zip";
    const QUrl expected("https://github.com/AfshinKI/openpaint/releases/download/v" + version +
                        '/' + name);
    const QRegularExpression digest("^sha256:[0-9a-f]{64}$");
    PortableAsset result;
    for (const auto& item : release.value("assets").toArray()) {
        const auto object = item.toObject();
        if (object.value("name").toString() != name)
            continue;
        const auto size = object.value("size").toDouble(-1);
        const auto hash = object.value("digest").toString();
        const QUrl url(object.value("browser_download_url").toString());
        if (result.valid() || !object.value("size").isDouble() || size <= 0 ||
            size > PortableUpdate::MaxDownload || std::floor(size) != size ||
            !digest.match(hash).hasMatch() || url != expected ||
            object.value("state").toString() != "uploaded")
            return {};
        result = {version, url, QByteArray::fromHex(hash.mid(7).toLatin1()), qint64(size)};
    }
    return result;
}
bool MacUpdate::safeRoot(const QString& root) {
#ifdef Q_OS_MACOS
    return native::eligible(root.toStdString()) &&
           native::stableVersion(native::bundleVersion(root.toStdString()));
#else
    Q_UNUSED(root)
    return false;
#endif
}
QString MacUpdate::installationRoot() {
#ifdef Q_OS_MACOS
    const auto root = QString::fromStdString(native::executableBundle());
    return safeRoot(root) ? root : QString();
#else
    return {};
#endif
}
bool MacUpdate::initializeProcess() {
#ifdef Q_OS_MACOS
    const auto root = native::executableBundle();
    if (native::stagedBundle(root))
        return false;
    if (!native::eligible(root))
        return true;
    // Direct execution of the editor must protect the bundle too. No environment
    // variable can exempt this process from the lease protocol.
    static native::Descriptor lease = native::runtimeLease(root);
    return bool(lease);
#else
    return true;
#endif
}
bool MacUpdate::ready(const QString& root, const QString& version) {
#ifdef Q_OS_MACOS
    if (!safeRoot(root))
        return false;
    const auto pending = native::readValue(state(root) + "/pending");
    return native::validSlot(pending) && pending.starts_with('v' + version.toStdString() + '-');
#else
    Q_UNUSED(root)
    Q_UNUSED(version)
    return false;
#endif
}
PortableStageResult MacUpdate::stage(const QString& archiveFile, const PortableAsset& asset,
                                     const QString& root,
                                     const std::shared_ptr<std::atomic_bool>& cancelled) {
    const auto fail = [](const char* message) {
        return PortableStageResult{false, QString::fromLatin1(message)};
    };
#ifdef Q_OS_MACOS
    if (!asset.valid() || asset.size > PortableUpdate::MaxDownload ||
        !Version.match(asset.version).hasMatch() || !safeRoot(root))
        return fail("This application is not in a private, user-owned writable location.");
    const auto baseline = native::bundleVersion(root.toStdString());
    if (!native::stableVersion(baseline) ||
        QVersionNumber::fromString(asset.version) <=
            QVersionNumber::fromString(QString::fromStdString(baseline)))
        return fail("This update is not newer than the installed application.");
    auto lock = native::stateLock(root.toStdString());
    if (!lock)
        return fail("Another update operation is active.");
    const auto updates = QString::fromStdString(state(root));
    if (!native::readValue(state(root) + "/activating").empty())
        return fail("The current update is still awaiting startup confirmation.");
    const auto pending = native::readValue(state(root) + "/pending");
    if (native::validSlot(pending)) {
        const auto pendingVersion =
            QString::fromStdString(pending.substr(1, pending.find('-') - 1));
        if (QVersionNumber::fromString(pendingVersion) >= QVersionNumber::fromString(asset.version))
            return {pendingVersion == asset.version,
                    pendingVersion == asset.version
                        ? QString()
                        : QStringLiteral("A newer update is already staged.")};
    }
    qint64 retained = 0;
    QDirIterator existing(updates, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (existing.hasNext()) {
        existing.next();
        retained += existing.fileInfo().size();
        if (retained > 4LL * 1024 * 1024 * 1024)
            return fail("Previous versions exceed the update storage budget.");
    }
    QFile download(archiveFile);
    if (QFileInfo(archiveFile).isSymLink() || !download.open(QIODevice::ReadOnly) ||
        download.size() != asset.size)
        return fail("The update download has the wrong size or cannot be read.");
    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 hashed = 0;
    while (!download.atEnd()) {
        if (cancelled && cancelled->load())
            return fail("Update cancelled.");
        const auto bytes = download.read(1024 * 1024);
        if (bytes.isEmpty() && download.error() != QFile::NoError)
            return fail("The update download could not be read.");
        if (bytes.size() > asset.size - hashed)
            return fail("The update download changed while being verified.");
        hashed += bytes.size();
        hash.addData(bytes);
    }
    if (hashed != asset.size || hash.result() != asset.sha256 || !download.seek(0))
        return fail("The update checksum does not match GitHub's metadata.");
    const QStorageInfo storage(root);
    if (storage.isValid() && storage.bytesAvailable() < 2LL * 1024 * 1024 * 1024 + asset.size)
        return fail("There is not enough free space to safely stage this update.");
    QTemporaryDir staging(updates + "/staging-XXXXXX");
    if (!staging.isValid())
        return fail("Could not create an update staging directory.");
    struct DeleteArchive {
        void operator()(struct archive* value) const {
            archive_read_free(value);
        }
    };
    std::unique_ptr<struct archive, DeleteArchive> reader(archive_read_new());
    archive_read_support_format_zip(reader.get());
    // libarchive does not close this descriptor. Decode the same opened file that
    // was hashed, so replacing the download pathname cannot substitute its bytes.
    if (archive_read_open_fd(reader.get(), download.handle(), 64 * 1024) != ARCHIVE_OK)
        return fail("The update ZIP could not be opened.");
    QSet<QString> names;
    QList<QPair<QString, QString>> symlinks;
    int entries = 0, status = 0;
    qint64 expanded = 0;
    struct archive_entry* entry = nullptr;
    while ((status = archive_read_next_header(reader.get(), &entry)) == ARCHIVE_OK) {
        if ((cancelled && cancelled->load()) || ++entries > 50000)
            return fail("Update cancelled or ZIP entry limit exceeded.");
        auto name = QString::fromUtf8(archive_entry_pathname(entry));
        if (name.endsWith('/'))
            name.chop(1);
        if (name == "OpenPaint.app" && archive_entry_filetype(entry) == AE_IFDIR) {
            if (!QDir().mkdir(staging.filePath(name)) ||
                !QFile::setPermissions(staging.filePath(name),
                                       QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                                           QFile::ReadGroup | QFile::ExeGroup | QFile::ReadOther |
                                           QFile::ExeOther))
                return fail("The update ZIP has a duplicate application root.");
            continue;
        }
        const auto folded = name.normalized(QString::NormalizationForm_C).toCaseFolded();
        if (!member(name) || names.contains(folded) || archive_entry_hardlink(entry) ||
            !parents(staging.path(), name))
            return fail("The update ZIP contains unsafe or conflicting paths.");
        names.insert(folded);
        const auto output = staging.filePath(name);
        const auto type = archive_entry_filetype(entry);
        if (type == AE_IFLNK) {
            const auto target = QString::fromUtf8(archive_entry_symlink(entry));
            const auto resolved = QDir::cleanPath(QFileInfo(name).path() + '/' + target);
            if (target.isEmpty() || QDir::isAbsolutePath(target) || target.contains('\\') ||
                target.contains(QChar::Null) || !resolved.startsWith("OpenPaint.app/"))
                return fail("The update ZIP contains an external symbolic link.");
            symlinks.append({name, target});
            continue;
        }
        if (type == AE_IFDIR) {
            if (!QDir().mkpath(output) ||
                !QFile::setPermissions(output, QFile::ReadOwner | QFile::WriteOwner |
                                                   QFile::ExeOwner | QFile::ReadGroup |
                                                   QFile::ExeGroup | QFile::ReadOther |
                                                   QFile::ExeOther))
                return fail("Could not create an update directory.");
            continue;
        }
        const qint64 size = archive_entry_size(entry);
        if (type != AE_IFREG || size < 0 || size > PortableUpdate::MaxDownload ||
            expanded > 2LL * 1024 * 1024 * 1024 - size || QFileInfo::exists(output))
            return fail("The update ZIP contains unsupported or excessive files.");
        expanded += size;
        QSaveFile file(output);
        file.setDirectWriteFallback(false);
        if (!file.open(QIODevice::WriteOnly))
            return fail("Could not write an update file.");
        qint64 written = 0;
        char buffer[64 * 1024];
        while (true) {
            if (cancelled && cancelled->load())
                return fail("Update cancelled.");
            const auto count = archive_read_data(reader.get(), buffer, sizeof buffer);
            if (!count)
                break;
            if (count < 0 || count > size - written || file.write(buffer, count) != count)
                return fail("The update ZIP is truncated or cannot be written.");
            written += count;
        }
        auto permissions =
            QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther;
        if (archive_entry_perm(entry) & 0111)
            permissions |= QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther;
        if (written != size || !file.setPermissions(permissions) || !file.commit())
            return fail("An update file could not be committed.");
    }
    if (status != ARCHIVE_EOF)
        return fail("The update ZIP is incomplete.");
    // Create links only after all files, so no archive member is written through one.
    for (const auto& [name, target] : symlinks)
        if (!parents(staging.path(), name) || QFileInfo::exists(staging.filePath(name)) ||
            symlink(QFile::encodeName(target).constData(),
                    QFile::encodeName(staging.filePath(name)).constData()))
            return fail("The update ZIP contains a conflicting symbolic link.");
    const auto application = staging.filePath("OpenPaint.app");
    for (const auto& [name, target] : symlinks) {
        Q_UNUSED(target)
        const auto resolved = QFileInfo(staging.filePath(name)).canonicalFilePath();
        if (!resolved.startsWith(application + '/'))
            return fail("The update ZIP contains a broken or escaping symbolic link.");
    }
    if (native::bundleVersion(application.toStdString()) != asset.version.toStdString() ||
        !native::verifyBundle(application.toStdString()) ||
        !QFileInfo(application + "/Contents/MacOS/OpenPaint").isExecutable() ||
        !QFileInfo(application + "/Contents/MacOS/OpenPaintEditor").isExecutable())
        return fail("The update's complete application signature or identity is invalid.");
    if (cancelled && cancelled->load())
        return fail("Update cancelled.");
    const auto slot =
        'v' + asset.version + '-' + QString::fromLatin1(asset.sha256.toHex().left(16));
    const auto destination = updates + '/' + slot;
    if (QFileInfo::exists(destination) || !QDir().rename(staging.path(), destination))
        return fail("The update staging destination is unavailable.");
    staging.setAutoRemove(false);
    if (!native::atomicText(state(root) + "/pending", slot.toStdString() + '\n')) {
        QDir(destination).removeRecursively();
        return fail("The update could not be selected. The installed application is unchanged.");
    }
    return {true, {}};
#else
    Q_UNUSED(archiveFile)
    Q_UNUSED(asset)
    Q_UNUSED(root)
    Q_UNUSED(cancelled)
    return fail("Automatic macOS installation requires a native macOS application.");
#endif
}
void MacUpdate::acknowledgeStartup() {
#ifdef Q_OS_MACOS
    const auto root = native::executableBundle();
    const auto health = qEnvironmentVariable("OPENPAINT_MAC_HEALTH").toStdString();
    if (!native::eligible(root) || health.empty())
        return;
    if (native::acknowledge(root, health)) {
        (void)QtConcurrent::run([root] { native::cleanup(root); });
        return;
    }
    auto* timer = new QTimer(QCoreApplication::instance());
    timer->setInterval(250);
    auto attempts = std::make_shared<int>(0);
    QObject::connect(timer, &QTimer::timeout, timer, [timer, root, health, attempts] {
        const bool acknowledged = native::acknowledge(root, health);
        if (acknowledged || ++*attempts >= 240) {
            timer->stop();
            timer->deleteLater();
            if (acknowledged)
                (void)QtConcurrent::run([root] { native::cleanup(root); });
        }
    });
    timer->start();
#endif
}
QString MacUpdate::failedVersion(const QString& root) {
#ifdef Q_OS_MACOS
    if (!safeRoot(root))
        return {};
    const auto version = native::readValue(state(root) + "/failed-version");
    return native::stableVersion(version) ? QString::fromStdString(version) : QString();
#else
    Q_UNUSED(root)
    return {};
#endif
}
bool MacUpdate::clearFailure(const QString& root) {
#ifdef Q_OS_MACOS
    auto lock = native::stateLock(root.toStdString());
    return lock && native::atomicText(state(root) + "/failed-version", "\n");
#else
    Q_UNUSED(root)
    return false;
#endif
}
