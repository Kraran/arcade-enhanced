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

#include <array>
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
std::span<const GamePhrase> dkong_phrases();
// Moon Cresta (mouncrst) and Berzerk print French: their first translation
// is English, in the place of French.
std::span<const GamePhrase> mooncresta_phrases();
std::span<const GamePhrase> berzerk_phrases();
inline int language_from_french(int lang) { return lang == kGameEnglish ? int(GlFr) : lang == GlFr ? kGameEnglish : lang; }
std::span<const GamePhrase> phoenix_phrases();        // each at its place, see phoenix.cpp
std::span<const GamePhrase> phoenix_prompt_phrases(); // the application's lines there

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

// ---------------------------------------------------------------- tile games

// A tile game's text: its cells upright, row by row (the offset of each in
// the tile RAM, -1 for none), and what its tile codes are.
struct TileText {
    int rows = 0, cols = 0;
    std::vector<int> cell;                // rows x cols offsets in the tile RAM
    std::array<char32_t, 256> decode{};   // code -> letter, U' ' blank, 0 not a letter
    uint8_t blank = 0;                    // the code drawn for a blank cell
    std::u32string extra;                 // letters drawn from the fallback font: codes extra_base + index
    int extra_base = 256;
    // The code that draws `c`: the game's own, else extra_base + its place
    // in `extra`, else -1.
    int encode(char32_t c) const;
};

// The codes to draw: `codes` gets the tile RAM with the translated texts
// (size `size`, codes over 255 from `extra`), and `colour_of` the offset
// whose colour each cell takes (itself, or the first letter of the original
// text for the cells a longer translation takes). Returns whether anything
// was translated.
bool translate_tiles(const uint8_t* ram, size_t size, const TileText& t, std::span<const GamePhrase> phrases,
                     int lang, std::vector<uint16_t>& codes, std::vector<uint16_t>& colour_of);

// Adds a tile (64 pixels, `ink` where lit) to `tiles` for each letter of
// `extra`, bold style. `upright(x, y, ux, uy)` gives the upright place of
// the native tile pixel x, y, for a turned monitor.
void append_glyph_tiles(std::vector<uint8_t>& tiles, const std::u32string& extra, uint8_t ink,
                        void (*upright)(int x, int y, int& ux, int& uy));
// The most used non-zero pixel of a tile: the pen of a game's letters.
uint8_t tile_ink(const uint8_t* tile);

// The letters of `phrases` a font of `decode` lacks (the fallback ones).
std::u32string missing_letters(std::span<const GamePhrase> phrases, const std::array<char32_t, 256>& decode);

class Machine;
// Space Invaders: its texts translated in the picture of Machine::render_mono().
void translate_invaders(const Machine& m, uint8_t* picture, int lang);

} // namespace ae
