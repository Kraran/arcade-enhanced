// The games' texts and their translations (see game_text.h). Each line: the
// text as the game prints it, the cells it may take, then fr es pt de it da
// nl no pl ru sv tr. Capitals without accents, as on the cabinets of the
// time; letters each game lacks come from the fallback fonts.
#include "core/game_text.h"

namespace ae {

namespace {

// Space Invaders: letters, digits, < > = * ? - only. "PLAY" and "SPACE
// INVADERS" are the title (and the alien's joke with the upside-down Y),
// "INSERT COIN" and "CREDIT" are hidden by the application.
constexpr GamePhrase kInvaders[] = {
    // The header: one free cell at each end of the row.
    {"SCORE<1>", 9, "SCORE<1>|PUNTOS<1>|PONTOS<1>|PUNKTE<1>|PUNTI<1>|POINT<1>|SCORE<1>|POENG<1>|WYNIK<1>|СЧЕТ<1>|POANG<1>|SKOR<1>",
     false, 1},
    {"SCORE<2>", 9, "SCORE<2>|PUNTOS<2>|PONTOS<2>|PUNKTE<2>|PUNTI<2>|POINT<2>|SCORE<2>|POENG<2>|WYNIK<2>|СЧЕТ<2>|POANG<2>|SKOR<2>",
     false, -1},
    {"HI-SCORE", 8, "RECORD|RECORD|RECORDE|REKORD|RECORD|REKORD|RECORD|REKORD|REKORD|РЕКОРД|REKORD|REKOR"},
    {"*SCORE ADVANCE TABLE*", 24,
     "*TABLE DES POINTS*|*TABLA DE PUNTOS*|*TABELA DE PONTOS*|*PUNKTETABELLE*|*TABELLA PUNTI*|*POINTTABEL*|"
     "*PUNTENTABEL*|*POENGTABELL*|*TABELA PUNKTOW*|*ТАБЛИЦА ОЧКОВ*|*POANGTABELL*|*PUAN TABLOSU*"},
    {"=? MYSTERY", 12,
     "=? MYSTERE|=? MISTERIO|=? MISTERIO|=? GEHEIM|=? MISTERO|=? MYSTERIUM|=? MYSTERIE|=? MYSTERIUM|=? ZAGADKA|"
     "=? ЗАГАДКА|=? MYSTERIUM|=? GIZEM",
     true, -1},
    {"=30 POINTS", 12,
     "=30 POINTS|=30 PUNTOS|=30 PONTOS|=30 PUNKTE|=30 PUNTI|=30 POINT|=30 PUNTEN|=30 POENG|=30 PUNKTOW|=30 ОЧКОВ|"
     "=30 POANG|=30 PUAN",
     true, -1},
    {"=20 POINTS", 12,
     "=20 POINTS|=20 PUNTOS|=20 PONTOS|=20 PUNKTE|=20 PUNTI|=20 POINT|=20 PUNTEN|=20 POENG|=20 PUNKTOW|=20 ОЧКОВ|"
     "=20 POANG|=20 PUAN",
     true, -1},
    {"=10 POINTS", 12,
     "=10 POINTS|=10 PUNTOS|=10 PONTOS|=10 PUNKTE|=10 PUNTI|=10 POINT|=10 PUNTEN|=10 POENG|=10 PUNKTOW|=10 ОЧКОВ|"
     "=10 POANG|=10 PUAN",
     true, -1},
    // "GAME OVER  PLAYER<1>": the first part typed, then the player.
    {"GAME OVER", 13,
     "FIN DE PARTIE|FIN DEL JUEGO|FIM DE JOGO|SPIELENDE|FINE PARTITA|SPIL SLUT|SPEL VOORBIJ|SPILL SLUTT|KONIEC GRY|"
     "КОНЕЦ ИГРЫ|SPELET SLUT|OYUN BITTI",
     true, 1},
    {"PLAY PLAYER<#>", 18,
     "JOUEUR<#> A VOUS|JUEGA JUGADOR<#>|JOGA JOGADOR<#>|DRAN SPIELER<#>|TOCCA GIOCATORE<#>|SPIL SPILLER<#>|"
     "SPEEL SPELER<#>|SPILL SPILLER<#>|GRAJ GRACZ<#>|ИГРАЕТ ИГРОК<#>|SPELA SPELARE<#>|OYNA OYUNCU<#>"},
    {"PLAYER<#>", 12,
     "JOUEUR<#>|JUGADOR<#>|JOGADOR<#>|SPIELER<#>|GIOCATORE<#>|SPILLER<#>|SPELER<#>|SPILLER<#>|GRACZ<#>|ИГРОК<#>|"
     "SPELARE<#>|OYUNCU<#>",
     false, -1},
    {"PUSH", 12, "APPUYEZ|PULSE|PRIMA|DRUECKEN|PREMI|TRYK|DRUK|TRYKK|WCISNIJ|НАЖМИТЕ|TRYCK|BASIN"},
    {"ONLY 1PLAYER  BUTTON", 26,
     "BOUTON 1 JOUEUR SEUL|SOLO BOTON 1JUGADOR|SO BOTAO 1JOGADOR|NUR 1SPIELER-KNOPF|SOLO TASTO 1GIOCATORE|"
     "KUN 1SPILLER-KNAP|ALLEEN 1SPELER-KNOP|KUN 1SPILLER-KNAPP|TYLKO PRZYCISK 1GRACZ|ТОЛЬКО КНОПКА 1ИГРОК|"
     "BARA 1SPELARE-KNAPP|SADECE 1OYUNCU TUSU"},
    {"1 OR 2PLAYERS BUTTON", 26,
     "BOUTON 1 OU 2JOUEURS|BOTON 1 O 2JUGADORES|BOTAO 1 OU 2JOGADORES|1 ODER 2SPIELER-KNOPF|TASTO 1 O 2GIOCATORI|"
     "1 ELLER 2SPILLER-KNAP|1 OF 2SPELERS-KNOP|1 ELLER 2SPILLER-KNAPP|PRZYCISK 1 LUB 2GRACZY|КНОПКА 1 ИЛИ 2ИГРОКА|"
     "1 ELLER 2SPELARE-KNAPP|1 VEYA 2OYUNCU TUSU"},
    {"<1 OR 2 PLAYERS>", 22,
     "<1 OU 2 JOUEURS>|<1 O 2 JUGADORES>|<1 OU 2 JOGADORES>|<1 ODER 2 SPIELER>|<1 O 2 GIOCATORI>|"
     "<1 ELLER 2 SPILLERE>|<1 OF 2 SPELERS>|<1 ELLER 2 SPILLERE>|<1 LUB 2 GRACZY>|<1 ИЛИ 2 ИГРОКА>|"
     "<1 ELLER 2 SPELARE>|<1 VEYA 2 OYUNCU>",
     true},
    {"*1 PLAYER  1 COIN", 22,
     "*1 JOUEUR  1 PIECE|*1 JUGADOR  1 MONEDA|*1 JOGADOR  1 MOEDA|*1 SPIELER  1 MUENZE|*1 GIOCATORE 1 MONETA|"
     "*1 SPILLER  1 MOENT|*1 SPELER  1 MUNT|*1 SPILLER  1 MYNT|*1 GRACZ  1 MONETA|*1 ИГРОК  1 МОНЕТА|"
     "*1 SPELARE  1 MYNT|*1 OYUNCU  1 JETON",
     true, -1},
    {"*2 PLAYERS 2 COINS", 22,
     "*2 JOUEURS 2 PIECES|*2 JUGADORES 2 MONEDAS|*2 JOGADORES 2 MOEDAS|*2 SPIELER 2 MUENZEN|*2 GIOCATORI 2 MONETE|"
     "*2 SPILLERE 2 MOENTER|*2 SPELERS 2 MUNTEN|*2 SPILLERE 2 MYNTER|*2 GRACZY 2 MONETY|*2 ИГРОКА 2 МОНЕТЫ|"
     "*2 SPELARE 2 MYNT|*2 OYUNCU 2 JETON",
     true, -1},
};

} // namespace

std::span<const GamePhrase> invaders_phrases() { return kInvaders; }
std::span<const GamePhrase> pacman_phrases() { return {}; }
std::span<const GamePhrase> galaxian_phrases() { return {}; }
std::span<const GamePhrase> galaga_phrases() { return {}; }

} // namespace ae
