#pragma once

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#include <limits.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <ctime>
#include <string>

namespace yanlv {
namespace utils {

/// Thread-safe localtime wrapper across Windows and POSIX.
inline void LocalTimeSafe(std::time_t t, std::tm& outTm) {
#ifdef _WIN32
    localtime_s(&outTm, &t);
#else
    localtime_r(&t, &outTm);
#endif
}

/// Convert a platform std::wstring (UTF-16 on Windows, UTF-32 on Linux) to UTF-8.
inline std::string WideToUtf8(const std::wstring& wstr) {
    if (wstr.empty()) return {};
#ifdef _WIN32
    int size = WideCharToMultiByte(CP_UTF8, 0, wstr.data(), static_cast<int>(wstr.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string result(size, 0);
    WideCharToMultiByte(CP_UTF8, 0, wstr.data(), static_cast<int>(wstr.size()), result.data(), size, nullptr, nullptr);
    return result;
#else
    std::string result;
    result.reserve(wstr.size() * 3);
    for (wchar_t wc : wstr) {
        uint32_t cp = static_cast<uint32_t>(wc);
        if (cp <= 0x7F) {
            result.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            result.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
            result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            result.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
            result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0x10FFFF) {
            result.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
            result.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            result.push_back('?');
        }
    }
    return result;
#endif
}

/// Convert a UTF-8 std::string to platform std::wstring (UTF-16 on Windows, UTF-32 on Linux).
inline std::wstring Utf8ToWide(const std::string& str) {
    if (str.empty()) return {};
#ifdef _WIN32
    int size = MultiByteToWideChar(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), nullptr, 0);
    if (size <= 0) return {};
    std::wstring result(size, 0);
    MultiByteToWideChar(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), result.data(), size);
    return result;
#else
    std::wstring result;
    result.reserve(str.size());
    size_t i = 0;
    while (i < str.size()) {
        uint8_t c = static_cast<uint8_t>(str[i]);
        uint32_t cp = 0xFFFD;
        size_t extra = 0;
        if (c <= 0x7F) {
            cp = c;
            extra = 0;
        } else if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1F;
            extra = 1;
        } else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0F;
            extra = 2;
        } else if ((c & 0xF8) == 0xF0) {
            cp = c & 0x07;
            extra = 3;
        } else {
            ++i;
            result.push_back(L'?');
            continue;
        }

        if (i + extra >= str.size()) {
            result.push_back(L'?');
            break;
        }
        bool valid = true;
        for (size_t j = 1; j <= extra; ++j) {
            uint8_t cont = static_cast<uint8_t>(str[i + j]);
            if ((cont & 0xC0) != 0x80) {
                valid = false;
                break;
            }
            cp = (cp << 6) | (cont & 0x3F);
        }
        if (valid) {
            result.push_back(static_cast<wchar_t>(cp));
            i += 1 + extra;
        } else {
            result.push_back(L'?');
            ++i;
        }
    }
    return result;
#endif
}

inline int HexNibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

/// Parse a "#RRGGBB" hex string into 0..255 RGB components. Falls back to Slate-900 (#0F172A).
inline void ParseHexRgb(const std::string& hex, unsigned int& outR, unsigned int& outG, unsigned int& outB) {
    outR = 15;
    outG = 23;
    outB = 42;
    if (hex.size() >= 7 && hex[0] == '#') {
        int r1 = HexNibble(hex[1]), r2 = HexNibble(hex[2]);
        int g1 = HexNibble(hex[3]), g2 = HexNibble(hex[4]);
        int b1 = HexNibble(hex[5]), b2 = HexNibble(hex[6]);
        if (r1 >= 0 && r2 >= 0 && g1 >= 0 && g2 >= 0 && b1 >= 0 && b2 >= 0) {
            outR = static_cast<unsigned int>((r1 << 4) | r2);
            outG = static_cast<unsigned int>((g1 << 4) | g2);
            outB = static_cast<unsigned int>((b1 << 4) | b2);
        }
    }
}

/// Return the directory containing the current executable (without trailing separator).
inline std::wstring GetExecutableDir() {
#ifdef _WIN32
    wchar_t path[MAX_PATH] = {0};
    DWORD len = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return L".";
    std::wstring full(path, len);
    size_t pos = full.find_last_of(L"\\/");
    return (pos == std::wstring::npos) ? L"." : full.substr(0, pos);
#else
    char path[PATH_MAX] = {0};
    ssize_t len = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (len <= 0) return L".";
    std::string full(path, static_cast<size_t>(len));
    size_t pos = full.find_last_of('/');
    return (pos == std::string::npos) ? L"." : Utf8ToWide(full.substr(0, pos));
#endif
}

/// Resolve a path relative to the executable directory.
inline std::wstring ResolveExeRelativePath(const std::wstring& relativePath) {
    if (relativePath.empty()) return GetExecutableDir();
#ifdef _WIN32
    return GetExecutableDir() + L"\\" + relativePath;
#else
    return GetExecutableDir() + L"/" + relativePath;
#endif
}

struct HotkeySpec {
    bool ctrl = false;
    bool alt = false;
    bool shift = false;
    bool super = false;
    char key = 0; // Uppercase 'A'..'Z' or '0'..'9'
};

/// Parse strings like "Ctrl+Alt+Y" or "Ctrl+Shift+P". Requires at least one modifier and an alphanumeric key.
inline bool ParseHotkeySpec(const std::string& text, HotkeySpec& outSpec) {
    HotkeySpec parsed{};
    size_t start = 0;
    while (start < text.size()) {
        size_t plus = text.find('+', start);
        std::string token = (plus == std::string::npos) ? text.substr(start) : text.substr(start, plus - start);
        size_t f = token.find_first_not_of(" \t\r\n");
        size_t l = token.find_last_not_of(" \t\r\n");
        if (f == std::string::npos) {
            return false;
        }
        token = token.substr(f, l - f + 1);
        std::string upper;
        upper.reserve(token.size());
        for (unsigned char ch : token) {
            upper.push_back(static_cast<char>(std::toupper(ch)));
        }

        if (upper == "CTRL" || upper == "CONTROL") {
            parsed.ctrl = true;
        } else if (upper == "ALT") {
            parsed.alt = true;
        } else if (upper == "SHIFT") {
            parsed.shift = true;
        } else if (upper == "WIN" || upper == "SUPER" || upper == "META") {
            parsed.super = true;
        } else if (upper.size() == 1 &&
                   ((upper[0] >= 'A' && upper[0] <= 'Z') || (upper[0] >= '0' && upper[0] <= '9')) &&
                   parsed.key == 0) {
            parsed.key = upper[0];
        } else {
            return false;
        }

        if (plus == std::string::npos) break;
        start = plus + 1;
    }

    if (parsed.key == 0 || (!parsed.ctrl && !parsed.alt && !parsed.shift && !parsed.super)) {
        return false;
    }
    outSpec = parsed;
    return true;
}

inline std::string FormatHotkeySpec(const HotkeySpec& spec) {
    if (spec.key == 0) return {};
    std::string out;
    if (spec.ctrl) out += "Ctrl+";
    if (spec.alt) out += "Alt+";
    if (spec.shift) out += "Shift+";
    if (spec.super) out += "Super+";
    out.push_back(spec.key);
    return out;
}

/// Sanitized machine name suffix for multi-device sync filenames.
inline std::string GetMachineHostTag() {
    std::string raw;
#ifdef _WIN32
    char buf[128] = {0};
    DWORD len = sizeof(buf);
    if (GetComputerNameA(buf, &len) && len > 0) {
        raw.assign(buf, len);
    }
#else
    char buf[128] = {0};
    if (gethostname(buf, sizeof(buf) - 1) == 0) {
        buf[sizeof(buf) - 1] = '\0';
        raw = buf;
    }
#endif
    std::string sanitized;
    for (unsigned char ch : raw) {
        if (std::isalnum(ch) || ch == '-' || ch == '_') {
            sanitized.push_back(static_cast<char>(std::tolower(ch)));
        }
    }
    if (sanitized.empty()) return "local";
    if (sanitized.size() > 32) sanitized.resize(32);
    return sanitized;
}

} // namespace utils
} // namespace yanlv
