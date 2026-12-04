# Arcade Enhanced

Version PC native d'un jeu d'arcade 8080 de 1978, à partir de la ROM « invaders » **que tu fournis toi-même**.
Ce dépôt ne contient aucune donnée de la ROM, aucun graphisme ni son d'origine : seulement un émulateur écrit pour le projet.

État : **jalon 1** (jouable dans une fenêtre, sans son).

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
| Start 2 joueurs | 2 | |
| Gauche / droite | Flèches ou A / D | Croix, stick gauche |
| Tir | Espace, Ctrl gauche ou flèche haut | A (bouton du bas) |
| Pause | P | |
| Reset | F3 | |
| Couleurs (bandes / noir et blanc) | F2 | |
| Plein écran | F11 ou Alt+Entrée | |
| Quitter | Échap | |

## Affichage et timing

- Mise à l'échelle entière, pixels nets, fenêtre redimensionnable.
- Vsync actif : une image émulée par rafraîchissement d'écran (ou une sur 2 / 4 à 120 / 240 Hz). Sur un écran 60 Hz, le jeu tourne 0,77 % plus vite que les 59,54 Hz de la borne, ce qui est imperceptible et supprime les saccades.
- Sans vsync : minuterie précise à 59,54 Hz.
- Les entrées sont lues juste avant chaque image émulée.

Le pilotage fin (VRR, frame delay, écrans 144 Hz) arrive au jalon 2.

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
src/core/   CPU 8080, machine (mémoire, ports, registre à décalage, interruptions), chargement ROM, SHA-1
src/app/    application SDL3 (fenêtre, clavier, manette, rendu)
tools/      exécution sans fenêtre
tests/      tests du CPU
```

## Droits

La ROM, le nom et les graphismes du jeu d'origine appartiennent à leurs ayants droit. Ne les ajoute jamais au dépôt ni à une version distribuée. Le `.gitignore` exclut les fichiers ROM courants.
