#include "core/defender_text.h"

#include "core/gorf_text.h"

#include <algorithm>
#include <cstring>

namespace ae {

namespace {

// The letters the game lacks, as its own: seven lines, strokes of two pixels
// on a side; 5 pixels wide, or 7.
struct Letter {
    char32_t c;
    int wide;
    std::array<const char*, 8> rows;
};
constexpr Letter kLetters[] = {
    {U'-', 5, {".....", ".....", ".....", "#####", ".....", ".....", ".....", "....."}},
    {U'\'', 1, {"#", "#", ".", ".", ".", ".", ".", "."}},
    {U'Б', 5, {"#####", "##...", "##...", "#####", "##..#", "##..#", "#####", "....."}},
    {U'Г', 5, {"#####", "##...", "##...", "##...", "##...", "##...", "##...", "....."}},
    {U'Д', 7, {".#####.", ".#..##.", ".#..##.", ".#..##.", ".#..##.", "#######", "#.....#", "......."}},
    {U'Ж', 7, {"#.##..#", "#.##..#", "#.##..#", "#######", "#.##..#", "#.##..#", "#.##..#", "......."}},
    {U'З', 5, {"#####", "...##", "...##", ".####", "...##", "...##", "#####", "....."}},
    {U'И', 5, {"#..##", "#..##", "#.###", "##.##", "#..##", "#..##", "#..##", "....."}},
    {U'Й', 5, {".##..", "#..##", "#..##", "#.###", "##.##", "#..##", "#..##", "....."}},
    {U'Л', 5, {"#####", "#..##", "#..##", "#..##", "#..##", "#..##", "#..##", "....."}},
    {U'П', 5, {"#####", "#..##", "#..##", "#..##", "#..##", "#..##", "#..##", "....."}},
    {U'У', 5, {"#..##", "#..##", "#..##", "#####", "...##", "...##", "#####", "....."}},
    {U'Ф', 7, {"#######", "#.##..#", "#.##..#", "#######", "..##...", "..##...", "..##...", "......."}},
    {U'Ц', 5, {"#.##.", "#.##.", "#.##.", "#.##.", "#.##.", "#.##.", "#####", "....#"}},
    {U'Ч', 5, {"#..##", "#..##", "#..##", "#####", "...##", "...##", "...##", "....."}},
    {U'Ш', 7, {"#.##..#", "#.##..#", "#.##..#", "#.##..#", "#.##..#", "#.##..#", "#######", "......."}},
    {U'Щ', 7, {"#.##.#.", "#.##.#.", "#.##.#.", "#.##.#.", "#.##.#.", "#.##.#.", "#######", "......#"}},
    {U'Ъ', 7, {"###....", ".##....", ".##....", ".######", ".##...#", ".##...#", ".######", "......."}},
    {U'Ы', 7, {"##....#", "##....#", "##....#", "####..#", "##.#..#", "##.#..#", "####..#", "......."}},
    {U'Ь', 5, {"##...", "##...", "##...", "#####", "##..#", "##..#", "#####", "....."}},
    {U'Э', 5, {"#####", "...##", "...##", ".####", "...##", "...##", "#####", "....."}},
    {U'Ю', 7, {"##.####", "##.#..#", "##.#..#", "####..#", "##.#..#", "##.#..#", "##.####", "......."}},
    {U'Я', 5, {"#####", "#..##", "#..##", "#####", "..###", ".#.##", "#..##", "....."}},
};

const Letter* own(char32_t c) {
    for (const Letter& l : kLetters)
        if (l.c == c) return &l;
    return nullptr;
}

// The place of a letter in the program's table, 4 bytes each: its columns,
// its lines, where its picture is. -1: it has none.
constexpr size_t kTable = 0x5E3;
int entry(char32_t c) {
    c = latin_twin(c);
    if (c == U' ') return 0;
    if (c == U'!') return 1;
    if (c == U',') return 2;
    if (c == U'.') return 4;
    if (c == U'0') return 6;
    if (c >= U'1' && c <= U':') return 7 + int(c - U'1');
    if (c == U'?') return 17;
    if (c >= U'A' && c <= U'Z') return 19 + int(c - U'A');
    return -1;
}

int columns(char32_t c) { // with the gap after it
    if (const Letter* l = own(c)) return l->wide / 2 + 2;
    c = latin_twin(c);
    if (c == U' ' || c == U'!' || c == U',' || c == U'.' || c == U':') return 2;
    if (c == U'I') return 3;
    return c == U'M' || c == U'W' ? 5 : 4;
}

// The lines of the messages that are translated: where they are from the
// message's place, or in the picture memory (`fixed`), and how many columns
// around their middle ours may take.
struct Line {
    uint16_t message;
    const char* pattern;
    bool fixed;
    int column, line, room;
    bool number = false; // the program writes one right after
};
constexpr Line kTexts[] = {
    {0xC0EF, "PLAYER ONE", false, 0, 0, 100},
    {0xC0F1, "PLAYER TWO", false, 0, 0, 100},
    {0xC075, "GAME OVER", false, 0, 0, 120},
    {0xC0F9, "ATTACK WAVE", false, 0, 0, 100, true},
    {0xC0FB, "COMPLETED", false, 0, 0, 100},
    {0xC0F3, "BONUS X", false, 0, 0, 60, true},
    {0xC0EB, "SCANNER", false, 0, 0, 60},
    {0xC0ED, "PRESENTS", false, 0x0C, 0x14, 100},
    {0xC101, "HALL OF FAME", false, 0, 0, 120},
    {0xC101, "TODAYS", true, 0x22, 0x68, 60},
    {0xC101, "ALL TIME", true, 0x60, 0x68, 60},
    {0xC101, "GREATEST today", true, 0x1E, 0x72, 60},
    {0xC101, "GREATEST ever", true, 0x5F, 0x72, 60},
};
constexpr int kStartLine = 0xE5;
constexpr uint16_t kCursor = 0xA050; // where the program goes on writing

const GamePhrase* phrase(std::string_view pattern) {
    for (const GamePhrase& p : defender_phrases())
        if (pattern == p.pattern) return &p;
    return nullptr;
}

} // namespace

void DefenderTexts::set_font(std::span<const uint8_t> bank) {
    letters_.clear();
    constexpr std::string_view kKnown = "HALL OF FAME/";
    if (bank.size() < 0x1000 || std::memcmp(&bank[0x423], kKnown.data(), kKnown.size()) != 0) return;
    letters_.assign(bank.begin(), bank.end());
}

void DefenderTexts::set(int lang, const std::string& start_key) {
    lang_ = lang < 0 || lang >= kGameLanguageCount ? int(kGameEnglish) : lang;
    start_ = start_key.empty() ? std::u32string() : GorfTexts::start_text(lang_, start_key);
}

int DefenderTexts::width(std::u32string_view text) {
    int w = 0;
    for (const char32_t c : text) w += columns(c);
    return std::max(0, w - 1);
}

void DefenderTexts::write(Ram& ram, std::u32string_view text, int column, int line) const {
    const auto put = [&](int c, int y, uint8_t v) {
        if (c >= 0 && c < kColumns && y >= 0 && y < 256) ram[size_t(c * 256 + y)] = v;
    };
    for (const char32_t c : text) {
        if (const Letter* l = own(c)) {
            // A pixel in from the left, as the program's.
            for (int y = 0; y < kLines; ++y) {
                const auto lit = [&](int x) { return x >= 1 && x <= l->wide && l->rows[size_t(y)][x - 1] == '#' ? 1 : 0; };
                for (int k = 0; k <= l->wide / 2; ++k) put(column + k, line + y, uint8_t(lit(2 * k) << 4 | lit(2 * k + 1)));
            }
        } else if (const int e = entry(c); e > 0) {
            const size_t at = kTable + 4 * size_t(e);
            const int wide = letters_[at], high = letters_[at + 1];
            const size_t from = size_t(letters_[at + 2] << 8 | letters_[at + 3]) - 0xC000;
            if (from + size_t(wide * high) <= letters_.size())
                for (int k = 0; k < wide * high; ++k) put(column + k / high, line + k % high, letters_[from + size_t(k)]);
        }
        column += columns(c);
    }
}

void DefenderTexts::finish(Ram& ram) {
    const uint16_t message = message_;
    message_ = 0;
    if (!message || letters_.empty() || lang_ == kGameEnglish) return;
    for (const Line& l : kTexts) {
        if (l.message != message) continue;
        const GamePhrase* known = phrase(l.pattern);
        if (!known) continue;
        // (in small letters, in the table: which of the two it is)
        std::u32string was = utf8_to_u32(l.pattern);
        if (const size_t end = was.find(U" today"), ever = was.find(U" ever"); std::min(end, ever) != was.npos) was.resize(std::min(end, ever));
        const std::u32string is = phrase_text(*known, lang_);
        const int column = l.fixed ? l.column : (place_ >> 8) + l.column, line = l.fixed ? l.line : (place_ & 0xFF) + l.line;
        for (int c = 0; c < width(was); ++c)
            for (int y = 0; y < kLines; ++y)
                if (column + c < kColumns && line + y < 256) ram[size_t((column + c) * 256 + line + y)] = 0;
        const int from = std::max(2, column + (width(was) - width(is)) / 2);
        write(ram, is, from, line);
        if (l.number) ram[kCursor] = uint8_t(ram[kCursor] + from + width(is) - column - width(was));
    }
}

void DefenderTexts::start(Ram& ram) const {
    if (letters_.empty() || start_.empty()) return;
    for (int c = 0; c < kColumns; ++c)
        for (int y = 0; y < kLines; ++y) ram[size_t(c * 256 + kStartLine + y)] = 0;
    write(ram, start_, (kColumns + 4 - width(start_)) / 2, kStartLine);
}

std::vector<std::string> DefenderTexts::problems() {
    std::vector<std::string> out;
    for (const Line& l : kTexts) {
        const GamePhrase* p = phrase(l.pattern);
        if (!p) {
            out.push_back(std::string(l.pattern) + " missing");
            continue;
        }
        for (int lang = 0; lang < kGameLanguageCount; ++lang) {
            const std::u32string text = phrase_text(*p, lang);
            if (width(text) > l.room) out.push_back(std::string(l.pattern) + " too long in " + std::to_string(lang));
            for (const char32_t c : text)
                if (lang != kGameEnglish && !own(c) && entry(c) < 0) out.push_back(std::string(l.pattern) + " letter in " + std::to_string(lang));
        }
    }
    for (int lang = 0; lang < kGameLanguageCount; ++lang)
        for (const char* key : {"KEY 1", "ENTER", "SPACE", "START", "BUTTON10"}) {
            const std::u32string text = GorfTexts::start_text(lang, key);
            if (width(text) > kColumns - 12) out.push_back("start too long in " + std::to_string(lang));
            for (const char32_t c : text)
                if (!own(c) && entry(c) < 0) out.push_back("start letter in " + std::to_string(lang));
        }
    return out;
}

} // namespace ae
