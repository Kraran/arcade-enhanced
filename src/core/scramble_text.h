// Scramble's texts in another language. The program writes them in its tiles,
// each line always at the same place, whole or letter by letter, and rubs them
// out from the right: a line is known by its place and its words, and ours is
// shown instead. The game's memory is left as it is, so nothing changes for
// the program.
//
// The French set (Karateco) and Konami's do not have the same words: the
// places are read in the program itself, where each text comes after its
// address on the screen.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace ae {

class ScrambleTexts {
public:
    static constexpr int kColumns = 32;             // upright, two out of sight on each side
    static constexpr uint16_t kFirstTile = 256;     // ours come after the game's
    using Row = std::array<uint16_t, size_t(kColumns)>; // tiles, from left to right

    // Adds the letters the game lacks to its tiles (64 dots each, as the beam goes).
    static void append_tiles(std::vector<uint8_t>& tiles);
    // Finds the texts of this program. None: nothing will be translated.
    void read_program(std::span<const uint8_t> program);
    bool known() const { return !lines_.empty(); }
    // A row of the picture, as it is shown in a language.
    void translate(int row, Row& tiles, int lang) const;

    // Translations too long, letters missing (for the tests).
    static std::vector<std::string> problems();

private:
    struct Line {
        int text = 0; // in the table
        int row = 0, column = 0, size = 0;
        std::array<uint8_t, size_t(kColumns)> own{}; // its tiles
        bool french = false; // the words are French already
    };
    std::vector<Line> lines_;
};

} // namespace ae
