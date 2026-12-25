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
