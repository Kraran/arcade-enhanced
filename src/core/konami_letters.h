// The letters of Konami's games of 1981 (Scramble, Frogger): both have the
// same ones at the same places among their tiles, and lack the same ones,
// which their translations need.
#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace ae {

inline constexpr uint8_t kKonamiBlank = 0x10, kKonamiA = 0x11, kKonamiDash = 0x2B;
inline constexpr uint16_t kKonamiExtra = 256; // the letters they lack come after their own tiles
inline constexpr uint16_t kNoKonamiTile = 0xFFFF;

// The tile of a letter, kNoKonamiTile when there is none.
uint16_t konami_tile(char32_t c);
constexpr bool is_konami_letter(uint16_t tile) {
    return tile != kKonamiBlank && (tile <= 9 || (tile >= kKonamiA && tile <= kKonamiDash));
}
// Adds the letters the games lack to their tiles (64 dots each, as the beam goes).
void append_konami_letters(std::vector<uint8_t>& tiles, uint8_t ink);

// One of the thirteen languages, in the order of GameLanguage, separated by '|'.
std::string_view translation(const char* all, int lang);

} // namespace ae
