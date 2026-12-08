// A zip archive opened from a path of any alphabet. miniz's own file functions
// (mz_zip_reader_init_file) go through the narrow fopen, which on Windows
// reads the name in the ANSI code page: the file is opened here with
// open_file() and handed over with mz_zip_reader_init_cfile().
#pragma once

#include <miniz.h>

#include <cstdio>
#include <filesystem>

namespace ae {

class ZipReader {
public:
    ZipReader() = default;
    ~ZipReader() { close(); }
    ZipReader(const ZipReader&) = delete;
    ZipReader& operator=(const ZipReader&) = delete;

    // False if the file cannot be opened or is not a zip archive.
    bool open(const std::filesystem::path& path);
    void close();

    mz_zip_archive* get() { return &zip_; }
    const char* error() { return mz_zip_get_error_string(mz_zip_get_last_error(&zip_)); }

private:
    mz_zip_archive zip_{};
    std::FILE* file_ = nullptr;
    bool open_ = false;
};

} // namespace ae
