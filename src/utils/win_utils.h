#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <string>

namespace yanlv {
namespace utils {

/// Convert a UTF-16 std::wstring to UTF-8 std::string.
inline std::string WideToUtf8(const std::wstring& wstr) {
    if (wstr.empty()) return {};
    int size = WideCharToMultiByte(CP_UTF8, 0, wstr.data(), static_cast<int>(wstr.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string result(size, 0);
    WideCharToMultiByte(CP_UTF8, 0, wstr.data(), static_cast<int>(wstr.size()), result.data(), size, nullptr, nullptr);
    return result;
}

/// Convert a UTF-8 std::string to UTF-16 std::wstring.
inline std::wstring Utf8ToWide(const std::string& str) {
    if (str.empty()) return {};
    int size = MultiByteToWideChar(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), nullptr, 0);
    if (size <= 0) return {};
    std::wstring result(size, 0);
    MultiByteToWideChar(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), result.data(), size);
    return result;
}

/// Parse a "#RRGGBB" hex string into 0..255 RGB components. Falls back to Slate-900 (#0F172A).
inline void ParseHexRgb(const std::string& hex, unsigned int& outR, unsigned int& outG, unsigned int& outB) {
    outR = 15;
    outG = 23;
    outB = 42;
    if (hex.size() >= 7 && hex[0] == '#') {
        unsigned int r = 0, g = 0, b = 0;
        if (sscanf_s(hex.c_str() + 1, "%02x%02x%02x", &r, &g, &b) == 3) {
            outR = r;
            outG = g;
            outB = b;
        }
    }
}

/// Return the directory containing the current executable (without trailing backslash).
inline std::wstring GetExecutableDir() {
    wchar_t path[MAX_PATH] = {0};
    DWORD len = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return L".";
    std::wstring full(path, len);
    size_t pos = full.find_last_of(L"\\/");
    return (pos == std::wstring::npos) ? L"." : full.substr(0, pos);
}

/// Resolve a path relative to the executable directory.
inline std::wstring ResolveExeRelativePath(const std::wstring& relativePath) {
    if (relativePath.empty()) return GetExecutableDir();
    return GetExecutableDir() + L"\\" + relativePath;
}

} // namespace utils
} // namespace yanlv
