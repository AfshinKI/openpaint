// SPDX-License-Identifier: GPL-3.0-or-later
// Generated-install test child only: no editor, networking or artwork access.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <string>

namespace {
void output(const std::wstring& value) {
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, value.data(), int(value.size()), nullptr, 0,
                                          nullptr, nullptr);
    std::string encoded(size_t(bytes), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), int(value.size()), encoded.data(), bytes, nullptr,
                        nullptr);
    DWORD written = 0;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), encoded.data(), DWORD(encoded.size()), &written,
              nullptr);
}
std::string read(const std::wstring& path) {
    const auto file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return {};
    char bytes[16]{};
    DWORD count = 0;
    ReadFile(file, bytes, sizeof(bytes), &count, nullptr);
    CloseHandle(file);
    return {bytes, count};
}
} // namespace
int wmain(int argc, wchar_t** argv) {
    std::wstring module(32768, L'\0');
    const auto length = GetModuleFileNameW(nullptr, module.data(), DWORD(module.size()));
    if (!length || length >= module.size())
        return 99;
    module.resize(length);
    const auto directory = module.substr(0, module.find_last_of(L'\\'));
    const auto mode = read(directory + L"\\mode.txt");
    if (mode == "fail")
        return 23;
    if (argc > 1 && std::wstring(argv[1]) == L"--version") {
        output(L"OpenPaint launcher probe\n");
        return 0;
    }
    std::wstring health(32768, L'\0');
    const auto size =
        GetEnvironmentVariableW(L"OPENPAINT_UPDATE_HEALTH", health.data(), DWORD(health.size()));
    if (size && size < health.size()) {
        health.resize(size);
        const auto file = CreateFileW(health.c_str(), GENERIC_WRITE, 0, nullptr, TRUNCATE_EXISTING,
                                      FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return 98;
        DWORD written = 0;
        const bool ok = WriteFile(file, "ready\n", 6, &written, nullptr) && written == 6 &&
                        FlushFileBuffers(file);
        CloseHandle(file);
        if (!ok)
            return 97;
    }
    for (int i = 1; i < argc; ++i)
        output(std::wstring(L"arg=") + argv[i] + L"\n");
    if (mode == "hold") {
        const auto until = GetTickCount64() + 10000;
        while (GetFileAttributesW((directory + L"\\release").c_str()) == INVALID_FILE_ATTRIBUTES) {
            if (GetTickCount64() > until)
                return 96;
            Sleep(20);
        }
    }
    return 0;
}
