#include "core/zip_reader.h"

#include "core/path_utf8.h"

#include <cstring>

namespace ae {

bool ZipReader::open(const std::filesystem::path& path) {
    close();
    std::memset(&zip_, 0, sizeof zip_);
    file_ = open_file(path, "rb");
    if (!file_) {
        zip_.m_last_error = MZ_ZIP_FILE_OPEN_FAILED;
        return false;
    }
    if (!mz_zip_reader_init_cfile(&zip_, file_, 0, 0)) {
        // zip_.m_last_error keeps the reason; the file is ours to close.
        const mz_zip_error e = mz_zip_get_last_error(&zip_);
        std::fclose(file_);
        file_ = nullptr;
        zip_.m_last_error = e;
        return false;
    }
    open_ = true;
    return true;
}

void ZipReader::close() {
    if (open_) mz_zip_reader_end(&zip_); // does not close a FILE it was given
    open_ = false;
    if (file_) std::fclose(file_);
    file_ = nullptr;
}

} // namespace ae
