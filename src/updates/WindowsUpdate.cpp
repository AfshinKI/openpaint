// SPDX-License-Identifier: GPL-3.0-or-later
#include "WindowsUpdate.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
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
#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <aclapi.h>
#else
#include <sys/file.h>
#include <unistd.h>
#endif

namespace {
constexpr qint64 MaxExpanded = 2LL * 1024 * 1024 * 1024;
const QRegularExpression
    Version("^(0|[1-9][0-9]{0,8})\\.(0|[1-9][0-9]{0,8})\\.(0|[1-9][0-9]{0,8})$");
const QRegularExpression
    Slot("^v(0|[1-9][0-9]{0,8})\\.(0|[1-9][0-9]{0,8})\\.(0|[1-9][0-9]{0,8})-[0-9a-f]{16}$");
bool reparse(const QString& path) {
#ifdef Q_OS_WIN
    const auto attributes = GetFileAttributesW(
        reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(path).utf16()));
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT);
#else
    return QFileInfo(path).isSymLink();
#endif
}
class InstallLock {
  public:
    explicit InstallLock(const QString& path) {
        if (reparse(path))
            return;
#ifdef Q_OS_WIN
        handle_ =
            CreateFileW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(path).utf16()),
                        GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
#else
        file_.setFileName(path);
        locked_ = file_.open(QIODevice::ReadWrite) && flock(file_.handle(), LOCK_EX | LOCK_NB) == 0;
#endif
    }
    ~InstallLock() {
#ifdef Q_OS_WIN
        if (handle_ != INVALID_HANDLE_VALUE)
            CloseHandle(handle_);
#endif
    }
    bool locked() const {
#ifdef Q_OS_WIN
        return handle_ != INVALID_HANDLE_VALUE;
#else
        return locked_;
#endif
    }

  private:
#ifdef Q_OS_WIN
    HANDLE handle_ = INVALID_HANDLE_VALUE;
#else
    QFile file_;
    bool locked_ = false;
#endif
};
QString readValue(const QString& path, const QRegularExpression& pattern) {
    QFile file(path);
    if (reparse(path) || !file.open(QIODevice::ReadOnly) || file.size() > 128)
        return {};
    const auto value = QString::fromLatin1(file.readAll()).trimmed();
    return pattern.match(value).hasMatch() ? value : QString();
}
bool atomicText(const QString& path, const QByteArray& data) {
    if (reparse(path))
        return false;
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}
bool safePath(const QString& relative) {
    if (relative.isEmpty() || relative.size() > 4096 || relative.startsWith('/') ||
        relative.contains('\\'))
        return false;
    const QRegularExpression forbidden("[<>:\"|?*\\x00-\\x1f]");
    const QRegularExpression reserved(
        "^(CON|PRN|AUX|NUL|CONIN\\$|CONOUT\\$|CLOCK\\$|COM[1-9\\x{00b9}\\x{00b2}\\x{00b3}]|LPT[1-"
        "9\\x{00b9}\\x{00b2}\\x{00b3}])$",
        QRegularExpression::CaseInsensitiveOption);
    for (const auto& part : relative.split('/')) {
        if (part.isEmpty() || part == "." || part == ".." || part.endsWith('.') ||
            part.endsWith(' ') || forbidden.match(part).hasMatch() ||
            reserved.match(part.section('.', 0, 0)).hasMatch())
            return false;
    }
    return true;
}
bool createParents(const QString& root, const QString& relative) {
    QString path = root;
    const auto parts = relative.split('/');
    for (qsizetype i = 0; i + 1 < parts.size(); ++i) {
        path += '/' + parts[i];
        const QFileInfo info(path);
        if (reparse(path) || (info.exists() && !info.isDir()) ||
            (!info.exists() && !QDir().mkdir(path)))
            return false;
    }
    return true;
}
bool userOwned(const QString& root) {
#ifdef Q_OS_WIN
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return false;
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    QByteArray data(int(size), '\0');
    const bool tokenRead = GetTokenInformation(token, TokenUser, data.data(), size, &size);
    CloseHandle(token);
    if (!tokenRead)
        return false;
    const auto user = reinterpret_cast<TOKEN_USER*>(data.data())->User.Sid;
    PSID owner = nullptr;
    PACL dacl = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    const auto path = QDir::toNativeSeparators(root);
    if (GetNamedSecurityInfoW(reinterpret_cast<const wchar_t*>(path.utf16()), SE_FILE_OBJECT,
                              OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION, &owner,
                              nullptr, &dacl, nullptr, &descriptor) != ERROR_SUCCESS)
        return false;
    bool safe = owner && EqualSid(owner, user) && dacl;
    if (safe) {
        for (DWORD i = 0; i < dacl->AceCount; ++i) {
            void* raw = nullptr;
            if (!GetAce(dacl, i, &raw)) {
                safe = false;
                break;
            }
            const auto header = static_cast<ACE_HEADER*>(raw);
            if (header->AceType == ACCESS_DENIED_ACE_TYPE)
                continue;
            if (header->AceType != ACCESS_ALLOWED_ACE_TYPE) {
                safe = false;
                break;
            }
            const auto ace = static_cast<ACCESS_ALLOWED_ACE*>(raw);
            const auto sid = reinterpret_cast<PSID>(&ace->SidStart);
            constexpr DWORD Writes = FILE_WRITE_DATA | FILE_APPEND_DATA | FILE_WRITE_EA |
                                     FILE_WRITE_ATTRIBUTES | FILE_DELETE_CHILD | DELETE |
                                     WRITE_DAC | WRITE_OWNER | GENERIC_ALL | GENERIC_WRITE;
            // Child-only grants govern the runtime files created below this root.
            // Creator Owner substitutes the actual creator; broad groups do not.
            const bool creatorOwner =
                (header->AceFlags & INHERIT_ONLY_ACE) && IsWellKnownSid(sid, WinCreatorOwnerSid);
            if ((ace->Mask & Writes) && !creatorOwner && !EqualSid(sid, user) &&
                !IsWellKnownSid(sid, WinLocalSystemSid) &&
                !IsWellKnownSid(sid, WinBuiltinAdministratorsSid)) {
                safe = false;
                break;
            }
        }
    }
    LocalFree(descriptor);
    return safe;
#else
    // Allows isolated cross-platform ZIP tests; production activation is Windows-only.
    const QFileInfo info(root);
    return info.ownerId() == getuid() &&
           !(info.permissions() & (QFile::WriteGroup | QFile::WriteOther));
#endif
}
bool protectedState(const QString& directory) {
    if (reparse(directory) || !QFileInfo(directory).isDir() || !userOwned(directory))
        return false;
    for (const auto name : {"current", "previous", "failed-version", "install.lock"}) {
        const auto path = directory + '/' + QString::fromLatin1(name);
        const QFileInfo info(path);
        if (info.exists() && (reparse(path) || !info.isFile() || !userOwned(path)))
            return false;
    }
    return true;
}
QString currentExecutable() {
#ifdef Q_OS_WIN
    std::wstring path(32768, L'\0');
    const auto length = GetModuleFileNameW(nullptr, path.data(), DWORD(path.size()));
    if (!length || length >= path.size())
        return {};
    path.resize(length);
    return QString::fromStdWString(path);
#else
    return {};
#endif
}
} // namespace

PortableAsset WindowsUpdate::asset(const QJsonObject& release, const QString& version) {
    if (!Version.match(version).hasMatch())
        return {};
    const QString name = "OpenPaint-" + version + "-windows-x64-portable.zip";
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
bool WindowsUpdate::safeRoot(const QString& root) {
    const QFileInfo info(root);
    if (root.startsWith("//") || !info.isAbsolute() || !info.isDir() || !info.isWritable() ||
        reparse(root) ||
        info.canonicalFilePath().compare(QDir::cleanPath(QDir::fromNativeSeparators(root)),
                                         Qt::CaseInsensitive) != 0 ||
        !userOwned(root))
        return false;
    const auto path = root + "/openpaint-portable.json";
    QFile marker(path);
    if (reparse(path) || !userOwned(path) || !marker.open(QIODevice::ReadOnly) ||
        marker.size() > 1024)
        return false;
    const auto object = QJsonDocument::fromJson(marker.readAll()).object();
    return object.value("schema").toInt() == 1 &&
           object.value("platform").toString() == "windows" &&
           object.value("architecture").toString() == "x64" &&
           Version.match(object.value("version").toString()).hasMatch();
}
QString WindowsUpdate::runtimeRoot(const QString& executable, QString* slot) {
    if (slot)
        slot->clear();
    const auto path = QFileInfo(executable).canonicalFilePath();
    const QString suffix("/app/openpaint.exe");
    if (!path.endsWith(suffix, Qt::CaseInsensitive))
        return {};
    const auto base = path.left(path.size() - suffix.size());
    const auto name = QFileInfo(base).fileName();
    if (Slot.match(name).hasMatch() && QFileInfo(base).dir().dirName() == ".openpaint-updates") {
        if (slot)
            *slot = name;
        const auto directory = QFileInfo(base).path();
        const auto root = QFileInfo(directory).path();
        if (!safeRoot(root) || !protectedState(directory) || reparse(base) || !userOwned(base) ||
            reparse(base + "/app") || !userOwned(base + "/app") || reparse(path) ||
            !userOwned(path))
            return {};
        return root;
    }
    return safeRoot(base) ? base : QString();
}
QString WindowsUpdate::installationRoot() {
    return runtimeRoot(currentExecutable());
}
UpdateRuntimeLease WindowsUpdate::runtimeLease(const QString& executable) {
    QString slot;
    const auto root = runtimeRoot(executable, &slot);
    if (slot.isEmpty())
        return {};
    UpdateRuntimeLease result{true, {}};
    if (root.isEmpty())
        return result;
    const auto directory = root + "/.openpaint-updates";
    InstallLock lock(directory + "/install.lock");
    if (!lock.locked() || runtimeRoot(executable) != root)
        return result;
    const auto path = directory + '/' + slot + "/.use.lock";
    if (reparse(path) || (QFileInfo::exists(path) && !userOwned(path)))
        return result;
#ifdef Q_OS_WIN
    const auto handle = CreateFileW(path.toStdWString().c_str(), GENERIC_READ | GENERIC_WRITE,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                                    FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle != INVALID_HANDLE_VALUE)
        result.guard = std::shared_ptr<void>(handle, [](void* value) { CloseHandle(value); });
#else
    auto lease = std::make_shared<QFile>(path);
    if (lease->open(QIODevice::ReadWrite) && flock(lease->handle(), LOCK_SH | LOCK_NB) == 0)
        result.guard = lease;
#endif
    return result;
}
bool WindowsUpdate::ready(const QString& root, const QString& version) {
    return safeRoot(root) &&
           readValue(root + "/.openpaint-updates/current", Slot).startsWith('v' + version + '-');
}
PortableStageResult WindowsUpdate::stage(const QString& archiveFile, const PortableAsset& asset,
                                         const QString& root,
                                         const std::shared_ptr<std::atomic_bool>& cancelled) {
    const auto fail = [](const char* message) {
        return PortableStageResult{false, QString::fromLatin1(message)};
    };
    if (!asset.valid() || !Version.match(asset.version).hasMatch() || !safeRoot(root))
        return fail("This Windows installation is not owned exclusively by the current user.");
    QFile baseline(root + "/openpaint-portable.json");
    if (!baseline.open(QIODevice::ReadOnly))
        return fail("The baseline version could not be read.");
    const auto baselineVersion =
        QJsonDocument::fromJson(baseline.readAll()).object().value("version").toString();
    if (!Version.match(baselineVersion).hasMatch() ||
        QVersionNumber::fromString(asset.version) <= QVersionNumber::fromString(baselineVersion))
        return fail("The candidate is not newer than the baseline installation.");
    const auto updates = root + "/.openpaint-updates";
    if (reparse(updates) || !QDir().mkpath(updates) || !protectedState(updates))
        return fail("Could not create a safe update directory.");
    InstallLock lock(updates + "/install.lock");
    if (!lock.locked())
        return fail("Another update operation is active.");
    const auto previous = readValue(updates + "/current", Slot);
    if (!previous.isEmpty()) {
        const auto version = previous.mid(1, previous.indexOf('-') - 1);
        if (QVersionNumber::fromString(version) >= QVersionNumber::fromString(asset.version))
            return {version == asset.version,
                    version == asset.version ? QString()
                                             : QStringLiteral("A newer update is already staged.")};
    }
    qint64 retained = 0;
    QDirIterator existing(updates, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (existing.hasNext()) {
        existing.next();
        retained += existing.fileInfo().size();
        if (retained > 4LL * 1024 * 1024 * 1024)
            return fail("Older versions exceed the update storage budget. Close other OpenPaint "
                        "windows and launch the newest version before retrying.");
    }
    QFile download(archiveFile);
    if (reparse(archiveFile) || !download.open(QIODevice::ReadOnly) ||
        download.size() != asset.size)
        return fail("The update download has the wrong size or cannot be read.");
    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 hashed = 0;
    while (!download.atEnd()) {
        if (cancelled && cancelled->load())
            return fail("Update cancelled.");
        const auto bytes = download.read(1024 * 1024);
        if ((bytes.isEmpty() && download.error() != QFile::NoError) ||
            bytes.size() > asset.size - hashed)
            return fail("The update download could not be read.");
        hashed += bytes.size();
        hash.addData(bytes);
    }
    if (hashed != asset.size || hash.result() != asset.sha256)
        return fail("The update checksum does not match GitHub's metadata.");
    if (!download.seek(0))
        return fail("The verified update could not be rewound.");
    const QStorageInfo storage(root);
    if (storage.isValid() && storage.bytesAvailable() < asset.size * 3 + 64 * 1024 * 1024)
        return fail("There is not enough free space for the update.");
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
    const int opened = archive_read_open_fd(reader.get(), download.handle(), 64 * 1024);
    if (opened != ARCHIVE_OK)
        return fail("The update ZIP could not be opened.");
    const auto prefix = "OpenPaint-" + asset.version + "-windows-x64";
    QSet<QString> names;
    int entries = 0, status = 0;
    qint64 expanded = 0;
    struct archive_entry* entry = nullptr;
    while ((status = archive_read_next_header(reader.get(), &entry)) == ARCHIVE_OK) {
        if ((cancelled && cancelled->load()) || ++entries > 50000)
            return fail("Update cancelled or ZIP entry limit exceeded.");
        auto name = QString::fromUtf8(archive_entry_pathname(entry));
        if (name.endsWith('/'))
            name.chop(1);
        if (!safePath(name) || !name.startsWith(prefix + '/'))
            return fail("The update ZIP contains an unsafe path.");
        const auto relative = name.mid(prefix.size() + 1);
        const auto top = relative.section('/', 0, 0).toCaseFolded();
        if (top == ".use.lock" || top == ".openpaint-updates")
            return fail("The update ZIP contains reserved updater state.");
        if (names.contains(relative.toCaseFolded()) || archive_entry_hardlink(entry) ||
            archive_entry_symlink(entry) || !createParents(staging.path(), relative))
            return fail("The update ZIP contains conflicting paths or links.");
        names.insert(relative.toCaseFolded());
        const auto output = staging.filePath(relative);
        const auto type = archive_entry_filetype(entry);
        if (type == AE_IFDIR) {
            if (!QDir().mkpath(output))
                return fail("Could not create an update directory.");
            continue;
        }
        const qint64 size = archive_entry_size(entry);
        if (type != AE_IFREG || size < 0 || size > PortableUpdate::MaxDownload ||
            expanded > MaxExpanded - size || QFileInfo::exists(output))
            return fail("The update ZIP contains an unsupported or excessive file.");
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
                return fail("The update ZIP is truncated or a file could not be written.");
            written += count;
        }
        if (written != size || !file.commit())
            return fail("An update file could not be committed.");
    }
    if (status != ARCHIVE_EOF || !safeRoot(staging.path()) ||
        !QFileInfo(staging.filePath("app/openpaint.exe")).isFile() ||
        reparse(staging.filePath("app/openpaint.exe")))
        return fail("The update is not a complete Windows package.");
    QFile marker(staging.filePath("openpaint-portable.json"));
    if (!marker.open(QIODevice::ReadOnly) ||
        QJsonDocument::fromJson(marker.readAll()).object().value("version").toString() !=
            asset.version)
        return fail("The package version does not match the release.");
    // Windows cannot rename a directory while one of its files is open without
    // delete sharing. Validation is complete; release our marker handle before
    // promoting the whole directory to its immutable version slot.
    marker.close();
    if (cancelled && cancelled->load())
        return fail("Update cancelled.");
    const auto slot =
        'v' + asset.version + '-' + QString::fromLatin1(asset.sha256.toHex().left(16));
    const auto destination = updates + '/' + slot;
    if (QFileInfo::exists(destination) || reparse(destination) ||
        !QDir().rename(staging.path(), destination))
        return fail("The update destination is already present or unavailable.");
    staging.setAutoRemove(false);
    if (!atomicText(updates + "/previous", previous.toLatin1() + '\n') ||
        !atomicText(updates + "/current", slot.toLatin1() + '\n')) {
        QDir(destination).removeRecursively();
        return fail("The update could not be activated. Your current version is unchanged.");
    }
    return {true, {}};
}
bool WindowsUpdate::initializeProcess() {
#ifdef Q_OS_WIN
    static HANDLE editor = CreateMutexW(nullptr, FALSE, L"Local\\OpenPaint.Editor");
    if (!editor)
        return false;
    const HANDLE installing = OpenMutexW(SYNCHRONIZE, FALSE, L"Local\\OpenPaint.Installing");
    if (installing) {
        CloseHandle(installing);
        return false;
    }
    static const auto lease = runtimeLease(currentExecutable());
    return lease.ready();
#else
    return true;
#endif
}
void WindowsUpdate::acknowledgeStartup() {
    const auto root = installationRoot();
    const auto marker = QDir::fromNativeSeparators(qEnvironmentVariable("OPENPAINT_UPDATE_HEALTH"));
    const QFileInfo info(marker);
    if (root.isEmpty())
        return;
    (void)QtConcurrent::run([root] { cleanup(root); });
    if (info.absolutePath().compare(root + "/.openpaint-updates", Qt::CaseInsensitive) != 0 ||
        !info.fileName().startsWith("health-") || !info.isFile() || reparse(marker) ||
        info.size() != 0)
        return;
    atomicText(marker, "ready\n");
}
QString WindowsUpdate::failedVersion(const QString& root) {
    return safeRoot(root) ? readValue(root + "/.openpaint-updates/failed-version", Version)
                          : QString();
}
bool WindowsUpdate::clearFailure(const QString& root) {
    if (!safeRoot(root))
        return false;
    const auto directory = root + "/.openpaint-updates";
    if (!QFileInfo::exists(directory))
        return true;
    if (!protectedState(directory))
        return false;
    InstallLock lock(directory + "/install.lock");
    return lock.locked() && atomicText(directory + "/failed-version", "\n");
}
void WindowsUpdate::cleanup(const QString& root) {
    if (!safeRoot(root))
        return;
    const auto directory = root + "/.openpaint-updates";
    if (!protectedState(directory))
        return;
    InstallLock lock(directory + "/install.lock");
    if (!lock.locked())
        return;
    const auto current = readValue(directory + "/current", Slot),
               previous = readValue(directory + "/previous", Slot);
    for (const auto& slot :
         QDir(directory).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
        if (!Slot.match(slot).hasMatch() || slot == current || slot == previous)
            continue;
        const auto path = directory + '/' + slot;
        if (reparse(path) || reparse(path + "/.use.lock"))
            continue;
        bool unused = false;
        {
            InstallLock lease(path + "/.use.lock");
            unused = lease.locked();
        }
        // Launcher acquires its shared lease while holding install.lock, so no
        // new process can enter this old slot between this check and deletion.
        if (unused)
            QDir(path).removeRecursively();
    }
}
