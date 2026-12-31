#include "core/scramble_text.h"

#include "core/game_text.h"

#include <algorithm>
#include <iterator>
#include <string_view>

namespace ae {

namespace {

constexpr uint8_t kBlank = 0x10, kLetterA = 0x11, kDash = 0x2B;
constexpr uint8_t kEnd = 0x3F, kToAscii = 0x30; // in the program, a text is its tiles + 30h, then 3Fh

// Marks the game lacks, as its own letters: 7 x 7 from the second column.
struct Mark {
    char32_t c;
    std::array<uint8_t, 8> rows;
};
constexpr Mark kMarks[] = {
    {U'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0x30, 0x00}},
};
constexpr std::u32string_view kCyrillic = U"БГДЖЗИЙЛПУФЦЧШЩЪЫЬЭЮЯ";

// The tile of a letter, 0xFFFF when there is none.
constexpr uint16_t kNone = 0xFFFF;
uint16_t tile_of(char32_t c) {
    c = latin_twin(c);
    if (c == U' ') return kBlank;
    if (c >= U'0' && c <= U'9') return uint16_t(c - U'0');
    if (c >= U'A' && c <= U'Z') return uint16_t(kLetterA + (c - U'A'));
    if (c == U'-') return kDash;
    for (size_t k = 0; k < std::size(kMarks); ++k)
        if (kMarks[k].c == c) return uint16_t(ScrambleTexts::kFirstTile + k);
    const size_t at = kCyrillic.find(c);
    return at == std::u32string_view::npos ? kNone : uint16_t(ScrambleTexts::kFirstTile + std::size(kMarks) + at);
}

// A text: Karateco's words and Konami's (nullptr: none that we know), the
// cells its translation may take, where it sits in them (-1 left, 0 centre,
// 1 right), then its thirteen languages: en fr es pt de it da nl no pl ru sv tr.
// `row`, `column`: where it is when the program has no place next to it.
struct Text {
    const char* karateco;
    bool french; // Karateco's words are French: they stay in that language
    const char* konami;
    int from, to, side;
    const char* tr;
    int row = -1, column = -1;
};
constexpr Text kTexts[] = {
    {"CHAMPION", true, "HIGH SCORE", 9, 23, 0,
     "HIGH SCORE|RECORD|RECORD|RECORDE|REKORD|RECORD|REKORD|RECORD|REKORD|REKORD|РЕКОРД|REKORD|REKOR"},
    {"FUEL", false, "FUEL", 2, 9, 1, "FUEL|ESSENCE|FUEL|FUEL|TANK|FUEL|FUEL|TANK|FUEL|PALIWO|БАК|FUEL|YAKIT"},
    // The title.
    {"KARATECO 1981 VOUS", true, nullptr, 2, 30, 0,
     "KARATECO 1981 CHALLENGES|KARATECO 1981 VOUS|KARATECO 1981 TE DESAFIA|KARATECO 1981 DESAFIA-TE|KARATECO 1981 FORDERT|"
     "KARATECO 1981 TI SFIDA|KARATECO 1981 UDFORDRER|KARATECO 1981 DAAGT JE|KARATECO 1981 UTFORDRER|KARATECO 1981 RZUCA CI|"
     "KARATECO 1981 ВЫЗЫВАЕТ|KARATECO 1981 UTMANAR|KARATECO 1981 SANA"},
    {"DEFIE AU SCRAMBLE", true, nullptr, 2, 30, 0,
     "YOU TO SCRAMBLE|DEFIE AU SCRAMBLE|A SCRAMBLE|PARA O SCRAMBLE|DICH ZU SCRAMBLE HERAUS|A SCRAMBLE|DIG TIL SCRAMBLE|"
     "UIT VOOR SCRAMBLE|DEG TIL SCRAMBLE|WYZWANIE W SCRAMBLE|ТЕБЯ НА SCRAMBLE|DIG I SCRAMBLE|SCRAMBLE ILE MEYDAN OKUR"},
    // The ranking.
    {"- LES CHAMPIONS -", true, "- SCORE RANKING -", 2, 30, 0,
     "- SCORE RANKING -|- LES CHAMPIONS -|- CLASIFICACION -|- CLASSIFICACAO -|- RANGLISTE -|- CLASSIFICA -|- RANGLISTE -|"
     "- RANGLIJST -|- RANGLISTE -|- RANKING -|- ТАБЛИЦА РЕКОРДОВ -|- TOPPLISTA -|- SIRALAMA -"},
    {"1ST", false, "1ST", 8, 13, -1, "1ST|1ER|1O|1O|1.|1O|1.|1E|1.|1.|1.|1A|1."},
    {"2ND", false, "2ND", 8, 13, -1, "2ND|2E|2O|2O|2.|2O|2.|2E|2.|2.|2.|2A|2."},
    {"3RD", false, "3RD", 8, 13, -1, "3RD|3E|3O|3O|3.|3O|3.|3E|3.|3.|3.|3E|3."},
    {"4TH", false, "4TH", 8, 13, -1, "4TH|4E|4O|4O|4.|4O|4.|4E|4.|4.|4.|4E|4."},
    {"5TH", false, "5TH", 8, 13, -1, "5TH|5E|5O|5O|5.|5O|5.|5E|5.|5.|5.|5E|5."},
    {"6TH", false, "6TH", 8, 13, -1, "6TH|6E|6O|6O|6.|6O|6.|6E|6.|6.|6.|6E|6."},
    {"7TH", false, "7TH", 8, 13, -1, "7TH|7E|7O|7O|7.|7O|7.|7E|7.|7.|7.|7E|7."},
    {"8TH", false, "8TH", 8, 13, -1, "8TH|8E|8O|8O|8.|8O|8.|8E|8.|8.|8.|8E|8."},
    {"9TH", false, "9TH", 8, 13, -1, "9TH|9E|9O|9O|9.|9O|9.|9E|9.|9.|9.|9E|9."},
    {"10TH", false, "10TH", 8, 13, -1, "10TH|10E|10O|10O|10.|10O|10.|10E|10.|10.|10.|10E|10."},
    // What things are worth.
    {"- VOS  POINTS -", true, "- SCORE TABLE -", 2, 30, 0,
     "- SCORE TABLE -|- VOS  POINTS -|- TABLA DE PUNTOS -|- TABELA DE PONTOS -|- PUNKTETABELLE -|- TABELLA PUNTI -|- POINTTABEL -|"
     "- PUNTENTABEL -|- POENGTABELL -|- TABELA PUNKTOW -|- ТАБЛИЦА ОЧКОВ -|- POANGTABELL -|- PUAN TABLOSU -"},
    {"MYSTERE", true, "MYSTERY", 17, 30, -1,
     "MYSTERY|MYSTERE|MISTERIO|MISTERIO|GEHEIM|MISTERO|MYSTERIUM|MYSTERIE|MYSTERIUM|ZAGADKA|ЗАГАДКА|MYSTERIUM|GIZEM", 25, 17},
    // Before a game.
    {"APPUYER SUR UN", true, "PUSH START BUTTON", 2, 30, 0,
     "PUSH START BUTTON|APPUYEZ SUR START|PULSE START|PRIMA START|STARTKNOPF DRUECKEN|PREMI START|TRYK PA START|DRUK OP START|"
     "TRYKK START|WCISNIJ START|НАЖМИТЕ СТАРТ|TRYCK PA START|STARTA BASIN"},
    {"JOUEUR SEUL", true, "ONE PLAYER ONLY", 2, 30, 0,
     "ONE PLAYER ONLY|UN JOUEUR SEUL|SOLO UN JUGADOR|SO UM JOGADOR|NUR EIN SPIELER|SOLO UN GIOCATORE|KUN EN SPILLER|"
     "ALLEEN EEN SPELER|KUN EN SPILLER|TYLKO JEDEN GRACZ|ТОЛЬКО ОДИН ИГРОК|BARA EN SPELARE|SADECE BIR OYUNCU"},
    {"OU DEUX JOUEURS", true, "ONE OR TWO PLAYERS", 2, 30, 0,
     "ONE OR TWO PLAYERS|UN OU DEUX JOUEURS|UNO O DOS JUGADORES|UM OU DOIS JOGADORES|EIN ODER ZWEI SPIELER|UNO O DUE GIOCATORI|"
     "EN ELLER TO SPILLERE|EEN OF TWEE SPELERS|EN ELLER TO SPILLERE|JEDEN LUB DWOCH GRACZY|ОДИН ИЛИ ДВА ИГРОКА|"
     "EN ELLER TVA SPELARE|BIR VEYA IKI OYUNCU"},
    {"BONUS  JET  A", false, "BONUS JET  FOR", 2, 18, 1,
     "BONUS JET FOR|VAISSEAU BONUS A|NAVE EXTRA A|NAVE EXTRA AOS|BONUSJET BEI|JET BONUS A|BONUSJET VED|BONUSJET BIJ|BONUSJET VED|"
     "BONUS ZA|КОРАБЛЬ ЗА|BONUSJET VID|BONUS UCAK"},
    // In a game.
    {"JOUEUR 1", true, "PLAYER ONE", 2, 30, 0,
     "PLAYER 1|JOUEUR 1|JUGADOR 1|JOGADOR 1|SPIELER 1|GIOCATORE 1|SPILLER 1|SPELER 1|SPILLER 1|GRACZ 1|ИГРОК 1|SPELARE 1|OYUNCU 1"},
    {"JOUEUR 2", true, "PLAYER TWO", 2, 30, 0,
     "PLAYER 2|JOUEUR 2|JUGADOR 2|JOGADOR 2|SPIELER 2|GIOCATORE 2|SPILLER 2|SPELER 2|SPILLER 2|GRACZ 2|ИГРОК 2|SPELARE 2|OYUNCU 2"},
    {"GAME  OVER", false, "GAME  OVER", 2, 30, 0,
     "GAME  OVER|FIN DE PARTIE|FIN DEL JUEGO|FIM DE JOGO|SPIELENDE|FINE PARTITA|SPIL SLUT|SPEL VOORBIJ|SPILL SLUTT|KONIEC GRY|"
     "КОНЕЦ ИГРЫ|SPELET SLUT|OYUN BITTI"},
    // The base is destroyed.
    {"FELICITATIONS", true, "CONGRATULATIONS", 2, 30, 0,
     "CONGRATULATIONS|FELICITATIONS|FELICIDADES|PARABENS|GLUECKWUNSCH|CONGRATULAZIONI|TILLYKKE|GEFELICITEERD|GRATULERER|GRATULACJE|"
     "ПОЗДРАВЛЯЕМ|GRATTIS|TEBRIKLER"},
    {"VOTRE MISSION EST FINIE", true, "YOU COMPLETED YOUR DUTIES", 2, 30, 0,
     "YOU COMPLETED YOUR DUTIES|VOTRE MISSION EST FINIE|HAS CUMPLIDO TU MISION|MISSAO CUMPRIDA|DEINE MISSION IST ERFUELLT|"
     "HAI COMPIUTO LA MISSIONE|DIN MISSION ER FULDFORT|JE MISSIE IS VOLBRACHT|OPPDRAGET ER FULLFORT|TWOJA MISJA WYKONANA|"
     "ТВОЯ МИССИЯ ВЫПОЛНЕНА|DITT UPPDRAG AR UTFORT|GOREVINI TAMAMLADIN"},
    {"A BIENTOT BONNE CHANCE", true, "GOOD LUCK NEXT TIME AGAIN", 2, 30, 0,
     "GOOD LUCK NEXT TIME AGAIN|A BIENTOT BONNE CHANCE|HASTA PRONTO Y SUERTE|ATE BREVE E BOA SORTE|BIS BALD UND VIEL GLUECK|"
     "A PRESTO E BUONA FORTUNA|PA GENSYN OG HELD OG LYKKE|TOT ZIENS EN VEEL GELUK|PA GJENSYN OG LYKKE TIL|DO ZOBACZENIA I POWODZENIA|"
     "ДО ВСТРЕЧИ И УДАЧИ|VI SES OCH LYCKA TILL|YINE GORUSURUZ BOL SANS"},
};

// "PTS" after a number: on every line of the ranking and of the table, and
// after the bonus.
constexpr const char* kPoints = "PTS|PTS|PTS|PTS|PKT|PTI|P|PTN|P|PKT|ОЧК|P|PUAN";
constexpr int kPointsRoom = 4;
struct Place {
    int row, column;
};
constexpr Place kPointsAt[] = {{7, 21}, {9, 21}, {11, 21}, {13, 21}, {15, 21}, {17, 21}, {19, 21}, {21, 21}, {23, 21}, {25, 21},
                               {10, 21}, {16, 21}, {22, 21}, {24, 25}};
constexpr int kPointsText = int(std::size(kTexts));

std::string_view words(const char* all, int lang) {
    std::string_view v(all);
    for (; lang > 0; --lang) {
        const size_t bar = v.find('|');
        if (bar == std::string_view::npos) return {};
        v.remove_prefix(bar + 1);
    }
    return v.substr(0, v.find('|'));
}

bool letter(uint16_t tile) { return tile != kBlank && (tile <= 9 || (tile >= kLetterA && tile <= kDash)); }

} // namespace

void ScrambleTexts::append_tiles(std::vector<uint8_t>& tiles) {
    constexpr uint8_t kInk = 3; // as the game's letters
    tiles.resize(size_t(kFirstTile) * 64);
    const auto add = [&](const uint8_t* rows) {
        uint8_t used = 0;
        for (int y = 0; y < 8; ++y) used |= rows[y];
        const int right = used & 1 ? 0 : 1; // the game's begin on the second column
        const size_t at = tiles.size();
        tiles.resize(at + 64, 0);
        for (int y = 0; y < 8; ++y)
            for (int x = right; x < 8; ++x)
                if (rows[y] & (0x80 >> (x - right))) tiles[at + size_t(7 - x) * 8 + size_t(y)] = kInk;
    };
    for (const Mark& m : kMarks) add(m.rows.data());
    for (const char32_t c : kCyrillic) add(fallback_glyph_bold(c));
}

void ScrambleTexts::read_program(std::span<const uint8_t> program) {
    lines_.clear();
    const auto put = [&](int text, std::string_view own, bool french, int row, int column) {
        Line l;
        l.text = text;
        l.row = row;
        l.column = column;
        l.size = int(own.size());
        l.french = french;
        for (size_t k = 0; k < own.size(); ++k) l.own[k] = uint8_t(tile_of(char32_t(own[k])));
        lines_.push_back(l);
    };
    // Where the program has these words: its address on the screen comes before
    // them (blanks between, perhaps).
    const auto find = [&](std::string_view own) {
        std::vector<uint8_t> bytes;
        for (const char c : own) bytes.push_back(uint8_t(tile_of(char32_t(c)) + kToAscii));
        for (auto from = program.begin();;) {
            const auto it = std::search(from, program.end(), bytes.begin(), bytes.end());
            if (it == program.end()) return Place{-1, -1};
            from = it + 1;
            size_t at = size_t(it - program.begin());
            const size_t end = at + bytes.size();
            int blanks = 0;
            while (at > 0 && program[at - 1] == kBlank + kToAscii) --at, ++blanks;
            if (at < 2 || end >= program.size() || (program[end] != kEnd && program[end] != kBlank + kToAscii)) continue;
            const int address = program[at - 2] | program[at - 1] << 8;
            if (address < 0x4800 || address >= 0x4C00) continue;
            const Place p{address & 31, 31 - ((address - 0x4800) >> 5) + blanks};
            if (p.column + int(own.size()) <= kColumns) return p;
        }
    };
    if (find("- SCRAMBLE -").row < 0) return; // another program
    bool karateco = false;
    for (size_t k = 0; k < std::size(kTexts); ++k) {
        const Text& t = kTexts[k];
        if (t.row >= 0) continue;
        Place p = find(t.karateco);
        if (p.row >= 0) {
            put(int(k), t.karateco, t.french, p.row, p.column);
            karateco = karateco || t.french;
        } else if (t.konami && (p = find(t.konami)).row >= 0) {
            put(int(k), t.konami, false, p.row, p.column);
        }
    }
    for (size_t k = 0; k < std::size(kTexts); ++k) {
        const Text& t = kTexts[k];
        if (t.row >= 0) put(int(k), karateco ? t.karateco : t.konami, karateco && t.french, t.row, t.column);
    }
    for (const Place& p : kPointsAt) put(kPointsText, "PTS", false, p.row, p.column);
}

void ScrambleTexts::translate(int row, Row& tiles, int lang) const {
    if (lang < 0 || lang >= kGameLanguageCount) return;
    const Row was = tiles;
    // How much of a line is there from its beginning, the rest blank.
    const auto there = [&](const Line& l) {
        if (l.column > 0 && letter(was[size_t(l.column - 1)])) return 0;
        int k = 0;
        while (k < l.size && was[size_t(l.column + k)] == l.own[size_t(k)]) ++k;
        for (int j = k; j < l.size; ++j)
            if (was[size_t(l.column + j)] != kBlank) return 0;
        const int end = l.column + l.size;
        return end < kColumns && letter(was[size_t(end)]) ? 0 : k;
    };
    std::array<bool, size_t(kColumns)> taken{}; // by a line that begins there
    for (const bool whole : {true, false})
        for (const Line& l : lines_) {
            if (l.row != row || taken[size_t(l.column)]) continue;
            const int k = there(l);
            if (k == 0 || (k == l.size) != whole) continue;
            taken[size_t(l.column)] = true;
            if (l.french && lang == GlFr) continue;
            const bool points = l.text == kPointsText;
            const Text* t = points ? nullptr : &kTexts[l.text];
            const std::u32string text = utf8_to_u32(words(points ? kPoints : t->tr, lang));
            const int from = points ? l.column : std::min(t->from, l.column);
            const int to = points ? l.column + kPointsRoom : std::max(t->to, l.column + l.size);
            const int side = points ? -1 : t->side, n = int(text.size());
            const int at = side < 0 ? from : side > 0 ? to - n : from + (to - from - n) / 2;
            if (n == l.size && std::equal(text.begin(), text.end(), l.own.begin(), [](char32_t c, uint8_t own) { return tile_of(c) == own; })) continue; // the same
            const int shown = whole ? n : (n * k + l.size / 2) / l.size;
            std::fill_n(tiles.begin() + l.column, l.size, uint16_t(kBlank));
            for (int j = 0; j < shown && at + j < kColumns; ++j) tiles[size_t(at + j)] = tile_of(text[size_t(j)]);
        }
}

std::vector<std::string> ScrambleTexts::problems() {
    std::vector<std::string> out;
    const auto look = [&](const std::string& name, const char* tr, int room) {
        const std::string_view all(tr);
        if (std::count(all.begin(), all.end(), '|') != kGameLanguageCount - 1) out.push_back(name + ": translations");
        for (int lang = 0; lang < kGameLanguageCount; ++lang) {
            const std::u32string text = utf8_to_u32(words(tr, lang));
            if (text.empty() || int(text.size()) > room) out.push_back(name + ": length, language " + std::to_string(lang));
            for (const char32_t c : text)
                if (tile_of(c) == kNone) out.push_back(name + ": letter, language " + std::to_string(lang));
        }
    };
    for (const Text& t : kTexts) look(t.karateco, t.tr, t.to - t.from);
    look("PTS", kPoints, kPointsRoom);
    return out;
}

} // namespace ae
