// Frogger's texts in another language. As in Scramble (scramble_text.h), each
// line is always at the same place in the tiles, written letter by letter and
// rubbed out from the right: a line is known by its place and its words, and
// ours is shown instead. The game's memory is left as it is.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ae {

class FroggerTexts {
public:
    static constexpr int kColumns = 32; // upright, two out of sight on each side
    using Row = std::array<uint16_t, size_t(kColumns)>; // tiles, from left to right

    // A row of the picture, as it is shown in a language. The application puts the
    // coins in itself: `start`, how a game begins, takes the place of "INSERT COIN".
    static void translate(int row, Row& tiles, int lang, std::u32string_view start);

    // Translations too long, letters missing (for the tests).
    static std::vector<std::string> problems();
};

} // namespace ae
