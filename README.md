# Pokémon Noire / Blanche — port PC natif (recompilation statique)

Port natif Windows de **Pokémon Version Noire** et **Pokémon Version Blanche**
(Nintendo DS, 2010-2011), sans émulateur : le code ARM9 du jeu, tiré du
désassemblage public [squiddonaut/pokeblack](https://github.com/squiddonaut/pokeblack),
est traduit en C puis compilé avec un environnement qui reproduit la DS
(mémoire aux adresses d'origine, ARM7, 2D/3D, son). Les parties que le
désassemblage laisse en octets bruts sont exécutées par un interpréteur
ARM/Thumb intégré. Journal détaillé, jalons et état : `PORTING_ROADMAP.md`.

Aucune donnée du jeu n'est fournie : il faut **sa propre ROM**.

| Jeu | Exe | ROM anglaise (USA/Europe) | ROM française |
|---|---|---|---|
| Pokémon Noire | `pokeblack.exe` | `IRBO` | `IRBF` |
| Pokémon Blanche | `pokewhite.exe` | `IRAO` | `IRAF` |

Chaque exe contient le code traduit des deux langues ; la ROM choisie fixe
la langue du jeu.

## `config.ini` : ROM et langue

Créé au premier lancement à côté de l'exe :

```ini
rom_dir =          ; dossier de vos ROM (vide : à côté de l'exe)
language = auto    ; auto (langue de Windows), fr ou en
```

La ROM de la langue voulue est cherchée : chemin donné en argument
(`pokeblack.exe <rom.nds>`, la langue est alors celle de la ROM), puis
dossier de l'exe, puis `rom_dir` (remplacé par `PBW_ROM_DIR`, puis par
`--rom-dir DOSSIER`). Sans ROM dans cette langue, l'autre langue est prise.
Le fichier est reconnu par son **en-tête** (titre et code jeu), jamais par
son nom. Langue : `--lang fr|en`, sinon `PBW_LANG`, sinon `language`.

Sauvegardes (image brute de 512 Kio de la mémoire flash), à côté de l'exe :
`pokeblack.sav` (anglais), `pokeblack_fr.sav` (français) ; `PBW_SAVE=fichier`
pour un autre.

## Jouer

Clavier : X = A, Z = B, S = X, A = Y, Q = L, W = R, Entrée = Start,
Maj droite / Retour arrière = Select, flèches ; souris sur l'écran du bas =
écran tactile.

Manette (Xbox, PlayStation, Switch… via SDL) : bouton du bas = A, droite = B,
haut = X, gauche = Y, gâchettes et boutons de tranche = L / R, Start,
Back/Select = Select, croix ou stick gauche = directions. Branchement à chaud.

## Compiler

Outils : Python 3, CMake ≥ 3.20, Ninja, Clang (llvm-mingw). SDL2 est
téléchargé et compilé s'il n'est pas installé.

```
# 1. adresses de Blanche et des ROM françaises (décalages mesurés sur les ROM)
python tools/recomp/waddr.py <ROM Noire EN> <ROM Noire FR>   ../pokeblack build/waddr_bfr.json
python tools/recomp/waddr.py <ROM Noire EN> <ROM Blanche EN> ../pokeblack build/waddr.json
python tools/recomp/waddr.py <ROM Noire EN> <ROM Blanche FR> ../pokeblack build/waddr_wfr.json
# 2. traduction asm -> C (une par ROM)
python tools/recomp/recomp.py ../pokeblack build/rc     --lang en --rom <ROM Noire EN>
python tools/recomp/recomp.py ../pokeblack build/rc_fr  --lang fr --addr-map build/waddr_bfr.json --rom <ROM Noire FR>
python tools/recomp/recomp.py ../pokeblack build/rc_w   --version white --lang en --addr-map build/waddr.json     --rom <ROM Blanche EN>
python tools/recomp/recomp.py ../pokeblack build/rc_wfr --version white --lang fr --addr-map build/waddr_wfr.json --rom <ROM Blanche FR>
# 3. compilation
cmake -S . -B build/pc -G Ninja -DCMAKE_C_COMPILER=clang                       # Noire
cmake -S . -B build/pc_w -G Ninja -DCMAKE_C_COMPILER=clang -DPBW_VERSION=white # Blanche
cmake --build build/pc
```

Sans `build/rc_fr` (ou `rc_wfr`), l'exe est compilé en anglais seulement.
Le C produit vient de la ROM : il reste local, comme les ROM et les
sauvegardes (voir `.gitignore`).

## Paquet pour les joueurs

```
cmake -S . -B build/release -G Ninja -DCMAKE_C_COMPILER=clang -DPBW_RELEASE=ON [-DPBW_VERSION=white]
cmake --build build/release
python tools/package.py build/release
```

Le zip contient l'exe (sans symboles ni console, SDL2 inclus), `config.ini`
et `LISEZMOI.txt` (français et anglais) ; jamais de ROM ni de sauvegarde
(le script le vérifie).

## Tests et débogage

- `tools/run_test.sh <nom> [secondes]` : partie sans fenêtre, captures dans
  `build/pc/shots_<nom>` (`tools/bmp2png.py` pour les lire), journal
  symbolisé en cas d'arrêt ; touches scriptées par `PBW_KEYS`
  (`tools/keys.py tests/<x>.spec`), horloge fixe `PBW_RTC`.
- `PBW_EXIT_AT=frame` : quitter à cette frame (sauvegarde écrite) ;
  `tests/save1.spec` puis `tests/reload1.spec` (avec `PBW_KEEP_SAVE=1`)
  testent la sauvegarde et le rechargement (voir `tests/README.md`).
- `PBW_INTERPALL=1` : tout le jeu interprété (référence pour savoir si un
  bug vient de la traduction).
- `PBW_INTERP_RANGE=lo-hi` et `tools/bisect.sh` : trouver la fonction mal
  traduite par bissection.
- `PBW_ITRACE=1` (dernières instructions interprétées), `PBW_FNTRACE=1`,
  `PBW_WATCH=s` (chien de garde), `PBW_WATCHADDR=hex`, `PBW_SPLOG=1`,
  `PBW_INTERPLOG=1`, `PBW_3DDUMP=frame`, `PBW_PROFILE=fichier`.

Ce projet n'est ni produit ni approuvé par Nintendo, Game Freak ou The
Pokémon Company.
