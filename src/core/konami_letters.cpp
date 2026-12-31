#include "core/konami_letters.h"

#include "core/game_text.h"

#include <array>
#include <iterator>

namespace ae {

namespace {

// Marks the games lack, as their own letters: 7 x 7 from the second column.
struct Mark {
    char32_t c;
    std::array<uint8_t, 8> rows;
};
constexpr Mark kMarks[] = {
    {U'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0x30, 0x00}},
};
constexpr std::u32string_view kCyrillic = U"БГДЖЗИЙЛПУФЦЧШЩЪЫЬЭЮЯ";

} // namespace

uint16_t konami_tile(char32_t c) {
    c = latin_twin(c);
    if (c == U' ') return kKonamiBlank;
    if (c >= U'0' && c <= U'9') return uint16_t(c - U'0');
    if (c >= U'A' && c <= U'Z') return uint16_t(kKonamiA + (c - U'A'));
    if (c == U'-') return kKonamiDash;
    for (size_t k = 0; k < std::size(kMarks); ++k)
        if (kMarks[k].c == c) return uint16_t(kKonamiExtra + k);
    const size_t at = kCyrillic.find(c);
    return at == std::u32string_view::npos ? kNoKonamiTile : uint16_t(kKonamiExtra + std::size(kMarks) + at);
}

void append_konami_letters(std::vector<uint8_t>& tiles, uint8_t ink) {
    tiles.resize(size_t(kKonamiExtra) * 64);
    const auto add = [&](const uint8_t* rows) {
        uint8_t used = 0;
        for (int y = 0; y < 8; ++y) used |= rows[y];
        const int right = used & 1 ? 0 : 1; // the games' begin on the second column
        const size_t at = tiles.size();
        tiles.resize(at + 64, 0);
        for (int y = 0; y < 8; ++y)
            for (int x = right; x < 8; ++x)
                if (rows[y] & (0x80 >> (x - right))) tiles[at + size_t(7 - x) * 8 + size_t(y)] = ink;
    };
    for (const Mark& m : kMarks) add(m.rows.data());
    for (const char32_t c : kCyrillic) add(fallback_glyph_bold(c));
}

std::string_view translation(const char* all, int lang) {
    std::string_view v(all);
    for (; lang > 0; --lang) {
        const size_t bar = v.find('|');
        if (bar == std::string_view::npos) return {};
        v.remove_prefix(bar + 1);
    }
    return v.substr(0, v.find('|'));
}

} // namespace ae
