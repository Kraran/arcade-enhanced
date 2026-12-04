#include "rom.h"

#include "sha1.h"

#include <miniz.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <utility>

namespace ae {

namespace {

struct Chip {
    const char* label;   // board location, also the usual file suffix
    uint16_t offset;
    const char* sha1;
};

// "invaders" set, as catalogued by MAME. Checksums only.
constexpr std::array<Chip, 4> kChips = {{
    {"h", 0x0000, "ff6200af4c9110d8181249cbcef1a8a40fa40b7f"},
    {"g", 0x0800, "16f48649b531bdef8c2d1446c429b5f414524350"},
    {"f", 0x1000, "537aef03468f63c5b9e11dd61e253f7ae17d9743"},
    {"e", 0x1800, "1d6ca0c99f9df71e2990b610deb9d7da0125e2d8"},
}};

constexpr size_t kChipSize = 0x800;

using NamedFile = std::pair<std::string, std::vector<uint8_t>>;

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

// Fallback when checksums do not match: classic names end in ".h", ".h1", "h.h1"...
int chip_from_name(const std::string& name) {
    std::string n = lower(std::filesystem::path(name).filename().string());
    for (size_t i = 0; i < kChips.size(); ++i) {
        std::string l = kChips[i].label;
        auto ends_with = [&](const std::string& suffix) {
            return n.size() >= suffix.size() && n.compare(n.size() - suffix.size(), suffix.size(), suffix) == 0;
        };
        if (n == "invaders." + l || ends_with("." + l + "1")) return int(i);
    }
    return -1;
}

bool read_zip(const std::string& path, std::vector<NamedFile>& files, std::string& error) {
    mz_zip_archive zip{};
    if (!mz_zip_reader_init_file(&zip, path.c_str(), 0)) {
        error = "cannot open zip archive";
        return false;
    }
    mz_uint count = mz_zip_reader_get_num_files(&zip);
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&zip, i, &st) || st.m_is_directory) continue;
        if (st.m_uncomp_size != kChipSize) continue; // ignore anything that is not a 2 KiB chip
        std::vector<uint8_t> data(kChipSize);
        if (mz_zip_reader_extract_to_mem(&zip, i, data.data(), data.size(), 0))
            files.emplace_back(st.m_filename, std::move(data));
    }
    mz_zip_reader_end(&zip);
    return true;
}

void read_dir(const std::string& path, std::vector<NamedFile>& files) {
    for (const auto& entry : std::filesystem::directory_iterator(path)) {
        if (!entry.is_regular_file() || entry.file_size() != kChipSize) continue;
        std::ifstream f(entry.path(), std::ios::binary);
        std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (data.size() == kChipSize) files.emplace_back(entry.path().filename().string(), std::move(data));
    }
}

} // namespace

RomLoadResult load_invaders_rom(const std::string& path) {
    RomLoadResult r;
    std::vector<NamedFile> files;
    std::error_code ec;

    if (std::filesystem::is_directory(path, ec)) {
        read_dir(path, files);
    } else if (std::filesystem::is_regular_file(path, ec)) {
        std::string err;
        if (!read_zip(path, files, err)) {
            r.messages.push_back(path + ": " + err);
            return r;
        }
    } else {
        r.messages.push_back(path + ": file not found");
        return r;
    }

    std::array<const std::vector<uint8_t>*, 4> slot{};
    std::array<bool, 4> by_hash{};
    for (const auto& [name, data] : files) {
        std::string digest = sha1_hex(data.data(), data.size());
        for (size_t i = 0; i < kChips.size(); ++i) {
            if (digest == kChips[i].sha1 && !slot[i]) {
                slot[i] = &data;
                by_hash[i] = true;
            }
        }
    }
    for (const auto& [name, data] : files) {
        int i = chip_from_name(name);
        if (i >= 0 && !slot[size_t(i)]) {
            slot[size_t(i)] = &data;
            r.messages.push_back(name + ": unknown checksum, loaded by file name");
        }
    }

    r.verified = true;
    for (size_t i = 0; i < kChips.size(); ++i) {
        if (!slot[i]) {
            r.messages.push_back(std::string("missing chip ") + kChips[i].label);
            return r;
        }
        r.verified = r.verified && by_hash[i];
    }

    r.program.assign(0x2000, 0);
    for (size_t i = 0; i < kChips.size(); ++i)
        std::copy(slot[i]->begin(), slot[i]->end(), r.program.begin() + kChips[i].offset);
    r.ok = true;
    r.messages.push_back(r.verified ? "ROM verified (invaders)" : "ROM loaded, version not verified");
    return r;
}

} // namespace ae
