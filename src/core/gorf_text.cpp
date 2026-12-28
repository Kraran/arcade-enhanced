#include "core/gorf_text.h"

#include <algorithm>
#include <map>

namespace ae {

namespace {

// The game's own table, and how many texts it has.
constexpr uint16_t kTable = 0x3CD9;
constexpr int kTexts = 52;
// Where the program enters the foreign ROM, and what it does with its own:
// the voice, the bookkeeping. The texts are in between.
constexpr uint16_t kVoice = 0xC000, kOwnVoice = 0x10B8;
constexpr uint16_t kForeignTexts = 0xC003;
constexpr uint16_t kBooks = 0xCC00, kOwnBooks = 0x1769;

// The letters the game lacks, 6 x 10 as its own, in the order of their codes.
constexpr int kFirstCode = 0x5D;
struct Letter {
    char32_t c;
    const char* rows; // 10 rows of 6
};
constexpr Letter kLetters[] = {
    {U'-', "......" "......" "......" "......" ".####." ".####." "......" "......" "......" "......"},
    {U'\'', "..##.." "..##.." "..##.." ".##..." "......" "......" "......" "......" "......" "......"},
    {U'!', "..##.." "..##.." "..##.." "..##.." "..##.." "..##.." "..##.." "......" "..##.." "..##.."},
    {U'.', "......" "......" "......" "......" "......" "......" "......" "......" "..##.." "..##.."},
    {U'Б', "######" "######" "##...." "##...." "#####." "######" "##..##" "##..##" "######" "#####."},
    {U'Г', "######" "######" "##...." "##...." "##...." "##...." "##...." "##...." "##...." "##...."},
    {U'Д', "..###." ".####." ".#..#." ".#..#." ".#..#." ".#..#." ".#..#." "######" "######" "#....#"},
    {U'Ж', "#.##.#" "#.##.#" "#.##.#" ".####." "..##.." ".####." "#.##.#" "#.##.#" "#.##.#" "#.##.#"},
    {U'З', ".####." "######" "##..##" "....##" "..###." "..####" "....##" "##..##" "######" ".####."},
    {U'И', "##..##" "##..##" "##..##" "##.###" "######" "######" "###.##" "##..##" "##..##" "##..##"},
    {U'Й', "..##.." "......" "##..##" "##..##" "##.###" "######" "###.##" "##..##" "##..##" "##..##"},
    {U'Л', "..####" ".#####" ".##.##" ".##.##" ".##.##" ".##.##" ".##.##" "##..##" "##..##" "#...##"},
    {U'П', "######" "######" "##..##" "##..##" "##..##" "##..##" "##..##" "##..##" "##..##" "##..##"},
    {U'У', "##..##" "##..##" "##..##" "##..##" "######" ".#####" "....##" "##..##" "######" ".####."},
    {U'Ф', "..##.." ".####." "######" "#.##.#" "#.##.#" "#.##.#" "######" ".####." "..##.." "..##.."},
    {U'Ц', "##.##." "##.##." "##.##." "##.##." "##.##." "##.##." "##.##." "######" "######" "....##"},
    {U'Ч', "##..##" "##..##" "##..##" "##..##" "######" ".#####" "....##" "....##" "....##" "....##"},
    {U'Ш', "#.##.#" "#.##.#" "#.##.#" "#.##.#" "#.##.#" "#.##.#" "#.##.#" "#.##.#" "######" "######"},
    {U'Щ', "#.#.#." "#.#.#." "#.#.#." "#.#.#." "#.#.#." "#.#.#." "#.#.#." "######" "######" "....##"},
    {U'Ъ', "###..." "###..." ".##..." ".##..." ".####." ".#####" ".##.##" ".##.##" ".#####" ".####."},
    {U'Ы', "#....#" "#....#" "#....#" "#....#" "###..#" "####.#" "#..#.#" "#..#.#" "####.#" "###..#"},
    {U'Ь', "##...." "##...." "##...." "##...." "#####." "######" "##..##" "##..##" "######" "#####."},
    {U'Э', ".####." "######" "##..##" "....##" "..####" "..####" "....##" "##..##" "######" ".####."},
    {U'Ю', "#..##." "#.####" "#.#..#" "#.#..#" "###..#" "###..#" "#.#..#" "#.#..#" "#.####" "#..##."},
    {U'Я', ".#####" "######" "##..##" "##..##" "######" ".#####" "..####" ".##.##" "##..##" "##..##"},
};

// "Press", then a key or a button by its number, "Enter" and the space bar.
struct Press {
    const char *press, *key, *button, *enter, *space;
};
constexpr Press kPress[kGameLanguageCount] = {
    {"PRESS #", "KEY ", "BUTTON ", "ENTER", "SPACE"},
    {"APPUYEZ SUR #", "LA TOUCHE ", "LE BOUTON ", "ENTREE", "ESPACE"},
    {"PULSA #", "LA TECLA ", "EL BOTON ", "INTRO", "ESPACIO"},
    {"PRIMA #", "A TECLA ", "O BOTAO ", "ENTER", "ESPACO"},
    {"DRUECKE #", "TASTE ", "KNOPF ", "ENTER", "LEERTASTE"},
    {"PREMI #", "IL TASTO ", "IL PULSANTE ", "INVIO", "SPAZIO"},
    {"TRYK PA #", "TASTEN ", "KNAP ", "ENTER", "MELLEMRUM"},
    {"DRUK OP #", "TOETS ", "KNOP ", "ENTER", "SPATIE"},
    {"TRYKK PA #", "TAST ", "KNAPP ", "ENTER", "MELLOMROM"},
    {"WCISNIJ #", "KLAWISZ ", "PRZYCISK ", "ENTER", "SPACJE"},
    {"НАЖМИТЕ #", "КЛАВИШУ ", "КНОПКУ ", "ENTER", "ПРОБЕЛ"},
    {"TRYCK PA #", "TANGENT ", "KNAPP ", "ENTER", "MELLANSLAG"},
    {"# BASIN", "TUS ", "DUGME ", "ENTER", "BOSLUK"},
};

// In the table: ':' and the copyright sign take the codes after the letters.
char32_t shown(uint8_t code) {
    return code == '[' ? U':' : code == '\\' ? U'©' : char32_t(code);
}

} // namespace

int GorfTexts::code(char32_t c) {
    c = latin_twin(c);
    if (c == U' ' || (c >= U'0' && c <= U'9') || (c >= U'A' && c <= U'Z')) return int(c);
    if (c == U':') return '[';
    if (c == U'©') return '\\';
    for (size_t k = 0; k < std::size(kLetters); ++k)
        if (kLetters[k].c == c) return kFirstCode + int(k);
    return -1;
}

int GorfTexts::letter_byte(uint16_t addr) {
    static_assert(kFont + (kFirstCode - 0x36) * kLetterBytes == kFontEnd);
    // A column from the left in each two bytes, its first pixel the fifth bit.
    static const std::vector<uint8_t> font = [] {
        std::vector<uint8_t> bytes;
        for (const Letter& l : kLetters)
            for (int x = 0; x < 6; ++x) {
                int column = 0;
                for (int y = 0; y < 10; ++y) column |= (l.rows[y * 6 + x] == '#') << (4 + y);
                bytes.push_back(uint8_t(column >> 8));
                bytes.push_back(uint8_t(column));
            }
        return bytes;
    }();
    const int at = int(addr) - kFontEnd;
    return at >= 0 && at < int(font.size()) ? font[size_t(at)] : -1;
}

std::u32string GorfTexts::start_text(int lang, std::string_view key) {
    const Press& p = kPress[size_t(lang >= 0 && lang < kGameLanguageCount ? lang : kGameEnglish)];
    std::string name;
    if (key.starts_with("KEY ")) name = std::string(p.key) + std::string(key.substr(4));
    else if (key.starts_with("BUTTON")) name = std::string(p.button) + std::string(key.substr(6));
    else if (key == "ENTER") name = p.enter;
    else if (key == "SPACE") name = p.space;
    else name = key;
    std::u32string text;
    for (char32_t c : utf8_to_u32(p.press)) {
        if (c != U'#') {
            text.push_back(c);
            continue;
        }
        for (char32_t d : utf8_to_u32(name)) {
            if (d >= U'a' && d <= U'z') d -= U'a' - U'A';
            if (code(d) >= 0) text.push_back(d);
        }
    }
    if (text.size() > size_t(kColumns)) text.resize(size_t(kColumns));
    return text;
}

std::vector<uint8_t> GorfTexts::rom(std::span<const uint8_t> program, int lang, const std::u32string& start) {
    std::map<std::u32string, const GamePhrase*> known;
    for (const GamePhrase& p : gorf_phrases()) known[utf8_to_u32(p.pattern)] = &p;

    std::vector<uint8_t> rom(kRomSize, 0);
    auto jump = [&](uint16_t from, uint16_t to) {
        rom[size_t(from - kRom)] = 0xC3;
        rom[size_t(from - kRom) + 1] = uint8_t(to);
        rom[size_t(from - kRom) + 2] = uint8_t(to >> 8);
    };
    jump(kVoice, kOwnVoice);
    jump(kBooks, kOwnBooks);

    size_t from = kTable, to = kForeignTexts - kRom;
    int found = 0;
    for (int n = 0; n < kTexts; ++n) {
        if (from >= program.size() || from + 1 + program[from] > program.size()) return {};
        const std::span<const uint8_t> own = program.subspan(from + 1, program[from]);
        from += 1 + own.size();
        std::u32string text;
        for (uint8_t c : own) text.push_back(shown(c));
        std::vector<uint8_t> put(own.begin(), own.end()); // lists of numbers too
        if (const auto it = known.find(text); it != known.end()) {
            ++found;
            const GamePhrase& p = *it->second;
            std::u32string t = text == U"INSERT COIN" ? start : phrase_text(p, lang);
            // What follows it stands at a place of its own.
            if (p.align > 0 && t.size() < text.size()) t.insert(0, text.size() - t.size(), U' ');
            put.clear();
            for (char32_t c : t)
                if (const int k = code(c); k >= 0) put.push_back(uint8_t(k));
        }
        if (put.empty()) put.push_back(' '); // the program's loops go through one letter at least
        if (to + 1 + put.size() > size_t(kBooks - kRom)) return {};
        rom[to++] = uint8_t(put.size());
        std::copy(put.begin(), put.end(), rom.begin() + std::ptrdiff_t(to));
        to += put.size();
    }
    return found == int(known.size()) ? rom : std::vector<uint8_t>{};
}

std::vector<std::string> GorfTexts::problems() {
    std::vector<std::string> out;
    for (const GamePhrase& p : gorf_phrases()) {
        if (std::string_view all(p.tr); std::count(all.begin(), all.end(), '|') != kGameLanguageCount - 2)
            out.push_back(std::string(p.pattern) + " [count]");
        const int room = p.room ? p.room : int(utf8_to_u32(p.pattern).size());
        for (int l = 1; l < kGameLanguageCount; ++l) {
            const std::u32string t = phrase_text(p, l);
            const std::string where = std::string(p.pattern) + " [" + std::to_string(l) + "]";
            if (int(t.size()) > room) out.push_back(where + " too long");
            for (char32_t c : t)
                if (code(c) < 0) {
                    out.push_back(where + " letter");
                    break;
                }
        }
    }
    return out;
}

} // namespace ae
