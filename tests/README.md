# Tests par touches scriptées

La ROM est trouvée par `rom_dir` (`build/pc/config.ini`, ici
`D:\data\LUC\pokemonall\roms`) ou donnée en argument ; la langue par `PBW_LANG`
(`en` / `fr`).

Un fichier `.spec` décrit les touches de façon compacte (`tools/keys.py`) :
`FRAME:TOUCHES`, `FRAME:TOUCHES*N/ÉCART` (N appuis), `FRAME:TOUCHES~DURÉE`,
`+DELTA:` (relatif à la fin de l'étape précédente). Il se transforme en
valeur de `PBW_KEYS` :

```
PBW_KEYS=$(python tools/keys.py tests/explore1.spec) PBW_LANG=en sh tools/run_test.sh essai 300
```

`tools/run_test.sh nom [secondes] [exe]` lance le jeu sans fenêtre ni son,
horloge fixe (`PBW_RTC`), sauvegarde `test.sav`, captures toutes les 300
frames dans `build/pc/shots_nom` (`python tools/bmp2png.py fichier.bmp`) et
journal `build/pc/nom.log` (pile symbolisée en cas d'arrêt). Sur la machine
partagée : `D:/data/LUC/pokemonall/tools/heavy.sh "noire-blanche: …" sh tools/run_test.sh …`.

- `explore1.spec` : Start sur l'écran titre (frame 5 200) puis A toutes les
  70 frames : nouvelle partie, professeure, choix du garçon, nom, arrivée à
  Renouet (vue 3D, ~12 300), chambre du joueur avec Bianca et Tcheren
  (~16 500).

- `explore3.spec` : comme `explore1`, puis A toutes les 60 frames jusqu'à
  ~42 000 : boîte cadeau, choix du starter (~20 800), premier combat contre
  Bianca (~21 100-30 000), chambre saccagée, joueur libre vers 35 500.
  Résultat attendu (2026-11-28) : aucun plantage jusqu'à 99 900 frames en
  Noire EN, Blanche EN et Noire FR.
- `save1.spec` : `explore3` avec A jusqu'à ~48 100 (les deux combats), puis
  X → Sauvegarder → Oui. Lancer avec `PBW_SAVE=s1.sav PBW_EXIT_AT=51000`.
- `reload1.spec` : Start sur le titre puis Continuer. Lancer sur une copie
  de la sauvegarde : `cp build/pc/s1.sav build/pc/r1.sav`, puis
  `PBW_SAVE=r1.sav PBW_KEEP_SAVE=1 PBW_EXIT_AT=8000` ; la chambre du joueur
  doit apparaître vers la frame 6 000.

Variables utiles :

- `PBW_EXIT_AT=frame` : quitte à cette frame (la sauvegarde est écrite à la
  sortie) ; plus fiable qu'un délai quand la machine est chargée ;
- `PBW_SHOTS_EVERY=n` : une capture toutes les n frames ;
- `PBW_WATCHADDR=adresse PBW_WATCHFROM=frame PBW_WATCHMAX=n` : point d'arrêt
  matériel sur une écriture (adresse DS en hexadécimal), avec pile hôte ;
- `PBW_ITRACE=1` : les 16 384 dernières entrées (instructions interprétées,
  « C » = entrée d'une fonction traduite, avec sp et lr) affichées au
  plantage : la dérive de sp d'une fonction à l'autre y est visible.

Référence : `PBW_INTERPALL=1` (tout interprété) doit donner les mêmes images ;
une différence vient de la traduction (`tools/bisect.sh` pour la trouver).
