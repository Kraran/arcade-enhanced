# Arcade Enhanced

[![CI](https://github.com/Kraran/arcade-enhanced/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Kraran/arcade-enhanced/actions/workflows/ci.yml)

Versions PC natives des plus grands jeux d'arcade (Space Invaders, Pac-Man, Galaxian, Asteroids Deluxe et Lunar Lander), à partir des ROM **que tu fournis toi-même**.
Ce dépôt ne contient aucune donnée de ROM, aucun graphisme ni son d'origine : seulement des émulateurs écrits pour le projet.

État : Space Invaders, Pac-Man, Galaxian, Asteroids Deluxe et Lunar Lander jouables (son, sauvegardes d'état, retour arrière, meilleurs scores), menu moderne dans un panneau latéral en 13 langues, effet CRT, version portable Windows.

| Choix du jeu (sans ROM) | Menu des options |
| --- | --- |
| ![Écran de choix du jeu](docs/images/selecteur.png) | ![Menu Options](docs/images/options.png) |

Ces captures sont produites par le programme lui-même, sans ROM : elles ne montrent que l'interface du projet, aucun graphisme d'origine. Pour les refaire, lance depuis `docs/images` le programme avec `AE_TEST_INPUT=captures.txt` (fenêtre de 1166 x 656 sous un écran de 1280 x 800, `settings.ini` en français).

## Compiler

Prérequis : CMake 3.20+, un compilateur C++20 (Visual Studio 2022, GCC 11+, Clang 14+) et Git.
SDL3, SDL3_ttf (avec FreeType) et miniz sont téléchargés automatiquement au premier configure. Les polices du menu sont intégrées à l'exécutable : il n'y a rien d'autre à copier.

Windows, le plus simple : lance `.\build.cmd` depuis PowerShell (ou l'invite de commandes) à la racine du dépôt. Il trouve tout seul CMake et Visual Studio 2022 (ou ses Build Tools), configure au premier lancement, compile en Release puis lance les tests. Options cumulables : `notests`, `run` (lance le jeu ensuite), `package` (fabrique aussi le ZIP portable), `reconfig` (relance la configuration). Le dossier `build` n'est jamais effacé, donc `build\Release\roms` et `build\Release\save` restent intacts. Si `build\Release\roms` contient `invaders.zip`, `pacman.zip`, `puckman.zip`, `galaxian.zip` ou `astdelux.zip`, les tests de ces jeux sont ajoutés (`-DAE_ROM`, `-DAE_PACMAN_ROM`, `-DAE_GALAXIAN_ROM`, `-DAE_ASTDELUX_ROM`) ; une ROM ajoutée après coup relance la configuration toute seule.

À la main (invite de commandes « Developer Command Prompt for VS 2022 ») :

```
cmake -S . -B build
cmake --build build --config Release
```

L'exécutable est `build\Release\arcade_enhanced.exe`.

Linux / macOS :

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

## Lancer

Au premier lancement, le programme crée deux dossiers à côté de l'exécutable :

- `roms` : mets-y les ROM des jeux, sous leur nom MAME : `invaders.zip` (ou les 4 puces), `pacman.zip`, `galaxian.zip`, `astdelux.zip`...
- `save` : réglages (`settings.ini`, communs à tous les jeux) et un dossier par jeu (`save/invaders`, `save/pacman`...) avec ses dix meilleurs scores (`scores.txt`) et ses sauvegardes d'état.

## Choix du jeu

Arcade Enhanced joue plusieurs jeux, seulement les plus grands succès de l'arcade. Au lancement, l'écran de choix montre une carte par jeu (dessinée par le programme, sans graphisme d'origine) : « Prêt à jouer » quand sa ROM est dans `roms`, « ROM manquante » sinon, « Bientôt » pour un jeu annoncé dont l'émulation n'est pas encore écrite. Flèches, croix ou stick pour choisir, Entrée / A pour jouer, Échap / B pour revenir au jeu en cours (ou quitter s'il n'y en a pas). Sous les cartes : ouvrir une ROM ailleurs, ouvrir le dossier `roms`, quitter. Le menu propose aussi « Changer de jeu » (une partie en cours est gardée pour « Reprendre la dernière partie »).

Une ROM donnée en ligne de commande démarre directement, sans l'écran de choix. Une ROM ouverte ailleurs (bouton, glisser-déposer, ligne de commande) est reconnue par son nom, sinon par son contenu, et copiée dans `roms` pour les prochains lancements : elle garde son nom quand c'est un nom MAME du jeu (`puckman.zip` reste `puckman.zip`), sinon elle prend le nom usuel (`pacman.zip`). Rien n'est copié si `roms` contient déjà ce jeu, et un fichier existant n'est jamais écrasé. Les dossiers avec accents ou d'autres alphabets (`C:\Users\François\...`) sont gérés partout.

Chaque jeu garde ses propres réglages d'habillage (vue, cadrage, taille...) et son emplacement de sauvegarde ; les autres réglages (image, son, commandes, interface) sont communs. Les fichiers de Space Invaders des versions précédentes, rangés directement dans `save`, sont déplacés une fois pour toutes dans `save/invaders` ; `settings.ini` garde ses clés d'avant pour Space Invaders et préfixe celles des autres jeux (`pacman.artwork_view=...`).

Côté code, chaque jeu est un pilote qui implémente `ae::Board` (`src/core/board.h`) : chargement des ROM, image, son, états, et ce que le jeu garde en mémoire (partie en cours, crédits, scores, vies, record). Le catalogue est dans `src/core/games.cpp`. Le lanceur sans crédits, le tableau des scores, le retour arrière et les sauvegardes d'état passent par cette interface et marchent donc pour tous les jeux ; ce qui est propre à Space Invaders (repérage de ses sprites dans l'image, palettes, bandes de couleur) reste dans son pilote et dans l'application. La stéréo positionnelle existe pour les deux jeux (voir plus bas) ; un pilote la propose en implémentant `Board::set_stereo()`.

### Pac-Man

Pilote `src/core/pacman.cpp` : Z80 à 3,072 MHz (cœur `src/core/z80.cpp`, validé par zexdoc et zexall), 60,61 images/s, décor de 36 x 28 tuiles et 8 sprites de 16 x 16 décodés depuis les puces graphiques, couleurs tirées des PROM de palette et de correspondance, son des 3 voix du générateur à formes d'onde Namco (96 kHz, ondes lues dans sa PROM). Jeux acceptés : `pacman.zip` (Midway) ou `puckman.zip` (Namco), au format MAME ; un jeu aux noms de fichiers connus mais aux sommes inconnues se charge, non vérifié.

Au lancement, les tests de démarrage de la carte (mémoire, grille, environ 5 s) tournent en accéléré sans être montrés : le jeu s'ouvre directement sur son mode démonstration.

Sans artwork, le jeu est posé sur un écran simulé : une vitre noire un peu plus large et plus haute que l'image, aux coins arrondis, avec un rebord et un léger assombrissement vers les bords, dans le cadre du thème. Avec un artwork (Space Invaders), c'est l'artwork qui sert d'écran, comme avant.

Commandes : stick à 4 directions (Haut, Bas, Gauche, Droite, réglables dans Commandes ; la dernière direction appuyée l'emporte, comme sur la borne), pas de bouton de tir. 3 vies, vie bonus à 10 000 points, comme les réglages d'usine.

**Règles de la borne** (Options > Jeu, pour Pac-Man) : les interrupteurs DIP de la borne, gardés par jeu dans `settings.ini` (`pacman.pac_lives`, `pacman.pac_bonus`, `pacman.pac_hard`, `pacman.pac_alt_names` ; ceux de Space Invaders gardent leurs clés d'avant). Par défaut ce sont les réglages d'usine (3 vies, vie bonus à 10 000, difficulté normale, noms normaux), donc rien ne change tant qu'on n'y touche pas. Correspondance avec l'octet DSW1 lu en 0x5080, comme MAME : vies 1/2/3/5 = bits 2-3 00/01/10/11, vie bonus 10 000/15 000/20 000/aucune = bits 4-5 00/01/10/11, difficulté bit 6 (1 = normale, 0 = difficile), noms des fantômes bit 7 (1 = normaux, 0 = alternatifs), monnayeur toujours 1 pièce 1 crédit. Le jeu lit ses interrupteurs une fois au démarrage, après ses tests : un changement s'applique au prochain lancement du jeu. Comme pour Space Invaders, les interrupteurs ne sont pas dans les sauvegardes d'état : un état chargé prend les réglages du moment. **Records** : une partie jouée avec des règles autres que celles d'usine (pour Pac-Man : autre chose que 3 vies, vie bonus à 10 000, difficulté normale, noms normaux ; pour Space Invaders : autre chose que 3 vies et vie bonus à 1500) n'entre pas dans le tableau des meilleurs scores, comme une partie où le retour arrière a servi. Les règles qui comptent sont celles en vigueur au démarrage de la carte, quand le jeu lit ses interrupteurs : un changement fait dans le menu ne compte qu'à partir du prochain lancement du jeu. Cette information est enregistrée avec l'état (même enveloppe que le drapeau « retour arrière », un bit de plus) et retrouvée en chargeant l'état ou avec « Reprendre la dernière partie » ; les états des versions précédentes, sans elle, comptent comme des parties avec les règles d'usine. Charger un état pendant une partie déjà disqualifiée ne l'efface pas. À la fin d'une telle partie, un message indique « Règles modifiées : score non retenu » (ou celui du retour arrière s'il a servi aussi) ; le HI-SCORE affiché dans le jeu est ramené au meilleur score du tableau, comme pour le retour arrière. Dans Options > Jeu, la note du bas ajoute « Règles modifiées : pas de record » quand les règles choisies ne sont pas celles d'usine. Le texte « CREDIT » en bas de l'écran est masqué : les crédits sont gérés par le lanceur.

**Mouvements fluides** (Options > Jeu, le même réglage que Space Invaders, actif par défaut) : la carte déplace ses 8 sprites matériels (Pac-Man, les fantômes, le fruit, les scores) d'un pixel entier par image, à 60,61 images/s. Sur un écran qui n'est pas un multiple de cette fréquence (75, 100, 144, 165 Hz, synchro verticale active, rythme sur minuterie), chaque rafraîchissement montre les sprites entre leurs places des deux dernières images, sur une grille 4 fois plus fine (`src/core/pacman_motion.cpp`). Comme pour Space Invaders, l'image a une image de retard au plus : un sprite n'est jamais montré au-delà de sa vraie place, et à la fin de chaque intervalle il est exactement là où le jeu l'a mis. Le décor (labyrinthe, pastilles, textes) reste l'image du jeu. Pas de glissement quand un sprite saute de plus de 8 pixels en une image (tunnel, nouvelle vie, nouveau niveau, autre usage de l'emplacement), ni quand son dessin et sa couleur changent ensemble (un autre objet dans le même emplacement) ; pendant un energizer, le jeu échange les emplacements de Pac-Man et du fantôme rouge (`4DA6`) : chacun glisse depuis sa propre place. À 60 ou 120 Hz (synchronisé sur la borne) et sans synchro verticale, rien ne change : l'image est exactement celle de la carte, comme quand l'option est coupée. Après un chargement d'état, pendant le retour arrière, en pause et sur une capture d'écran, la vraie image est montrée. Le rythme propre du jeu reste visible : Pac-Man et les fantômes ne bougent pas à toutes les images (leur vitesse alterne des images à 0, 1 ou 2 pixels), le glissement ne lisse que l'intérieur de chaque image.

**Poses intermédiaires** (Options > Jeu, le même réglage que Space Invaders, avec les mouvements fluides) : quand Pac-Man meurt, le jeu montre 12 images (sprites `34` à `3F`), chacune pendant environ 15 images. Avec cette option, chaque nouvelle image naît de la précédente : chaque pixel allumé de l'ancienne image se déplace vers un pixel de la nouvelle (les trajets les plus courts au total, la même méthode que pour les envahisseurs), sur la durée pendant laquelle l'image précédente était montrée (15 images ; la première image de la mort, plus longue, n'impose pas son rythme). Les pixels restent sur la grille du jeu, la couleur est celle de la nouvelle image ; comme pour Space Invaders, la nouvelle image est atteinte avec au plus ce délai de retard. Marche aussi à 60 Hz (une étape par image), avec les mouvements fluides (le sprite glisse) et avec le lissage des pixels (la pose est lissée comme un sprite). Détection : seulement pour l'emplacement de Pac-Man (le 5, ou le 1 pendant un energizer), seulement entre deux images de la mort, et seulement si l'état de mort `4DA5` n'est pas 0 ; arrêt au chargement d'un état, au retour arrière et à chaque discontinuité. Les captures d'écran montrent la vraie image. Laissés de côté : la bouche de Pac-Man (elle change toutes les 2 à 4 images, en rythme avec ses pas : un fondu la brouillerait et la retarderait), les fantômes (deux images qui alternent vite, et changent avec la direction) et les scores des fantômes mangés (ils apparaissent d'un coup, sans suite d'images).

**Lissage des pixels** (Options > Jeu, le même réglage et les mêmes valeurs que Space Invaders : Non, Scale2x, Scale3x, Scale4x ; Non par défaut) : les règles de Scale2x / Scale3x (Scale4x = Scale2x deux fois) ne comparent que l'égalité exacte de deux pixels, elles s'appliquent donc telles quelles aux couleurs de Pac-Man (`src/core/scale.cpp`, la même implémentation pour les octets et les couleurs 32 bits) : aucune couleur nouvelle n'est créée, seuls les escaliers des diagonales (Pac-Man, fantômes, murs courbes, texte) sont arrondis. C'est la dernière étape de l'image, avant l'effet CRT, l'habillage et la mise à l'échelle, comme pour Space Invaders. Sans mouvements fluides actifs (60 / 120 Hz synchronisé, synchro verticale coupée, retour arrière), le lissage s'applique à l'image finale de la carte, décor et sprites ensemble. Pendant que les sprites glissent (voir ci-dessus), le décor est lissé tel que la carte le dessine et chaque sprite est lissé séparément, puis posé sur la grille plus fine (l'image est 2, 3 ou 4 fois plus grande, les sprites avancent par pas de 1/2, 1/3 ou 1/4 de pixel) : un contour de sprite contre le décor n'est donc pas arrondi en fonction du décor, seulement contre le fond transparent. « Non » garde l'image de la carte bit pour bit. Coût mesuré : au pire environ 1 ms par rafraîchissement en Scale4x (décor relissé à chaque image émulée, sinon 0,3 ms), plus le transfert de la texture de 896 x 1152.

**Vibration, barre lumineuse, flash** (mêmes réglages et mêmes intensités que Space Invaders, dans Options > Commandes) : les événements sont lus dans la mémoire du jeu (`PacManWatcher`, sans rien modifier), une seule fois à chaque changement, et seulement pendant une partie (le mode démo, où Pac-Man meurt aussi, reste silencieux). Pac-Man attrapé (début de l'animation, `4DA5` passe de 0 à autre chose) : vibration très forte et barre lumineuse rouge ; à la dernière vie (`4E14` vaut 1, et l'autre joueur n'en a plus, `4E42`) : plus forte, plus longue, et la barre clignote plus longtemps ; fantôme mangé (`4DD0` augmente) : vibration légère et courte ; vie bonus (`4E14` augmente) : le fond de l'écran s'illumine. Rien au changement de joueur (le jeu échange alors les vies), au chargement d'un état ni pendant le retour arrière.

Avec la ROM, `cmake -DAE_PACMAN_ROM=<chemin de pacman.zip>` ajoute `regress_pacman` à ctest : démarrage (tests de mémoire), lanceur 1 et 2 joueurs sans crédit restant, son, perte d'une vie, fin de partie, record affiché et « CREDIT » masqué. Le meilleur score sauvegardé est réécrit dans la RAM du jeu et affiché sous HIGH SCORE (le jeu ne l'affiche lui-même que quand un score le dépasse).

### Galaxian

Pilote `src/core/galaxian.cpp` : Z80 à 3,072 MHz (le même cœur que Pac-Man), NMI à chaque retour de trame, 60,61 images/s, image de 256 x 224 tournée d'un quart de tour (224 x 256 à l'écran). Décor de 32 x 32 tuiles dont chaque colonne défile verticalement à part (les rangées d'aliens qui glissent de gauche à droite), 8 sprites de 16 x 16 (les trois premiers une ligne plus bas, les 16 premiers pixels de chaque ligne cachés, comme sur la carte), les tirs dessinés par le circuit (7 obus blancs, le missile jaune du joueur, 4 pixels de long, un seul de chaque sorte par ligne) et le champ d'étoiles (registre à décalage de 17 bits lu deux fois par pixel, une étoile là où ses 8 bits du haut valent 1 et le bas 0, sa couleur dans les 6 bits en dessous ; une rangée de 8 pixels sur deux, en alternance à chaque ligne ; le registre fait un pas de moins que sa période à chaque image, d'où la dérive des étoiles). Couleurs tirées de la PROM de palette (8 jeux de 4 couleurs). Jeux acceptés : `galaxian.zip` (Namco) ou `galaxianm.zip` (Midway), au format MAME.

**Son** : la carte est analogique, il est donc reconstruit d'après le schéma, composant par composant, sans échantillons, à 48 kHz (`src/core/galaxian_sound.cpp`) : le générateur de notes (compteur rechargé avec la hauteur écrite en `7800`, ses bits QA, QC et QD mélangés selon VOL1 et VOL2) ; le bourdonnement de l'essaim (un convertisseur 4 bits écrit en `6004`-`6007` règle le courant qui charge le condensateur d'un 555, dont la rampe module la tension de commande de trois oscillateurs 555 FS1 à FS3) ; l'explosion (HIT : le bruit d'un registre de 17 bits, échantillonné à 7,92 kHz, charge un condensateur de 2,2 µF puis passe par le filtre passe-bande de la carte vers 168 Hz, écrêté comme l'ampli op) ; le tir (FIRE : un 555 dont la tension de commande descend pendant le tir, mêlée de bruit, qui ouvre un condensateur de 1 µF), puis les mélangeurs à résistances et le condensateur de sortie. La description du circuit et les modèles de composants suivent ceux du son discret de MAME (licence BSD-3-Clause, voir `THIRD-PARTY.txt`). **Comparaison avec l'original** : une partie de 60 s a été jouée dans MAME (script Lua : pièce, départ, déplacements, tirs), avec chaque écriture des registres son notée au cycle près ; ces mêmes écritures rejouées dans notre carte donnent des niveaux à moins de 0,5 dB de ceux de MAME dans chaque bande de 20 Hz à 24 kHz, et le même volume moyen à 2 % près, toutes les 3 secondes de la partie (le modèle approché d'avant s'écartait jusqu'à 8 dB : graves et médiums trop faibles, aigus trop forts). Les échantillons ne sont pas identiques un à un, les oscillateurs et le bruit n'étant pas en phase. Le volume est celui de MAME (les plus fortes explosions touchent le maximum), soit en jeu à peu près celui de Pac-Man. Seul écart voulu : le bourdonnement de l'essaim (le « wawa » de fond) est joué deux fois moins fort que sur la carte (-6 dB, `kHumLevel`), pour mieux entendre les autres sons ; les autres sons gardent le niveau de MAME. La borne est mono ; la stéréo est décrite plus bas.

**Stéréo** (Options > Son > Stéréo, le même réglage que les autres jeux, 0 = mono comme la borne) : la carte son calcule ses quatre sources à part (le générateur de notes, le bourdonnement de l'essaim, l'explosion, le tir ; leur somme est la sortie mono, au bit près), et chacune est placée là où est ce qui la fait : le tir et l'explosion (HIT ne sonne que la destruction du vaisseau) au vaisseau du joueur, le bourdonnement au centre des aliens encore dans l'essaim, les notes au centre pour les musiques, mais le sifflement des piqués suit les aliens qui plongent, et l'air d'un alien touché vient de l'endroit où il explose. Ce sifflement est le générateur de notes avec ses deux volumes coupés (bits 6 et 7 du verrou son à 0) ; les musiques et les aliens touchés en allument au moins un. Les aliens en piqué sont les sprites visibles (les codes `1C`-`1F`, des explosions, ne comptent pas, ni un sprite à moitié sorti en haut ou en bas, qui fait le tour de l'écran) ; le son est placé au centre de ceux qui sont à l'écran, et garde leur dernière place quand il n'y en a plus. Un alien touché (dans l'essaim ou en piqué) est remplacé par le sprite d'explosion (codes `1C`-`1F`) au moment où son air commence ; l'air reste à cette place jusqu'à ce que le générateur se taise (hauteur `FF`) ou se remette à siffler, un peu après la fin de l'explosion. Les tirs des aliens sont muets sur la borne (la carte n'a pas de son pour eux). Le vaisseau est fait de tuiles des colonnes 26 à 29, déplacées par leur défilement : son centre est à x = 111,5 + défilement (de 5 à 216 sur 224, les extrêmes) ; un défilement de 127 le range hors de l'écran (vaisseau détruit), sa dernière place est alors gardée. L'essaim : les tuiles d'aliens des colonnes 4 à 12 (les cases vides sont les codes `10` et `2C`-`2F`). Même panoramique à puissance constante que les autres jeux, déplacement glissé en 5 ms.

**Vibration, barre lumineuse, flash** (mêmes réglages que les autres jeux) : lus dans la mémoire du jeu et ses verrous son (`GalaxianWatcher`), seulement pendant une partie. Tir (montée de FIRE) : vibration courte ; vaisseau détruit (montée de HIT, le jeu retire le vaisseau du compte `421D` au même moment) : forte vibration et la barre lumineuse s'allume, plus longues pour le dernier vaisseau de la partie (aucun vaisseau restant, ni pour l'autre joueur, dont les vaisseaux sont gardés en `4195` / `41B5` pendant le tour de l'autre) ; vaisseau bonus (un de plus au compte) : flash du fond. Au changement de joueur, le jeu vide le compte puis charge celui de l'autre joueur une demi-seconde plus tard : ce n'est pas un bonus.

**Mouvements fluides** (Options > Jeu, le même réglage, actif par défaut ; pas de poses intermédiaires pour Galaxian) : la carte déplace tout d'un pixel entier par image : l'essaim et le vaisseau (le défilement de leurs colonnes de tuiles), les aliens en piqué (sprites) et les tirs. Sur un écran qui n'est pas un multiple de 60,61 Hz, chaque rafraîchissement les montre entre leurs places des deux dernières images, sur une grille 4 fois plus fine, avec une image de retard comme les autres jeux (`src/core/galaxian_motion.cpp`). Un saut (plus de 8 pixels, un tir qui part ou disparaît, un alien d'une autre couleur dans le même sprite) est montré tel quel. Avec le lissage des pixels, chaque couche est lissée à part (les étoiles, chaque groupe de colonnes qui défilent ensemble, chaque sprite) puis placée sur la grille du lissage. Les étoiles et les dessins restent ceux de l'image du jeu. À l'instant d'une vraie image, l'image composée est celle de la carte, pixel pour pixel (vérifié par `regress_galaxian`).

**Fond étoilé** (Options > Jeu > Fond étoilé : Parallaxe ou Original ; Parallaxe avec le profil Enhanced, Original avec le profil Original) : le champ d'étoiles de la carte est remplacé par un ciel en parallaxe qui reprend les caractéristiques de celui de Swarm Attack (`src/core/starfield.cpp`) : trois plans qui défilent vers le bas à 1, 2 et 3 pixels par image à 60 Hz, 740, 470 et 170 étoiles par carreau de 2048 x 2048 pixels (le ciel se répète au-delà), des disques au bord adouci sur un pixel, de rayon 0,6 ou 1 pixel au loin, 1 ou 1,5 au milieu, 1,5, 2 ou 2,8 au premier plan (les plus grosses un peu plus vives), d'intensité croissante vers le premier plan avec une légère correction gamma (0,75), et les couleurs des types d'étoiles (22 % bleues, 33 % blanches, 27 % jaunes, 18 % rouge orangé). Chaque plan glisse sur le côté à l'opposé du vaisseau, d'autant plus qu'il est proche (jusqu'à 14, 30 et 52 pixels, le vaisseau au bord), et rattrape sa place en douceur (taux de 3 par seconde) ; les positions sont des pixels entiers, les étoiles restent nettes. Le ciel est dessiné à la résolution de l'écran sous l'image du jeu, qui s'y ajoute (le noir n'ajoute rien), un pixel du ciel par pixel de l'écran jusqu'à 1440 lignes, doublé au-delà (4K). Il défile avec le temps du jeu (il s'arrête en pause et recule pendant le retour arrière) et n'apparaît que quand le jeu montre ses étoiles.

**Mémoire du jeu** (vérifiée avec la vraie ROM) : `4002` crédits, `4005` état (1 démo, 2 crédits insérés, 3 joueur 1 en jeu, 4 joueur 2), `400D` joueur en jeu, `400E` 2 joueurs, scores en BCD (`40A2`, `40A5`, octet faible d'abord), record `40A8`, `421D` vaisseaux du joueur en jeu, celui en cours compris (3 au départ). Le jeu teste sa mémoire environ 1,5 s à la mise sous tension (écran de caractères), sauté comme pour Pac-Man. Le record sauvegardé est réécrit dans la RAM et le jeu l'affiche lui-même sous HIGH SCORE. Le texte « CREDIT » en bas de l'écran est masqué : les crédits sont gérés par le lanceur.

**Règles de la borne** (Options > Jeu, pour Galaxian) : vies 2 ou 3, vie bonus à 7000, 10 000, 12 000 ou 20 000 (octet lu en `7000` : bits 0-1 pour la vie bonus, bit 2 pour 3 vies), gardées par jeu dans `settings.ini` (`galaxian.gal_lives`, `galaxian.gal_bonus`). Par défaut : 3 vies, vie bonus à 7000, les réglages d'usine. Comme Pac-Man, le jeu ne lit ses interrupteurs qu'au démarrage : un changement s'applique au prochain lancement du jeu, et une partie jouée avec d'autres règles n'entre pas dans le tableau des meilleurs scores. Pas de mouvements fluides ni de poses intermédiaires pour Galaxian (le profil règle le lissage des pixels et la rémanence).

Avec la ROM, `cmake -DAE_GALAXIAN_ROM=<chemin de galaxian.zip>` ajoute `regress_galaxian` à ctest : démarrage, lanceur 1 et 2 joueurs sans crédit restant, 3 vaisseaux au départ, son, perte d'un vaisseau, passage au joueur 2, fin de partie, record restauré gardé et « CREDIT » masqué ; et les ajouts : tirs, vaisseaux perdus (chacun une fois) et dernier vaisseau signalés, pas de faux bonus au changement de joueur, place du vaisseau qui suit le stick, tir entendu du côté du vaisseau, image à l'échelle 1 identique à celle de la carte, glissement entre deux images. Sans ROM, `ae_regress` vérifie la carte avec un petit programme et des graphismes écrits pour l'occasion (NMI, tuiles et défilement par colonne, sprite, missile, son, sauvegardes d'état, interrupteurs) et la carte son (muette au repos, chaque son part et s'arrête avec son verrou).

### Asteroids Deluxe

Premier jeu vectoriel. Pilote `src/core/astdelux.cpp` : 6502 à 1,512 MHz (`src/core/m6502.cpp`, NMOS, cycles exacts, mode décimal, passe le test fonctionnel de Klaus Dormann), NMI toutes les 6144 cycles, une image toutes les 4 NMI (61,52 images/s). Le générateur de vecteurs numérique d'Atari (DVG, `src/core/vector.cpp`) exécute la liste d'affichage de la mémoire vecteurs (vecteurs longs et courts, positions absolues, sous-programmes) ; la longueur des vecteurs suit les multiplicateurs de fréquence 7497 comme le modèle de MAME, les extrémités sont donc les mêmes. La carte ne produit pas de pixels mais une liste de lignes (`VectorLine`, commune aux futurs jeux vectoriels), cadrée comme MAME (1044 x 788 unités, 4:3). Les meilleurs scores sont ceux du jeu, avec ses initiales (« PRESS ROTATE TO SELECT LETTER ») : il les garde dans son EAROM ER2055 de 64 octets, que l'application enregistre dans `save/astdelux/nvram.bin` et montre dans son tableau des records ; pas de saisie d'initiales de l'application pour ce jeu. Une partie avec retour arrière ou d'autres règles ne garde pas ce que le jeu a écrit. Les textes « 1 COIN 1 CREDIT » et « CREDITS 0 » de la démonstration sont cachés (pas de crédits dans l'application), repérés par la position absolue qui les commence. Réglages de la borne : 3 vaisseaux au départ (2 en usine), le reste comme MAME. Jeu accepté : `astdelux.zip` (révision 3) au format MAME.

**Affichage** (`src/core/vector_render.cpp`) : les lignes sont tracées à la résolution de l'écran, pas dans une image basse définition agrandie : un trait d'environ un pixel et demi en 1080p, antialiasé, dont la luminosité s'additionne là où les lignes se croisent (les points des tirs plus brillants, comme sur le tube). Un halo (flou à quart de résolution, réglage « Halo des lignes » de 0 à 10, 5 par défaut, 3 en Original) et la rémanence imitent le phosphore. **Rémanence du phosphore** (réglage « Rémanence » d'Options > Jeu, aucune par défaut pour Asteroids Deluxe, Enhanced comme Original : à monter à la main, le profil passe alors en Personnalisé) : chaque pixel garde la plus forte de la lumière nouvelle et de l'ancienne qui s'éteint comme un phosphore blanc (P4), dont le bleu meurt en premier : les traînées derrière les rochers, le vaisseau et les tirs tournent au blanc chaud en s'éteignant. L'extinction suit le temps écoulé depuis le dernier tracé, pas le nombre d'images : la même à 60, 75 ou 144 Hz, et l'image d'une pause s'éteint d'elle-même vers le dernier état. Même coût qu'avant (une passe sur l'image). Le lissage des pixels ne s'applique pas aux jeux vectoriels. Environ 4,5 ms par image en 1440 x 1080 sur un seul cœur.

**Son** : le POKEY (`src/core/pokey.cpp` : 4 voies, polynômes 4, 5, 9 et 17 bits, filtres, étage de sortie RC 10 kΩ / 15 nF comme la carte, qui donne aussi les nombres aléatoires du jeu) et les deux sons analogiques d'Asteroids gardés sur cette carte (`src/core/asteroids_sound.cpp` : la poussée, bruit filtré passe-bande vers 90 Hz ; l'explosion, bruit échantillonné à la hauteur choisie par le jeu, volume sur 4 bits), d'après les modèles de MAME (licence BSD-3-Clause, voir `THIRD-PARTY.txt`), mélangés à parts égales comme dans MAME, à 47 250 Hz puis rééchantillonnés. Les plus fortes explosions restent sous le maximum. Comparé à MAME écriture par écriture (MAME compilé avec le pilote `asteroid`, une partie de 40 s jouée par script Lua qui note chaque écriture son avec son instant, rejouée dans notre modèle) : niveaux identiques à 0,01 dB près pour le POKEY et pour les sons analogiques, corrélation 0,987 (POKEY) et 1,000 (analogique), bandes de fréquence à 0,1 dB près jusqu'à 8 kHz. Le rééchantillonnage vers la carte son (47 250 Hz vers 48 000 Hz) interpole en Catmull-Rom avec les deux derniers échantillons de l'image précédente : en ligne droite il atténuait l'octave du haut de 1 à 1,5 dB.

**Commandes** : rotation gauche/droite, tir, poussée (haut, ou B à la manette), bouclier (bas, ou X).

**Stéréo** : la borne est mono. Les objets du joueur en cours sont lus dans sa page de mémoire (`0x200`, échangée avec l'autre joueur par RAMSEL) : un octet d'état par objet (33 : astéroïdes `0x00`-`0x18`, vaisseau `0x19`, soucoupe `0x1A`, ses tirs `0x1B`-`0x1C`, tirs du joueur `0x1D`-`0x20` ; bit 7 pendant l'explosion), puis la position en tables de 33 (x haut `0x263`, y haut `0x284`, x bas `0x2A5`, y bas `0x2C6`, en 1/8 d'unité du DVG). Les quatre voies du POKEY servent toujours aux mêmes sons (vérifié sur la ROM) : voie 1 tirs du joueur, voie 2 tirs de la soucoupe, voie 3 soucoupe, voie 4 battement. Chaque voie est calculée seule à travers le même étage de sortie, puis placée : tirs et poussée là où est le vaisseau, soucoupe et ses tirs là où est la soucoupe, explosion là où un objet vient d'exploser, battement au centre. Les voies seules additionnées sonnent un peu plus fort que la vraie sortie (ses résistances ne s'additionnent pas) : elles sont ramenées au niveau réel, suivi sur 20 ms. Réglage Stéréo à 0 : le son de la borne, inchangé.

**Mouvements fluides** (Options > Jeu, le même réglage que les autres jeux, actif par défaut, compris dans le profil Enhanced) : le jeu garde la place de chaque objet (rochers, vaisseau, soucoupe, tirs) à 1/8 d'unité près, mais sa liste d'affichage ne les place qu'à l'unité entière : un rocher qui avance d'une demi-unité par image fait un pas toutes les deux images, d'où des saccades. Chaque objet de la liste est retrouvé dans la mémoire du jeu (sa place arrondie, l'image d'avant) et tracé à sa place exacte (`AsteroidsDeluxe::smooth_vectors`). Sur un écran qui n'est pas calé sur la borne (75, 144 Hz, rythme sur minuterie), chaque rafraîchissement le montre en plus entre ses places des deux dernières images, avec une image de retard au plus comme les autres jeux ; calé sur l'écran, rien n'est retardé. Un saut (plus de 24 unités en une image : bord de l'écran, hyperespace, nouvelle vague) est montré tel quel. Les rochers tournent en continu : le jeu les dessine d'après des images déjà tournées, la suivante toutes les 4 ou 8 images environ, donc par à-coups. Le jeu tourne ses rochers par pas de 1/32 de tour (11,25°). Quand un rocher passe à une copie tournée de son image (mêmes lignes, moins de 35° autour de sa place), le pas est compté, et c'est sa première image qui est tracée, tournée à vitesse constante : un pas réparti sur la durée moyenne des derniers pas (`AsteroidsDeluxe::update_spins`), sans à-coup quand le jeu, en retard, sert une image tous les 10 puis 6 rafraîchissements ou dessine un rocher entre deux de ses places (il est alors retrouvé à quelques unités près). L'angle montré suit celui du jeu à un pas près au plus, sans effet sur le jeu. Un rocher coupé par le bord de l'écran sans changer d'angle continue de tourner. Un autre changement (nouveau rocher, rocher qui change de lignes au bord de l'écran) est montré tel quel. Les textes et les scores restent ceux du jeu ; collisions et rythme ne changent pas. Coupé, l'image est exactement la liste d'affichage.

**Explosions animées** (Options > Jeu, le même réglage que Space Invaders, avec les mouvements fluides, compris dans le profil Enhanced ; `src/core/astdelux_fx.cpp`) : sur la borne, un rocher ou la soucoupe touché devient 10 points qui s'écartent par paliers, et le vaisseau se brise en morceaux placés à l'unité entière. Ici, le contour du rocher ou de la soucoupe se brise en éclats, un par ligne, qui partent du centre avec la vitesse de l'objet, en tournant, rapetissent et s'éteignent ; quelques étincelles jaillissent à chaque impact (vaisseau compris) ; les points du jeu s'écartent en continu et s'éteignent en fondu à la fin de l'explosion ; les morceaux du vaisseau suivent la droite que dessinent leurs places, tournent lentement et pâlissent. Le jeu n'en sait rien : les éclats ne touchent rien, collisions, score et rythme ne changent pas.

**Vibration, barre lumineuse, flash** (`AsteroidsWatcher`, pendant une partie seulement) : un tir du joueur (un des quatre emplacements de tir qui s'allume) donne une vibration courte ; le vaisseau détruit (son état prend le bit 7, le compte de vaisseaux baisse en même temps) une forte vibration et la barre lumineuse, plus longues pour le dernier vaisseau de la partie ; un vaisseau bonus (le compte monte pendant que le vaisseau vole) fait flasher le fond. Le programme teste sa mémoire au démarrage en y écrivant l'adresse de chaque octet : la mémoire n'est lue qu'une fois la première liste d'affichage tracée (`booting()`).

**Bouclier** (lu dans la mémoire du jeu, vérifié sur la ROM rev 3) : son état en `0x73` (des 1 entrent par le bit 7 tant que le bouton est tenu, `0x80` puis `0xAA` ; ils sortent par la droite une fois le bouton lâché ou l'énergie vide), son énergie en `0x2EF`, dans la page du joueur : 255 à chaque nouveau vaisseau, un de moins toutes les quatre images d'usage (environ 17 s en tout), 0 = plus de bouclier. **Halo du bouclier** (Options > Jeu, dans le profil Enhanced, coupé en Original) : deux anneaux bleutés autour de l'octogone que le jeu trace (`AsteroidsDeluxe::add_shield_halo`), qui pulsent 1,6 fois par seconde, seulement tant que l'octogone est à l'écran. **Vibration douce** tant que le bouclier est levé (un léger grondement renouvelé, qui laisse passer d'abord une secousse plus forte). **Jauge du bouclier** (Options > Jeu, active par défaut, hors profil) : l'énergie restante en 20 feux orange, à la verticale, dans la bande à droite du jeu (hors de l'image du jeu mais dans le 16:9 de sa hauteur), habillée comme les bandes latérales du bezel : rails et barres blancs, signe du bouclier dans un carré orange. Elle clignote en rouge sous 20 %, s'entoure du bleu du halo tant que le bouclier est levé, et se remplit à chaque nouveau vaisseau. Pas de jauge si la bande est trop étroite.

**Flamme du réacteur** (Options > Jeu, « Vivante » dans le profil Enhanced, « Originale » en Original) : le jeu trace un petit V derrière le vaisseau (deux lignes des coins arrière à un point 4 unités en arrière) sur une partie des images seulement, tant que la poussée est active (bit de son de poussée du verrou). Ici ce V est masqué et une flamme est tracée à chaque image, depuis les coins arrière de l'image du vaisseau (les points les plus en arrière de chaque côté de son cap, octet `0x79`, 0 vers la droite, 256 pour un tour) : une flamme extérieure orange dont la longueur, la largeur et la pointe changent à chaque image (souvent longue, parfois un hoquet court), un cœur presque blanc, de temps en temps une langue de feu sur un côté, et des étincelles qui partent de la pointe vers l'arrière avec la vitesse du vaisseau et s'éteignent (`src/core/astdelux_fx.cpp`). Elle grandit en trois images au début de la poussée et s'éteint en quatre après. Avec un bezel qui teinte l'image, la flamme prend cette teinte, comme le reste du jeu.

**Couleurs** (Options > Jeu, « Enhanced » dans le profil Enhanced, « Blanc original » en Original) : la borne n'affiche que du blanc. Ici chaque objet prend sa couleur, d'après la table d'objets en RAM : vaisseau cyan clair (comme le halo du bouclier), tirs du joueur cyan pâle, soucoupe verte, tirs de la soucoupe rouges, mines et morceaux d'étoile de la mort magenta (bit 6 du statut), explosions (statut `0xA0` à `0xFF`) jaune puis orange puis rouge en s'éteignant ; les astéroïdes et les textes restent blancs. Pour ne rien perdre en luminosité, une ligne colorée reçoit plus d'intensité, jusqu'à être aussi lumineuse que la ligne blanche (au plus x3). Avec un bezel qui teinte l'écran (l'overlay en multiplication de l'artwork MAME, cyan), la couleur est d'abord divisée par cette teinte, pour qu'elle reste visible et aussi lumineuse à travers. « Blanc original » remet tout en blanc, comme la borne.

**Cadre** : l'artwork MAME du jeu suffit pour un écran 21:9. Avec le cadrage « Jeu » (par défaut), la vue de la borne (`Upright_Artwork`, première du fichier) montre le décor de fond, le filtre bleu-vert de l'écran et les colonnes du cadre de chaque côté, jusqu'aux bords d'un écran 2560 x 1080 ; la vue `Hausjam_Artwork` (cadre 16:9) aussi.

Avec la ROM, `cmake -DAE_ASTDELUX_ROM=<chemin de astdelux.zip>` ajoute `regress_astdelux` à ctest : démonstration dessinée, textes de crédits cachés, lanceur 1 et 2 joueurs, 3 vaisseaux, points marqués, son, tour du joueur 2, fin de partie, tirs et vaisseaux perdus signalés chacun une fois, dernier vaisseau signalé une fois, tir entendu du côté du vaisseau, score écrit dans l'EAROM après les initiales, tableau trié, EAROM gardée d'un lancement à l'autre, états rejoués à l'identique. Sans ROM, `ae_regress` vérifie le DVG (vecteur long, découpe au bord), le tracé (ligne allumée, sombre ailleurs, halo), le POKEY (hauteur d'une note pure) et la poussée. Pour le 6502 : `ae_m6502_tests` vérifie les cycles, et `cmake -DAE_6502_TEST_DIR=<dossier avec 6502_functional_test.bin>` ajoute `m6502_functional`.

### Lunar Lander

Deuxième jeu vectoriel (ROM MAME `llander`, rev 2, vérifiée par SHA-1). Pilote `src/core/llander.cpp`, sur les mêmes pièces qu'Asteroids Deluxe : 6502 à 1,512 MHz, NMI à 246 Hz (3 kHz / 12), générateur vectoriel DVG. Le programme trace une image toutes les 6 NMI, soit environ 41 images par seconde : c'est la cadence de la borne. Pas de RAMSEL ni de POKEY : 256 octets de RAM, un levier de poussée analogique lu en `0x2C00` (0 à 254), un verrou de lampes en `0x3200` (les quatre missions et le bouton de sélection).

**Son** (`src/core/lander_sound.cpp`) : tout est analogique, porté du modèle discret de MAME nœud par nœud, à 48 kHz. Bruit à 12 kHz (registre à décalage de 16 bits), filtre RC, volume de la poussée en 8 pas écrits par le programme, passe-bande à 89,5 Hz puis passe-bas à 560 Hz ; l'explosion ajoute le bruit sans le passe-bande ; deux bips carrés à 3 et 6 kHz.

**Missions** : le menu d'accueil propose les quatre missions de la borne (Entraînement, Cadet, Prime, Commandant). Le lanceur met une pièce (750 unités de carburant), appuie sur le bouton de sélection jusqu'à ce que la lampe de la mission voulue s'allume, puis sur le départ. Le bouton de départ rejoue la dernière mission choisie. Le panneau latéral montre le carburant restant et la mission à la place des vies et des joueurs ; la partie se termine quand il n'y a plus de carburant. Le jeu ne garde pas de meilleur score : c'est le tableau des dix meilleurs de l'application, avec les initiales.

**Commandes** : rotation gauche/droite, poussée (haut, ou B à la manette), abandon (bas, ou X : la borne remonte le module en brûlant beaucoup de carburant). La poussée est un levier : à la manette, la gâchette droite ou le stick gauche poussé vers le haut le placent directement (plus on appuie, plus il pousse) ; la touche ou le bouton de poussée le monte tant qu'il est tenu et le laisse redescendre une fois lâché, en un tiers de seconde dans chaque sens, si bien qu'une pression brève donne une poussée légère.

**Mouvements fluides** (Options > Jeu, profil Amélioré) : la borne ne trace que 41 images par seconde, ce qui saccade sur un écran à 60 Hz (une image sur deux reste affichée deux fois). L'application place chaque objet entre les deux dernières images, à l'instant exact du rafraîchissement de l'écran : le module glisse depuis sa place exacte en mémoire (`0x07` et `0x09`, 2 octets chacun, en 1/64 d'unité), le relief qui défile et les autres objets (groupes de traits tracés depuis le même positionnement absolu) glissent de leur place précédente à la nouvelle. Les sauts (changement de vue, passage au gros plan près du sol) ne glissent pas. Les images où la borne ne trace rien (rare) restent telles quelles.

**Levier** : la borne lit en `0x2C00` un compteur qui suit la tension du levier pas à pas. Le programme ignore une baisse de plus de 128 environ entre deux lectures (sa soustraction déborde) : lu tel quel (comme le fait MAME), un levier relâché d'un coup (gâchette lâchée) gardait la poussée à fond. Le compteur est émulé : 16 pas par NMI, toute la course en 65 ms.

**Stéréo, vibrations** : la poussée et le crash viennent de la place du module à l'écran, les bips restent au centre (Mono : comme la borne). À la manette, la poussée fait ronronner doucement, plus fort à fond ; un crash secoue fort (et la barre lumineuse des manettes PlayStation clignote en rouge), un atterrissage réussi donne un petit choc. Le crash se reconnaît au bit d'explosion du verrou de son, mis à l'image même où la phase passe de « en vol » à « posé ou écrasé ».

**Cadre** : l'artwork MAME du jeu (`llander.zip`) a des lampes nommées (`lamp0` à `lamp4`) que l'application allume d'après le verrou de la borne : la mission choisie s'éclaire sous l'écran comme sur le panneau de la borne. Le cadrage par défaut de Lunar Lander est « Tout » (la vue entière, avec le panneau des missions), côtés noirs. Pour les écrans larges, `tools/llander_panel.py llander.zip sortie.zip` ajoute à l'artwork une vue `Upright_Artwork_Wide` : le jeu en pleine hauteur au milieu d'une vue 16:9, le panneau des missions debout à sa droite, ses cases découpées, gardées à l'endroit (textes lisibles) et empilées ; l'application la choisit d'office (son nom contient « wide »). Les artworks peuvent aussi tourner leurs éléments d'un quart de tour (90, 180, 270 degrés), comme dans MAME.

Mémoire de travail lue par l'application (vérifiée sur la ROM rev 2) : phase `0x22` (0 démonstration ou fin de partie, `0x20` choix de la mission, `0x40` en vol, `0x80` posé ou écrasé ; `0x02`, qui y ressemblait, est le cap du module), score `0xA4` (2 octets BCD, octet bas en premier), carburant `0xAD` (idem). Lampes : bit 3 Entraînement, 2 Cadet, 1 Prime, 0 Commandant, 4 sélection.

Avec la ROM, `cmake -DAE_LLANDER_ROM=<chemin de llander.zip>` ajoute `regress_llander` à ctest (`build.cmd` le fait seul quand `build\Release\roms\llander.zip` existe) : 41 images par seconde, les quatre missions lancées, carburant brûlé selon le levier, crashs, fin de partie, levier relâché d'un coup, stéréo, mouvements fluides, états sauvegardés.


Tests sans ROM : `ae_regress` fait tourner un petit programme Z80 écrit pour l'occasion (interruptions IM 2, position des tuiles et des sprites, PROM, son, états, chargeur de ROM). Pour le Z80 : `cmake -DAE_Z80_TEST_DIR=<dossier avec zexdoc.com et zexall.com>` ajoute `z80_zexdoc` et `z80_zexall` à ctest.

F8 ou F12 (hotkey + R3 à la manette) enregistre une capture d'écran en PNG, telle qu'affichée (menu, habillage et effet CRT compris), dans le dossier `captures` à côté de l'exécutable, créé à la première capture. Le nom donne la date et l'heure : `ArcadeEnhanced_2026-12-07_09-54-12.png`. F12 marche en partie, en pause et dans les menus.

Retour arrière et avance rapide, comme dans RetroArch / RetroBat : en partie, hotkey + croix gauche (ou la touche Retour arrière) remonte le temps tant qu'il est maintenu, image par image, sans le son ; relâcher reprend la partie à l'image affichée. hotkey + croix droite (ou L, ou Tab) accélère le jeu tant qu'il est maintenu. La hotkey est Select, comme dans RetroBat, et Guide marche aussi ; Guide relâché seul ouvre toujours le menu, hotkey + Start propose toujours de quitter. Réglages dans Options > Jeu : durée gardée (Non, 10, 20, 30 ou 60 s, 30 par défaut) et vitesse (x2, x3, x4 ou x8, x3 par défaut). Les états sont gardés en mémoire sous forme de différences : 30 s tiennent dans moins de 1 Mo. Une partie où le retour arrière a servi n'entre pas dans les records (pas de saisie d'initiales, le HI-SCORE ne bouge pas) ; l'avance rapide, elle, ne change rien aux records. Cette information est enregistrée avec l'état (sauvegarde manuelle, sauvegarde automatique à la fermeture) et retrouvée en chargeant l'état ou avec « Reprendre la dernière partie » ; les états des versions précédentes, sans elle, comptent comme des parties sans retour arrière. Charger un état depuis le menu pause, pendant une partie où le retour arrière a déjà servi, ne l'efface pas ; hors partie, l'état chargé apporte sa propre information. Une nouvelle partie ou un changement de jeu repart de zéro. Le retour arrière ne remonte pas avant le début de la partie, ni au-delà d'une fin de partie (les scores sont déjà enregistrés), et ne marche pas en pause, dans les menus ou pendant la saisie des initiales.

La ROM est vérifiée par SHA-1. Une version inconnue se charge quand même si les noms de fichiers sont reconnus, avec l'avertissement « ROM non verifiee ».

## Écran et menu

La fenêtre s'ouvre en 16:9. Le jeu est affiché à gauche dans un cadre, à la plus grande taille possible, et un panneau à droite montre :

- le logo, le score, le record, les vies et le nombre de joueurs (lus dans la mémoire du jeu) ;
- en jeu, les commandes avec les touches ou les boutons de la manette, selon le dernier périphérique utilisé ; en démonstration, les commandes et les meilleurs scores en alternance ;
- quand le menu est ouvert, les pages du menu, le jeu restant visible et figé derrière un voile ;
- en bas, une barre d'aide avec les glyphes clavier, manette (Xbox, PlayStation ou Nintendo) ou joystick (numéros de boutons).

Si la fenêtre est plus haute que large, le menu s'affiche par-dessus le jeu.

F1 au clavier, hotkey + bouton du bas ou de droite, Start maintenu ou le bouton Guide à la manette, le bouton Retour ou Pause / Menu maintenu au joystick, ou le bouton « Menu » du panneau ouvre le menu et met le jeu en pause. Échap, ou hotkey + Start, quitte (avec confirmation si une partie est en cours). Fermer le menu reprend toujours la partie, même mise en pause avec P.

| Page | Contenu |
| --- | --- |
| Accueil (hors partie) | 1 joueur, 2 joueurs, Reprendre la dernière partie, Charger l'état, Meilleurs scores, Options, Quitter ; sans ROM, « Charger une ROM » en tête |
| Pause (en partie) | Continuer, Recommencer…, Sauver l'état, Charger l'état, Options, Abandonner la partie… (retour à l'accueil, la partie reste reprenable), Quitter… |
| Meilleurs scores | Le tableau des 10, Effacer les scores… |
| Options > Jeu | Version du jeu : profil (Original, Enhanced ou Personnalisé), mouvements fluides, poses intermédiaires, explosions animées, lissage des pixels, rémanence ; Règles de la borne : vies (3 à 6), vie bonus à 1000 ou 1500 points. Pour Pac-Man : profil (gardé par jeu), mouvements fluides, poses intermédiaires, lissage des pixels, rémanence, retour arrière et avance rapide, et ses propres règles de la borne (vies 1, 2, 3 ou 5 ; vie bonus à 10 000, 15 000, 20 000 ou aucune ; difficulté normale ou difficile ; noms des fantômes normaux ou alternatifs). Pour Galaxian : profil, mouvements fluides, lissage des pixels, rémanence, fond étoilé (parallaxe ou original), retour arrière et avance rapide, règles de la borne (vies 2 ou 3 ; vie bonus à 7000, 10 000, 12 000 ou 20 000). Pour Asteroids Deluxe : profil, mouvements fluides, explosions animées, halo et jauge du bouclier, flamme du réacteur, halo des lignes, rémanence, retour arrière et avance rapide |
| Options > Image | Plein écran, mise à l'échelle (maximale avec mise à l'échelle nette, ou pixels entiers), couleurs (six palettes), Effet CRT, Habillage (artwork) |
| Options > Image > Effet CRT | Oui ou non, puis lignes de balayage, phosphore, halo, écran bombé et vignettage, chacun de 0 à 10, avec aperçu en direct sur le jeu |
| Options > Son | Volume (réglette), muet, largeur stéréo (réglette, 100 % par défaut, 0 = mono comme la borne ; Space Invaders, Pac-Man, Galaxian et Asteroids Deluxe), sons du menu |
| Options > Commandes | Clavier : une touche par action. Manette : un bouton par action (gâchettes L2/R2, ZL/ZR, LT/RT comprises), « Valider (Nintendo) » : bouton A (à droite, comme sur la Switch) ou B (en bas), vibration (réglette, 0 = non, 70 % par défaut ; Space Invaders : légère au tir, très forte à la perte d'un canon, très forte et plus longue à la perte du dernier canon ; Pac-Man : légère quand un fantôme est mangé, très forte quand Pac-Man est attrapé, très forte et plus longue à la dernière vie ; aucune en mode démo), Essayer la vibration, barre lumineuse PlayStation (couleur du thème, clignote en rouge à la perte d'un canon ou d'une vie, ou normale). Le fond de l'écran s'illumine à la vie bonus, dans les deux jeux. Joystick (quand il est branché) : un bouton par rôle. Valeurs par défaut |
| Options > Interface | Langue (13 langues avec leur drapeau, comme Swarm Attack : English, Français, Español, Português, Deutsch, Italiano, Dansk, Nederlands, Norsk, Polski, Русский, Svenska, Türkçe), thème (Orbital, Bunker, Canon, Nuit lunaire, Tube), menu à droite ou à gauche, menu masqué pendant la partie (il revient en touchant le bord de l'écran avec la souris) |
| Options > Avancé | Synchronisation (écran ou 59,54 Hz), délai d'image (frame delay), moteur de rendu, infos à l'écran, ROM |
| ROM | Ouvrir un fichier, ouvrir le dossier `roms`, rechercher à nouveau |

Navigation, calée sur RetroBat : flèches, croix ou stick (maintenir répète), Entrée, X ou A pour valider, gauche / droite pour changer une valeur, Échap, Z (W en QWERTY) ou B pour revenir, Page préc. / Page suiv. ou L1 / R1 pour sauter de 5 lignes ; au joystick, le manche ou le chapeau, le bouton de tir pour valider et le bouton Retour pour revenir. À la souris : survol pour choisir, clic pour valider (clic sur la partie gauche de la valeur pour la diminuer), molette pour défiler, clic droit ou bouton « précédent » de la souris pour revenir. Recommencer, Quitter pendant une partie et Effacer les meilleurs scores demandent une confirmation. Les réglages sont enregistrés en quittant chaque page.

Il n'y a pas de crédits : « 1 joueur » ou « 2 joueurs » lance la partie tout de suite (en démonstration, les touches 1 et 2 aussi). Le programme met lui-même les pièces et appuie sur Start sur les ports d'entrée de la borne, sans toucher à la ROM ; le compteur « CREDIT » du bas de l'écran et « INSERT COIN » dans la démo sont masqués, et la table « 1 PLAYER 1 COIN » n'est plus affichée.

Les dix meilleurs scores sont conservés d'une session à l'autre (la borne d'origine oubliait son record à l'extinction) ; le premier est le HI-SCORE du jeu. Le record unique des versions précédentes devient la première ligne, avec « --- » pour initiales.

### Saisie des initiales

En fin de partie, un score qui entre dans le tableau ouvre la saisie de trois lettres (à deux joueurs, le joueur 1 puis le joueur 2). Les dernières initiales saisies sont proposées.

- **Clavier** : tape les lettres directement, ou choisis la lettre avec haut / bas et la place avec gauche / droite. Retour arrière revient d'une lettre, Entrée enregistre, Échap passe la saisie. Les touches de jeu marchent aussi (tir = lettre suivante).
- **Manette** : haut / bas à la croix ou au stick change la lettre, gauche / droite la place (maintenir répète). A passe à la lettre suivante et enregistre sur la dernière, B revient à la précédente et, sur la première, passe la saisie. Start enregistre.
- **Joystick** : le manche ou le chapeau comme la croix, le bouton de tir passe à la lettre suivante, le bouton Retour revient en arrière, le bouton Pause / Menu enregistre.
- **Souris** : clic sur une case pour la choisir, molette pour changer la lettre, boutons Enregistrer et Passer.

Le tableau s'affiche ensuite avec le nouveau score en surbrillance. À égalité, les scores déjà inscrits gardent leur place. En quittant pendant une partie, elle est sauvegardée et « Reprendre la dernière partie » la relance.

## Touches

Les touches de jeu se changent dans le menu Contrôles. Par défaut :

| Action | Clavier | Manette | Joystick |
| --- | --- | --- | --- |
| Partie 1 joueur | 1 | Start | bouton 10 |
| Partie 2 joueurs | 2 | Y (bouton du haut) | bouton 9 |
| Gauche / droite | Flèches | Croix (le stick gauche marche toujours) | manche ou chapeau |
| Tir | Espace | A (bouton du bas) | bouton 1 |
| Pause | P | Start (appui court) | bouton 10 (appui court) |
| Menu | F1 | Select + A, Select + B, Start maintenu, Guide (relâché seul) | bouton 2, ou bouton 10 maintenu |
| Quitter | Échap | Select + Start | |
| Retour arrière (maintenu) | Retour arrière (⌫) | Select + croix gauche | |
| Avance rapide (maintenue) | L (ou Tab) | Select + croix droite | |

Les boutons « du bas », « du haut »… sont des places : Croix, Triangle sur PlayStation ; B, X sur Nintendo. Sur une manette Nintendo, valider et revenir dans les menus suivent la Switch par défaut : A (à droite) valide, B (en bas) revient (réglable dans Contrôles).

### Manettes PlayStation et Nintendo

Reconnues automatiquement : DualShock 4, DualSense, Switch Pro, Joy-Con (seul tenu à l'horizontale, ou la paire), manette GameCube, en plus des manettes Xbox. Les menus et la barre d'aide montrent les boutons de la manette utilisée en dernier, dessinés par le programme (pas d'image des fabricants) : symboles Croix / Rond / Carré / Triangle (en couleur pour la DualShock 4, gris clair pour la DualSense), lettres Nintendo grises, + / − / Home, L1 / R1, L / R, SL / SR, L2 / R2, ZL / ZR, Options, Share, Create, pavé tactile. Un Joy-Con seul n'a pas de lettre fixe par place : le glyphe montre la place du bouton.

Plusieurs manettes peuvent rester branchées : la dernière qui a servi pilote le jeu, vibre et donne ses glyphes. Les vibrations marchent sur toutes (Bluetooth compris pour la DualShock 4 et la DualSense) ; les témoins de joueur s'allument sur « joueur 1 ».

Le joystick, c'est un contrôleur que SDL ne reconnaît pas comme une manette : stick arcade, joystick de vol, vieille manette USB. Ses boutons n'ont que des numéros (comptés à partir de 1, comme dans le panneau « Contrôleurs de jeu » de Windows), d'où les rôles réassignables dans Contrôles : Tir / Valider, 1 joueur, 2 joueurs, Retour / Menu, Pause / Menu. Les numéros par défaut sont ceux des manettes USB génériques.

Raccourcis en jeu, calés sur les hotkeys de RetroBat. À la manette, la hotkey est Select (− sur Nintendo, Share / Create sur PlayStation, Vue sur Xbox), à maintenir avant l'autre bouton ; Guide fait aussi hotkey. Si une action de jeu est assignée à Select dans Contrôles, seul Guide reste hotkey.

| Action | Clavier | Manette |
| --- | --- | --- |
| Quitter | Échap | Select + Start |
| Menu | F1 | Select + A ou B |
| Pause | P | Select + L3, ou Start (appui court) |
| Image par image (met en pause, puis une image par appui) | K | |
| Sauver / charger l'état | F2 / F4 | Select + X / Y |
| Emplacement précédent / suivant (1 à 9) | F6 / F7 | Select + croix bas / haut |
| Retour arrière (maintenu) | Retour arrière (⌫) | Select + croix gauche |
| Avance rapide (maintenue) | L ou Tab | Select + croix droite |
| Capture d'écran | F8 ou F12 | Select + R3 |
| Palette suivante / précédente | M / N | |
| Effet CRT actif / inactif | Maj+M | |
| Couper le son, volume + / - | O, + / - | |
| Infos à l'écran (Non / Simple / Détails) | F3 | |
| Recommencer | H | |
| Frame delay 0 à 8 ms | F5 | |
| Plein écran | F, F11 ou Alt+Entrée | |

Les raccourcis clavier ne s'appliquent pas à une touche assignée à une action de jeu dans Contrôles. La synchro écran / exacte n'a plus de raccourci (Options > Avancé).

## Options de lancement

Les options de ligne de commande remplacent les réglages enregistrés pour la session.

| Option | Effet |
| --- | --- |
| `--sync=auto` | Par défaut. Verrouille le jeu sur l'écran quand c'est possible |
| `--sync=exact` | Minuterie à 59,54 Hz exacts, idéal sur écran G-Sync / FreeSync |
| `--frame-delay=MS` | Attend MS ms après le vsync avant d'émuler, pour réduire la latence (0 à 12) |
| `--volume=0..100` | Volume de départ (70 par défaut) |
| `--mono` | Noir et blanc au lieu des bandes de couleur |
| `--fullscreen` | Démarre en plein écran |
| `--no-vsync` | Désactive le vsync (minuterie) |
| `--motion=on` ou `off` | Active ou coupe les mouvements fluides (les deux jeux) |
| `--perf-log` | Écrit chaque seconde le temps passé par image dans chaque étape (émulation, image, rendu, attente du vsync) |
| `--shot=FICHIER` | Enregistre une capture PNG de la fenêtre puis quitte (tests), après 45 s ou `--shot-after=SECONDES` |
| `--load-state=FICHIER` | Démarre depuis une sauvegarde d'état (tests), avec la ROM donnée |

Une option inconnue (ou une deuxième ROM) est signalée dans le journal et sur la sortie d'erreur, puis ignorée.

## Affichage et timing

- **Profil** (Options > Jeu, Enhanced par défaut) : **Original** donne l'image de la borne (pas de lissage, mouvements par à-coups, poses et explosions d'origine, pas de rémanence). **Enhanced** active toutes les améliorations sur des pixels nets, sans lissage (mouvements fluides, poses intermédiaires, explosions animées, rémanence 2/10). Ces cinq réglages restent affichés sous le profil : en changer un fait passer le profil en **Personnalisé**. Les autres réglages (image, son, avancé) ne dépendent pas du profil. Un fichier de réglages d'avant les profils s'ouvre en Personnalisé et garde ses valeurs. Pac-Man a les mêmes profils (Options > Jeu, ligne « Profil »), avec les mêmes valeurs : **Original** = pas de mouvements fluides, de poses intermédiaires, de lissage des pixels ni de rémanence (l'image et le mouvement de la borne) ; **Enhanced** = mouvements fluides, poses intermédiaires de la mort et rémanence 2/10, sans lissage des pixels ; **Personnalisé** dès qu'une de ces lignes est changée à la main. Le profil et ces réglages sont **gardés par jeu** (`profile=`, `smooth_motion=`… pour Space Invaders ; `pacman.profile=`, `pacman.smooth_motion=`… pour Pac-Man) : choisir Original dans un jeu ne change rien dans l'autre. Un fichier d'avant cette séparation donne à Pac-Man le profil qu'il partageait avec Space Invaders. Les règles de la borne (DIP) ne dépendent pas du profil. La stéréo, la vibration et la barre lumineuse non plus : elles restent des réglages à part, comme pour Space Invaders.
- Mise à l'échelle nette : le jeu est agrandi au multiple entier supérieur sans lissage, puis réduit à la taille du cadre. Les pixels restent nets et réguliers à toutes les tailles. L'option « Pixels entiers » garde un multiple entier exact.
- **Lissage des pixels** (Options > Jeu) : les algorithmes Scale2x, Scale3x et Scale4x (Scale2x appliqué deux fois) arrondissent les diagonales des sprites et du texte sans flou. Il se combine avec l'effet CRT. Même réglage pour Space Invaders (image à un bit) et pour Pac-Man (image en couleurs, voir sa section).
- **Mouvements fluides** (Options > Jeu, actif par défaut) : sur la borne, les envahisseurs avancent de 2 pixels d'un coup, un par image, si bien que chacun ne bouge qu'une fois toutes les 55 images environ ; les tirs ennemis tombent de 4 pixels toutes les 3 images et la soucoupe avance de 2 pixels toutes les 3 images. Avec cette option, ces sprites glissent en continu entre deux pas, sur une grille 4 fois plus fine que les pixels du jeu. Le programme les retrouve dans l'image en comparant avec les dessins du jeu (lus dans ta ROM au lancement), près des positions que le jeu garde en mémoire, les retire de l'image et les redessine à leur position glissée. Le jeu lui-même n'est pas modifié : collisions, score et rythme restent ceux de la borne. Un sprite affiché a au plus un pas de retard sur sa vraie position (2 pixels sur le côté, la descente de 8 pixels se fait en 8 images), et l'image redevient exactement celle du jeu à la fin de chaque glissement. Ce qui n'est pas reconnu avec certitude (sprite en partie caché, explosion) reste tel quel. **Poses intermédiaires** (Options > Jeu, « Oui » par défaut) : chaque envahisseur alterne entre deux poses à chaque pas, et les tirs ennemis (vrilles) changent d'image à chaque pas de 4 pixels. Pendant leur glissement, ils passent maintenant par des poses intermédiaires : chaque pixel allumé de l'ancienne pose se déplace vers un pixel de la nouvelle (les trajets les plus courts au total, calculés une fois par paire de poses), et la pose reste alignée sur les pixels du jeu pour rester du pixel art net. Les vrilles tournent ainsi en continu, et glissent à vitesse constante dès leur départ. « Non » garde le changement de pose instantané. Le même réglage anime la mort de Pac-Man (voir sa section). **Explosions animées** (Options > Jeu, « Oui » par défaut) : l'envahisseur touché se transforme en explosion en quelques images, pixel par pixel, en glissant jusqu'à l'endroit où le jeu l'a touché. L'explosion reste affichée tant que le jeu la montre, puis éclate en débris : chaque pixel s'éloigne du centre à sa propre vitesse, tombe un peu et s'éteint à son propre moment, en une demi-seconde. Le canon du joueur touché se transforme de même en explosion ; ses deux images d'explosion, qui alternent toutes les 5 images, se fondent l'une dans l'autre au lieu de clignoter, des étincelles jaillissent et retombent, puis l'explosion éclate en débris. La soucoupe touchée se transforme en explosion, qui éclate en débris, et son score apparaît pixel par pixel. Quand un tir explose (en haut de l'écran, sur un bunker, au sol ou contre un autre tir), il se transforme en éclat, qui éclate à son tour en petits débris. Les morceaux de bunker arrachés par un impact ne disparaissent plus d'un coup : ils sautent un peu, retombent et s'éteignent, et les débris s'arrêtent sur la ligne du sol. Les débris sont dessinés sur la grille fine. Le jeu n'en sait rien : ils ne touchent rien. Sur un écran qui n'est pas un multiple de 59,54 Hz (75, 144, 165 Hz), chaque rafraîchissement est dessiné et l'image est placée entre les deux dernières images émulées, canon et tir du joueur compris : le mouvement reste régulier sans VRR. Pac-Man a aussi ses mouvements fluides (même réglage, voir sa section).
- **Rémanence** (Options > Jeu, de 0 à 10) : comme sur un écran à phosphore, un pixel qui s'éteint s'estompe sur quelques images. Les tirs et les déplacements laissent de courtes traînées.
- **Couleurs** (Options > Image, ou M / N) : bandes colorées façon calque, noir et blanc, phosphore vert, phosphore ambre, arc-en-ciel vertical ou néon (dégradé cyan vers magenta).
- **Artwork façon MAME** (Options > Image > Habillage) : si tu as un artwork MAME pour ce jeu (le fichier `invaders.zip` avec son `.lay` et ses images), mets-le dans le dossier `artwork` à côté du programme, ou glisse-le sur la fenêtre. Il est aussi trouvé dans un dossier `artwork` jusqu'à trois niveaux au-dessus. La page Habillage choisit la vue du fichier `.lay` (par défaut, une vue élargie dont le nom contient « Wide » ou « 21:9 », sinon la première), le cadrage (sur l'écran avec le décor autour et un peu de cadre en haut et en bas, réglable, ou la vue entière), la taille du jeu dans l'ouverture du cadre (88 % par défaut, le jeu reste centré dans la partie visible de l'écran) et affiche ou masque chaque collection (calque, fond, cadre, panneau de commande). Comme dans MAME, les éléments sont dessinés dans l'ordre du fichier, avec les modes de mélange normal, additif et multiplicatif. Avec un artwork, le fond animé du menu disparaît : c'est le cadre qui sert de fond. Sur un écran plus large que l'artwork (ultra wide), l'option « Prolonger sur les côtés » complète les côtés : en mode Flou (par défaut), les couleurs du bord du cadre, adoucies et étirées jusqu'au bord de l'écran ; en mode Miroir, le bord du cadre reflété plusieurs fois. Dans les deux cas, c'est assombri vers l'extérieur. C'est calculé à l'affichage depuis ton artwork, rien n'est enregistré. Les cartes qui dépendent des DIP switches (vie bonus, nombre de vies) suivent les réglages de la borne. Quand l'artwork a son propre calque de couleur, les bandes de couleur du programme sont remplacées par du blanc pour ne pas colorer deux fois, sauf la ligne du sol, qui reste entièrement verte. Les anciens noms d'éléments encore présents dans beaucoup d'artworks (`backdrop`, `overlay`, `bezel`, `cpanel`, `marquee`, avec l'attribut `element`) sont lus comme dans MAME : fond additif, calque multiplicatif, le reste dessiné par-dessus. Non pris en charge : `param`, `repeat`, disques, textes, LED et rotations de 90°.

  **Élargir un cadre en 21:9** : `tools/merge_bezel.py original.png elargi.jpg sortie.png` fusionne un cadre d'origine (avec son ouverture transparente) et une version élargie par une IA d'image dont le centre a été redessiné. L'original est mis à la hauteur de la version élargie et centré, puis raccordé de chaque côté le long d'une couture qui passe par les zones les plus sombres des deux images (programmation dynamique, comme le seam carving), pour ne pas couper une planète ou une étoile en deux, avec quelques pixels de fondu. Le script donne la place de l'original dans l'image produite, à reporter dans le `.lay` (une vue large avec l'image élargie, l'écran du jeu aux mêmes coordonnées que dans la vue d'origine). L'option `--hole X,Y,W,H,R` découpe une nouvelle ouverture, un rectangle aux coins arrondis (rayon R) donné en pixels de l'original, pour que le cadre colle à l'image du jeu ; le reste de l'ancienne ouverture devient du cadre noir. `--rim LARGEUR,GRIS` trace un fin liseré gris autour de la nouvelle ouverture, pour que ses coins arrondis se voient sur un jeu au fond noir `--surround X,Y,W,H,R` noircit un rectangle aux coins arrondis autour de l'ouverture : la jonction entre le noir central et le dessin du cadre devient arrondie (Galaxian : `--surround 752,573,2511,3042,600 --hole 1079,855,1859,2478,160`, sans liseré, taille du jeu 98 %, cadrage 18 %). Le jeu remplit l'ouverture à la taille réglée dans Habillage (98 % pour un cadre qui colle). Fait pour le cadre de Galaxian ; l'artwork reste le tien et n'est pas dans le dépôt.
- Chaque ligne de la mémoire vidéo est lue au moment où le faisceau y passe, comme sur la borne : pas de sprite à moitié redessiné.
- **Écran 60 Hz (ou 120, 240 Hz)** : une image émulée par rafraîchissement (ou une sur 2 / 4). Le jeu tourne 0,77 % plus vite que les 59,54 Hz de la borne, ce qui est imperceptible, et chaque image est affichée exactement une fois.
- **Écran 144 / 165 Hz ou 75 Hz** : pas de multiple propre, le jeu passe sur une minuterie à 59,54 Hz. Avec les mouvements fluides, chaque rafraîchissement est dessiné et placé entre deux images du jeu. Sans eux, la cadence est un peu irrégulière : règle l'écran sur 120 Hz ou active le VRR.
- **Mode exact (`--sync=exact`)** : minuterie à 59,54 Hz et une présentation par image. Parfait avec G-Sync / FreeSync, une image doublée toutes les 2,2 s sur un écran fixe à 60 Hz.
- **Effet CRT** (Maj+M pour l'activer, réglages dans Options > Image > Effet CRT) : lignes de balayage, masque de phosphore RVB, halo lumineux, écran bombé et vignettage, chacun réglable de 0 à 10. Tout est fait avec le rendu SDL, sans shader, et ne coûte presque rien.
- Les entrées sont lues juste avant chaque image émulée. Le frame delay (F5) rapproche ce moment du vsync suivant ; s'il provoque des saccades, reviens à 0.
- Le choix de la synchro est rappelé dans la console au lancement, et F3 l'affiche en jeu.
- **Infos à l'écran** (F3, ou Options > Avancé) : affichées tout à gauche de la fenêtre, en trois réglages. *Non* les cache, *Simple* montre seulement les images par seconde (fps), *Détails* montre tout : en plus de la synchro, le temps moyen par image passé à émuler, à préparer l'image, à dessiner et à attendre le vsync, le nombre d'images affichées par seconde, celles qui ont raté un rafraîchissement et le plus grand écart entre deux images. Quand le jeu tourne à moins de 59 images/s, c'est là qu'on voit quelle étape coûte trop.

## Son

Les sons de la borne étaient produits par des circuits analogiques, pas par la ROM. Ils sont ici **synthétisés par le programme** (oscillateurs, bruit, enveloppes), sans aucun échantillon : soucoupe, tir, explosion du joueur, envahisseur touché, vie bonus, les 4 notes de la marche et soucoupe touchée. Le son est coupé en mode démo, comme sur la borne.

**Stéréo positionnelle** : la borne est mono ; ici chaque bruit est placé à gauche ou à droite selon la position horizontale de ce qui le produit, lue dans la mémoire du jeu à chaque image. Le tir et la perte du canon viennent du canon, l'envahisseur touché de l'endroit où il explose, la soucoupe la suit pendant qu'elle traverse l'écran (et explose là où elle est touchée), et les 4 notes de la marche viennent du barycentre des envahisseurs encore vivants : quand il ne reste qu'un groupe à droite, la marche est à droite. Les deux extrêmes sont les bords du balayage des envahisseurs, les colonnes extérieures au plus loin de leur course (le canon et la soucoupe restent entre les deux). Un bruit reste là où il a commencé ; seul le bourdonnement de la soucoupe se déplace, en glissant pour ne pas cliquer. La vie bonus reste au centre. Panoramique à puissance constante : un bruit au centre a le même volume qu'en mono.

**Stéréo de Pac-Man** : même principe et même réglage (Options > Son > Stéréo, 0 = mono comme la borne), appliqué aux trois voix de la puce sonore Namco (WSG). La borne est mono et le jeu ne rattache pas une voix à ce qui la fait, mais il les utilise toujours de la même façon (lu dans le désassemblage du jeu) : la voix 3 joue les pastilles, le fruit, le fantôme mangé et la mort, c'est-à-dire des bruits de Pac-Man ; la voix 2 joue la sirène, les fantômes bleus et les yeux, c'est-à-dire des bruits de fantômes ; la voix 1 joue le crédit et la vie bonus, et les voix 1 et 2 jouent ensemble les musiques. Chaque voix est donc placée là où est sa source : la voix 3 suit Pac-Man, la voix 2 le barycentre des fantômes visibles à l'écran (comme la marche de Space Invaders suit le barycentre des envahisseurs), la voix 1 et les musiques restent au centre. Les positions sont celles des sprites que le jeu envoie au circuit vidéo à chaque image, donc exactement celles de l'image (quand une énergie est active le jeu échange les places de Pac-Man et du fantôme rouge ; c'est pris en compte, et un fantôme hors de l'écran ne compte pas). Les extrêmes sont les abords des tunnels (x 8 et 216 sur 224). Le déplacement glisse en 5 ms pour ne pas cliquer, avec le même panoramique à puissance constante que Space Invaders. À 0 la sortie est identique, échantillon pour échantillon, à celle d'avant la stéréo.

La sortie audio vise environ 45 ms de latence. Le nombre d'échantillons suit la cadence réelle du jeu (corrigée de 1 % au plus), donc le son ne dérive jamais de l'image.

`ae_headless ... --wav sortie.wav` enregistre le son d'une partie automatique pour l'écouter ou l'analyser.

## Version portable (Windows)

```
cmake --build build --config Release --target package
```

produit `build\ArcadeEnhanced-<version>-windows-x64.zip` : l'exécutable (sans dépendance, pas besoin du redistribuable Visual C++), un dossier `roms` et un dossier `artwork` vides avec une note, ce fichier et les licences. On le décompresse où on veut, on met la ROM dans `roms`, et c'est prêt. Le programme garde `roms` et `save` à côté de lui, c'est pourquoi il n'est pas installé dans « Program Files ».

## Tests

`ae_regress` vérifie la machine sans aucune donnée protégée (registre à décalage, interruptions, mémoire vidéo, sauvegardes d'état, synthèse sonore). Avec ta ROM, il joue aussi une partie automatique et contrôle le déterminisme, le score, les crédits, la relecture d'une sauvegarde d'état, la restauration du record, le réglage des vies, le classement des meilleurs scores, la saisie des initiales et la détection de la fin de partie à 1 et 2 joueurs. Il vérifie aussi les mouvements fluides sur 9 000 images : les sprites sont retrouvés, ils glissent sans sauter, n'ont jamais plus d'un pas de retard et l'image redevient celle du jeu au bout de chaque glissement :

```
ae_regress                     # sans ROM, ~1 s
ae_regress roms/invaders.zip   # avec la partie
ctest --test-dir build -C Release   # les mêmes, via CTest (option -DAE_ROM=chemin pour la partie)
```

Sans ROM, `ae_regress` vérifie aussi les chemins avec accents et autres alphabets (dossier `Été_ÄÖ_日本` : fichiers, ROM en zip et en dossier, artwork), les écritures atomiques et le nom des ROM copiées dans `roms`.

`ae_settings_tests` (test `settings`) vérifie le fichier de réglages : valeurs par défaut, écriture et relecture de chaque réglage, clés des anciennes versions (`mono`, `show_stats`, clés d'habillage sans préfixe), valeurs invalides ramenées dans leurs bornes, fichier enregistré par un éditeur (fins de ligne Windows, marque UTF-8 en tête).

**Tests de l'interface** (`tests/ui`, option CMake `-DAE_UI_TESTS=ON`, désactivée par défaut car ils ouvrent une fenêtre) : le programme est copié dans un dossier neuf (ses dossiers `save`, `roms`, `captures` ne touchent jamais au build ni à tes réglages), démarre en français, joue un script `AE_TEST_INPUT` et son journal (`AE_TEST_LOG`) est comparé aux lignes `# expect` / `# reject` / `# file` / `# filetext` du script. Scénarios : écran de choix du jeu, navigation dans les options, changement de langue (enregistré dans `settings.ini`), contenu de Options > Jeu pour chaque jeu. Ils vérifient l'état et le journal, pas des pixels : une capture de référence dépendrait du pilote graphique, des polices et des animations, donc échouerait au hasard. La CI les lance sous Linux (serveur X virtuel Xvfb) et sous Windows.

```
cmake -S . -B build -DAE_UI_TESTS=ON
ctest --test-dir build -C Release -L ui            # Windows, ou Linux avec un écran
xvfb-run -a ctest --test-dir build -L ui           # Linux sans écran
```

La CI (GitHub Actions, `.github/workflows/ci.yml`) compile sous Windows (MSVC) et Linux (GCC) à chaque push sur `main` et à chaque pull request, lance tous les tests sans ROM, vérifie les traductions, le manifeste Windows (UTF-8), le programme lancé depuis un dossier avec accents et `build.cmd`.


`ae_cpu_tests` passe les programmes de test CP/M classiques du 8080 (TST8080, 8080PRE, CPUTEST, 8080EXM), avec un compte de cycles identique à la référence. Ces programmes ne sont pas fournis ici :

```
ae_cpu_tests dossier_des_tests          # tout, ~20 s
ae_cpu_tests dossier_des_tests --quick  # sans 8080EXM
```

`ae_headless` fait tourner un jeu sans fenêtre et peut sauver des captures (PPM) et le son (WAV). Le jeu est trouvé par le nom du fichier, sinon par son contenu, ou imposé avec `--game invaders|pacman|galaxian|astdelux`. Space Invaders : image noir et blanc comme la carte, son synthétisé et compte des sons déclenchés. Pac-Man et Galaxian : image en couleurs et son de la carte ; `--play` met une pièce, lance une partie et tourne le stick (Pac-Man) ou va de gauche à droite en tirant (Galaxian).

```
ae_headless invaders.zip --frames 2000 --play --shot 700:partie.ppm
ae_headless pacman.zip --frames 1200 --play --shot 900:pacman.ppm --wav pacman.wav
```

Ne publie pas ces captures : elles montrent les graphismes d'origine.

Pour des captures du menu avec les glyphes de manette sans manette branchée : variable d'environnement `AE_PREVIEW_PAD=xbox`, `ps`, `ps5`, `nintendo`, `joycon`, `gamecube` ou `joy`.

Pour tester les menus à la manette et au joystick sans matériel : `AE_TEST_INPUT=fichier` joue des lignes « secondes commande », une par image au plus (manette et joystick virtuels de SDL, modèles PS4, PS5, Switch Pro, Joy-Con, Xbox, touches, molette, captures, état du menu dans le journal, choix d'un jeu sans sa ROM avec `game`, ouverture d'une page avec `menu`, lignes de la page avec `items`). `AE_TEST_LOG=fichier` copie le journal dans un fichier. La liste des commandes est en tête de `run_test_input()` dans `src/app/main.cpp`.

## Publier une version

La version vient du tag : pousser un tag `vX.Y.Z` lance `.github/workflows/release.yml`, qui compile sous Windows avec `-DAE_VERSION=X.Y.Z` (numéro de version de l'exécutable et nom du ZIP), lance les tests, vérifie le contenu du ZIP (aucune ROM, aucune archive), puis crée la release GitHub avec `ArcadeEnhanced-X.Y.Z-windows-x64.zip` et des notes générées à partir des pull requests.

```
git checkout main
git pull
git tag v1.2.0
git push origin v1.2.0
```

Un tag qui n'est pas de la forme `vX.Y.Z` fait échouer le workflow. Pour refaire une release, supprime d'abord la release et le tag sur GitHub. En local, `cmake -S . -B build -DAE_VERSION=1.2.0` donne le même numéro (sans cette option, c'est la valeur par défaut de `AE_VERSION` dans `CMakeLists.txt`). Le workflow ne pousse rien sur `main` : il ne fait que compiler et publier.

## Ajouter un thème

Un thème est une simple fiche de données dans `src/app/theme.cpp` : couleurs, polices et tailles, formes (inclinaison et coins coupés des boutons, coins du panneau et des cadres, épaisseur des bordures, halo du bouton actif, ombre) et décor (fond animé, emblème de l'en-tête, marque du bouton actif). Le menu ne lit que cette fiche, il n'y a donc rien d'autre à modifier, sauf pour un nouveau style de décor (`Backdrop`, `Emblem`, `FocusMark` dans `src/app/theme.h`, une fonction de dessin chacun dans `src/app/ui.cpp`). Le thème est enregistré par son identifiant (`theme=orbital` dans `save/settings.ini`) : ne renomme jamais l'identifiant d'un thème existant.

### Traductions

Le texte français est la source : chaque texte s'écrit `T("français", "English")` dans le code. Les 11 autres langues sont dans `tools/i18n/rows_*.py` (une ligne par texte : français, anglais, puis es, pt, de, it, da, nl, no, pl, ru, sv, tr). Après un ajout, lance `python tools/i18n/gen_lang_text.py --check` : il vérifie que chaque `T(...)` du code a sa ligne et régénère `src/app/lang_text.cpp`. Un texte sans traduction s'affiche en anglais. La langue est enregistrée par son code (`language=de`).

## Arborescence

```
src/core/            sans SDL : tout ce qui se teste sans fenêtre
  board.h, games.*     interface commune des jeux, catalogue, recherche des ROM
  i8080.*, machine.*   Space Invaders : CPU 8080, carte (ports, registre à décalage, interruptions)
  z80.*, pacman.*      Pac-Man : CPU Z80, carte (tuiles, sprites, PROM, son Namco)
  galaxian.*           Galaxian : carte (tuiles à colonnes défilantes, sprites, tirs, étoiles)
  galaxian_sound.*     Galaxian : carte son analogique, composant par composant
  galaxian_motion.*    Galaxian : mouvements fluides (essaim, vaisseau, aliens, tirs)
  starfield.*          ciel étoilé en parallaxe (Galaxian), façon Swarm Attack
  m6502.*, astdelux.*  Asteroids Deluxe : CPU 6502, carte (DVG, EAROM, entrées)
  pokey.*, asteroids_sound.*  son POKEY, poussée et explosion analogiques
  vector.*, vector_render.*   lignes des jeux vectoriels (DVG), tracé à la résolution de l'écran
  sound.*, stereo.*    son synthétisé de Space Invaders, stéréo positionnelle (panoramique commun aux deux jeux)
  motion.*, scale.*, persistence.*   mouvements fluides, Scale2x/3x/4x, rémanence
  launcher.*, scoreboard.*, rewind.*  lanceur sans crédits, meilleurs scores, retour arrière
  rom.*, sha1.*, layout.*            chargement des ROM, sommes SHA-1, artworks MAME (.lay)
  state_file.*, atomic_file.*        sauvegardes d'état, écritures atomiques
  path_utf8.*, zip_reader.*          chemins UTF-8 (accents sous Windows), lecture des zip
src/app/             application SDL3 : fenêtre, panneau et menus, thèmes, glyphes, réglages,
                     clavier, souris, manettes, rendu, effet CRT, audio, synchro
  lang.*, lang_text.cpp  traductions (13 langues ; lang_text.cpp est généré)
assets/              polices du menu (SIL OFL 1.1), icône et manifeste Windows, notes du ZIP
tools/headless.cpp   un jeu sans fenêtre (captures PPM, son WAV)
tools/embed.cpp      intégration des polices et images dans l'exécutable
tools/i18n/          tables de traduction (rows_*.py) et générateur de lang_text.cpp
tests/               regress (sans ROM ou avec), settings, CPU 8080, Z80, ui/ (scénarios d'interface)
docs/images/         captures de l'interface pour ce fichier (sans ROM)
.github/workflows/   ci.yml (compilation et tests Windows + Linux), release.yml (ZIP sur tag vX.Y.Z)
build.cmd            compilation Windows en une commande
```

## Droits

La ROM, le nom et les graphismes du jeu d'origine appartiennent à leurs ayants droit, tout comme les artworks MAME (scans de la borne). Aucun artwork n'est fourni : comme la ROM, il vient de ta propre copie et n'est jamais ajouté au dépôt ni au ZIP. Le logo et les thèmes du menu sont propres au projet. Les polices Orbitron, Rajdhani, Bebas Neue, Teko, Press Start 2P, VT323, Russo One, Exo 2 et Oswald (ces trois dernières pour le cyrillique, le polonais et le turc) sont sous SIL Open Font License 1.1 : elles sont versionnées dans `assets/fonts` et intégrées à l'exécutable, ce que la licence permet, avec leurs licences (`assets/fonts/LICENCES-POLICES.txt`, copiée dans `licences` du ZIP) et la liste de `assets/packaging/THIRD-PARTY.txt`. Les ROM et les artworks, eux, ne doivent jamais être ajoutés au dépôt ni à une version distribuée ; le `.gitignore` exclut les fichiers ROM courants.
