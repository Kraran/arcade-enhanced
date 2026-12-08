// Atomic writes of the files the program keeps (settings, best scores, saved
// states): the data goes to "<file>.tmp" in the same folder, is flushed, then
// replaces the file in one step. A crash or a full disk in the middle leaves
// the previous file as it was, never a half-written one.
#pragma once

#include <cstddef>
#include <filesystem>
#include <string_view>

namespace ae {

// Writes `size` bytes to `path` atomically. False on failure (the previous
// file is kept, and the temporary file is removed).
bool write_file_atomic(const std::filesystem::path& path, const void* data, size_t size);
inline bool write_file_atomic(const std::filesystem::path& path, std::string_view text) {
    return write_file_atomic(path, text.data(), text.size());
}

} // namespace ae
