// Gorf's texts in another language. The board has a socket for it: with the
// switch "Language" on "Foreign", the program reads its texts from a ROM at
// C000 instead of its own table, and goes through that ROM for its voice and
// its bookkeeping too. No such ROM is needed here: this one is made up, with
// our translations and with jumps back to the program's own routines. The
// letters fly in, stand and go as the game's own do.
//
// The texts are found by their number: the translated table keeps the order
// of the game's own, read from its ROM.
#pragma once

#include "game_text.h"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ae {

std::span<const GamePhrase> gorf_phrases();

class GorfTexts {
public:
    static constexpr uint16_t kRom = 0xC000, kRomSize = 0x1000;
    // Drawn by the pattern mover: 12 bytes a letter, the first one the code 2F.
    static constexpr uint16_t kFont = 0x076A, kFontEnd = 0x093E;
    static constexpr int kLetterBytes = 12;
    static constexpr int kColumns = 28; // the widest line: 7 pixels a letter, 204 across

    // The ROM for a language, from the program's. `start` says how to begin a
    // game, instead of "INSERT COIN". Empty when the program has no such table.
    static std::vector<uint8_t> rom(std::span<const uint8_t> program, int lang, const std::u32string& start);
    // "PRESS KEY 1", "APPUYEZ SUR START"... `key`: a key's or a button's name in
    // capitals, as App::prompt_label() gives it in English ("KEY 1", "START").
    static std::u32string start_text(int lang, std::string_view key);

    // The code of a letter: the game's own font, then ours. -1: none has it.
    static int code(char32_t c);
    // A byte of our letters, by the address the program works out for it
    // (kFontEnd and on, over its own code); -1 elsewhere.
    static int letter_byte(uint16_t addr);

    // Translations too long, letters missing (for the tests).
    static std::vector<std::string> problems();
};

} // namespace ae
