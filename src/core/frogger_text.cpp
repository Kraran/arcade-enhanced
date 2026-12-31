#include "core/frogger_text.h"

#include "core/game_text.h"
#include "core/gorf_text.h"
#include "core/konami_letters.h"

#include <algorithm>
#include <iterator>

namespace ae {

namespace {

constexpr int kLeft = 2, kRight = 30; // what is in sight

// A line: where the program writes it, its words ('#' is any digit, copied where
// the translation has one too), the cells its translation may take, where it
// sits in them (-1 left, 0 centre, 1 right), then its thirteen languages: en fr
// es pt de it da nl no pl ru sv tr.
struct Line {
    int row, column;
    std::string_view own;
    int from, to, side;
    const char* tr;
};
constexpr int kTimeRow = 31; // the time left: a bar that ends at the word
constexpr const char* kPoints = "PTS|PTS|PTS|PTS|PKT|PTI|P|PTN|P|PKT|ОЧК|P|PUAN";
constexpr Line kLines[] = {
    {0, 12, "HI-SCORE", 11, 22, 0, "HI-SCORE|RECORD|RECORD|RECORDE|REKORD|RECORD|REKORD|RECORD|REKORD|REKORD|РЕКОРД|REKORD|REKOR"},
    {kTimeRow, 26, "TIME", 23, kRight, 1, "TIME|TEMPS|TIEMPO|TEMPO|ZEIT|TEMPO|TID|TIJD|TID|CZAS|ВРЕМЯ|TID|SURE"},
    // The points.
    {10, 9, "-POINT TABLE-", kLeft, kRight, 0,
     "-POINT TABLE-|-BAREME DES POINTS-|-TABLA DE PUNTOS-|-TABELA DE PONTOS-|-PUNKTETABELLE-|-TABELLA PUNTI-|-POINTTABEL-|"
     "-PUNTENTABEL-|-POENGTABELL-|-TABELA PUNKTOW-|-ТАБЛИЦА ОЧКОВ-|-POANGTABELL-|-PUAN TABLOSU-"},
    {13, 4, "10 PTS FOR EACH STEP", 4, kRight, -1,
     "10 PTS FOR EACH STEP|10 PTS PAR BOND|10 PTS POR CADA SALTO|10 PTS POR CADA SALTO|10 PKT FUER JEDEN SPRUNG|"
     "10 PTI PER OGNI SALTO|10 P FOR HVERT HOP|10 PTN PER SPRONG|10 P FOR HVERT HOPP|10 PKT ZA KAZDY SKOK|10 ОЧК ЗА КАЖДЫЙ ПРЫЖОК|"
     "10 P FOR VARJE HOPP|HER ADIM 10 PUAN"},
    {16, 4, "50 PTS FOR EVERY FROG", 4, kRight, -1,
     "50 PTS FOR EVERY FROG|50 PTS PAR GRENOUILLE|50 PTS POR CADA RANA|50 PTS POR CADA SAPO|50 PKT FUER JEDEN FROSCH|"
     "50 PTI PER OGNI RANA|50 P FOR HVER FRO|50 PTN PER KIKKER|50 P FOR HVER FROSK|50 PKT ZA KAZDA ZABE|50 ОЧК ЗА КАЖДУЮ ЛЯГУШКУ|"
     "50 P FOR VARJE GRODA|EVINE SAG SALIM VARAN"},
    {17, 4, "ARRIVED HOME SAFELY", 4, kRight, -1,
     "ARRIVED HOME SAFELY|BIEN RENTREE CHEZ ELLE|QUE LLEGA A CASA|QUE CHEGA A CASA|DER SICHER ANKOMMT|ARRIVATA A CASA|"
     "DER KOMMER HJEM|DIE VEILIG THUISKOMT|SOM KOMMER HJEM|KTORA WROCI DO DOMU|ВЕРНУВШУЮСЯ ДОМОЙ|SOM KOMMER HEM|HER KURBAGA 50 PUAN"},
    {19, 4, "1000 PTS BY SAVING FROGS", 4, kRight, -1,
     "1000 PTS BY SAVING FROGS|1000 PTS EN RAMENANT|1000 PTS AL LLEVAR RANAS|1000 PTS AO LEVAR SAPOS|1000 PKT WENN FROESCHE|"
     "1000 PTI SE LE RANE|1000 P NAR FROER REDDES|1000 PTN ALS KIKKERS|1000 P NAR FROSKER REDDES|1000 PKT ZA ZAJECIE|"
     "1000 ОЧК КОГДА ЗАНЯТЫ|1000 P NAR GRODOR RADDAS|BES YUVAYI DOLDURUNCA"},
    {20, 4, "INTO FIYE HOMES", 4, kRight, -1, // as the program spells it
     "INTO FIVE HOMES|CINQ GRENOUILLES|A LAS CINCO CASAS|PARA AS CINCO CASAS|ALLE FUENF HAEUSER FUELLEN|RIEMPIONO CINQUE TANE|"
     "TIL FEM HJEM|VIJF HUIZEN VULLEN|TIL FEM HJEM|PIECIU DOMOW|ВСЕ ПЯТЬ ДОМОВ|TILL FEM HEM|1000 PUAN"},
    {22, 4, "PLUS BONUS", 4, kRight, -1,
     "PLUS BONUS|PLUS UN BONUS|MAS UN BONUS|MAIS UM BONUS|PLUS BONUS|PIU UN BONUS|PLUS BONUS|PLUS BONUS|PLUSS BONUS|"
     "PLUS PREMIA|ПЛЮС БОНУС|PLUS BONUS|ARTI BONUS"},
    {23, 4, "10 PTS X REMAINING SECOND", 4, kRight, -1,
     "10 PTS X REMAINING SECOND|10 PTS X SECONDE RESTANTE|10 PTS X SEGUNDO RESTANTE|10 PTS X SEGUNDO RESTANTE|10 PKT X RESTSEKUNDE|"
     "10 PTI X SECONDO RIMASTO|10 P X SEKUND TILBAGE|10 PTN X SECONDE OVER|10 P X SEKUND IGJEN|10 PKT X SEKUNDA|10 ОЧК X СЕКУНДА|"
     "10 P X SEKUND KVAR|10 PUAN X KALAN SANIYE"},
    // The ranking.
    {12, 10, "SCORE RANKING", kLeft, kRight, 0,
     "SCORE RANKING|MEILLEURS SCORES|CLASIFICACION|CLASSIFICACAO|RANGLISTE|CLASSIFICA|RANGLISTE|RANGLIJST|RANGLISTE|RANKING|"
     "ТАБЛИЦА РЕКОРДОВ|TOPPLISTA|SIRALAMA"},
    {15, 9, "1 ST", 9, 14, -1, "1 ST|1 ER|1 O|1 O|1.|1 O|1.|1 E|1.|1.|1.|1 A|1."},
    {17, 9, "2 ND", 9, 14, -1, "2 ND|2 E|2 O|2 O|2.|2 O|2.|2 E|2.|2.|2.|2 A|2."},
    {19, 9, "3 RD", 9, 14, -1, "3 RD|3 E|3 O|3 O|3.|3 O|3.|3 E|3.|3.|3.|3 E|3."},
    {21, 9, "4 TH", 9, 14, -1, "4 TH|4 E|4 O|4 O|4.|4 O|4.|4 E|4.|4.|4.|4 E|4."},
    {23, 9, "5 TH", 9, 14, -1, "5 TH|5 E|5 O|5 O|5.|5 O|5.|5 E|5.|5.|5.|5 E|5."},
    {15, 22, "PTS", 22, 26, -1, kPoints},
    {17, 22, "PTS", 22, 26, -1, kPoints},
    {19, 22, "PTS", 22, 26, -1, kPoints},
    {21, 22, "PTS", 22, 26, -1, kPoints},
    {23, 22, "PTS", 22, 26, -1, kPoints},
    {21, 7, "# FROGS  PER PLAYER", kLeft, kRight, 0,
     "# FROGS PER PLAYER|# GRENOUILLES PAR JOUEUR|# RANAS POR JUGADOR|# SAPOS POR JOGADOR|# FROESCHE PRO SPIELER|# RANE PER GIOCATORE|"
     "# FROER PR SPILLER|# KIKKERS PER SPELER|# FROSKER PER SPILLER|# ZABY NA GRACZA|# ЛЯГУШКИ НА ИГРОКА|# GRODOR PER SPELARE|"
     "OYUNCU BASI # KURBAGA"},
    // Before a game.
    {8, 14, "PUSH", kLeft, kRight, 0, "PUSH|APPUYEZ SUR|PULSA|PRIMA|DRUECKE|PREMI|TRYK PA|DRUK OP|TRYKK PA|WCISNIJ|НАЖМИТЕ|TRYCK PA|BASIN"},
    {13, 10, "START BUTTON", kLeft, kRight, 0,
     "START BUTTON|LE BOUTON START|EL BOTON START|O BOTAO START|STARTKNOPF|IL PULSANTE START|STARTKNAPPEN|DE STARTKNOP|STARTKNAPPEN|"
     "PRZYCISK START|КНОПКУ СТАРТ|STARTKNAPPEN|START DUGMESINE"},
    {17, 8, "ONE PLAYER ONLY", kLeft, kRight, 0,
     "ONE PLAYER ONLY|UN JOUEUR SEUL|SOLO UN JUGADOR|SO UM JOGADOR|NUR EIN SPIELER|SOLO UN GIOCATORE|KUN EN SPILLER|"
     "ALLEEN EEN SPELER|KUN EN SPILLER|TYLKO JEDEN GRACZ|ТОЛЬКО ОДИН ИГРОК|BARA EN SPELARE|SADECE BIR OYUNCU"},
    {17, 7, "ONE OR TWO PLAYERS", kLeft, kRight, 0,
     "ONE OR TWO PLAYERS|UN OU DEUX JOUEURS|UNO O DOS JUGADORES|UM OU DOIS JOGADORES|EIN ODER ZWEI SPIELER|UNO O DUE GIOCATORI|"
     "EN ELLER TO SPILLERE|EEN OF TWEE SPELERS|EN ELLER TO SPILLERE|JEDEN LUB DWOCH GRACZY|ОДИН ИЛИ ДВА ИГРОКА|"
     "EN ELLER TVA SPELARE|BIR VEYA IKI OYUNCU"},
    {20, 4, "ONE EXTRA FROG #0000 PTS", kLeft, kRight, 0,
     "ONE EXTRA FROG #0000 PTS|GRENOUILLE BONUS #0000 PTS|RANA EXTRA A #0000 PTS|SAPO EXTRA AOS #0000 PTS|EXTRAFROSCH BEI #0000 PKT|"
     "RANA EXTRA A #0000 PTI|EKSTRA FRO VED #0000 P|EXTRA KIKKER BIJ #0000 PTN|EKSTRA FROSK VED #0000 P|DODATKOWA ZABA #0000 PKT|"
     "ЛЯГУШКА ЗА #0000 ОЧК|EXTRA GRODA VID #0000 P|#0000 PUANDA EK KURBAGA"},
    // In a game, on the bank in the middle.
    {17, 13, "TIME ##", kLeft, kRight, 0, "TIME ##|TEMPS ##|TIEMPO ##|TEMPO ##|ZEIT ##|TEMPO ##|TID ##|TIJD ##|TID ##|CZAS ##|ВРЕМЯ ##|TID ##|SURE ##"},
    {17, 13, " START ", kLeft, kRight, 0, " START | DEPART | ADELANTE | COMECE | START | VIA | START | START | START | START | СТАРТ | START | BASLA "},
    {17, 13, "TIME OVER", kLeft, kRight, 0,
     "TIME OVER|TEMPS ECOULE|TIEMPO AGOTADO|TEMPO ESGOTADO|ZEIT ABGELAUFEN|TEMPO SCADUTO|TIDEN ER GAET|TIJD OM|TIDEN ER UTE|"
     "KONIEC CZASU|ВРЕМЯ ВЫШЛО|TIDEN AR UTE|SURE BITTI"},
    {16, 12, "GAME OVER", kLeft, kRight, 0,
     "GAME OVER|FIN DE PARTIE|FIN DEL JUEGO|FIM DE JOGO|SPIELENDE|FINE PARTITA|SPIL SLUT|SPEL VOORBIJ|SPILL SLUTT|KONIEC GRY|"
     "КОНЕЦ ИГРЫ|SPELET SLUT|OYUN BITTI"},
};
constexpr Line kInsertCoin = {13, 11, "INSERT COIN", kLeft, kRight, 0, nullptr};

bool same(uint16_t tile, char own) { return own == '#' ? tile <= 9 : tile == konami_tile(char32_t(own)); }

// How much of a line is there from its beginning, the rest blank.
int there(const Line& l, const FroggerTexts::Row& was) {
    const size_t size = l.own.size(), at = size_t(l.column);
    if (is_konami_letter(was[at - 1])) return 0;
    size_t k = 0;
    while (k < size && same(was[at + k], l.own[k])) ++k;
    if (l.own.find_first_not_of(' ') >= k) return 0;
    for (size_t j = k; j < size; ++j)
        if (was[at + j] != kKonamiBlank) return 0;
    return at + size < was.size() && is_konami_letter(was[at + size]) ? 0 : int(k);
}

} // namespace

void FroggerTexts::translate(int row, Row& tiles, int lang, std::u32string_view start) {
    if (lang < 0 || lang >= kGameLanguageCount) return;
    const Row was = tiles;
    const auto show = [&](const Line& l, int k, std::u32string text) {
        const int size = int(l.own.size()), n = std::min(int(text.size()), l.to - l.from);
        size_t digit = 0;
        for (char32_t& c : text) // the numbers
            if (c == U'#') {
                digit = l.own.find('#', digit);
                if (digit != std::string_view::npos && int(digit) < k) c = U'0' + was[size_t(l.column) + digit++];
            }
        const int at = l.side < 0 ? l.from : l.side > 0 ? l.to - n : std::max(l.from, l.column + (size - n) / 2);
        const int from = std::min(at, l.to - n), shown = k == size ? n : (n * k + size / 2) / size;
        // On the bank, what it does not cover any more is grass again.
        const uint16_t beside = was[size_t(l.column - 2)];
        const bool grass = beside != kKonamiBlank && !is_konami_letter(beside) && row != kTimeRow;
        if (row == kTimeRow) // the bar makes room for a longer word
            for (int more = std::max(0, l.column - from), c = kLeft; c < l.column; ++c) tiles[size_t(c)] = c + more < l.column ? was[size_t(c + more)] : uint16_t(kKonamiBlank);
        for (int c = l.column; c < l.column + size; ++c) tiles[size_t(c)] = grass ? was[size_t(l.column - 2 + ((c - l.column) & 1))] : uint16_t(kKonamiBlank);
        for (int j = 0; j < shown; ++j) tiles[size_t(from + j)] = konami_tile(text[size_t(j)]);
    };
    if (row == kInsertCoin.row && !start.empty())
        if (const int k = there(kInsertCoin, was)) return show(kInsertCoin, k, std::u32string(start));
    std::array<bool, size_t(kColumns)> taken{}; // by a line that begins there
    for (const bool whole : {true, false})
        for (const Line& l : kLines) {
            if (l.row != row || taken[size_t(l.column)]) continue;
            const int k = there(l, was);
            if (k == 0 || (k == int(l.own.size())) != whole) continue;
            taken[size_t(l.column)] = true;
            show(l, k, utf8_to_u32(translation(l.tr, lang)));
        }
}

// "1 ST   00000 PTS" becomes "1 ST  AAA  00000 PTS", still in the middle.
constexpr int kRankAt = 9, kScoreAt = 16, kPointsAt = 22;

int FroggerTexts::ranked(int row, const Row& own) {
    const int rank = (row - 15) / 2;
    if (row < 15 || row > 23 || (row - 15) % 2 || own[size_t(kRankAt)] != rank + 1 || own[size_t(kRankAt - 1)] != kKonamiBlank) return -1;
    for (int c = 0; c < 5; ++c)
        if (own[size_t(kScoreAt + c)] > 9) return -1;
    for (int c = 0; c < 3; ++c)
        if (own[size_t(kPointsAt + c)] != konami_tile(char32_t("PTS"[c]))) return -1;
    return rank;
}

void FroggerTexts::add_initials(Row& tiles, std::string_view initials) {
    const Row was = tiles;
    std::fill(tiles.begin() + kLeft, tiles.begin() + kRight, uint16_t(kKonamiBlank));
    std::copy_n(was.begin() + kRankAt, 5, tiles.begin() + kRankAt - 3);
    for (size_t k = 0; k < 3 && k < initials.size(); ++k)
        if (const uint16_t tile = konami_tile(char32_t(initials[k])); tile != kNoKonamiTile) tiles[12 + k] = tile;
    std::copy(was.begin() + kScoreAt, was.begin() + kRight - 1, tiles.begin() + kScoreAt + 1);
}

std::vector<std::string> FroggerTexts::problems() {
    std::vector<std::string> out;
    const auto look = [&](const std::string& name, const std::u32string& text, int room, int lang) {
        if (text.empty() || int(text.size()) > room) out.push_back(name + ": length, language " + std::to_string(lang));
        for (const char32_t c : text)
            if (c != U'#' && konami_tile(c) == kNoKonamiTile) out.push_back(name + ": letter, language " + std::to_string(lang));
    };
    for (const Line& l : kLines) {
        const std::string name(l.own);
        const std::string_view all(l.tr);
        if (std::count(all.begin(), all.end(), '|') != kGameLanguageCount - 1) out.push_back(name + ": translations");
        for (int lang = 0; lang < kGameLanguageCount; ++lang) {
            const std::u32string text = utf8_to_u32(translation(l.tr, lang));
            look(name, text, l.to - l.from, lang);
            if (std::count(text.begin(), text.end(), U'#') != std::count(l.own.begin(), l.own.end(), '#')) out.push_back(name + ": numbers, language " + std::to_string(lang));
        }
    }
    for (int lang = 0; lang < kGameLanguageCount; ++lang)
        for (const char* key : {"KEY 1", "BUTTON START", "ENTER", "SPACE", "START"}) look(key, GorfTexts::start_text(lang, key), kInsertCoin.to - kInsertCoin.from, lang);
    return out;
}

} // namespace ae
