#include "core/shollow_text.h"

#include "core/game_text.h"

#include <algorithm>
#include <iterator>
#include <string_view>

namespace ae {

namespace {

// The letters the game lacks: 6 x 6 as its own, from the third line of the
// tile; an accent goes on the two lines above.
struct Letter {
    char32_t c;
    const char* rows; // 8 rows of 6
};
constexpr Letter kLetters[] = {
    {U'-', "......" "......" "......" "......" ".####." "......" "......" "......"},
    {U'\'', "......" "......" "..##.." "...#.." "..#..." "......" "......" "......"},
    {U'!', "......" "......" "..##.." "..##.." "..##.." "..##.." "......" "..##.."},
    {U'.', "......" "......" "......" "......" "......" "......" "..##.." "..##.."},
    {U'Б', "......" "......" "######" "##...." "######" "##..##" "##..##" "######"},
    {U'Г', "......" "......" "######" "##...." "##...." "##...." "##...." "##...."},
    {U'Д', "......" "......" ".####." ".#..#." ".#..#." ".#..#." "######" "#....#"},
    {U'Ж', "......" "......" "#.##.#" "#.##.#" "######" "#.##.#" "#.##.#" "#.##.#"},
    {U'З', "......" "......" "######" "....##" ".#####" "....##" "....##" "######"},
    {U'И', "......" "......" "##..##" "##..##" "##.###" "###.##" "##..##" "##..##"},
    {U'Й', "..##.." "......" "##..##" "##..##" "##.###" "###.##" "##..##" "##..##"},
    {U'Л', "......" "......" ".#####" ".##.##" ".##.##" ".##.##" ".##.##" "##..##"},
    {U'П', "......" "......" "######" "##..##" "##..##" "##..##" "##..##" "##..##"},
    {U'У', "......" "......" "##..##" "##..##" "##..##" "######" "....##" "######"},
    {U'Ф', "......" "......" "######" "#.##.#" "#.##.#" "######" "..##.." "..##.."},
    {U'Ц', "......" "......" "##.##." "##.##." "##.##." "##.##." "######" ".....#"},
    {U'Ч', "......" "......" "##..##" "##..##" "##..##" "######" "....##" "....##"},
    {U'Ш', "......" "......" "#.##.#" "#.##.#" "#.##.#" "#.##.#" "#.##.#" "######"},
    {U'Щ', "......" "......" "#.#.#." "#.#.#." "#.#.#." "#.#.#." "######" ".....#"},
    {U'Ъ', "......" "......" "###..." ".##..." ".#####" ".##.##" ".##.##" ".#####"},
    {U'Ы', "......" "......" "#....#" "#....#" "####.#" "#..#.#" "#..#.#" "####.#"},
    {U'Ь', "......" "......" "##...." "##...." "######" "##..##" "##..##" "######"},
    {U'Э', "......" "......" "######" "....##" "..####" "....##" "....##" "######"},
    {U'Ю', "......" "......" "#.####" "#.#..#" "###..#" "#.#..#" "#.#..#" "#.####"},
    {U'Я', "......" "......" "######" "##..##" "##..##" "######" ".##.##" "##..##"},
};
constexpr int kOwn = int(std::size(kLetters));

// The colours in a tile: the letter, what is behind it in the sky and on the
// ground, and the empty tiles of both.
constexpr uint8_t kInk = 8, kSky = 2, kGround = 7;
constexpr uint32_t kSkyTile = 0xA6, kGroundTile = 0xAB;
constexpr uint32_t kOnGround = ShollowTexts::kFirstTile + kOwn; // A to Z, then ours

// What the program writes on the ground: digits, and the letters of SHIELD and CREDITS.
struct Written {
    char32_t c = 0; // 0: not a letter
    bool ground = false;
};
Written written(uint32_t tile) {
    const uint32_t c = tile & 0x1FF;
    if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z')) return {char32_t(c)};
    if (c == kSkyTile) return {U' '};
    if (c == kGroundTile) return {U' ', true};
    if (c >= 0xEE && c <= 0xF7) return {char32_t(U'0' + c - 0xEE), true};
    switch (c) {
    case 0xD3: return {U'S', true};
    case 0xD4: return {U'H', true};
    case 0xD6: return {U'L', true};
    case 0xF9: return {U'E', true};
    case 0xFB: return {U'C', true};
    case 0xFC: return {U'R', true};
    case 0xFD: return {U'D', true};
    case 0xFE: return {U'I', true};
    case 0xFF: return {U'T', true};
    default: return {};
    }
}

// The tile that draws a letter, 0 for none.
uint32_t tile_of(char32_t c, bool ground) {
    c = latin_twin(c);
    if (c == U' ') return ground ? kGroundTile : kSkyTile;
    if (c >= U'0' && c <= U'9') return ground ? 0xEE + uint32_t(c - U'0') : uint32_t(c);
    if (c >= U'A' && c <= U'Z') return ground ? kOnGround + uint32_t(c - U'A') : uint32_t(c);
    for (int k = 0; k < kOwn; ++k)
        if (kLetters[k].c == c) return ground ? kOnGround + 26 + uint32_t(k) : ShollowTexts::kFirstTile + uint32_t(k);
    return 0;
}

constexpr const char* kNothing = nullptr;    // the line goes away
constexpr const char* kStart = "\x01";       // how to start
// A line of the game: where it begins, the columns the translation may take
// (from, to excluded), and its side there: -1 left, 0 centre, 1 right. '#' is
// a digit; those in a row are one '#' in the translation.
struct Line {
    int row, column, from, to, side;
    GamePhrase text;
};
constexpr Line kLines[] = {
    // The title: how to start instead of the price, then the rights.
    {16, 3, 3, 29, -1, {"1 CREDIT PER PLAYER", 0, kNothing}},
    {18, 3, 0, 30, -1, {"INSERT COIN", 0, kStart}},
    {24, 3, 3, 30, -1, {"ALL RIGHTS RESERVED", 0,
     "TOUS DROITS RESERVES|RESERVADOS LOS DERECHOS|DIREITOS RESERVADOS|ALLE RECHTE VORBEHALTEN|DIRITTI RISERVATI|"
     "ALLE RETTIGHEDER FORBEHOLDT|ALLE RECHTEN VOORBEHOUDEN|ALLE RETTIGHETER RESERVERT|PRAWA ZASTRZEZONE|ВСЕ ПРАВА ЗАЩИЩЕНЫ|"
     "ALLA RATTIGHETER FORBEHALLS|TUM HAKLARI SAKLIDIR"}},
    {29, 14, 14, 29, -1, {"CREDITS 0", 0, kNothing}},
    {29, 14, 14, 29, -1, {"CREDITS #", 0,
     "CREDITS #|CREDITOS #|CREDITOS #|KREDITE #|CREDITI #|KREDIT #|CREDITS #|KREDITT #|KREDYTY #|КРЕДИТЫ #|KREDITER #|KREDI #"}},
    // The top of the picture, and the shield's count on the ground.
    {1, 3, 3, 6, -1, {"1ST", 0,
     "J1|J1|J1|SP1|G1|S1|S1|S1|G1|И1|S1|O1"}},
    {1, 11, 11, 14, -1, {"2ND", 0,
     "J2|J2|J2|SP2|G2|S2|S2|S2|G2|И2|S2|O2"}},
    {3, 6, 6, 13, -1, {"HISCORE", 0,
     "RECORD|RECORD|RECORDE|REKORD|RECORD|REKORD|RECORD|REKORD|REKORD|РЕКОРД|REKORD|REKOR"}},
    {29, 2, 0, 8, 1, {"SHIELD", 0,
     "BOUCLIER|ESCUDO|ESCUDO|SCHILD|SCUDO|SKJOLD|SCHILD|SKJOLD|TARCZA|ЩИТ|SKOLD|KALKAN"}},
    // A credit is in.
    {6, 6, 6, 29, -1, {"1 CREDIT PER PLAYER", 0,
     "1 CREDIT PAR JOUEUR|1 CREDITO POR JUGADOR|1 CREDITO POR JOGADOR|1 KREDIT PRO SPIELER|1 CREDITO A GIOCATORE|1 KREDIT PR. SPILLER|"
     "1 CREDIT PER SPELER|1 KREDITT PER SPILLER|1 KREDYT NA GRACZA|1 КРЕДИТ НА ИГРОКА|1 KREDIT PER SPELARE|OYUNCU BASI 1 KREDI"}},
    {9, 6, 6, 29, -1, {"FOR DIRECTIONS", 0,
     "POUR LES INSTRUCTIONS|PARA LAS INSTRUCCIONES|PARA AS INSTRUCOES|FUER DIE ANLEITUNG|PER LE ISTRUZIONI|FOR VEJLEDNING|VOOR UITLEG|"
     "FOR VEILEDNING|ABY ZOBACZYC INSTRUKCJE|ДЛЯ СПРАВКИ|FOR INSTRUKTIONER|ACIKLAMALAR ICIN"}},
    {11, 6, 6, 29, -1, {"HIT SHIELD BUTTON", 0,
     "APPUYEZ SUR BOUCLIER|PULSA ESCUDO|APERTE ESCUDO|DRUECKE SCHILD|PREMI SCUDO|TRYK PA SKJOLD|DRUK OP SCHILD|TRYKK PA SKJOLD|"
     "WCISNIJ TARCZE|НАЖМИТЕ ЩИТ|TRYCK PA SKOLD|KALKAN DUGMESINE BAS"}},
    {14, 6, 6, 29, -1, {"TO START GAME", 0,
     "POUR COMMENCER|PARA EMPEZAR|PARA COMECAR|UM ZU STARTEN|PER INIZIARE|FOR AT STARTE|OM TE BEGINNEN|FOR A STARTE|ABY ZACZAC|"
     "ЧТОБЫ НАЧАТЬ|FOR ATT BORJA|BASLAMAK ICIN"}},
    {16, 6, 6, 29, -1, {"PRESS 1 PLAYER", 0,
     "APPUYEZ SUR 1 JOUEUR|PULSA 1 JUGADOR|APERTE 1 JOGADOR|DRUECKE 1 SPIELER|PREMI 1 GIOCATORE|TRYK PA 1 SPILLER|DRUK OP 1 SPELER|"
     "TRYKK PA 1 SPILLER|WCISNIJ 1 GRACZ|НАЖМИТЕ 1 ИГРОК|TRYCK PA 1 SPELARE|1 OYUNCU DUGMESINE BAS"}},
    {22, 6, 6, 29, -1, {"OR DEPOSIT", 0,
     "OU AJOUTEZ|O INSERTA|OU INSIRA|ODER WIRF|O INSERISCI|ELLER INDKAST|OF GOOI|ELLER LEGG PA|LUB WRZUC|ИЛИ ДОБАВЬТЕ|ELLER LAGG I|YA DA"}},
    {24, 6, 6, 29, -1, {"MORE COINS FOR", 0,
     "DES PIECES POUR|MAS MONEDAS PARA|MAIS MOEDAS PARA|MEHR MUENZEN EIN FUER|ALTRE MONETE PER|FLERE MONTER TIL|MEER MUNTEN IN VOOR|"
     "FLERE MYNTER FOR|WIECEJ MONET DLA|МОНЕТЫ ДЛЯ|FLER MYNT FOR|DAHA COK JETON AT"}},
    {22, 6, 6, 29, -1, {"OR PUSH", 0,
     "OU APPUYEZ SUR|O PULSA|OU APERTE|ODER DRUECKE|O PREMI|ELLER TRYK PA|OF DRUK OP|ELLER TRYKK PA|LUB WCISNIJ|ИЛИ НАЖМИТЕ|"
     "ELLER TRYCK PA|YA DA BAS"}},
    {24, 6, 6, 29, -1, {"2 PLAYERS", 0,
     "2 JOUEURS|2 JUGADORES|2 JOGADORES|2 SPIELER|2 GIOCATORI|2 SPILLERE|2 SPELERS|2 SPILLERE|2 GRACZY|2 ИГРОКА|2 SPELARE|2 OYUNCU"}},
    {26, 6, 6, 29, -1, {"2 PLAYERS", 0,
     "2 JOUEURS|2 JUGADORES|2 JOGADORES|2 SPIELER|2 GIOCATORI|2 SPILLERE|2 SPELERS|2 SPILLERE|2 GRACZY|2 ИГРОКА|2 SPELARE|2 OYUNCU"}},
    // A game begins, goes on, ends.
    {6, 6, 6, 29, -1, {"BONUS BASE AWARDED", 0,
     "BASE SUPPLEMENTAIRE|BASE EXTRA|BASE EXTRA|BONUSBASIS|BASE EXTRA|EKSTRA BASE|EXTRA BASIS|EKSTRA BASE|DODATKOWA BAZA|"
     "ДОПОЛНИТЕЛЬНАЯ БАЗА|EXTRA BAS|EK US"}},
    {8, 6, 6, 29, -1, {"AT ###### POINTS", 0,
     "A # POINTS|A LOS # PUNTOS|AOS # PONTOS|BEI # PUNKTEN|A # PUNTI|VED # POINT|BIJ # PUNTEN|VED # POENG|PRZY # PUNKTACH|ЗА # ОЧКОВ|"
     "VID # POANG|# PUANDA"}},
    {6, 6, 6, 29, -1, {"PLAYER # UP", 0,
     "AU JOUEUR #|TURNO DEL JUGADOR #|VEZ DO JOGADOR #|SPIELER # IST DRAN|TOCCA AL GIOCATORE #|SPILLER # SIN TUR|SPELER # AAN DE BEURT|"
     "SPILLER # SIN TUR|KOLEJ GRACZA #|ХОД ИГРОКА #|SPELARE # PA TUR|SIRA # OYUNCUDA"}},
    {6, 6, 6, 29, -1, {"GAME OVER", 0,
     "FIN DE PARTIE|FIN DEL JUEGO|FIM DE JOGO|SPIELENDE|FINE PARTITA|SPIL SLUT|SPEL VOORBIJ|SPILL SLUTT|KONIEC GRY|КОНЕЦ ИГРЫ|"
     "SPELET SLUT|OYUN BITTI"}},
    {8, 6, 6, 29, -1, {"PLAYER #", 0,
     "JOUEUR #|JUGADOR #|JOGADOR #|SPIELER #|GIOCATORE #|SPILLER #|SPELER #|SPILLER #|GRACZ #|ИГРОК #|SPELARE #|OYUNCU #"}},
    {10, 6, 6, 29, -1, {"YOUR SCORE", 0,
     "VOTRE SCORE|TU PUNTUACION|SUA PONTUACAO|DEIN ERGEBNIS|IL TUO PUNTEGGIO|DIN SCORE|JOUW SCORE|DIN POENGSUM|TWOJ WYNIK|ВАШ РЕЗУЛЬТАТ|"
     "DIN POANG|SKORUN"}},
    {12, 6, 6, 29, -1, {"RANKING IS", 0,
     "CLASSEMENT|CLASIFICACION|CLASSIFICACAO|RANG|POSIZIONE|PLACERING|PLAATS|PLASSERING|MIEJSCE|МЕСТО|PLACERING|SIRALAMA"}},
    {14, 6, 6, 29, -1, {"NOT IN THE TOP", 0,
     "HORS DES 100|FUERA DE LOS 100|FORA DAS 100|NICHT UNTER DEN|FUORI DAI 100|IKKE BLANDT DE|NIET BIJ DE|IKKE BLANT DE|POZA SETKA|"
     "НЕ ВХОДИТ В 100|INTE BLAND DE|ILK 100"}},
    {16, 6, 6, 29, -1, {"100 SCORES", 0,
     "MEILLEURS SCORES|MEJORES|MELHORES|BESTEN 100|MIGLIORI|100 BEDSTE|BESTE 100|100 BESTE|NAJLEPSZYCH|ЛУЧШИХ|100 BASTA|ICINDE DEGIL"}},
    // The best scores.
    {1, 9, 3, 23, 0, {"RANKINGS", 0,
     "CLASSEMENT|CLASIFICACION|CLASSIFICACAO|RANGLISTE|CLASSIFICA|RANGLISTE|RANGLIJST|RANGLISTE|RANKING|РЕЙТИНГ|TOPPLISTA|SIRALAMA"}},
    // How the bridge is built.
    {2, 4, 2, 25, 0, {"BUILDING THE BRIDGE", 0,
     "CONSTRUIRE LE PONT|CONSTRUIR EL PUENTE|CONSTRUIR A PONTE|BAU DER BRUECKE|COSTRUIRE IL PONTE|BYG BROEN|DE BRUG BOUWEN|BYGG BROEN|"
     "BUDOWA MOSTU|СТРОИМ МОСТ|BYGG BRON|KOPRU YAPIMI"}},
    {5, 3, 3, 29, -1, {"OBTAIN BRIDGE PIECES", 0,
     "GAGNEZ DES PIECES DE PONT|CONSIGUE PIEZAS DE PUENTE|OBTENHA PECAS DA PONTE|GEWINNE BRUECKENTEILE|OTTIENI PEZZI DI PONTE|"
     "FA BRODELE|VERDIEN BRUGDELEN|FA BRODELER|ZDOBYWAJ CZESCI MOSTU|ДОБЫВАЙТЕ ЧАСТИ МОСТА|FA BRODELAR|DUSMANI VURARAK"}},
    {6, 3, 3, 29, -1, {"BY SHOOTING THE ENEMY", 0,
     "EN TIRANT SUR L'ENNEMI|DISPARANDO AL ENEMIGO|ATIRANDO NO INIMIGO|DURCH ABSCHUSS DER GEGNER|SPARANDO AI NEMICI|"
     "VED AT SKYDE FJENDEN|DOOR VIJANDEN TE RAKEN|VED A SKYTE FIENDEN|STRZELAJAC DO WROGA|СТРЕЛЯЯ ПО ВРАГАМ|GENOM ATT SKJUTA FIENDEN|"
     "KOPRU PARCALARI KAZAN"}},
    {7, 3, 3, 29, -1, {"GET BRIDGE PIECE FROM", 0,
     "PRENEZ UNE PIECE DU PONT|TOMA UNA PIEZA DEL PUENTE|PEGUE UMA PECA DA PONTE|HOLE EIN BRUECKENTEIL|PRENDI UN PEZZO DI PONTE|"
     "HENT EN BRODEL|HAAL EEN BRUGDEEL|HENT EN BRODEL|WEZ CZESC MOSTU|БЕРИТЕ ЧАСТЬ МОСТА|HAMTA EN BRODEL|SOLDAN BIR PARCA AL"}},
    {8, 3, 3, 29, -1, {"LEFT SIDE AND DEPOSIT", 0,
     "A GAUCHE ET POSEZ-LA|A LA IZQUIERDA Y COLOCALA|A ESQUERDA E COLOQUE-A|VON LINKS UND LEGE ES|A SINISTRA E POSALO|"
     "I VENSTRE SIDE OG LAEG DEN|AAN DE LINKERKANT EN LEG|PA VENSTRE SIDE OG LEGG|Z LEWEJ STRONY I POLOZ JA|СЛЕВА И СТАВЬТЕ ЕЕ|"
     "TILL VANSTER OCH LAGG DEN|VE ONU SAGA"}},
    {9, 3, 3, 29, -1, {"THE PIECE ON THE RIGHT", 0,
     "A DROITE|A LA DERECHA|A DIREITA|RECHTS AB|A DESTRA|I HOJRE SIDE|HET RECHTS NEER|DEN PA HOYRE SIDE|PO PRAWEJ|СПРАВА|TILL HOGER|"
     "YERLESTIR"}},
    // The shield, and what it stops, one after the other.
    {1, 11, 4, 24, 0, {"SHIELD", 0,
     "LE BOUCLIER|EL ESCUDO|O ESCUDO|DER SCHILD|LO SCUDO|SKJOLDET|HET SCHILD|SKJOLDET|TARCZA|ЩИТ|SKOLDEN|KALKAN"}},
    {4, 6, 6, 29, -1, {"THE SHIELD PROTECTS", 0,
     "LE BOUCLIER PROTEGE|EL ESCUDO PROTEGE|O ESCUDO PROTEGE|DER SCHILD SCHUETZT|LO SCUDO PROTEGGE|SKJOLDET BESKYTTER|"
     "HET SCHILD BESCHERMT|SKJOLDET BESKYTTER|TARCZA CHRONI|ЩИТ ЗАЩИЩАЕТ|SKOLDEN SKYDDAR|KALKAN USSU"}},
    {5, 6, 6, 29, -1, {"THE BASE AGAINST", 0,
     "LA BASE CONTRE|LA BASE CONTRA|A BASE CONTRA|DIE BASIS VOR|LA BASE DA|BASEN MOD|DE BASIS TEGEN|BASEN MOT|BAZE PRZED|БАЗУ ОТ|"
     "BASEN MOT|SUNLARDAN KORUR"}},
    {7, 11, 4, 24, 0, {"BOMBS", 0,
     "LES BOMBES|BOMBAS|BOMBAS|BOMBEN|BOMBE|BOMBER|BOMMEN|BOMBER|BOMBAMI|БОМБ|BOMBER|BOMBALAR"}},
    {7, 11, 4, 24, 0, {"FLAME", 0,
     "LES FLAMMES|LLAMAS|CHAMAS|FLAMMEN|FIAMME|FLAMMER|VLAMMEN|FLAMMER|PLOMIENIAMI|ПЛАМЕНИ|FLAMMOR|ALEVLER"}},
    {7, 11, 4, 24, 0, {"GARGOYLE", 0,
     "LES GARGOUILLES|GARGOLAS|GARGULAS|GARGOYLES|GARGOYLE|GARGOILER|WATERSPUWERS|GARGOILER|GARGULCAMI|ГОРГУЛИЙ|GARGOYLER|GARGOYLELER"}},
    {7, 11, 4, 24, 0, {"ROCKS", 0,
     "LES ROCHERS|ROCAS|ROCHAS|FELSEN|ROCCE|STEN|ROTSEN|STEINER|SKALAMI|КАМНЕЙ|STENAR|KAYALAR"}},
    {7, 11, 4, 24, 0, {"EGGS", 0,
     "LES OEUFS|HUEVOS|OVOS|EIERN|UOVA|AEG|EIEREN|EGG|JAJAMI|ЯИЦ|AGG|YUMURTALAR"}},
    {22, 6, 6, 29, -1, {"THE GAUGE AT THE", 0,
     "LA JAUGE EN BAS|EL INDICADOR DE ABAJO|O MEDIDOR ABAIXO|DIE ANZEIGE UNTEN|L'INDICATORE IN BASSO|MALEREN I BUNDEN|DE METER ONDERAAN|"
     "MALEREN NEDERST|WSKAZNIK NA DOLE|ШКАЛА ВНИЗУ|MATAREN LANGST NER|ALTTAKI GOSTERGE"}},
    {23, 6, 6, 29, -1, {"BOTTOM INDICATES", 0,
     "INDIQUE L'ENERGIE|MUESTRA LA ENERGIA|INDICA A ENERGIA|ZEIGT DIE VERFUEGBARE|MOSTRA L'ENERGIA|VISER SKJOLDETS|TOONT DE BESCHIKBARE|"
     "VISER SKJOLDETS|POKAZUJE DOSTEPNA|ПОКАЗЫВАЕТ|VISAR SKOLDENS|KALKANIN KALAN"}},
    {24, 6, 6, 29, -1, {"AVAILABLE SHIELD", 0,
     "DISPONIBLE|DISPONIBLE|DISPONIVEL|ENERGIE|DISPONIBILE|TILGAENGELIGE|ENERGIE|TILGJENGELIGE|ENERGIE|ОСТАТОК ЭНЕРГИИ|TILLGANGLIGA|"
     "ENERJISINI"}},
    {25, 6, 6, 29, -1, {"ENERGY", 0,
     "DU BOUCLIER|DEL ESCUDO|DO ESCUDO|DES SCHILDES|DELLO SCUDO|ENERGI|VAN HET SCHILD|ENERGI|TARCZY|ЩИТА|ENERGI|GOSTERIR"}},
    // The one that breaks the bridge.
    {2, 8, 4, 25, 0, {"BRIDGE BOMBER", 0,
     "BOMBARDIER|BOMBARDERO|BOMBARDEIRO|BOMBER|BOMBARDIERE|BROBOMBER|BRUGBOMBER|BROBOMBER|BOMBOWIEC|БОМБАРДИР|BROBOMBARE|KOPRU BOMBACI"}},
    {4, 3, 3, 29, -1, {"BRIDGE BOMBER DROPS ROCKS", 0,
     "IL LACHE DES ROCHERS|LANZA ROCAS|ELE SOLTA ROCHAS|ER WIRFT FELSEN AB|LANCIA ROCCE|DEN KASTER STEN|HIJ LAAT ROTSEN VALLEN|"
     "DEN SLIPPER STEINER|ZRZUCA SKALY|ОН СБРАСЫВАЕТ КАМНИ|DEN SLAPPER STENAR|KAYALAR ATAR"}},
    {5, 3, 3, 29, -1, {"IF THE ROCK HITS THE", 0,
     "SI UN ROCHER TOUCHE|SI LA ROCA ALCANZA|SE A ROCHA ATINGIR|TRIFFT EIN FELSEN|SE LA ROCCIA COLPISCE|HVIS STENEN RAMMER|"
     "ALS DE ROTS DE BRUG RAAKT|HVIS STEINEN TREFFER|GDY SKALA TRAFI|ЕСЛИ КАМЕНЬ ПОПАДЕТ|OM STENEN TRAFFAR|KAYA KOPRUYE CARPARSA"}},
    {6, 3, 3, 29, -1, {"BRIDGE THAT SECTION OF", 0,
     "LE PONT CETTE PARTIE|EL PUENTE ESE TRAMO|A PONTE ESSA PARTE|DIE BRUECKE WIRD DIESER|IL PONTE QUEL TRATTO|BROEN BLIVER DEN DEL|"
     "WORDT DAT DEEL|BROEN BLIR DEN DELEN|W MOST TA CZESC|В МОСТ ЭТА ЧАСТЬ|BRON FORSTORS DEN|KOPRUNUN O BOLUMU"}},
    {7, 3, 3, 29, -1, {"BRIDGE WILL BE DESTROYED", 0,
     "DU PONT EST DETRUITE|QUEDA DESTRUIDO|SERA DESTRUIDA|TEIL ZERSTOERT|VIENE DISTRUTTO|AF BROEN ODELAGT|VAN DE BRUG VERNIELD|"
     "AV BROEN ODELAGT|ZOSTANIE ZNISZCZONA|БУДЕТ РАЗРУШЕНА|DELEN AV BRON|YOK OLUR"}},
    // The flags and the guns.
    {4, 13, 4, 27, 0, {"BONUS", 0,
     "BONUS|BONUS|BONUS|BONUS|BONUS|BONUS|BONUS|BONUS|PREMIA|ПРИЗ|BONUS|BONUS"}},
    {6, 4, 4, 29, -1, {"A BONUS FLAG IS ADDED", 0,
     "UN DRAPEAU BONUS EST|SE ANADE UNA BANDERA|UMA BANDEIRA DE BONUS|NACH JEDER GEWONNENEN|UNA BANDIERA BONUS VIENE|"
     "ET BONUSFLAG TILFOJES|NA ELKE GEWONNEN SLAG|ET BONUSFLAGG LEGGES TIL|PO KAZDEJ WYGRANEJ BITWIE|ПРИЗОВОЙ ФЛАГ ДАЕТСЯ|"
     "EN BONUSFLAGGA LAGGS TILL|KAZANILAN HER SAVASTA"}},
    {7, 4, 4, 29, -1, {"EACH TIME A BATTLE HAS", 0,
     "AJOUTE A CHAQUE BATAILLE|DE BONUS CADA VEZ QUE|E ADICIONADA A CADA|SCHLACHT KOMMT EINE|AGGIUNTA PER OGNI|HVER GANG ET SLAG|"
     "KOMT ER EEN BONUSVLAG|HVER GANG ET SLAG|DODAWANA JEST FLAGA|ЗА КАЖДУЮ ВЫИГРАННУЮ|VARJE GANG ETT SLAG|BIR BONUS BAYRAGI"}},
    {8, 4, 4, 29, -1, {"BEEN SUCCESSFULLY", 0,
     "GAGNEE|GANAS UNA BATALLA|BATALHA VENCIDA|BONUSFLAGGE DAZU|BATTAGLIA VINTA|ER VUNDET|BIJ|ER VUNNET|PREMIOWA|БИТВУ|HAR VUNNITS|"
     "EKLENIR"}},
    {9, 4, 4, 29, -1, {"COMPLETED", 0,
     " | | | | | | | | | | | "}},
    {11, 4, 4, 29, -1, {"EACH BONUS FLAG IS", 0,
     "CHAQUE DRAPEAU BONUS VAUT|CADA BANDERA DE BONUS|CADA BANDEIRA DE BONUS|JEDE BONUSFLAGGE BRINGT|OGNI BANDIERA BONUS VALE|"
     "HVERT BONUSFLAG GIVER|ELKE BONUSVLAG IS|HVERT BONUSFLAGG GIR|KAZDA FLAGA PREMIOWA|КАЖДЫЙ ПРИЗОВОЙ ФЛАГ|VARJE BONUSFLAGGA GER|"
     "HER BONUS BAYRAGI"}},
    {12, 4, 4, 29, -1, {"WORTH 1000 ADDITIONAL", 0,
     "1000 POINTS DE PLUS|VALE 1000 PUNTOS MAS|VALE MAIS 1000 PONTOS|1000 PUNKTE EXTRA|1000 PUNTI IN PIU|1000 EKSTRA POINT|"
     "1000 EXTRA PUNTEN WAARD|1000 EKSTRA POENG|DAJE 1000 PUNKTOW WIECEJ|ДАЕТ ЕЩЕ 1000 ОЧКОВ|1000 EXTRA POANG|1000 EK PUAN DEGERINDEDIR"}},
    {13, 4, 4, 29, -1, {"POINTS", 0,
     " | | | | | | | | | | | "}},
    {15, 4, 4, 29, -1, {"TO COLLECT THE BONUS", 0,
     "POUR TOUCHER LE BONUS|PARA COBRAR EL BONUS|PARA RECEBER O BONUS|UM DEN BONUS ZU ERHALTEN|PER OTTENERE IL BONUS|FOR AT FA BONUSSEN|"
     "OM DE BONUS TE KRIJGEN|FOR A FA BONUSEN|ABY ZDOBYC PREMIE|ЧТОБЫ ПОЛУЧИТЬ ПРИЗ|FOR ATT FA BONUSEN|BONUSU ALMAK ICIN"}},
    {16, 4, 4, 29, -1, {"BUILD THE BRIDGE INTO", 0,
     "CONSTRUISEZ LE PONT VERS|LLEVA EL PUENTE HASTA|LEVE A PONTE ATE|BAUE DIE BRUECKE BIS INS|COSTRUISCI IL PONTE FINO|BYG BROEN IND I|"
     "BOUW DE BRUG TOT IN|BYGG BROEN INN I|ZBUDUJ MOST DO|ПОСТРОЙТЕ МОСТ В ЗЕМЛЮ|BYGG BRON IN I|KOPRUYU SEYTANIN"}},
    {17, 4, 4, 29, -1, {"THE LAND OF SATAN AND", 0,
     "LE ROYAUME DE SATAN ET|LA TIERRA DE SATANAS|A TERRA DE SATANAS|LAND DES SATANS UND|ALLA TERRA DI SATANA E|SATANS LAND OG|"
     "HET LAND VAN SATAN EN|SATANS LAND OG|KRAINY SZATANA I|САТАНЫ И|SATANS LAND OCH|ULKESINE KADAR KUR"}},
    {18, 4, 4, 29, -1, {"DEFEAT SATAN", 0,
     "BATTEZ SATAN|Y DERROTALO|E DERROTE-O|BESIEGE IHN|SCONFIGGILO|BESEJR SATAN|VERSLA SATAN|BESEIR SATAN|POKONAJ SZATANA|ПОБЕДИТЕ ЕГО|"
     "BESEGRA SATAN|VE SEYTANI YEN"}},
    {20, 4, 4, 29, -1, {"EACH TIME SATAN IS", 0,
     "CHAQUE FOIS QUE SATAN EST|CADA VEZ QUE DERROTAS|CADA VEZ QUE SATANAS E|JEDES MAL WENN SATAN|OGNI VOLTA CHE SATANA E|"
     "HVER GANG SATAN ER|TELKENS ALS SATAN IS|HVER GANG SATAN ER|ZA KAZDYM RAZEM GDY|ЗА КАЖДУЮ ПОБЕДУ|VARJE GANG SATAN HAR|"
     "SEYTAN HER YENILDIGINDE"}},
    {21, 4, 4, 29, -1, {"DEFEATED AN ADDITIONAL", 0,
     "VAINCU UN CANON DE PLUS|A SATANAS SE ANADE|DERROTADO MAIS UM CANHAO|BESIEGT WIRD ERHAELT DIE|SCONFITTO LA BASE RICEVE|"
     "BESEJRET FAR BASEN|VERSLAGEN KRIJGT DE BASIS|BESEIRET FAR BASEN|POKONASZ SZATANA BAZA|НАД САТАНОЙ БАЗА|BESEGRATS FAR BASEN|"
     "USSE BIR NAMLU DAHA"}},
    {22, 4, 4, 29, -1, {"BARREL IS ADDED TO THE", 0,
     "EST AJOUTE A LA BASE|UN CANON MAS A LA BASE|E ADICIONADO A BASE|BASIS EIN WEITERES ROHR|UN CANNONE IN PIU|ET EKSTRA KANONROR|"
     "EEN EXTRA LOOP|ET EKSTRA KANONLOP|DOSTAJE KOLEJNA LUFE|ПОЛУЧАЕТ ЕЩЕ ОДИН СТВОЛ|ETT EXTRA KANONROR|EKLENIR"}},
    {23, 4, 4, 29, -1, {"BASE UP TO A MAXIMUM", 0,
     "AVEC UN MAXIMUM|HASTA UN MAXIMO|ATE UM MAXIMO|BIS ZU HOECHSTENS|FINO A UN MASSIMO|OP TIL HOJST|TOT MAXIMAAL|OPPTIL|MAKSYMALNIE|"
     "НО НЕ БОЛЕЕ|UPP TILL HOGST|EN FAZLA"}},
    {24, 4, 4, 29, -1, {"OF 3 BARRELS", 0,
     "DE 3 CANONS|DE 3 CANONES|DE 3 CANHOES|3 ROHREN|DI 3 CANNONI|3 KANONROR|3 LOPEN|3 KANONLOP|3 LUFY|3 СТВОЛОВ|3 KANONROR|3 NAMLU"}},
    // What each is worth, on their right.
    {2, 11, 6, 28, 0, {"POINT VALUES", 0,
     "VALEUR EN POINTS|PUNTUACION|PONTUACAO|PUNKTWERTE|PUNTEGGI|POINTVAERDIER|PUNTENWAARDE|POENGVERDIER|PUNKTACJA|ОЧКИ|POANGVARDEN|"
     "PUAN DEGERLERI"}},
    {4, 8, 8, 20, -1, {"SATAN", 0,
     "SATAN|SATANAS|SATANAS|SATAN|SATANA|SATAN|SATAN|SATAN|SZATAN|САТАНА|SATAN|SEYTAN"}},
    {8, 8, 8, 20, -1, {"LUCIFER", 0,
     "LUCIFER|LUCIFER|LUCIFER|LUZIFER|LUCIFERO|LUCIFER|LUCIFER|LUCIFER|LUCYFER|ЛЮЦИФЕР|LUCIFER|LUSIFER"}},
    {12, 8, 8, 21, -1, {"OLD NICK", 0,
     "LE MALIN|PEDRO BOTERO|O TINHOSO|DER TEUFEL|IL MALIGNO|GAMMEL ERIK|HEINTJE PIK|GAMLE-ERIK|CZART|НЕЧИСТЫЙ|HIN HALE|IBLIS"}},
    {17, 8, 8, 21, -1, {"BEELZEBUB", 0,
     "BELZEBUTH|BELCEBU|BELZEBU|BEELZEBUB|BELZEBU|BEELZEBUB|BEELZEBUB|BEELSEBUB|BELZEBUB|ВЕЛЬЗЕВУЛ|BELSEBUB|BEELZEBUB"}},
    {21, 8, 8, 21, -1, {"EGG THROWER", 0,
     "LANCE-OEUFS|LANZAHUEVOS|LANCA-OVOS|EIERWERFER|LANCIAUOVA|AEGGEKASTER|EIERWERPER|EGGKASTER|MIOTACZ JAJ|ЯЙЦЕМЕТ|AGGKASTARE|"
     "YUMURTA ATAN"}},
    {24, 8, 8, 21, -1, {"BRIDGE BOMBER", 0,
     "BOMBARDIER|BOMBARDERO|BOMBARDEIRO|BOMBER|BOMBARDIERE|BROBOMBER|BRUGBOMBER|BROBOMBER|BOMBOWIEC|БОМБАРДИР|BROBOMBARE|KOPRU BOMBACI"}},
    {27, 8, 8, 21, -1, {"GARGOYLE", 0,
     "GARGOUILLE|GARGOLA|GARGULA|GARGOYLE|GARGOYLE|GARGOIL|WATERSPUWER|GARGOIL|GARGULEC|ГОРГУЛЬЯ|GARGOYLE|GARGOYLE"}},
};

// How many cells of the line are there from its beginning: all of them, or
// what is left as the program writes or rubs it out (the rest is blank).
int found(const std::array<Written, ShollowTexts::kColumns>& row, const Line& l) {
    const std::string_view text(l.text.pattern);
    const int n = int(text.size());
    int k = 0;
    for (; k < n; ++k) {
        const char32_t c = row[size_t(l.column + k)].c;
        if (text[size_t(k)] == '#' ? !(c == U' ' || (c >= U'0' && c <= U'9')) : c != char32_t(text[size_t(k)])) break;
    }
    const int end = l.column + n;
    const auto letter = [&](int at) { return row[size_t(at)].c != 0 && row[size_t(at)].c != U' '; };
    if (l.column > 0 && letter(l.column - 1)) return 0;
    if (k == n) return end < ShollowTexts::kColumns && letter(end) ? 0 : n;
    for (int j = k; j < n; ++j)
        if (row[size_t(l.column + j)].c != U' ') return 0;
    return k >= 2 ? k : 0;
}

} // namespace

void ShollowTexts::append_tiles(std::vector<uint8_t>& tiles) {
    tiles.resize(size_t(kFirstTile) * 64);
    // Upright, the first column is the tile's last line.
    for (const uint8_t behind : {kSky, kGround}) {
        if (behind == kGround)
            for (size_t at = 'A' * 64; at < size_t('Z' + 1) * 64; ++at) tiles.push_back(tiles[at] == kSky ? kGround : tiles[at]);
        for (const Letter& l : kLetters)
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x) {
                    const int column = 7 - y - 1;
                    tiles.push_back(column >= 0 && column < 6 && l.rows[x * 6 + column] == '#' ? kInk : behind);
                }
    }
}

void ShollowTexts::translate(Page& page, int lang, const std::u32string& start) {
    if (lang < 0 || lang >= kGameLanguageCount) return;
    std::array<Written, kColumns> row;
    for (int r = 0; r < kRows; ++r) {
        uint32_t* const cells = &page[size_t(r) * kColumns];
        bool letters = false;
        for (int c = 0; c < kColumns; ++c) {
            row[size_t(c)] = written(cells[c]);
            letters = letters || row[size_t(c)].c > U' ';
        }
        if (!letters) continue;
        std::array<bool, kColumns> taken{}; // a line is there already
        for (const bool whole : {true, false})
            for (const Line& l : kLines) {
                if (l.row != r || taken[size_t(l.column)]) continue;
                const int size = int(std::char_traits<char>::length(l.text.pattern)), there = found(row, l);
                if (!there || (there == size) != whole) continue;
                std::fill_n(taken.begin() + l.column, size, true);
                const bool begins = l.text.tr == kStart;
                if (lang == kGameEnglish && l.text.tr != kNothing && !begins) continue; // the game's own

                std::u32string text;
                if (begins) {
                    text = start;
                } else if (l.text.tr != kNothing) {
                    std::u32string number;
                    for (int k = 0; k < there; ++k)
                        if (l.text.pattern[k] == '#' && row[size_t(l.column + k)].c != U' ') number.push_back(row[size_t(l.column + k)].c);
                    for (const char32_t c : phrase_text(l.text, lang)) {
                        if (c == U'#') text += number;
                        else text.push_back(c);
                    }
                }
                const int room = l.to - l.from;
                if (int(text.size()) > room) text.resize(size_t(room));
                const int n = int(text.size()), spare = room - n;
                const int at = begins ? std::min(l.column, l.to - n) : l.from + (l.side < 0 ? 0 : l.side > 0 ? spare : spare / 2);
                if (!whole) text.resize(size_t((n * there + size / 2) / size));

                const uint32_t colours = cells[l.column] & 0xF800;
                const bool ground = row[size_t(l.column)].ground;
                for (int k = 0; k < size; ++k) cells[l.column + k] = colours | tile_of(U' ', ground);
                for (size_t k = 0; k < text.size(); ++k) {
                    const uint32_t tile = tile_of(text[k], ground);
                    cells[at + int(k)] = tile >= kFirstTile ? tile << 16 | colours : colours | (tile ? tile : tile_of(U' ', ground));
                }
            }
    }
}

std::vector<std::string> ShollowTexts::problems() {
    std::vector<std::string> out;
    for (const Line& l : kLines) {
        const std::string name = std::to_string(l.row) + " " + l.text.pattern;
        const int size = int(std::char_traits<char>::length(l.text.pattern));
        if (l.from < 0 || l.to > kColumns || l.from > l.column || l.column + size > kColumns) out.push_back(name + ": place");
        if (l.text.tr == kNothing || l.text.tr == kStart) continue;
        const std::string_view all(l.text.tr);
        if (std::count(all.begin(), all.end(), '|') != kGameLanguageCount - 2) out.push_back(name + ": translations");
        const auto digits = std::count(l.text.pattern, l.text.pattern + size, '#');
        for (int lang = kGameEnglish + 1; lang < kGameLanguageCount; ++lang) {
            const std::u32string text = phrase_text(l.text, lang);
            const auto numbers = std::count(text.begin(), text.end(), U'#');
            if (int(text.size()) + (numbers ? int(digits) - 1 : 0) > l.to - l.from) out.push_back(name + ": too long, language " + std::to_string(lang));
            if (numbers != (digits ? 1 : 0)) out.push_back(name + ": number, language " + std::to_string(lang));
            for (const char32_t c : text)
                if (c != U'#' && !tile_of(c, false)) out.push_back(name + ": letter, language " + std::to_string(lang));
        }
    }
    return out;
}

} // namespace ae
