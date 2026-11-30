// SPDX-License-Identifier: GPL-3.0-or-later
#include "MacUpdateState.h"
#import <Foundation/Foundation.h>
#include <array>
#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <spawn.h>
#include <sys/acl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utility>

extern char** environ;
namespace openpaint::macupdate {
namespace fs = std::filesystem;
namespace {
bool noWriteAcl(const std::string& path) {
    acl_t acl = acl_get_file(path.c_str(), ACL_TYPE_EXTENDED);
    if (!acl)
        return errno == ENOENT || errno == ENOTSUP;
    acl_entry_t entry;
    int next = ACL_FIRST_ENTRY;
    bool safe = true;
    while (acl_get_entry(acl, next, &entry) == 0) {
        next = ACL_NEXT_ENTRY;
        acl_tag_t tag;
        acl_permset_t permissions;
        if (acl_get_tag_type(entry, &tag) || acl_get_permset(entry, &permissions)) {
            safe = false;
            break;
        }
        if (tag != ACL_EXTENDED_ALLOW)
            continue;
        for (const auto permission :
             {ACL_WRITE_DATA, ACL_APPEND_DATA, ACL_WRITE_ATTRIBUTES, ACL_WRITE_EXTATTRIBUTES,
              ACL_DELETE, ACL_DELETE_CHILD, ACL_WRITE_SECURITY, ACL_CHANGE_OWNER})
            if (acl_get_perm_np(permissions, permission) == 1)
                safe = false;
    }
    acl_free(acl);
    return safe;
}
std::string canonical(const std::string& path) {
    std::array<char, PATH_MAX> resolved{};
    return realpath(path.c_str(), resolved.data()) ? resolved.data() : std::string();
}
std::string randomName() {
    std::array<unsigned char, 16> bytes{};
    arc4random_buf(bytes.data(), bytes.size());
    constexpr char hex[] = "0123456789abcdef";
    std::string text;
    for (const auto byte : bytes) {
        text += hex[byte >> 4];
        text += hex[byte & 15];
    }
    return text;
}
Descriptor file(const std::string& path, int flags) {
    Descriptor value(open(path.c_str(), flags | O_NOFOLLOW | O_CLOEXEC, 0600));
    struct stat info {};
    if (!value || fstat(value.get(), &info) || !S_ISREG(info.st_mode) || info.st_uid != getuid() ||
        (info.st_mode & 022) || !noWriteAcl(path))
        return {};
    return value;
}
bool syncParent(const std::string& path) {
    Descriptor directory(open(fs::path(path).parent_path().c_str(), O_RDONLY | O_DIRECTORY));
    return directory && fsync(directory.get()) == 0;
}
NSData* boundedData(const std::string& path, size_t maximum) {
    if (canonical(path) != path)
        return nil;
    Descriptor input(open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC));
    struct stat info {};
    if (!input || fstat(input.get(), &info) || !S_ISREG(info.st_mode) || info.st_size <= 0 ||
        uint64_t(info.st_size) > maximum)
        return nil;
    std::string bytes(size_t(info.st_size), '\0');
    if (read(input.get(), bytes.data(), bytes.size()) != ssize_t(bytes.size()))
        return nil;
    return [NSData dataWithBytes:bytes.data() length:bytes.size()];
}
bool arm64Executable(const std::string& path) {
    auto executable = file(path, O_RDONLY);
    mach_header_64 header{};
    return executable && read(executable.get(), &header, sizeof(header)) == sizeof(header) &&
           header.magic == MH_MAGIC_64 && header.cputype == CPU_TYPE_ARM64 &&
           header.filetype == MH_EXECUTE;
}
void cleanupSlots(const std::string& state) {
    const auto previous = readValue(state + "/previous");
    const auto pending = readValue(state + "/pending");
    const auto activating = readValue(state + "/activating");
    std::error_code error;
    fs::directory_iterator iterator(state, error), end;
    if (error)
        return;
    for (; iterator != end; iterator.increment(error)) {
        if (error)
            return;
        const auto name = iterator->path().filename().string();
        if (!validSlot(name) || name == previous || name == pending || name == activating ||
            !privatePath(iterator->path().string(), true))
            continue;
        const auto bundle = iterator->path() / "OpenPaint.app";
        if (bundleVersion(bundle.string()).empty())
            continue;
        fs::remove_all(iterator->path(), error);
        error.clear();
    }
}
bool exchange(const std::string& application, const std::string& state, const std::string& slot) {
    return validSlot(slot) &&
           renameatx_np(AT_FDCWD, application.c_str(), AT_FDCWD,
                        (state + '/' + slot + "/OpenPaint.app").c_str(), RENAME_SWAP) == 0 &&
           syncParent(application) && syncParent(state + '/' + slot + "/OpenPaint.app");
}
bool newer(const std::string& candidate, const std::string& installed) {
    if (!stableVersion(candidate) || !stableVersion(installed))
        return false;
    std::array<unsigned long, 3> a{}, b{};
    size_t left = 0, right = 0;
    for (size_t i = 0; i < 3; ++i) {
        a[i] = std::stoul(candidate.substr(left));
        b[i] = std::stoul(installed.substr(right));
        left = candidate.find('.', left) + 1;
        right = installed.find('.', right) + 1;
    }
    return a > b;
}
bool recover(const std::string& application, const std::string& state) {
    const auto journal = readValue(state + "/activating");
    if (journal.empty())
        return true;
    if (!validSlot(journal))
        return false;
    const auto version = journal.substr(1, journal.find('-') - 1);
    if (bundleVersion(application) == version) {
        if (readValue(state + "/confirmed") == journal)
            return atomicText(state + "/previous", journal + '\n') &&
                   atomicText(state + "/pending", "\n") && atomicText(state + "/activating", "\n");
        const auto previous = state + '/' + journal + "/OpenPaint.app";
        if (!verifyBundle(previous) || !exchange(application, state, journal) ||
            !atomicText(state + "/failed-version", version + '\n'))
            return false;
    }
    // If the exchange never happened, the original bundle is still installed.
    return atomicText(state + "/pending", "\n") && atomicText(state + "/activating", "\n");
}
} // namespace
Descriptor::~Descriptor() {
    reset();
}
Descriptor::Descriptor(Descriptor&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
Descriptor& Descriptor::operator=(Descriptor&& other) noexcept {
    reset();
    fd_ = std::exchange(other.fd_, -1);
    return *this;
}
void Descriptor::reset() {
    if (fd_ >= 0)
        close(std::exchange(fd_, -1));
}
bool stableVersion(const std::string& value) {
    size_t at = 0;
    for (int component = 0; component < 3; ++component) {
        const auto start = at;
        while (at < value.size() && value[at] >= '0' && value[at] <= '9')
            ++at;
        if (at == start || at - start > 9 || (at - start > 1 && value[start] == '0'))
            return false;
        if (component < 2 && (at == value.size() || value[at++] != '.'))
            return false;
    }
    return at == value.size();
}
bool validSlot(const std::string& value) {
    if (value.empty() || value.front() != 'v' || value.size() > 64)
        return false;
    const auto dash = value.find('-');
    if (dash == std::string::npos || !stableVersion(value.substr(1, dash - 1)) ||
        value.size() - dash != 17)
        return false;
    for (size_t at = dash + 1; at < value.size(); ++at)
        if (!((value[at] >= '0' && value[at] <= '9') || (value[at] >= 'a' && value[at] <= 'f')))
            return false;
    return true;
}
std::string executableBundle() {
    std::array<char, PATH_MAX> path{};
    uint32_t size = path.size();
    if (_NSGetExecutablePath(path.data(), &size))
        return {};
    const fs::path executable(canonical(path.data()));
    const auto macos = executable.parent_path();
    const auto contents = macos.parent_path();
    const auto application = contents.parent_path();
    if (macos.filename() != "MacOS" || contents.filename() != "Contents" ||
        application.extension() != ".app")
        return {};
    return application.string();
}
std::string stateDirectory(const std::string& application) {
    const fs::path path(application);
    return (path.parent_path() / ('.' + path.filename().string() + ".openpaint-updates")).string();
}
bool stagedBundle(const std::string& application) {
    const auto slot = fs::path(application).parent_path();
    const auto state = slot.parent_path().filename().string();
    return validSlot(slot.filename().string()) && state.starts_with('.') &&
           state.ends_with(".app.openpaint-updates");
}
std::string bundleVersion(const std::string& application) {
    @autoreleasepool {
        NSData* data = boundedData(application + "/Contents/Resources/openpaint-update.json", 1024);
        if (!data)
            return {};
        id object = [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
        if (![object isKindOfClass:[NSDictionary class]] || [object count] != 4 ||
            ![object[@"schema"] isEqual:@1] || ![object[@"platform"] isEqual:@"macos"] ||
            ![object[@"architecture"] isEqual:@"arm64"] ||
            ![object[@"version"] isKindOfClass:[NSString class]])
            return {};
        NSString* version = object[@"version"];
        const std::string text(version.UTF8String);
        if (text.size() > 100 || !stableVersion(text.substr(0, text.find('-'))))
            return {};
        for (char c : text)
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  c == '.' || c == '-'))
                return {};
        NSData* plist = boundedData(application + "/Contents/Info.plist", 64 * 1024);
        if (!plist)
            return {};
        id info = [NSPropertyListSerialization propertyListWithData:plist
                                                            options:NSPropertyListImmutable
                                                             format:nil
                                                              error:nil];
        if (![info isKindOfClass:[NSDictionary class]])
            return {};
        NSString* core = [NSString stringWithUTF8String:text.substr(0, text.find('-')).c_str()];
        if (![info[@"CFBundleIdentifier"] isEqual:@"io.github.AfshinKI.OpenPaint"] ||
            ![info[@"CFBundleExecutable"] isEqual:@"OpenPaint"] ||
            ![info[@"OpenPaintVersion"] isEqual:version] ||
            ![info[@"CFBundleShortVersionString"] isEqual:core])
            return {};
        return text;
    }
}
bool privatePath(const std::string& path, bool directory) {
    struct stat info {};
    return lstat(path.c_str(), &info) == 0 && info.st_uid == getuid() &&
           (directory ? S_ISDIR(info.st_mode) : S_ISREG(info.st_mode)) && !(info.st_mode & 022) &&
           canonical(path) == path && noWriteAcl(path);
}
bool eligible(const std::string& application) {
    return !application.empty() && fs::path(application).extension() == ".app" &&
           !stagedBundle(application) &&
           application.find("/AppTranslocation/") == std::string::npos &&
           privatePath(application, true) &&
           privatePath(fs::path(application).parent_path().string(), true) &&
           privatePath(application + "/Contents/Info.plist", false) &&
           privatePath(application + "/Contents/Resources/openpaint-update.json", false) &&
           access(application.c_str(), W_OK) == 0 &&
           access(fs::path(application).parent_path().c_str(), W_OK) == 0 &&
           !bundleVersion(application).empty();
}
bool verifyBundle(const std::string& application) {
    if (!privatePath(application, true) || bundleVersion(application).empty() ||
        !arm64Executable(application + "/Contents/MacOS/OpenPaint") ||
        !arm64Executable(application + "/Contents/MacOS/OpenPaintEditor"))
        return false;
    std::error_code error;
    fs::recursive_directory_iterator iterator(application, error), end;
    if (error)
        return false;
    for (; iterator != end; iterator.increment(error)) {
        if (error)
            return false;
        const auto path = iterator->path().string();
        struct stat info {};
        if (lstat(path.c_str(), &info) || info.st_uid != getuid())
            return false;
        if (S_ISLNK(info.st_mode)) {
            if (!canonical(path).starts_with(application + '/'))
                return false;
        } else if (!privatePath(path, S_ISDIR(info.st_mode)))
            return false;
    }
    if (error)
        return false;
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    const char* arguments[] = {"/usr/bin/codesign", "--verify",          "--deep",
                               "--strict",          application.c_str(), nullptr};
    pid_t pid = 0;
    const int result =
        posix_spawn(&pid, arguments[0], &actions, nullptr, const_cast<char**>(arguments), environ);
    posix_spawn_file_actions_destroy(&actions);
    if (result)
        return false;
    int status = 0;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR)
            return false;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}
Descriptor stateLock(const std::string& application, bool create) {
    if (!eligible(application))
        return {};
    const auto state = stateDirectory(application);
    if (create && mkdir(state.c_str(), 0700) && errno != EEXIST)
        return {};
    if (!privatePath(state, true))
        return {};
    auto lock = file(state + "/install.lock", O_RDWR | O_CREAT);
    if (!lock || flock(lock.get(), LOCK_EX | LOCK_NB))
        return {};
    return lock;
}
Descriptor runtimeLease(const std::string& application) {
    auto lock = stateLock(application);
    if (!lock)
        return {};
    auto lease = file(stateDirectory(application) + "/runtime.lock", O_RDWR | O_CREAT);
    if (!lease || flock(lease.get(), LOCK_SH | LOCK_NB))
        return {};
    return lease;
}
std::string readValue(const std::string& path) {
    auto input = file(path, O_RDONLY);
    if (!input)
        return {};
    std::array<char, 129> buffer{};
    const auto size = read(input.get(), buffer.data(), buffer.size());
    if (size < 0 || size > 128)
        return {};
    std::string value(buffer.data(), size_t(size));
    if (value.ends_with('\n'))
        value.pop_back();
    return value;
}
bool atomicText(const std::string& path, const std::string& value) {
    struct stat info {};
    if (lstat(path.c_str(), &info) == 0 && !privatePath(path, false))
        return false;
    const auto temporary = path + '.' + randomName();
    auto output = file(temporary, O_WRONLY | O_CREAT | O_EXCL);
    if (!output)
        return false;
    const bool written = write(output.get(), value.data(), value.size()) == ssize_t(value.size()) &&
                         fsync(output.get()) == 0;
    output.reset();
    if (!written || rename(temporary.c_str(), path.c_str()) != 0 || !syncParent(path)) {
        unlink(temporary.c_str());
        return false;
    }
    return true;
}
bool prepare(const std::string& application, Session& session) {
    session.application = application;
    if (stagedBundle(application) || bundleVersion(application).empty())
        return false;
    if (!eligible(application))
        return true; // Shared/read-only/translocated packages remain manually managed.
    auto lock = stateLock(application);
    if (!lock)
        return false;
    session.state = stateDirectory(application);
    session.lease = file(session.state + "/runtime.lock", O_RDWR | O_CREAT);
    if (!session.lease)
        return false;
    const bool exclusive = flock(session.lease.get(), LOCK_EX | LOCK_NB) == 0;
    if (exclusive) {
        if (!recover(application, session.state))
            return false;
        cleanupSlots(session.state);
        const auto pending = readValue(session.state + "/pending");
        if (!pending.empty()) {
            if (!validSlot(pending))
                return false;
            const auto candidate = session.state + '/' + pending + "/OpenPaint.app";
            const auto version = pending.substr(1, pending.find('-') - 1);
            // A manual reinstall may be newer than a previously staged update.
            if (!newer(version, bundleVersion(application))) {
                if (!atomicText(session.state + "/pending", "\n"))
                    return false;
            } else if (bundleVersion(candidate) != version || !verifyBundle(candidate)) {
                // Corruption before activation must not make the intact installed
                // application unavailable. Never run the rejected candidate.
                if (!atomicText(session.state + "/failed-version", version + '\n') ||
                    !atomicText(session.state + "/pending", "\n"))
                    return false;
            } else if (!atomicText(session.state + "/activating", pending + '\n') ||
                       !exchange(application, session.state, pending))
                return false;
            else
                session.activatedHere = true;
        }
    }
    if (flock(session.lease.get(), LOCK_SH | LOCK_NB))
        return false;
    session.activation = readValue(session.state + "/activating");
    session.unconfirmed = validSlot(session.activation);
    session.health = session.state + "/health-" + randomName();
    return atomicText(session.health, "");
}
bool acknowledge(const std::string& application, const std::string& health) {
    auto lock = stateLock(application);
    if (!lock)
        return false;
    const auto state = stateDirectory(application);
    if (fs::path(health).parent_path() != state ||
        !fs::path(health).filename().string().starts_with("health-") ||
        !privatePath(health, false) || !readValue(health).empty())
        return false;
    const auto journal = readValue(state + "/activating");
    if (!journal.empty()) {
        if (!validSlot(journal) ||
            bundleVersion(application) != journal.substr(1, journal.find('-') - 1) ||
            !atomicText(state + "/confirmed", journal + '\n') ||
            !atomicText(state + "/previous", journal + '\n') ||
            !atomicText(state + "/pending", "\n") || !atomicText(state + "/activating", "\n"))
            return false;
    }
    return atomicText(health, "ready\n");
}
bool healthy(const Session& session) {
    return (!session.health.empty() && readValue(session.health) == "ready") ||
           (session.unconfirmed && readValue(session.state + "/confirmed") == session.activation);
}
void cleanup(const std::string& application) {
    auto lock = stateLock(application);
    if (!lock)
        return;
    const auto state = stateDirectory(application);
    auto lease = file(state + "/runtime.lock", O_RDWR | O_CREAT);
    if (lease && flock(lease.get(), LOCK_EX | LOCK_NB) == 0)
        cleanupSlots(state);
}
} // namespace openpaint::macupdate
