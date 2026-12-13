// The games' own texts (PLAYER 1, GAME OVER, READY!...) in another language:
// a setting apart from the interface's. The text the program prints is found
// in its video memory (the tiles, or Space Invaders' bitmap) and drawn again,
// translated, in the game's own letters where it has them. The vector games
// of Atari already speak four languages: their switches choose them.
//
// Translations keep to capitals without accents, as the arcade games of
// the time wrote French, German or Spanish; Russian uses Cyrillic letters
// drawn in the same style as each game's font.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ae {

// The languages, in the order of the interface's list (app/lang.h): the
// settings keep the same index for both. English is the original text.
inline constexpr int kGameLanguageCount = 13;
inline constexpr int kGameEnglish = 0;
enum GameLanguage { GlEn, GlFr, GlEs, GlPt, GlDe, GlIt, GlDa, GlNl, GlNo, GlPl, GlRu, GlSv, GlTr };

// One text of a game and its translations.
//   pattern: the text as the game shows it, in capitals. '#' stands for one
//            or more letters or digits that change (a number, a player), copied
//            in the translation where it has '#' too.
//   room:    the cells the translation may take (0: the pattern's own length),
//            centred on where the original was.
//   tr:      the 12 translations after English, in kLanguages order (fr es pt
//            de it da nl no pl ru sv tr), separated by '|'. Empty: as English.
//   typed:   the game prints it a letter at a time: the translation shows
//            as much of itself as the original shows.
struct GamePhrase {
    const char* pattern;
    int room;
    const char* tr;
    bool typed = false;
    int align = 0; // -1 left, 0 centre, 1 right: where the translation sits in its room
};

// The tables of each raster game (game_text_tables.cpp).
std::span<const GamePhrase> invaders_phrases();
std::span<const GamePhrase> pacman_phrases();
std::span<const GamePhrase> galaxian_phrases();
std::span<const GamePhrase> galaga_phrases();

// The translation of a phrase in a language, as code points ('#' kept).
std::u32string phrase_text(const GamePhrase& p, int lang);
std::u32string utf8_to_u32(std::string_view s);

// One translated text on a row of cells: write `text` from cell `start`,
// and blank the cells [clear_from, clear_to) it does not cover.
struct TextPlacement {
    int start = 0;
    std::u32string text;
    int clear_from = 0, clear_to = 0;
    int source = 0; // first cell of the original text (its colour)
};

// Finds the phrases on one row of cells and places their translations.
// `row`: one code point per cell, U' ' for a blank cell, 0 for a cell that
// holds something else (a picture, not a letter).
std::vector<TextPlacement> translate_row(const std::u32string& row, std::span<const GamePhrase> phrases, int lang);

// Letters a game's font lacks, 8 x 8, one byte a row from the top, bit 7 at
// the left. Thin 5 x 7 letters (Space Invaders) or bold Namco ones. nullptr
// when there is none.
const uint8_t* fallback_glyph_thin(char32_t c);
const uint8_t* fallback_glyph_bold(char32_t c);

// The Latin letter drawn the same as a Cyrillic capital (А -> A), else c.
char32_t latin_twin(char32_t c);

// Every letter the translations of `phrases` use.
std::u32string letters_used(std::span<const GamePhrase> phrases);

// Lines whose translation does not fit its room, or uses a letter neither the
// game nor the fallback font has (for the tests): "game: pattern [lang]".
std::vector<std::string> phrase_problems(std::span<const GamePhrase> phrases, const char* game,
                                         std::u32string_view font, bool bold);

class Machine;
// Space Invaders: its texts translated in the picture of Machine::render_mono().
void translate_invaders(const Machine& m, uint8_t* picture, int lang);

} // namespace ae
