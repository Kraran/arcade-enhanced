#include "rom.h"

#include "path_utf8.h"
#include "sha1.h"
#include "zip_reader.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cstdint>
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
    // The name inside an archive: plain text, not a path (it may not be UTF-8).
    const size_t slash = name.find_last_of("/\\");
    std::string n = lower(slash == std::string::npos ? name : name.substr(slash + 1));
    for (size_t i = 0; i < kChips.size(); ++i) {
        std::string l = kChips[i].label;
        auto ends_with = [&](const std::string& suffix) {
            return n.size() >= suffix.size() && n.compare(n.size() - suffix.size(), suffix.size(), suffix) == 0;
        };
        if (n == "invaders." + l || ends_with("." + l + "1")) return int(i);
    }
    return -1;
}

// `path` is UTF-8 (see path_utf8.h).
bool read_zip(const std::string& path, std::vector<NamedFile>& files, std::string& error,
              size_t min_size = kChipSize, size_t max_size = kChipSize) {
    ZipReader reader;
    if (!reader.open(path_from_utf8(path))) {
        error = "cannot open zip archive";
        return false;
    }
    mz_zip_archive& zip = *reader.get();
    mz_uint count = mz_zip_reader_get_num_files(&zip);
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&zip, i, &st) || st.m_is_directory) continue;
        if (st.m_uncomp_size < min_size || st.m_uncomp_size > max_size) continue; // not a chip
        std::vector<uint8_t> data(size_t(st.m_uncomp_size));
        if (mz_zip_reader_extract_to_mem(&zip, i, data.data(), data.size(), 0))
            files.emplace_back(st.m_filename, std::move(data));
    }
    return true;
}

void read_dir(const std::string& path, std::vector<NamedFile>& files,
              size_t min_size = kChipSize, size_t max_size = kChipSize) {
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(path_from_utf8(path), ec)) {
        if (!entry.is_regular_file(ec)) continue;
        const auto size = entry.file_size(ec);
        if (ec || size < min_size || size > max_size) continue;
        std::ifstream f(entry.path(), std::ios::binary);
        std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (data.size() == size) files.emplace_back(path_to_utf8(entry.path().filename()), std::move(data));
    }
}

// The file name inside an archive or a folder, without any folder, lower case.
std::string base_name(const std::string& name) {
    std::string n = name;
    const size_t slash = n.find_last_of("/\\");
    if (slash != std::string::npos) n = n.substr(slash + 1);
    return lower(n);
}

} // namespace

RomLoadResult load_invaders_rom(const std::string& path) {
    RomLoadResult r;
    std::vector<NamedFile> files;
    std::error_code ec;

    if (std::filesystem::is_directory(path_from_utf8(path), ec)) {
        read_dir(path, files);
    } else if (std::filesystem::is_regular_file(path_from_utf8(path), ec)) {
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

RomLoadResult load_rom_set(const std::string& path, const std::vector<RomSet>& sets, size_t image_size) {
    RomLoadResult r;
    std::vector<NamedFile> files;
    std::error_code ec;
    size_t min_size = SIZE_MAX, max_size = 0;
    for (const RomSet& s : sets)
        for (const RomChip& c : s.chips) {
            min_size = std::min<size_t>(min_size, c.size);
            max_size = std::max<size_t>(max_size, c.size);
        }
    if (std::filesystem::is_directory(path_from_utf8(path), ec)) {
        read_dir(path, files, min_size, max_size);
    } else if (std::filesystem::is_regular_file(path_from_utf8(path), ec)) {
        std::string err;
        if (!read_zip(path, files, err, min_size, max_size)) {
            r.messages.push_back(path + ": " + err);
            return r;
        }
    } else {
        r.messages.push_back(path + ": file not found");
        return r;
    }

    std::vector<std::string> digests;
    for (const auto& f : files) digests.push_back(sha1_hex(f.second.data(), f.second.size()));

    // The set with every chip found and the most checksums known wins.
    int best = -1, best_known = -1;
    std::vector<const std::vector<uint8_t>*> best_slots;
    std::vector<std::string> missing_first;
    for (size_t si = 0; si < sets.size(); ++si) {
        const RomSet& set = sets[si];
        std::vector<const std::vector<uint8_t>*> slot(set.chips.size(), nullptr);
        int known = 0;
        for (size_t ci = 0; ci < set.chips.size(); ++ci) {
            const RomChip& c = set.chips[ci];
            for (size_t fi = 0; fi < files.size() && !slot[ci]; ++fi)
                if (digests[fi] == c.sha1) {
                    slot[ci] = &files[fi].second;
                    ++known;
                }
            for (size_t fi = 0; fi < files.size() && !slot[ci]; ++fi)
                if (files[fi].second.size() == c.size && base_name(files[fi].first) == lower(c.name))
                    slot[ci] = &files[fi].second;
        }
        std::vector<std::string> missing;
        for (size_t ci = 0; ci < set.chips.size(); ++ci)
            if (!slot[ci]) missing.push_back(set.chips[ci].name);
        if (si == 0) missing_first = missing;
        if (missing.empty() && known > best_known) {
            best = int(si);
            best_known = known;
            best_slots = slot;
        }
    }
    if (best < 0) {
        for (const std::string& m : missing_first) r.messages.push_back("missing chip " + m);
        return r;
    }
    const RomSet& set = sets[size_t(best)];
    r.program.assign(image_size, 0);
    for (size_t ci = 0; ci < set.chips.size(); ++ci) {
        const RomChip& c = set.chips[ci];
        if (c.offset + c.size > image_size) continue;
        std::copy(best_slots[ci]->begin(), best_slots[ci]->end(), r.program.begin() + c.offset);
    }
    r.verified = best_known == int(set.chips.size());
    r.ok = true;
    r.set = set.id;
    r.messages.push_back(r.verified ? std::string("ROM verified (") + set.id + ")"
                                    : std::string("ROM loaded (") + set.id + "), version not verified");
    return r;
}

} // namespace ae
