// The texts of Atari's vector games in the languages their programs lack.
// The program writes a letter by calling its drawing in the vector ROM: the
// calls give back the text, and the lines of a known one are replaced by
// those of its translation, in the game's own letters (Cyrillic ones drawn
// here in their style). Only the picture changes, never the game's memory.
#pragma once

#include "core/game_text.h"
#include "core/vector.h"

#include <array>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace ae {

class VectorText {
public:
    // Where the vector ROM (words from the start of the vector memory) draws
    // the blank, 0-9 and A-Z. A drawing used twice (0 and O, 5 and S) reads
    // as the letter.
    using Letters = std::array<uint16_t, 37>;
    void set_font(const Letters& letters, Dvg::Reader read, const void* ctx);

    // The texts of a picture just drawn, as printed ("SCORE  0000").
    std::vector<std::string> read(const std::vector<DvgCall>& calls) const;
    // `lines` (generator units) with the phrases known in the language; a
    // text stays between x `left` and `right`.
    void translate(VectorList& lines, const std::vector<DvgCall>& calls, std::span<const GamePhrase> phrases, int lang,
                   int left, int right);
    // The letters a translation can use.
    static bool has_letter(char32_t c);

private:
    struct Glyph {
        VectorList lines; // from the letter's place
    };
    struct Size {
        int advance = 0;
        std::map<char32_t, Glyph> glyphs;
    };
    struct Run {
        size_t first = 0, last = 0; // calls
        std::u32string text;
    };
    const Size& size_of(int scale);
    std::vector<Run> runs(const std::vector<DvgCall>& calls) const;

    std::map<uint16_t, char32_t> letter_of_;
    std::map<char32_t, uint16_t> drawing_of_;
    std::vector<uint8_t> memory_; // the vector memory, for the letters' drawings
    std::map<int, Size> sizes_;   // by the generator's scale
};

// The tables of the two games (game_text_tables.cpp). French, Spanish and
// German are the programs' own: empty there.
std::span<const GamePhrase> astdelux_phrases();
std::span<const GamePhrase> llander_phrases();

} // namespace ae
