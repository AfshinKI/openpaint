// SPDX-License-Identifier: GPL-3.0-or-later
#include "platform/WindowsLauncherArguments.h"
#include <iostream>
#include <string>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <shellapi.h>
#endif

int main() {
    using namespace openpaint::launcher;
    int failures = 0;
    const auto check = [&](bool result, const char* what) {
        if (!result) {
            std::cerr << what << '\n';
            ++failures;
        }
    };
    for (const auto* slot : {L"v0.0.0-0123456789abcdef", L"v123.456.789-fedcba9876543210"})
        check(validSlot(slot), "Valid version slot rejected");
    for (const auto* slot :
         {L"", L"../outside", L"v1.2.3-0123456789abcdef/extra", L"v01.2.3-0123456789abcdef",
          L"v1.2.3-0123456789ABCDEF", L"v1.2.3-0123456789abcde", L"v1.2.3-0123456789abcdef:",
          L"v1000000000.0.0-0123456789abcdef", L"v1.2.-0123456789abcdef"})
        check(!validSlot(slot), "Unsafe version slot accepted");
    check(
        validMarker(R"({"schema":1,"version":"3.0.0","architecture":"x64","platform":"windows"})"),
        "Stable install marker rejected");
    check(
        validMarker(
            R"({"architecture":"x64", "platform":"windows", "version":"2.2.0-dev.123", "schema":1})"),
        "CI prerelease install marker rejected");
    check(
        validMarker(
            R"({"schema": 1, "version": "2.2.0-dev.123", "architecture": "x64", "platform": "windows"})"),
        "Generated Python fixture marker rejected");
    for (const auto* marker :
         {R"({"schema":1,"schema":1,"architecture":"x64","platform":"windows"})",
          R"({"schema":10,"version":"3.0.0","architecture":"x64","platform":"windows"})",
          R"({"schema":1,"version":"3.0.0-","architecture":"x64","platform":"windows"})",
          R"({"schema":1,"version":"3.0.0","architecture":"arm64","platform":"windows"})",
          R"({"schema":1,"version":"3.0.0","architecture":"x64","platform":"linux"})",
          R"({"schema":1,"version":"3.0.0","architecture":"x64","platform":"windows"} extra)"})
        check(!validMarker(marker), "Invalid install marker accepted");
    check(quoteArgument(L"") == L"\"\"", "Empty argument changed");
    check(quoteArgument(L"a b") == L"\"a b\"", "Spaced argument changed");
    check(quoteArgument(L"a\"b") == L"\"a\\\"b\"", "Quote escaping failed");
    check(quoteArgument(L"C:\\ending\\") == L"\"C:\\ending\\\\\"",
          "Trailing slash escaping failed");
#ifdef _WIN32
    const std::vector<std::wstring> arguments{L"",
                                              L"normal",
                                              L"with space",
                                              L"tab\tvalue",
                                              L"embedded\"quote",
                                              L"C:\\path\\",
                                              L"slash\\\"quote",
                                              L"Unicode \u03b1\u6f22\u00e9.png"};
    std::wstring command = quoteArgument(L"C:\\Program Files\\OpenPaint\\app\\openpaint.exe");
    for (const auto& argument : arguments)
        command += L" " + quoteArgument(argument);
    int count = 0;
    auto** parsed = CommandLineToArgvW(command.c_str(), &count);
    check(parsed && count == int(arguments.size()) + 1,
          "Windows command-line argument count changed");
    if (parsed && count == int(arguments.size()) + 1)
        for (int i = 1; i < count; ++i)
            check(arguments[size_t(i - 1)] == parsed[i], "Windows argument round trip failed");
    if (parsed)
        LocalFree(parsed);
#endif
    return failures ? 1 : 0;
}
