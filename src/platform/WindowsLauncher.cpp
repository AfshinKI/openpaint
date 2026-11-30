// SPDX-License-Identifier: GPL-3.0-or-later
// Native bootstrapper: no Qt runtime is loaded before a version is selected.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "WindowsLauncherArguments.h"
#include <array>
#include <bcrypt.h>
#include <shellapi.h>
#include <string>
#include <utility>
#include <vector>

namespace {
using openpaint::launcher::quoteArgument;
using openpaint::launcher::validSlot;
class Handle {
  public:
    Handle() = default;
    explicit Handle(HANDLE value) : value_(value) {}
    ~Handle() {
        reset();
    }
    Handle(Handle&& other) noexcept : value_(std::exchange(other.value_, INVALID_HANDLE_VALUE)) {}
    Handle& operator=(Handle&& other) noexcept {
        reset(std::exchange(other.value_, INVALID_HANDLE_VALUE));
        return *this;
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    explicit operator bool() const {
        return value_ != INVALID_HANDLE_VALUE && value_ != nullptr;
    }
    HANDLE get() const {
        return value_;
    }
    void reset(HANDLE value = INVALID_HANDLE_VALUE) {
        if (*this)
            CloseHandle(value_);
        value_ = value;
    }

  private:
    HANDLE value_ = INVALID_HANDLE_VALUE;
};

bool commandOnly = false;
int fail(const wchar_t* message) {
    if (commandOnly) {
        const int length =
            WideCharToMultiByte(CP_UTF8, 0, message, -1, nullptr, 0, nullptr, nullptr);
        if (length > 0) {
            std::string text(size_t(length), '\0');
            WideCharToMultiByte(CP_UTF8, 0, message, -1, text.data(), length, nullptr, nullptr);
            text.back() = '\n';
            DWORD written = 0;
            WriteFile(GetStdHandle(STD_ERROR_HANDLE), text.data(), DWORD(text.size()), &written,
                      nullptr);
        }
    } else {
        MessageBoxW(nullptr, message, L"OpenPaint", MB_OK | MB_ICONERROR);
    }
    return 1;
}
std::wstring canonical(HANDLE handle) {
    std::wstring path(32768, L'\0');
    const DWORD length = GetFinalPathNameByHandleW(handle, path.data(), DWORD(path.size()),
                                                   FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (!length || length >= path.size())
        return {};
    path.resize(length);
    return path;
}
std::wstring ordinaryPath(std::wstring path) {
    if (path.starts_with(L"\\\\?\\") && path.size() > 6 && path[5] == L':')
        path.erase(0, 4);
    return path;
}
std::wstring longPath(const std::wstring& path) {
    std::wstring expanded(32768, L'\0');
    const DWORD length = GetLongPathNameW(path.c_str(), expanded.data(), DWORD(expanded.size()));
    if (!length || length >= expanded.size())
        return {};
    expanded.resize(length);
    return ordinaryPath(std::move(expanded));
}
bool samePath(const std::wstring& first, const std::wstring& second) {
    return CompareStringOrdinal(first.c_str(), -1, second.c_str(), -1, TRUE) == CSTR_EQUAL;
}
Handle openChecked(const std::wstring& path, bool directory, DWORD access = GENERIC_READ,
                   DWORD sharing = FILE_SHARE_READ, DWORD creation = OPEN_EXISTING) {
    Handle handle(CreateFileW(path.c_str(), access, sharing, nullptr, creation,
                              FILE_FLAG_OPEN_REPARSE_POINT |
                                  (directory ? FILE_FLAG_BACKUP_SEMANTICS : FILE_ATTRIBUTE_NORMAL),
                              nullptr));
    BY_HANDLE_FILE_INFORMATION information{};
    if (!handle || !GetFileInformationByHandle(handle.get(), &information) ||
        (information.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
        bool(information.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != directory ||
        !samePath(ordinaryPath(canonical(handle.get())), ordinaryPath(path)))
        return {};
    return handle;
}
std::string readSmall(const std::wstring& path, DWORD maximum) {
    auto file = openChecked(path, false, GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE);
    LARGE_INTEGER size{};
    if (!file || !GetFileSizeEx(file.get(), &size) || size.QuadPart < 0 || size.QuadPart > maximum)
        return {};
    std::string data(size_t(size.QuadPart), '\0');
    DWORD read = 0;
    if (!ReadFile(file.get(), data.data(), DWORD(data.size()), &read, nullptr) ||
        read != data.size())
        return {};
    return data;
}
std::wstring readSlot(const std::wstring& path) {
    auto value = readSmall(path, 128);
    if (value.ends_with("\n"))
        value.pop_back();
    if (value.ends_with("\r"))
        value.pop_back();
    const std::wstring wide(value.begin(), value.end());
    return validSlot(wide) ? wide : std::wstring();
}
std::wstring nonce() {
    std::array<unsigned char, 16> bytes{};
    if (BCryptGenRandom(nullptr, bytes.data(), ULONG(bytes.size()),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        return {};
    constexpr wchar_t hex[] = L"0123456789abcdef";
    std::wstring result;
    for (const auto byte : bytes) {
        result += hex[byte >> 4];
        result += hex[byte & 15];
    }
    return result;
}
Handle installLock(const std::wstring& directory) {
    const auto until = GetTickCount64() + 3000;
    do {
        auto lock = openChecked(directory + L"\\install.lock", false, GENERIC_READ | GENERIC_WRITE,
                                0, OPEN_ALWAYS);
        if (lock)
            return lock;
        if (GetLastError() != ERROR_SHARING_VIOLATION && GetLastError() != ERROR_LOCK_VIOLATION)
            return {};
        Sleep(25);
    } while (GetTickCount64() < until);
    return {};
}
bool atomicText(const std::wstring& path, const std::string& data) {
    const auto random = nonce();
    if (random.empty())
        return false;
    const auto temporary = path + L"." + random + L".tmp";
    auto file = openChecked(temporary, false, GENERIC_WRITE, 0, CREATE_NEW);
    if (!file)
        return false;
    DWORD written = 0;
    const bool ok = WriteFile(file.get(), data.data(), DWORD(data.size()), &written, nullptr) &&
                    written == data.size() && FlushFileBuffers(file.get());
    file.reset();
    const DWORD attributes = GetFileAttributesW(path.c_str());
    const bool safe = attributes == INVALID_FILE_ATTRIBUTES ||
                      !(attributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY));
    if (!ok || !safe ||
        !MoveFileExW(temporary.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temporary.c_str());
        return false;
    }
    return true;
}
struct Launch {
    std::wstring slot, executable, health;
    Handle updatesDirectory, version, app, lease, executableHandle;
};
bool prepare(const std::wstring& root, const std::wstring& updates, Launch& launch,
             const std::wstring& rejected = {}) {
    launch.updatesDirectory =
        openChecked(updates, true, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE);
    Handle lock;
    if (launch.updatesDirectory) {
        lock = installLock(updates);
        if (!lock)
            return false;
        launch.slot = readSlot(updates + L"\\current");
        if (!rejected.empty() && launch.slot == rejected)
            return false;
    }
    std::wstring base = root;
    if (!launch.slot.empty()) {
        base = updates + L"\\" + launch.slot;
        launch.version =
            openChecked(base, true, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE);
        if (!launch.version)
            return false;
        launch.lease = openChecked(base + L"\\.use.lock", false, GENERIC_READ | GENERIC_WRITE,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE, OPEN_ALWAYS);
        if (!launch.lease)
            return false;
    }
    if (launch.updatesDirectory) {
        const auto random = nonce();
        if (random.empty())
            return false;
        launch.health = updates + L"\\health-" + random;
        auto health = openChecked(launch.health, false, GENERIC_WRITE, 0, CREATE_NEW);
        if (!health)
            return false;
    }
    launch.app = openChecked(base + L"\\app", true, FILE_READ_ATTRIBUTES,
                             FILE_SHARE_READ | FILE_SHARE_WRITE);
    launch.executable = base + L"\\app\\openpaint.exe";
    launch.executableHandle = openChecked(launch.executable, false);
    return launch.app && launch.executableHandle;
}
Handle standardHandle(DWORD kind, DWORD access) {
    HANDLE duplicate = nullptr;
    const auto source = GetStdHandle(kind);
    if (source && source != INVALID_HANDLE_VALUE &&
        DuplicateHandle(GetCurrentProcess(), source, GetCurrentProcess(), &duplicate, 0, TRUE,
                        DUPLICATE_SAME_ACCESS))
        return Handle(duplicate);
    SECURITY_ATTRIBUTES security{sizeof(security), nullptr, TRUE};
    return Handle(CreateFileW(L"NUL", access, FILE_SHARE_READ | FILE_SHARE_WRITE, &security,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
}
struct Result {
    bool started = false;
    DWORD code = 1;
};
Result run(const Launch& launch, const std::wstring& root,
           const std::vector<std::wstring>& arguments) {
    std::wstring command = quoteArgument(launch.executable);
    for (const auto& argument : arguments)
        command += L" " + quoteArgument(argument);
    if (command.size() >= 32767 ||
        !SetEnvironmentVariableW(L"OPENPAINT_WINDOWS_ROOT", root.c_str()) ||
        (!SetEnvironmentVariableW(L"OPENPAINT_UPDATE_HEALTH",
                                  launch.health.empty() ? nullptr : launch.health.c_str()) &&
         !(launch.health.empty() && GetLastError() == ERROR_ENVVAR_NOT_FOUND)))
        return {};
    auto input = standardHandle(STD_INPUT_HANDLE, GENERIC_READ);
    auto output = standardHandle(STD_OUTPUT_HANDLE, GENERIC_WRITE);
    auto error = standardHandle(STD_ERROR_HANDLE, GENERIC_WRITE);
    if (!input || !output || !error)
        return {};
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = input.get();
    startup.StartupInfo.hStdOutput = output.get();
    startup.StartupInfo.hStdError = error.get();
    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
    std::vector<unsigned char> storage(bytes);
    startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &bytes))
        return {};
    const HANDLE handles[] = {input.get(), output.get(), error.get()};
    if (!UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                   const_cast<HANDLE*>(handles), sizeof(handles), nullptr,
                                   nullptr)) {
        DeleteProcThreadAttributeList(startup.lpAttributeList);
        return {};
    }
    PROCESS_INFORMATION process{};
    const bool started = CreateProcessW(launch.executable.c_str(), command.data(), nullptr, nullptr,
                                        TRUE, CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT,
                                        nullptr, nullptr, &startup.StartupInfo, &process);
    DeleteProcThreadAttributeList(startup.lpAttributeList);
    if (!started)
        return {};
    Handle child(process.hProcess), thread(process.hThread);
    // Do not terminate a slow process: it may already contain unsaved artwork.
    // Keeping the launcher alive retains the version lease until the editor exits.
    if (WaitForSingleObject(child.get(), INFINITE) != WAIT_OBJECT_0)
        return {true, 1};
    DWORD code = 1;
    GetExitCodeProcess(child.get(), &code);
    return {true, code};
}
bool rollback(const std::wstring& root, const std::wstring& updates, const std::wstring& failed) {
    auto directory =
        openChecked(updates, true, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE);
    auto lock = directory ? installLock(updates) : Handle();
    if (!lock)
        return false;
    if (readSlot(updates + L"\\current") != failed)
        return true;
    auto previous = readSlot(updates + L"\\previous");
    if (previous == failed)
        previous.clear();
    if (!previous.empty()) {
        auto version = openChecked(updates + L"\\" + previous, true);
        auto app = openChecked(updates + L"\\" + previous + L"\\app", true);
        auto executable = openChecked(updates + L"\\" + previous + L"\\app\\openpaint.exe", false);
        if (!version || !app || !executable)
            previous.clear();
    }
    const auto version = failed.substr(1, failed.find(L'-') - 1);
    const std::string versionText(version.begin(), version.end());
    const std::string previousText(previous.begin(), previous.end());
    (void)root;
    return atomicText(updates + L"\\failed-version", versionText + '\n') &&
           atomicText(updates + L"\\previous", "\n") &&
           atomicText(updates + L"\\current", previousText + '\n');
}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int count = 0;
    auto** parsed = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!parsed)
        return 1;
    std::vector<std::wstring> arguments;
    for (int i = 1; i < count; ++i) {
        arguments.emplace_back(parsed[i]);
        const auto& arg = arguments.back();
        commandOnly |= arg == L"--version" || arg == L"-v" || arg == L"--help" || arg == L"-h" ||
                       arg == L"--help-all";
    }
    LocalFree(parsed);

    Handle running(CreateMutexW(nullptr, FALSE, L"Local\\OpenPaint.Editor"));
    if (!running)
        return fail(L"OpenPaint could not reserve its application session.");
    Handle installing(OpenMutexW(SYNCHRONIZE, FALSE, L"Local\\OpenPaint.Installing"));
    if (installing)
        return fail(L"OpenPaint is being installed or removed. Try again when setup finishes.");
    std::wstring module(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, module.data(), DWORD(module.size()));
    if (!length || length >= module.size())
        return fail(L"OpenPaint could not locate its installation.");
    module.resize(length);
    const auto slash = module.find_last_of(L"\\/");
    if (slash == std::wstring::npos)
        return 1;
    // GetModuleFileName preserves the spelling used to launch the executable,
    // including DOS short names. Expand those names without following junctions;
    // openChecked still compares the opened object's final path and rejects any
    // reparse-point redirection in the installation ancestry.
    const auto root = longPath(module.substr(0, slash));
    if (root.empty())
        return fail(L"OpenPaint could not resolve its installation directory.");
    // Hold directories without delete sharing while a child is running. Reparse
    // points and changed paths cannot redirect a selected version outside root.
    auto rootHandle =
        openChecked(root, true, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE);
    if (!rootHandle)
        return fail(L"The OpenPaint installation directory could not be validated. Reinstall the "
                    L"application in a regular local folder.");
    auto marker = openChecked(root + L"\\openpaint-portable.json", false);
    LARGE_INTEGER markerSize{};
    if (!marker || !GetFileSizeEx(marker.get(), &markerSize) || markerSize.QuadPart <= 0 ||
        markerSize.QuadPart > 1024)
        return fail(L"The OpenPaint installation metadata is missing or unreadable. Reinstall the "
                    L"application.");
    if (!openpaint::launcher::validMarker(readSmall(root + L"\\openpaint-portable.json", 1024)))
        return fail(L"The OpenPaint installation metadata has an invalid identity. Reinstall the "
                    L"application.");
    marker.reset();
    const auto updates = root + L"\\.openpaint-updates";
    std::wstring failed;
    for (int attempt = 0; attempt < 2; ++attempt) {
        Launch launch;
        const bool prepared = prepare(root, updates, launch, failed);
        Result result;
        if (prepared)
            result = run(launch, root, arguments);
        const bool healthy = !launch.health.empty() && readSmall(launch.health, 16) == "ready\n";
        if (!launch.health.empty())
            DeleteFileW(launch.health.c_str());
        if (prepared && result.started &&
            (launch.slot.empty() || healthy || (commandOnly && result.code == 0)))
            return int(result.code);
        if (launch.slot.empty() || attempt != 0)
            break;
        failed = launch.slot;
        if (!rollback(root, updates, failed))
            return fail(L"The update could not start or be rolled back. Your artwork files were "
                        L"not changed. Reinstall OpenPaint to continue.");
    }
    return fail(
        L"OpenPaint could not start. Reinstall the application or try its previous package.");
}
