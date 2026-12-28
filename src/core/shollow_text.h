// Satan's Hollow's texts in another language. The program writes them in its
// background, a tile a letter, each line always at the same place: a line is
// known by its place and its words, and ours is drawn instead. The game's
// memory is left as it is, so nothing changes for the program.
//
// "INSERT COIN" gives way to how to start, in every language; the price above
// it and "CREDITS 0" have nothing to say any more.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace ae {

class ShollowTexts {
public:
    static constexpr int kRows = 32, kColumns = 30; // upright
    // A tile as the board has it (16 bits: its code, its colours), and in the
    // high half the code of one of ours when it is not 0.
    using Page = std::array<uint32_t, size_t(kRows) * kColumns>;
    static constexpr uint32_t kFirstTile = 512; // after the game's own
    static uint32_t code(uint32_t tile) { return tile >> 16 ? tile >> 16 : tile & 0x1FF; }

    // Adds our tiles to the game's (64 dots each, as the beam goes): the
    // letters it lacks, then every letter over the ground.
    static void append_tiles(std::vector<uint8_t>& tiles);
    // The page in a language. `start`: how to start a game, in that language.
    static void translate(Page& page, int lang, const std::u32string& start);

    // Translations too long, letters missing (for the tests).
    static std::vector<std::string> problems();
};

} // namespace ae
