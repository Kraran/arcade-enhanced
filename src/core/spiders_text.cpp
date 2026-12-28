#include "core/spiders_text.h"

#include "core/gorf_text.h"

#include <algorithm>
#include <optional>
#include <string_view>

namespace ae {

namespace {

// The letters of the game's font, by their codes. '~': a second F, unused.
constexpr std::u32string_view kCodes = U"0123456789ACDEWGHIOPRSTUY-KN MLBVF©.~!X'";
static_assert(kCodes.size() == size_t(SpidersTexts::kOwnLetters));

// The letters it lacks, on the 8 lines of its own, the first one most often
// empty. The other Cyrillic ones: fallback_glyph_bold(), a line lower.
struct Letter {
    char32_t c;
    std::array<uint8_t, 8> rows;
};
constexpr Letter kLetters[] = {
    {U'J', {0x00, 0x06, 0x06, 0x06, 0x06, 0xC6, 0xC6, 0x7C}}, {U'Q', {0x00, 0x7C, 0xC6, 0xC6, 0xC6, 0xDE, 0xCC, 0x7A}},
    {U'Z', {0x00, 0xFE, 0x0E, 0x1C, 0x38, 0x70, 0xE0, 0xFE}}, {U'Й', {0x38, 0xC6, 0xC6, 0xCE, 0xDE, 0xF6, 0xE6, 0xC6}},
    {U'Д', {0x00, 0x3E, 0x26, 0x26, 0x66, 0x66, 0xFF, 0xC3}}, {U'Ц', {0x00, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xFE, 0x06}},
    {U'Щ', {0x00, 0xD6, 0xD6, 0xD6, 0xD6, 0xD6, 0xFF, 0x03}},
};

std::optional<std::array<uint8_t, 8>> letter(char32_t c) {
    for (const Letter& l : kLetters)
        if (l.c == c) return l.rows;
    const uint8_t* bold = fallback_glyph_bold(c);
    if (!bold) return std::nullopt;
    std::array<uint8_t, 8> rows{};
    std::copy(bold, bold + 7, rows.begin() + 1);
    return rows;
}

// What the program prints, and where. A place: the column in the high byte
// (with the half-page's bit), the line in the low one. `from`, `to`: the
// columns it may take. `cut`: how many letters at its end are printed by the
// next line of the table. A digit alone goes under the one of the line before.
struct Print {
    uint16_t text, place;
    uint8_t length;
    const char* pattern; // of kSpiders; "" for the start text, "1" or "2" for a digit
    int from, to;
    int cut = 0;
};
constexpr Print kPrints[] = {
    {0xD4D9, 0x099F, 3, "TOP SCORE", 6, 21, 1}, {0xD4DD, 0x0D9F, 5, nullptr, 0, 0},
    {0xD4F2, 0x0615, 4, "RANK", 6, 15},
    {0xD4DD, 0x1115, 5, "SCORE", 17, 27},
    {0xD536, 0x0C11, 4, "PUSH", 0, 28},
    {0xD50A, 0x040F, 20, "ONLY 1 PLAYER BUTTON", 0, 28},
    {0xD51F, 0x040F, 20, "1 OR 2 PLAYER BUTTON", 0, 28},
    {0xD534, 0x040F, 1, "1", 0, 0}, {0xD535, 0x090F, 1, "2", 0, 0},
    {0xD54E, 0x0990, 6, "PLAYER", 1, 16}, {0xD54E, 0x0999, 6, "PLAYER", 1, 16},
    {0xD556, 0x0997, 9, "GAME OVER", 0, 28},
    {0xD53B, 0x080D, 12, "PLAY SPIDERS", 0, 28},
    {0xD585, 0x090B, 12, "", 0, 28}, {0xD591, 0x0909, 12, nullptr, 0, 0},
    {0xD578, 0x019B, 9, "WEB POWER", 1, 10},
    {0xD560, 0, 5, "BONUS", 0, 5}, // where the ship is won: it goes on from the place it ends at
    {0xCB75, 0x2215, 22, "GROWNABLE COCOON", 2, 24},
};
constexpr const char* kListed[] = {"SEED", "COCOON LEVEL1", "COCOON LEVEL2", "SPIDER EGG", "ATTACKING SPIDER", "SUPER WEB", "WHITE SPIDER"};

const GamePhrase* phrase(std::string_view pattern) {
    for (const GamePhrase& p : spiders_phrases())
        if (pattern == p.pattern) return &p;
    return nullptr;
}

int own_code(char32_t c) {
    const size_t at = kCodes.find(latin_twin(c));
    return at == kCodes.npos ? -1 : int(at);
}

bool same(std::span<const uint8_t> program, uint16_t at, std::u32string_view text) {
    for (size_t k = 0; k < text.size(); ++k)
        if (int(program[size_t(at - 0xC000) + k]) != own_code(text[k])) return false;
    return true;
}

} // namespace

const SpidersTexts::Line* SpidersTexts::find(uint16_t text, uint16_t place) const {
    auto at = lines_.find({text, place});
    if (at == lines_.end()) at = lines_.find({text, uint16_t(0)});
    return at == lines_.end() ? nullptr : &at->second;
}

SpidersTexts SpidersTexts::make(std::span<const uint8_t> program, int lang, const std::string& start_key) {
    SpidersTexts t;
    if (lang < 0 || lang >= kGameLanguageCount || program.size() < 0x4000) return t;
    // The program known, its end empty.
    const auto free = program.subspan(kFree - 0xC000, kFreeSize);
    if (!same(program, 0xD53B, U"PLAY SPIDERS") || !same(program, 0xD556, U"GAME OVER") || !same(program, kListAt, U"SEED0COCOON LEVEL10") ||
        std::any_of(free.begin(), free.end(), [](uint8_t v) { return v != 0xFF; }))
        return t;

    std::u32string extra; // the letters the game lacks
    auto put = [&](std::u32string_view text) {
        const uint16_t at = uint16_t(kFree + t.bytes_.size());
        for (const char32_t c : text) {
            int code = own_code(c);
            if (code < 0 && letter(c)) {
                size_t k = extra.find(c);
                if (k == extra.npos) {
                    k = extra.size();
                    extra.push_back(c);
                }
                code = kOwnLetters + int(k);
            }
            t.bytes_.push_back(uint8_t(code < 0 ? own_code(U' ') : code));
        }
        return at;
    };
    std::u32string line; // the last one, for what belongs to it
    int column = 0, cut = 0;
    for (const Print& p : kPrints) {
        const uint16_t low = p.place & 0xE0FF;
        auto add = [&](std::u32string_view text, int at) {
            t.lines_[{p.text, p.place}] = {put(text), uint16_t(low | at << 8), uint8_t(text.size())};
        };
        const std::string_view pattern = p.pattern ? p.pattern : "";
        if (lang == kGameEnglish && p.text != 0xD585 && p.text != 0xD591) continue; // the game's own
        if (!p.pattern) { // the end of the line before, or nothing more
            if (cut) add(std::u32string_view(line).substr(line.size() - size_t(cut)), column + int(line.size()) - cut);
            else add(U" ", 0);
            continue;
        }
        if (pattern == "1" || pattern == "2") {
            const std::u32string digit(1, char32_t(pattern[0]));
            const size_t at = line.find(digit);
            if (at != line.npos) add(digit, column + int(at));
            continue;
        }
        const GamePhrase* known = pattern.empty() ? nullptr : phrase(pattern);
        line = known ? phrase_text(*known, lang) : GorfTexts::start_text(lang, start_key);
        const int room = p.to - p.from;
        if (int(line.size()) > room) line.resize(size_t(room));
        if (pattern == "GROWNABLE COCOON") line.resize(size_t(room), U'-');
        const int side = known ? known->align : 0, spare = room - int(line.size());
        column = p.from + (side < 0 ? 0 : side > 0 ? spare : spare / 2);
        cut = p.cut;
        const std::u32string_view whole(line);
        if (p.place) {
            // The digits come over it, in their colour.
            std::u32string shown(whole.substr(0, line.size() - size_t(cut)));
            if (pattern == "1 OR 2 PLAYER BUTTON")
                for (char32_t& c : shown)
                    if (c == U'1' || c == U'2') c = U' ';
            add(shown, column);
        } else {
            line.resize(size_t(room), U' ');
            t.lines_[{p.text, uint16_t(0)}] = {put(line), uint16_t(0), uint8_t(line.size())};
        }
    }
    if (lang != kGameEnglish) t.list_ = uint16_t(kFree + t.bytes_.size());
    for (const char* listed : kListed) {
        if (lang == kGameEnglish) break;
        put(phrase_text(*phrase(listed), lang));
        t.bytes_.push_back(0); // its end
    }
    t.letters_ = uint16_t(kFree + t.bytes_.size());
    for (const char32_t c : extra) {
        // A column from the left in each byte, the top line in its bit 7.
        const std::array<uint8_t, 8> rows = *letter(c);
        for (int x = 0; x < 8; ++x) {
            uint8_t v = 0;
            for (int y = 0; y < 8; ++y)
                if (rows[size_t(y)] & (0x80 >> x)) v |= uint8_t(0x80 >> y);
            t.bytes_.push_back(v);
        }
    }
    t.letters_size_ = int(extra.size()) * 8;
    if (t.bytes_.size() > size_t(kFreeSize)) return {};
    return t;
}

std::vector<std::string> SpidersTexts::problems() {
    std::vector<std::string> out = phrase_problems(spiders_phrases(), "spiders", std::u32string(kCodes) + U"JQZ", true);
    // A 0 ends the lines of the list.
    for (const char* listed : kListed)
        for (int l = 0; l < kGameLanguageCount; ++l)
            if (!phrase(listed) || phrase_text(*phrase(listed), l).find(U'0') != std::u32string::npos) out.push_back(std::string(listed) + " cut");
    for (const Print& p : kPrints)
        if (p.pattern && *p.pattern && p.length > 1 && !phrase(p.pattern)) out.push_back(std::string(p.pattern) + " missing");
    // The page of the prices names a player's number twice.
    for (int l = 0; l < kGameLanguageCount; ++l) {
        const std::u32string t = phrase_text(*phrase("1 OR 2 PLAYER BUTTON"), l);
        if (t.find(U'1') == t.npos || t.find(U'2') == t.npos) out.push_back("1 OR 2 digits");
    }
    return out;
}

} // namespace ae
