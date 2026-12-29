# Cadre 21:9 de Lunar Lander

Le panneau de commande du module lunaire, modélisé en 3D d'après des photos du vrai cockpit et calculé par Blender. Tout est décrit en pixels de l'image de 5120 x 2160 dans `layout.py`.

Dans un dossier de travail vide (`pip install bpy playwright pillow numpy`, police Liberation Sans, `T` = ce dossier) :

```
python T/moon.py               # la Lune derrière le hublot
python T/decal.py              # marquages, cadrans, afficheurs, voyants
python T/shot.py               # les mêmes en PNG
python T/scene.py spp=48       # le rendu (10 min sur 4 coeurs), crop=x0,y0,x1,y1 pour une partie
python T/pack.py render.png    # écrit artwork/llander
```

`pack.py render.png llander.zip sortie.zip` complète aussi un artwork MAME existant.

## Le cadre vivant

Les images de `artwork/llander_hd` et la liste `src/core/llander_panel_places.h` viennent du même modèle, sans ce qui bouge, puis éclairé de chaque côté (environ 9 min de calcul sur 4 coeurs). Dans le même dossier de travail, après `moon.py` :

```
python T/moon.py nu            # la Lune tout autour du hublot
python T/decal.py
python T/decal.py nu           # sans aiguilles ni chiffres, les voyants allumés, les pièces
python T/shot.py ball decal_nu emit_nu emit_lit pieces
python T/scene.py mode=bare spp=48 crop=30,24,1130,1870 out=$PWD/nu0.png
python T/scene.py mode=bare spp=48 crop=4420,50,5090,1850 out=$PWD/nu1.png
python T/scene.py mode=right spp=24 scale=.5 crop=0,0,2560,2160 out=$PWD/lumiere_right.png
python T/scene.py mode=left spp=24 scale=.5 crop=2560,0,5120,2160 out=$PWD/lumiere_left.png
python T/scene.py mode=below spp=24 scale=.5 out=$PWD/lumiere_below.png
python T/scene.py mode=above spp=24 scale=.5 out=$PWD/lumiere_above.png
python T/scene.py mode=lit spp=16 crop=30,24,1130,1870 out=$PWD/lit0.png
python T/scene.py mode=lit spp=16 crop=4420,50,5090,1850 out=$PWD/lit1.png
python T/scene.py mode=wires spp=48 crop=132,1248,452,1568 out=$PWD/fils0.png
python T/scene.py mode=wires spp=48 crop=4496,900,4816,1220 out=$PWD/fils1.png
python T/living.py
```

`CHROMIUM` donne le chemin d'un Chromium déjà installé, si besoin.
