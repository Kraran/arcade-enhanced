#include "core/atomic_file.h"

#include <cstdio>
#ifndef _WIN32
#include <unistd.h>
#endif
#ifdef _WIN32
#include <io.h>
#endif
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace ae {
namespace {

// "<file>.tmp" beside the file, so that the replacement stays on one volume.
fs::path temp_path(const fs::path& path) {
    fs::path t = path;
    t += ".tmp";
    return t;
}

void remove_quietly(const fs::path& p) {
    std::error_code ec;
    fs::remove(p, ec);
}

// Writes the temporary file, then pushes it to the disk (so that a power cut
// right after the replacement does not leave an empty file).
bool write_temp(const fs::path& tmp, const void* data, size_t size) {
#ifdef _WIN32
    FILE* f = nullptr;
    _wfopen_s(&f, tmp.c_str(), L"wb");
#else
    FILE* f = std::fopen(tmp.c_str(), "wb");
#endif
    if (!f) return false;
    bool ok = size == 0 || std::fwrite(data, 1, size, f) == size;
    if (std::fflush(f) != 0) ok = false;
#ifdef _WIN32
    if (ok && _commit(_fileno(f)) != 0) ok = false;
#else
    if (ok && fsync(fileno(f)) != 0) ok = false;
#endif
    if (std::fclose(f) != 0) ok = false;
    return ok;
}

bool replace_file(const fs::path& tmp, const fs::path& path) {
#ifdef _WIN32
    // MoveFileExW replaces an existing file in one step and waits until the
    // change is on the disk (WRITE_THROUGH).
    return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    std::error_code ec;
    fs::rename(tmp, path, ec);
    return !ec;
#endif
}

} // namespace

bool write_file_atomic(const fs::path& path, const void* data, size_t size) {
    const fs::path tmp = temp_path(path);
    if (!write_temp(tmp, data, size)) {
        remove_quietly(tmp);
        return false;
    }
    if (!replace_file(tmp, path)) {
        remove_quietly(tmp);
        return false;
    }
    return true;
}

} // namespace ae
