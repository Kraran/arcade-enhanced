// Loading and verification of the user-supplied ROM set.
// Only checksums are stored here, never ROM contents.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ae {

struct RomLoadResult {
    bool ok = false;
    bool verified = false;             // every chip matched a known SHA-1
    std::vector<uint8_t> program;      // 8 KiB image mapped at 0x0000
    std::vector<std::string> messages; // human readable report
    std::string set;                   // load_rom_set: the id of the set loaded
};

// Accepts a .zip archive or a directory containing the four 2 KiB chips.
RomLoadResult load_invaders_rom(const std::string& path);

// A chip of a ROM set: copied at `offset` in the loaded image.
struct RomChip {
    const char* name;   // MAME file name, used when the checksum is unknown
    uint32_t offset;
    uint32_t size;
    const char* sha1;
};

// One known dump of a game (MAME set), every chip it needs.
struct RomSet {
    const char* id;
    std::vector<RomChip> chips;
};

// Loads the first of `sets` whose chips are all in the archive or folder,
// found by checksum, or else by file name (then not "verified"). The image
// has `image_size` bytes, zero where no chip goes.
RomLoadResult load_rom_set(const std::string& path, const std::vector<RomSet>& sets, size_t image_size);

} // namespace ae
