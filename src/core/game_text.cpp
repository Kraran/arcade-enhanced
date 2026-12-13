#include "core/game_text.h"

#include "core/machine.h"

#include <algorithm>
#include <array>
#include <map>
#include <unordered_map>

namespace ae {

std::u32string utf8_to_u32(std::string_view s) {
    std::u32string out;
    for (size_t i = 0; i < s.size();) {
        const auto c = uint8_t(s[i]);
        char32_t cp = c;
        int n = 0;
        if (c >= 0xF0) cp = c & 0x07, n = 3;
        else if (c >= 0xE0) cp = c & 0x0F, n = 2;
        else if (c >= 0xC0) cp = c & 0x1F, n = 1;
        ++i;
        for (; n > 0 && i < s.size(); --n, ++i) cp = cp << 6 | (uint8_t(s[i]) & 0x3F);
        out.push_back(cp);
    }
    return out;
}

std::u32string phrase_text(const GamePhrase& p, int lang) {
    if (lang <= kGameEnglish || lang >= kGameLanguageCount) return utf8_to_u32(p.pattern);
    std::string_view all(p.tr);
    for (int k = 1; k < lang; ++k) {
        const size_t bar = all.find('|');
        if (bar == std::string_view::npos) return utf8_to_u32(p.pattern);
        all.remove_prefix(bar + 1);
    }
    const std::string_view t = all.substr(0, all.find('|'));
    return t.empty() ? utf8_to_u32(p.pattern) : utf8_to_u32(t);
}

namespace {

bool letter(char32_t c) { return c != U' ' && c != 0; }

// Matches `pat` against `row` from cell `at`: the end cell, or -1. '#'
// takes one letter or more (the shortest that lets the rest match).
int match_at(const std::u32string& pat, size_t pi, const std::u32string& row, size_t at,
             std::vector<std::u32string>& caps) {
    if (pi == pat.size()) return int(at);
    if (pat[pi] == U'#') {
        for (size_t e = at + 1; e <= row.size() && letter(row[e - 1]); ++e) {
            caps.push_back(row.substr(at, e - at));
            const int end = match_at(pat, pi + 1, row, e, caps);
            // The capture must end at a letter boundary when it is last.
            if (end >= 0 && (pi + 1 < pat.size() || size_t(end) == row.size() || !letter(row[size_t(end)]))) return end;
            caps.pop_back();
        }
        return -1;
    }
    if (at >= row.size() || row[at] != pat[pi]) return -1;
    return match_at(pat, pi + 1, row, at + 1, caps);
}

} // namespace

std::vector<TextPlacement> translate_row(const std::u32string& row, std::span<const GamePhrase> phrases, int lang) {
    std::vector<TextPlacement> out;
    if (lang <= kGameEnglish || lang >= kGameLanguageCount) return out;
    const int n = int(row.size());
    // Longest patterns first: "PLAY PLAYER<1>" before "PLAYER<1>".
    std::vector<const GamePhrase*> order;
    for (const auto& p : phrases) order.push_back(&p);
    std::stable_sort(order.begin(), order.end(), [](const GamePhrase* a, const GamePhrase* b) {
        return std::char_traits<char>::length(a->pattern) > std::char_traits<char>::length(b->pattern);
    });
    std::vector<std::u32string> pats;
    for (const GamePhrase* p : order) pats.push_back(utf8_to_u32(p->pattern));

    int s = 0;
    while (s < n) {
        if (!letter(row[size_t(s)]) || (s > 0 && letter(row[size_t(s) - 1]))) {
            ++s;
            continue;
        }
        bool found = false;
        for (size_t i = 0; i < order.size() && !found; ++i) {
            const GamePhrase& p = *order[i];
            const std::u32string& pat = pats[i];
            std::vector<std::u32string> caps;
            int e = match_at(pat, 0, row, size_t(s), caps);
            int shown = -1; // letters of the translation shown (typed texts)
            if (e >= 0 && e < n && letter(row[size_t(e)])) e = -1; // a longer word
            if (e < 0 && p.typed) {
                // Typed so far: a prefix of two letters or more, blank after.
                // ('#' takes the letters there are.)
                int k = 0, c = s;
                while (k < int(pat.size()) && c < n) {
                    if (pat[size_t(k)] == U'#') {
                        if (!letter(row[size_t(c)])) break;
                        while (c < n && letter(row[size_t(c)])) ++c;
                    } else if (row[size_t(c)] != pat[size_t(k)]) {
                        break;
                    } else {
                        ++c;
                    }
                    ++k;
                }
                bool blank = k >= 2 && k < int(pat.size());
                for (int j = c; blank && j < s + int(pat.size()) && j < n; ++j) blank = row[size_t(j)] == U' ';
                if (blank) {
                    e = std::max(c, s + int(pat.size()));
                    shown = k;
                }
            }
            if (e < 0) continue;
            found = true;

            // The translation, with the captured parts in place of '#'.
            std::u32string t;
            size_t c = 0;
            for (char32_t ch : phrase_text(p, lang)) {
                if (ch == U'#' && c < caps.size()) t += caps[c++];
                else t.push_back(ch);
            }
            const int len = e - s;
            const int room = (p.room ? p.room : int(pat.size())) + (len - int(pat.size()));
            const int rs = p.align < 0 ? s : p.align > 0 ? e - room : s - (room - len) / 2;
            if (int(t.size()) > std::min(room, n)) t.resize(size_t(std::min(room, n)));
            const int lt = int(t.size());
            // In its room, kept inside the row.
            const int ts = std::clamp(p.align < 0 ? rs : p.align > 0 ? rs + room - lt : rs + (room - lt) / 2, 0, n - lt);
            if (shown >= 0) {
                const int full = int(pat.size());
                t.resize(size_t((lt * shown + full / 2) / full));
            }
            TextPlacement tp;
            tp.start = ts;
            tp.text = std::move(t);
            tp.clear_from = s;
            tp.clear_to = e;
            tp.source = s;
            out.push_back(std::move(tp));
            s = std::max(e, ts + lt);
        }
        if (!found) ++s;
    }
    return out;
}

namespace {

struct Glyph {
    char32_t c;
    std::array<uint8_t, 8> rows;
};

// Cyrillic capitals that have no Latin twin, in the 5 x 7 style of Space
// Invaders' font (top row blank, as its letters).
constexpr Glyph kThin[] = {
    {U'Б', {0x00, 0x7C, 0x40, 0x40, 0x78, 0x44, 0x44, 0x78}},
    {U'Г', {0x00, 0x7C, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40}},
    {U'Д', {0x00, 0x18, 0x28, 0x28, 0x28, 0x28, 0x7C, 0x44}},
    {U'Ж', {0x00, 0x54, 0x54, 0x38, 0x10, 0x38, 0x54, 0x54}},
    {U'З', {0x00, 0x38, 0x44, 0x04, 0x18, 0x04, 0x44, 0x38}},
    {U'И', {0x00, 0x44, 0x44, 0x4C, 0x54, 0x64, 0x44, 0x44}},
    {U'Й', {0x00, 0x38, 0x44, 0x4C, 0x54, 0x64, 0x44, 0x44}},
    {U'Л', {0x00, 0x1C, 0x24, 0x24, 0x24, 0x24, 0x24, 0x44}},
    {U'П', {0x00, 0x7C, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44}},
    {U'У', {0x00, 0x44, 0x44, 0x44, 0x3C, 0x04, 0x44, 0x38}},
    {U'Ф', {0x00, 0x10, 0x38, 0x54, 0x54, 0x38, 0x10, 0x10}},
    {U'Ц', {0x00, 0x48, 0x48, 0x48, 0x48, 0x48, 0x7C, 0x04}},
    {U'Ч', {0x00, 0x44, 0x44, 0x44, 0x3C, 0x04, 0x04, 0x04}},
    {U'Ш', {0x00, 0x44, 0x44, 0x54, 0x54, 0x54, 0x54, 0x7C}},
    {U'Щ', {0x00, 0x54, 0x54, 0x54, 0x54, 0x54, 0x7C, 0x04}},
    {U'Ъ', {0x00, 0x60, 0x20, 0x20, 0x38, 0x24, 0x24, 0x38}},
    {U'Ы', {0x00, 0x44, 0x44, 0x44, 0x64, 0x54, 0x54, 0x64}},
    {U'Ь', {0x00, 0x40, 0x40, 0x40, 0x78, 0x44, 0x44, 0x78}},
    {U'Э', {0x00, 0x38, 0x44, 0x04, 0x1C, 0x04, 0x44, 0x38}},
    {U'Ю', {0x00, 0x48, 0x54, 0x54, 0x74, 0x54, 0x54, 0x48}},
    {U'Я', {0x00, 0x3C, 0x44, 0x44, 0x3C, 0x14, 0x24, 0x44}},
};

// The same in the bold Namco style (from the font Press Start 2P, OFL, which
// draws those letters).
constexpr Glyph kBold[] = {
    {U'Б', {0xFC, 0xC0, 0xC0, 0xFC, 0xC6, 0xC6, 0xFC, 0x00}},
    {U'Г', {0x7E, 0x62, 0x60, 0x60, 0x60, 0x60, 0x60, 0x00}},
    {U'Д', {0x3E, 0x26, 0x26, 0x26, 0x66, 0x66, 0xFF, 0xC3}},
    {U'Ж', {0xD6, 0xD6, 0x54, 0x38, 0x54, 0xD6, 0xD6, 0x00}},
    {U'З', {0x7C, 0xC6, 0x06, 0x3C, 0x06, 0xC6, 0x7C, 0x00}},
    {U'И', {0xC6, 0xC6, 0xCE, 0xDE, 0xF6, 0xE6, 0xC6, 0x00}},
    {U'Й', {0x7C, 0x00, 0xC6, 0xCE, 0xDE, 0xF6, 0xE6, 0x00}},
    {U'Л', {0x3E, 0x26, 0x26, 0x26, 0x66, 0xE6, 0xC6, 0x00}},
    {U'П', {0xFE, 0xC6, 0xC6, 0xC6, 0xC6, 0xC6, 0xC6, 0x00}},
    {U'У', {0xC6, 0xC6, 0xC6, 0x7E, 0x06, 0xC6, 0x7C, 0x00}},
    {U'Ф', {0x10, 0x7C, 0xD6, 0xD6, 0xD6, 0x7C, 0x10, 0x00}},
    {U'Ц', {0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xFE, 0x06}},
    {U'Ч', {0xC6, 0xC6, 0xC6, 0x7E, 0x06, 0x06, 0x06, 0x00}},
    {U'Ш', {0xD6, 0xD6, 0xD6, 0xD6, 0xD6, 0xD6, 0xFE, 0x00}},
    {U'Щ', {0xD6, 0xD6, 0xD6, 0xD6, 0xD6, 0xD6, 0xFF, 0x03}},
    {U'Ъ', {0xE0, 0x60, 0x7C, 0x66, 0x66, 0x66, 0x7C, 0x00}},
    {U'Ы', {0xC6, 0xC6, 0xF6, 0xD6, 0xD6, 0xD6, 0xF6, 0x00}},
    {U'Ь', {0xC0, 0xC0, 0xFC, 0xC6, 0xC6, 0xC6, 0xFC, 0x00}},
    {U'Э', {0x78, 0xCC, 0x06, 0x7E, 0x06, 0xCC, 0x78, 0x00}},
    {U'Ю', {0x9C, 0xB6, 0xB6, 0xF6, 0xB6, 0xB6, 0x9C, 0x00}},
    {U'Я', {0x7E, 0xC6, 0xC6, 0xE6, 0x3E, 0x66, 0xE6, 0x00}},
};

const uint8_t* find_glyph(std::span<const Glyph> set, char32_t c) {
    for (const Glyph& g : set)
        if (g.c == c) return g.rows.data();
    return nullptr;
}

} // namespace

const uint8_t* fallback_glyph_thin(char32_t c) { return find_glyph(kThin, c); }
const uint8_t* fallback_glyph_bold(char32_t c) { return find_glyph(kBold, c); }

char32_t latin_twin(char32_t c) {
    switch (c) {
    case U'А': return U'A';
    case U'В': return U'B';
    case U'Е': case U'Ё': return U'E';
    case U'К': return U'K';
    case U'М': return U'M';
    case U'Н': return U'H';
    case U'О': return U'O';
    case U'Р': return U'P';
    case U'С': return U'C';
    case U'Т': return U'T';
    case U'Х': return U'X';
    default: return c;
    }
}

std::u32string letters_used(std::span<const GamePhrase> phrases) {
    std::u32string all;
    for (const auto& p : phrases)
        for (int l = 1; l < kGameLanguageCount; ++l)
            for (char32_t c : phrase_text(p, l)) {
                c = latin_twin(c);
                if (c != U'#' && all.find(c) == std::u32string::npos) all.push_back(c);
            }
    std::sort(all.begin(), all.end());
    return all;
}

std::vector<std::string> phrase_problems(std::span<const GamePhrase> phrases, const char* game, std::u32string_view font,
                                         bool bold) {
    static const char* const ids[] = {"en", "fr", "es", "pt", "de", "it", "da", "nl", "no", "pl", "ru", "sv", "tr"};
    std::vector<std::string> out;
    for (const auto& p : phrases) {
        // Exactly 12 translations.
        if (std::count(p.tr, p.tr + std::char_traits<char>::length(p.tr), '|') != kGameLanguageCount - 2)
            out.push_back(std::string(game) + ": " + p.pattern + " [count]");
        const std::u32string pat = utf8_to_u32(p.pattern);
        const int room = p.room ? p.room : int(pat.size());
        for (int l = 1; l < kGameLanguageCount; ++l) {
            const std::u32string t = phrase_text(p, l);
            const auto hashes = [](const std::u32string& s) { return std::count(s.begin(), s.end(), U'#'); };
            if (int(t.size()) > room || hashes(t) != hashes(pat))
                out.push_back(std::string(game) + ": " + p.pattern + " [" + ids[l] + "] too long");
            for (char32_t c : t) {
                const char32_t d = latin_twin(c);
                if (d == U'#' || font.find(d) != std::u32string_view::npos) continue;
                if (bold ? fallback_glyph_bold(d) : fallback_glyph_thin(d)) continue;
                out.push_back(std::string(game) + ": " + p.pattern + " [" + ids[l] + "] letter");
                break;
            }
        }
    }
    return out;
}

// ---------------------------------------------------------------- tile games

int TileText::encode(char32_t c) const {
    c = latin_twin(c);
    if (c == U' ') return blank;
    for (int i = 0; i < 256; ++i)
        if (decode[size_t(i)] == c) return i;
    const size_t k = extra.find(c);
    return k == std::u32string::npos ? -1 : extra_base + int(k);
}

std::u32string missing_letters(std::span<const GamePhrase> phrases, const std::array<char32_t, 256>& decode) {
    std::u32string out;
    for (char32_t c : letters_used(phrases))
        if (c != U' ' && std::find(decode.begin(), decode.end(), c) == decode.end()) out.push_back(c);
    return out;
}

void append_glyph_tiles(std::vector<uint8_t>& tiles, const std::u32string& extra, uint8_t ink,
                        void (*upright)(int x, int y, int& ux, int& uy)) {
    for (char32_t c : extra) {
        const uint8_t* g = fallback_glyph_bold(c);
        const size_t at = tiles.size();
        tiles.resize(at + 64, 0);
        if (!g) continue;
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x) {
                int ux = 0, uy = 0;
                upright(x, y, ux, uy);
                if (g[uy] & (0x80 >> ux)) tiles[at + size_t(y * 8 + x)] = ink;
            }
    }
}

uint8_t tile_ink(const uint8_t* tile) {
    int count[4] = {};
    for (int i = 0; i < 64; ++i) ++count[tile[i] & 3];
    int best = 1;
    for (int k = 2; k < 4; ++k)
        if (count[k] > count[best]) best = k;
    return uint8_t(best);
}

bool translate_tiles(const uint8_t* ram, size_t size, const TileText& t, std::span<const GamePhrase> phrases,
                     int lang, std::vector<uint16_t>& codes, std::vector<uint16_t>& colour_of) {
    codes.resize(size);
    colour_of.resize(size);
    for (size_t i = 0; i < size; ++i) {
        codes[i] = ram[i];
        colour_of[i] = uint16_t(i);
    }
    if (lang <= kGameEnglish || lang >= kGameLanguageCount || phrases.empty()) return false;
    bool any = false;
    std::u32string row(size_t(t.cols), U' ');
    for (int r = 0; r < t.rows; ++r) {
        bool letters = false;
        for (int c = 0; c < t.cols; ++c) {
            const int at = t.cell[size_t(r * t.cols + c)];
            const char32_t ch = at < 0 ? U' ' : t.decode[ram[size_t(at)]];
            row[size_t(c)] = ch;
            letters = letters || (ch != U' ' && ch != 0);
        }
        if (!letters) continue;
        for (const TextPlacement& tp : translate_row(row, phrases, lang)) {
            const int source = t.cell[size_t(r * t.cols + tp.source)];
            for (int c = tp.clear_from; c < tp.clear_to; ++c) {
                const int at = t.cell[size_t(r * t.cols + c)];
                if (at >= 0) codes[size_t(at)] = t.blank;
            }
            for (size_t k = 0; k < tp.text.size(); ++k) {
                const int c = tp.start + int(k);
                const int at = c >= 0 && c < t.cols ? t.cell[size_t(r * t.cols + c)] : -1;
                const int code = t.encode(tp.text[k]);
                if (at < 0 || code < 0) continue;
                codes[size_t(at)] = uint16_t(code);
                if (source >= 0) colour_of[size_t(at)] = uint16_t(source);
            }
            any = true;
        }
    }
    return any;
}

// ---------------------------------------------------------------- Space Invaders

namespace {

// The font at 0x1E00, 8 bytes (columns) per character.
constexpr uint16_t kInvadersFont = 0x1E00;
constexpr char32_t kInvadersChars[] = U"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789<> =*";
constexpr int kInvadersQuestion = 0x38, kInvadersDash = 0x3F;

int invaders_code(char32_t c) {
    for (int i = 0; kInvadersChars[i]; ++i)
        if (kInvadersChars[i] == c) return i;
    if (c == U'?') return kInvadersQuestion;
    if (c == U'-') return kInvadersDash;
    return -1;
}

} // namespace

void translate_invaders(const Machine& m, uint8_t* picture, int lang) {
    if (lang <= kGameEnglish || lang >= kGameLanguageCount) return;
    constexpr int W = Machine::kScreenWidth, H = Machine::kScreenHeight;
    // The letters by their 8 columns.
    static thread_local std::unordered_map<uint64_t, char32_t> font;
    static thread_local uint64_t font_of = 0;
    auto columns = [&](int code) {
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i) v |= uint64_t(m.peek(uint16_t(kInvadersFont + code * 8 + i))) << (8 * i);
        return v;
    };
    if (font_of != columns(0) + 1) {
        font.clear();
        for (int i = 0; kInvadersChars[i]; ++i)
            if (kInvadersChars[i] != U' ') font[columns(i)] = kInvadersChars[i];
        font[columns(kInvadersQuestion)] = U'?';
        font[columns(kInvadersDash)] = U'-';
        font_of = columns(0) + 1;
    }
    // A cell's 8 columns of one 8-pixel band (a VRAM byte row), bit 0 at the bottom.
    auto cell = [&](int band, int x) {
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i) {
            uint8_t b = 0;
            for (int bit = 0; bit < 8; ++bit) {
                const int y = H - 1 - (band * 8 + bit);
                if (picture[y * W + x + i]) b |= uint8_t(1u << bit);
            }
            v |= uint64_t(b) << (8 * i);
        }
        return v;
    };
    auto put = [&](int band, int x, uint64_t cols) {
        for (int i = 0; i < 8; ++i)
            for (int bit = 0; bit < 8; ++bit) {
                const int y = H - 1 - (band * 8 + bit);
                picture[y * W + x + i] = uint8_t(cols >> (8 * i + bit) & 1);
            }
    };
    auto glyph = [&](char32_t c) -> uint64_t {
        c = latin_twin(c);
        const int code = invaders_code(c);
        if (code >= 0) return columns(code);
        const uint8_t* g = fallback_glyph_thin(c);
        if (!g) return 0;
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i)
            for (int r = 0; r < 8; ++r)
                if (g[r] & (0x80 >> i)) v |= uint64_t(1) << (8 * i + (7 - r));
        return v;
    };

    const auto phrases = invaders_phrases();
    for (int band = 0; band < H / 8; ++band)
        for (int phase = 0; phase < 8; ++phase) {
            const int cells = (W - phase) / 8;
            std::u32string row(size_t(cells), U' ');
            bool any = false;
            for (int k = 0; k < cells; ++k) {
                const uint64_t v = cell(band, phase + 8 * k);
                if (!v) continue;
                const auto it = font.find(v);
                row[size_t(k)] = it == font.end() ? 0 : it->second;
                any = any || it != font.end();
            }
            if (!any) continue;
            for (const TextPlacement& tp : translate_row(row, phrases, lang)) {
                for (int k = tp.clear_from; k < tp.clear_to; ++k) put(band, phase + 8 * k, 0);
                for (size_t k = 0; k < tp.text.size(); ++k) {
                    const int at = tp.start + int(k);
                    if (at >= 0 && at < cells) put(band, phase + 8 * at, glyph(tp.text[k]));
                }
            }
        }
}

} // namespace ae
