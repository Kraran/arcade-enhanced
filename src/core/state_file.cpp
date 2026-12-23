#include "core/state_file.h"

#include <cstddef>

namespace ae {
namespace {

constexpr uint8_t kMagic[4] = {'A', 'E', 'W', '1'};
constexpr uint16_t kVersion = 1;
constexpr uint16_t kHeaderSize = 12;
constexpr uint32_t kFlagRewindUsed = 1u << 0;
constexpr uint32_t kFlagRulesChanged = 1u << 1;

uint16_t get16(const std::vector<uint8_t>& d, size_t at) {
    return uint16_t(d[at] | (d[at + 1] << 8));
}
uint32_t get32(const std::vector<uint8_t>& d, size_t at) {
    return uint32_t(d[at]) | (uint32_t(d[at + 1]) << 8) | (uint32_t(d[at + 2]) << 16) | (uint32_t(d[at + 3]) << 24);
}
void put16(std::vector<uint8_t>& d, uint16_t v) {
    d.push_back(uint8_t(v & 0xFF));
    d.push_back(uint8_t(v >> 8));
}
void put32(std::vector<uint8_t>& d, uint32_t v) {
    for (int k = 0; k < 4; ++k) d.push_back(uint8_t(v >> (8 * k)));
}

bool has_magic(const std::vector<uint8_t>& d) {
    return d.size() >= 4 && d[0] == kMagic[0] && d[1] == kMagic[1] && d[2] == kMagic[2] && d[3] == kMagic[3];
}

} // namespace

std::vector<uint8_t> wrap_saved_game(const std::vector<uint8_t>& board, bool rewind_used, bool rules_changed,
                                     const std::vector<uint8_t>& progress) {
    std::vector<uint8_t> out;
    // The header's size holds on 16 bits.
    const size_t extra = progress.size() <= 0xFFFFu - kHeaderSize ? progress.size() : 0;
    out.reserve(kHeaderSize + extra + board.size());
    out.insert(out.end(), kMagic, kMagic + 4);
    put16(out, kVersion);
    put16(out, uint16_t(kHeaderSize + extra));
    put32(out, (rewind_used ? kFlagRewindUsed : 0u) | (rules_changed ? kFlagRulesChanged : 0u));
    out.insert(out.end(), progress.begin(), progress.begin() + std::ptrdiff_t(extra));
    out.insert(out.end(), board.begin(), board.end());
    return out;
}

bool unwrap_saved_game(const std::vector<uint8_t>& file, SavedGame& out) {
    if (!has_magic(file)) {
        out.board = file;
        out.rewind_used = false;
        out.rules_changed = false;
        out.progress.clear();
        return true;
    }
    if (file.size() < 8) return false;
    const uint16_t version = get16(file, 4);
    const uint16_t header = get16(file, 6);
    // A newer wrapper may have a longer header (header size tells where the
    // board starts) but the same flags at byte 8: it loads, extra fields ignored.
    if (version == 0) return false;
    if (header < kHeaderSize || header > file.size()) return false;
    out.rewind_used = (get32(file, 8) & kFlagRewindUsed) != 0;
    out.rules_changed = (get32(file, 8) & kFlagRulesChanged) != 0;
    out.progress.assign(file.begin() + kHeaderSize, file.begin() + header);
    out.board.assign(file.begin() + header, file.end());
    return true;
}

} // namespace ae
