#include "core/path_utf8.h"

#include <exception>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h> // CommandLineToArgvW
#endif

namespace ae {

std::filesystem::path path_from_utf8(std::string_view s) {
    try {
        const std::u8string u(reinterpret_cast<const char8_t*>(s.data()), s.size());
        return std::filesystem::path(u);
    } catch (const std::exception&) {
        return {};
    }
}

std::string path_to_utf8(const std::filesystem::path& p) {
    try {
        const std::u8string u = p.u8string();
        return std::string(reinterpret_cast<const char*>(u.data()), u.size());
    } catch (const std::exception&) {
        return {};
    }
}

std::FILE* open_file(const std::filesystem::path& p, const char* mode) {
#ifdef _WIN32
    std::wstring wmode;
    for (const char* c = mode; *c; ++c) wmode += wchar_t(static_cast<unsigned char>(*c));
    std::FILE* f = nullptr;
    if (_wfopen_s(&f, p.c_str(), wmode.c_str()) != 0) return nullptr;
    return f;
#else
    return std::fopen(p.c_str(), mode);
#endif
}

std::vector<std::string> command_line_utf8(int argc, char** argv) {
    std::vector<std::string> out;
#ifdef _WIN32
    int n = 0;
    if (LPWSTR* w = CommandLineToArgvW(GetCommandLineW(), &n)) {
        for (int i = 0; i < n; ++i) {
            const int len = WideCharToMultiByte(CP_UTF8, 0, w[i], -1, nullptr, 0, nullptr, nullptr);
            std::string s(len > 1 ? size_t(len - 1) : 0, '\0');
            if (len > 1) WideCharToMultiByte(CP_UTF8, 0, w[i], -1, s.data(), len, nullptr, nullptr);
            out.push_back(std::move(s));
        }
        LocalFree(w);
        return out;
    }
#endif
    for (int i = 0; i < argc; ++i) out.emplace_back(argv[i]);
    return out;
}

} // namespace ae
