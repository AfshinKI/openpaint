// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <string_view>

namespace openpaint::launcher {
inline bool validSlot(std::wstring_view slot) {
    if (slot.empty() || slot.front() != L'v' || slot.size() > 64)
        return false;
    size_t at = 1;
    for (int component = 0; component < 3; ++component) {
        const size_t start = at;
        while (at < slot.size() && slot[at] >= L'0' && slot[at] <= L'9')
            ++at;
        if (at == start || at - start > 9 || (at - start > 1 && slot[start] == L'0') ||
            at == slot.size() || slot[at++] != (component == 2 ? L'-' : L'.'))
            return false;
    }
    if (slot.size() - at != 16)
        return false;
    for (; at < slot.size(); ++at)
        if (!((slot[at] >= L'0' && slot[at] <= L'9') || (slot[at] >= L'a' && slot[at] <= L'f')))
            return false;
    return true;
}

// The install marker is a bounded flat JSON object authored by our packager.
// Reject duplicates, unknown keys, escapes and non-ASCII fields rather than
// interpreting an ambiguous installation identity in the bootstrapper.
inline bool validMarker(std::string_view text) {
    if (text.size() > 1024)
        return false;
    size_t at = 0;
    const auto space = [&] {
        while (at < text.size() &&
               (text[at] == ' ' || text[at] == '\t' || text[at] == '\r' || text[at] == '\n'))
            ++at;
    };
    const auto token = [&](char expected) {
        space();
        return at < text.size() && text[at++] == expected;
    };
    const auto string = [&]() -> std::string_view {
        if (!token('"'))
            return {};
        const size_t start = at;
        while (at < text.size() && text[at] != '"') {
            const auto character = static_cast<unsigned char>(text[at]);
            if (character < 32 || character > 126 || character == '\\')
                return {};
            ++at;
        }
        if (at == text.size())
            return {};
        return text.substr(start, at++ - start);
    };
    if (!token('{'))
        return false;
    unsigned seen = 0;
    for (int field = 0; field < 4; ++field) {
        if (field && !token(','))
            return false;
        const auto key = string();
        if (!token(':'))
            return false;
        unsigned bit = 0;
        if (key == "schema") {
            bit = 1;
            if (!token('1'))
                return false;
        } else {
            const auto value = string();
            if (key == "architecture") {
                bit = 2;
                if (value != "x64")
                    return false;
            } else if (key == "platform") {
                bit = 4;
                if (value != "windows")
                    return false;
            } else if (key == "version") {
                bit = 8;
                const auto dash = value.find('-');
                const auto stable = value.substr(0, dash);
                if (!validSlot(L"v" + std::wstring(stable.begin(), stable.end()) +
                               L"-0123456789abcdef"))
                    return false;
                if (dash != std::string_view::npos) {
                    bool segment = false;
                    for (size_t i = dash + 1; i < value.size(); ++i) {
                        const char c = value[i];
                        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
                            (c >= 'A' && c <= 'Z'))
                            segment = true;
                        else if ((c == '.' || c == '-') && segment)
                            segment = false;
                        else
                            return false;
                    }
                    if (!segment)
                        return false;
                }
            } else
                return false;
        }
        if (seen & bit)
            return false;
        seen |= bit;
    }
    if (seen != 15 || !token('}'))
        return false;
    space();
    return at == text.size();
}

// Encode one argument for the Microsoft C runtime command-line parser. Every
// argument is quoted, and backslashes preceding a quote/end are doubled.
inline std::wstring quoteArgument(std::wstring_view argument) {
    std::wstring result(1, L'"');
    size_t slashes = 0;
    for (const wchar_t character : argument) {
        if (character == L'\\') {
            ++slashes;
            continue;
        }
        result.append(slashes * (character == L'"' ? 2 : 1), L'\\');
        slashes = 0;
        if (character == L'"')
            result.push_back(L'\\');
        result.push_back(character);
    }
    result.append(slashes * 2, L'\\');
    result.push_back(L'"');
    return result;
}
} // namespace openpaint::launcher
