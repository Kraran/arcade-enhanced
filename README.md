# Arcade Enhanced

Version PC native d'un jeu d'arcade 8080 de 1978, à partir de la ROM « invaders » **que tu fournis toi-même**.
Ce dépôt ne contient aucune donnée de la ROM, aucun graphisme ni son d'origine : seulement un émulateur écrit pour le projet.

État : **jalon 2** (jouable, fluide, avec son synthétisé).

## Compiler

Prérequis : CMake 3.20+, un compilateur C++20 (Visual Studio 2022, GCC 11+, Clang 14+) et Git.
SDL3 et miniz sont téléchargés automatiquement au premier configure si SDL3 n'est pas installé.

Windows (invite de commandes « Developer Command Prompt for VS 2022 ») :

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

Trois façons de donner la ROM :

- `arcade_enhanced chemin\vers\invaders.zip`
- poser `invaders.zip` à côté de l'exécutable
- glisser-déposer le zip (ou le dossier des 4 puces) sur la fenêtre

La ROM est vérifiée par SHA-1. Une version inconnue se charge quand même si les noms de fichiers sont reconnus, avec l'avertissement « ROM non verifiee ».

## Touches

| Action | Clavier | Manette |
| --- | --- | --- |
| Crédit | 5 ou C | Select / Back |
| Start 1 joueur | 1 ou Entrée | Start |
| Start 2 joueurs | 2 | Y (bouton du haut) |
| Gauche / droite | Flèches ou A / D | Croix, stick gauche |
| Tir | Espace, Ctrl gauche ou flèche haut | A, B ou gâchette droite |
| Pause | P | |
| Volume + / - | + / - | |
| Couper le son | M | |
| Infos (Hz, synchro, latence audio) | F1 | |
| Synchro écran / exacte 59,54 Hz | F4 | |
| Frame delay 0, 2, 4, 6, 8 ms | F5 | |
| Reset | F3 | |
| Couleurs (bandes / noir et blanc) | F2 | |
| Plein écran | F11 ou Alt+Entrée | |
| Quitter | Échap | |

## Options de lancement

| Option | Effet |
| --- | --- |
| `--sync=auto` | Par défaut. Verrouille le jeu sur l'écran quand c'est possible |
| `--sync=exact` | Minuterie à 59,54 Hz exacts, idéal sur écran G-Sync / FreeSync |
| `--frame-delay=MS` | Attend MS ms après le vsync avant d'émuler, pour réduire la latence (0 à 12) |
| `--volume=0..100` | Volume de départ (70 par défaut) |
| `--mono` | Noir et blanc au lieu des bandes de couleur |
| `--fullscreen` | Démarre en plein écran |
| `--no-vsync` | Désactive le vsync (minuterie) |

## Affichage et timing

- Mise à l'échelle entière, pixels nets, fenêtre redimensionnable.
- Chaque ligne de la mémoire vidéo est lue au moment où le faisceau y passe, comme sur la borne : pas de sprite à moitié redessiné.
- **Écran 60 Hz (ou 120, 240 Hz)** : une image émulée par rafraîchissement (ou une sur 2 / 4). Le jeu tourne 0,77 % plus vite que les 59,54 Hz de la borne, ce qui est imperceptible, et chaque image est affichée exactement une fois.
- **Écran 144 / 165 Hz ou 75 Hz** : pas de multiple propre, le jeu passe sur une minuterie à 59,54 Hz. Sans VRR, la cadence est un peu irrégulière : règle l'écran sur 120 Hz ou active le VRR.
- **Mode exact (F4 ou `--sync=exact`)** : minuterie à 59,54 Hz et une présentation par image. Parfait avec G-Sync / FreeSync, une image doublée toutes les 2,2 s sur un écran fixe à 60 Hz.
- Les entrées sont lues juste avant chaque image émulée. Le frame delay (F5) rapproche ce moment du vsync suivant ; s'il provoque des saccades, reviens à 0.
- Le choix de la synchro est rappelé dans la console au lancement, et F1 l'affiche en jeu.

## Son

Les sons de la borne étaient produits par des circuits analogiques, pas par la ROM. Ils sont ici **synthétisés par le programme** (oscillateurs, bruit, enveloppes), sans aucun échantillon : soucoupe, tir, explosion du joueur, envahisseur touché, vie bonus, les 4 notes de la marche et soucoupe touchée. Le son est coupé en mode démo, comme sur la borne.

La sortie audio vise environ 45 ms de latence. Le nombre d'échantillons suit la cadence réelle du jeu (corrigée de 1 % au plus), donc le son ne dérive jamais de l'image.

`ae_headless ... --wav sortie.wav` enregistre le son d'une partie automatique pour l'écouter ou l'analyser.

## Tests

`ae_cpu_tests` passe les programmes de test CP/M classiques du 8080 (TST8080, 8080PRE, CPUTEST, 8080EXM), avec un compte de cycles identique à la référence. Ces programmes ne sont pas fournis ici :

```
ae_cpu_tests dossier_des_tests          # tout, ~20 s
ae_cpu_tests dossier_des_tests --quick  # sans 8080EXM
```

`ae_headless` fait tourner la machine sans fenêtre et peut sauver des captures (PPM) :

```
ae_headless invaders.zip --frames 2000 --play --shot 700:partie.ppm
```

Ne publie pas ces captures : elles montrent les graphismes d'origine.

## Arborescence

```
src/core/   CPU 8080, machine (mémoire, ports, registre à décalage, interruptions), synthèse sonore, chargement ROM, SHA-1
src/app/    application SDL3 (fenêtre, clavier, manette avec vibration, rendu, audio, synchro)
tools/      exécution sans fenêtre
tests/      tests du CPU
```

## Droits

La ROM, le nom et les graphismes du jeu d'origine appartiennent à leurs ayants droit. Ne les ajoute jamais au dépôt ni à une version distribuée. Le `.gitignore` exclut les fichiers ROM courants.
