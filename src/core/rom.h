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
};

// Accepts a .zip archive or a directory containing the four 2 KiB chips.
RomLoadResult load_invaders_rom(const std::string& path);

} // namespace ae
