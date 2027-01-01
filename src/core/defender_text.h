// Defender's texts in another language. The program prints a message word by
// word, letter by letter, straight into the picture memory, and never reads
// it back: as it has finished one, the line is rubbed out there and ours is
// written in its place, in the game's own letters. What passes over the texts
// later passes over ours too.
//
// "CREDITS:" gives way to how to start a game, in every language.
#pragma once

#include "game_text.h"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace ae {

std::span<const GamePhrase> defender_phrases();

class DefenderTexts {
public:
    static constexpr int kColumns = 0x98; // of the picture memory: bytes, two pixels each
    static constexpr int kLines = 8;      // of a letter
    using Ram = std::array<uint8_t, 0xC000>;

    // The letters are the program's: `font` is its second bank.
    void set_font(std::span<const uint8_t> bank);
    void set(int lang, const std::string& start_key);
    // The program starts a message, by its number, at a place (column, line)...
    void begin(uint16_t message, uint16_t place) {
        message_ = message;
        place_ = place;
    }
    // ... and has finished it.
    void finish(Ram& ram);
    // Writes how to start a game.
    void start(Ram& ram) const;

    // How many columns a line takes, the gap after its last letter left out.
    static int width(std::u32string_view text);

    // Translations too long, letters missing (for the tests).
    static std::vector<std::string> problems();

private:
    void write(Ram& ram, std::u32string_view text, int column, int line) const;

    std::vector<uint8_t> letters_; // empty: another program, its texts are left alone
    int lang_ = kGameEnglish;
    std::u32string start_;
    uint16_t message_ = 0, place_ = 0;
};

} // namespace ae
