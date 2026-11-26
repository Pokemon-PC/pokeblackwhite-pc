# Tests par touches scriptées

La ROM est trouvée par `rom_dir` (`build/pc/config.ini`, ici
`D:\LUC\pokemonall\roms`) ou donnée en argument ; la langue par `PBW_LANG`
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
partagée : `D:/LUC/pokemonall/tools/heavy.sh "noire-blanche: …" sh tools/run_test.sh …`.

- `explore1.spec` : Start sur l'écran titre (frame 5 200) puis A toutes les
  70 frames : nouvelle partie, professeure, choix du garçon, nom, arrivée à
  Renouet (vue 3D, ~12 300), chambre du joueur avec Bianca et Tcheren
  (~16 500).

Référence : `PBW_INTERPALL=1` (tout interprété) doit donner les mêmes images ;
une différence vient de la traduction (`tools/bisect.sh` pour la trouver).
