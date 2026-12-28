// Spiders' texts in another language. The program prints a line by its
// address, its length and its place: as it is about to, it is given a line of
// ours instead, and it draws it itself, letter by letter. What passes over
// the texts (the curtains, the huge spider) passes over ours too.
//
// Our lines and the letters the game lacks go in the end of its last ROM,
// which is empty. The prices ("1 COIN 1 PLAY") give way to how to start.
#pragma once

#include "game_text.h"

#include <array>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace ae {

std::span<const GamePhrase> spiders_phrases();

class SpidersTexts {
public:
    // Where the program is about to print: a line of B codes at U, placed at
    // Y (its ordinary routine, and the gauge's); the list of the
    // instructions, lines at U that end with a 0; the prices' digits; and the
    // place of a letter's picture, in X.
    static constexpr uint16_t kPrint = 0xD9D3, kPrintGauge = 0xDA9F, kPrintList = 0xCAF9, kListAt = 0xCB8C, kPrices = 0xD94D, kPricesEnd = 0xD972;
    static constexpr uint16_t kLetter = 0xDA76, kLetterGauge = 0xDAAB;
    static constexpr uint16_t kFont = 0xDBA1; // 8 bytes a letter, 0x28 letters
    static constexpr int kOwnLetters = 0x28, kColumns = 28;
    static constexpr uint16_t kFree = 0xFC85; // the empty end of the ROM
    static constexpr int kFreeSize = 0x36A;

    struct Line {
        uint16_t text = 0, place = 0;
        uint8_t length = 0;
    };
    // Nothing when the program is another one, or the language is -1.
    static SpidersTexts make(std::span<const uint8_t> program, int lang, const std::string& start_key);

    bool empty() const { return bytes_.empty(); }
    const std::vector<uint8_t>& bytes() const { return bytes_; } // to put at kFree
    // Ours for the line at `text`, placed at `place`; nullptr: the game's own.
    const Line* find(uint16_t text, uint16_t place) const;
    uint16_t list() const { return list_ ? list_ : kListAt; }
    // The place of the picture of a letter of ours, from the one the program works out.
    uint16_t picture(uint16_t at) const {
        const int past = int(at) - kFont - kOwnLetters * 8;
        return !empty() && past >= 0 && past < letters_size_ ? uint16_t(letters_ + past) : at;
    }

    // Translations too long, letters missing (for the tests).
    static std::vector<std::string> problems();

private:
    std::vector<uint8_t> bytes_;
    std::map<std::pair<uint16_t, uint16_t>, Line> lines_; // by address and place, place 0: anywhere
    uint16_t list_ = 0, letters_ = 0;
    int letters_size_ = 0;
};

} // namespace ae
