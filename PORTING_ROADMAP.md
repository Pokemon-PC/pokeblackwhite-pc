# Pokémon Noire / Blanche — port PC par recompilation statique

Méthode et outils repris du port de Noire 2 (copiés, sans dépendance de
compilation vers ce dépôt). Source asm : [squiddonaut/pokeblack](https://github.com/squiddonaut/pokeblack)
(cloné dans `../pokeblack`, sha1 identique à la ROM Noire du joueur ; Blanche
par `#ifdef WHITE`, sha1 identique aussi).

## Jalons

| Jalon | Contenu | État |
|---|---|---|
| B1 Traducteur | `tools/recomp/recomp.py` adapté à pokeblack (`#ifdef`, main.lsf, octets bruts, appels en octets, ROM pour les fonctions écrites en C) | ✅ 29 737 fonctions, 99,997 % des instructions |
| B2 Interpréteur | `src/runtime/interp.c` (ARMv5TE ARM+Thumb) pour ~1 Mo de code laissé en octets bruts | ✅ |
| B3 Adresses SDK | `tools/recomp/sigmatch.py` (signatures depuis Noire 2) → `src/runtime/game.h` | ✅ |
| B4 Blanche | `tools/recomp/waddr.py` (décalages mesurés) → `build/rc_w`, `build/rc_wfr` ; `tools/build_all.sh white` | ✅ Blanche EN et FR jusqu'au premier combat (2026-11-28) |
| B5 Écran titre (Noire EN) | intro, titre | ✅ frame ~5 000 |
| B6 Jeu | nouvelle partie, terrain, combat, sauvegarde/rechargement | ✅ jusqu'au premier combat et retour au contrôle du joueur (Noire EN : 99 900 frames sans plantage), sauvegarde et rechargement (Noire EN) ; suite du jeu non testée |
| B7 Français | ROM FR du joueur (IRBF, IRAF) ; décalages EN→FR mesurés, code FR traduit et lié dans le même exe ; `language = auto\|fr\|en` | ✅ Noire FR et Blanche FR jusqu'au premier combat, textes et barre d'état en français |
| B8 Paquet | exe sans symboles + LISEZMOI bilingue (`tools/package.py`), manette SDL | ✅ `dist/PokemonNoire-PC-2026-11-28.zip` et `dist/PokemonBlanche-PC-2026-11-28.zip` (17,7 Mio chacun) testés depuis un dossier neuf (ROM par `rom_dir`, langue auto et forcée) |

## Outils de débogage

- `PBW_INTERPALL=1` : tout le jeu interprété (référence).
- `PBW_INTERP_RANGE=lo-hi` + `tools/bisect.sh lo hi secondes 'test'` : trouve
  la fonction mal traduite (interpréter la plage doit faire passer le test).
- `PBW_INTERPLOG=1`, `PBW_FNTRACE=1`, `PBW_WATCH=s`, `tools/run_test.sh`,
  `tools/keys.py` (séquences de touches), `tools/bmp2png.py`.

## Pièges de pokeblack (corrigés dans le traducteur)

- fonctions ARM désassemblées en Thumb (et l'inverse) : un appel dont le mode
  ne correspond pas va à l'interpréteur ; idem pour une fonction qui « tombe »
  dans une suivante d'un autre mode ;
- drapeaux à garder vivants avant tout passage à l'interpréteur ;
- l'heuristique « `bl` Thumb = saut long » de Noire 2 limitée aux morceaux
  d'une même fonction découpée ;
- l'interpréteur ne fait d'appel natif que pour bl/blx et sauts par registre.

## Journal du 2026-11-26

Corrigé et vérifié (Noire EN, touches `tests/explore1.spec`) :

- plantages après Start : lr transmis aux morceaux de fonction coupés
  (`LR = ret_` sur un saut vers une autre fonction après des appels), sauts
  calculés hors de la fonction confiés à l'interpréteur avec l'adresse de
  retour du cadre ;
- overlays à la même adresse (203/204 presque identiques) : le runtime suit
  l'overlay réellement chargé (lectures de cartouche du début du fichier,
  `rom_note_read`) ; seule sa traduction est utilisée, sinon interprétation ;
- fragments de fonction (dépilent un cadre qu'ils n'ont pas empilé, marqués
  `whole = 0` par le traducteur) : jamais appelés en natif sur un saut par
  registre de l'interpréteur ;
- DMA de cartouche : le SDK de Noire transfère un mot par requête (mode
  répétition) et active parfois le DMA après la commande : `dma_trigger_card`
  tourne tant que la cartouche a des données ; l'interruption « carte » (19)
  est différée (posée dans IF) pour ne pas relancer une lecture au milieu du
  DMA en cours (mots perdus, overlay corrompu) ;
- pilote son : pointeurs d'archives d'ondes hors de la RAM principale ignorés.

Résultat : titre -> nouvelle partie -> professeure -> nom -> **arrivée sur le
terrain en 3D** (vue de Renouet). En mode tout interprété : chambre du
joueur, dialogue de Bianca et Tcheren (frame 16 500), sans plantage jusqu'à
54 000. En code traduit : plantage vers 12 850, défaut de traduction dans
l'overlay 0x02183000-0x02188000 (bissection en cours).

Ajouté : un exe = code EN + FR (`recomp.py --lang`, `GameCode`,
`language = auto|fr|en`, `--lang`, `PBW_LANG`, sauvegarde `_fr.sav`),
manette SDL, `tools/build_all.sh black|white`, `README.md`, LISEZMOI joueur
bilingue, `tools/package.py` adapté.

Reste : défaut de l'overlay ci-dessus, chambre -> premier combat, sauvegarde
et rechargement, Blanche (en compilation), test en français, paquet.

## Où j'en suis (2026-11-26, soir)

| Version | Atteint en code traduit |
|---|---|
| Noire EN | titre, nouvelle partie, Renouet en 3D, chambre (Bianca, Tcheren, boîte cadeau), ~20 800 |
| Noire FR | titre (« Version Noire »), textes en français, terrain 3D |
| Blanche EN | titre (Zekrom), terrain 3D |

Corrigé depuis la publication : cibles d'appel lues dans l'instruction de la
ROM visée (12 741 appels de Blanche étaient faux d'après les noms), ITCM
jamais déplacée, pile des appels de l'interpréteur (un retour vers du code
qu'il a appelé lui-même reste interprété), fragments appelés via
l'interpréteur. Paquet joueur testé : `dist/PokemonNoire-PC-<date>.zip`
(17,7 Mio, exe 59 Mio avec code EN + FR) ; depuis un dossier neuf, il trouve
la ROM par `rom_dir`, choisit la langue de Windows et affiche le titre.

Défaut ouvert : en code traduit, plantage vers la frame 20 800 quand le
joueur parle près de la boîte cadeau (`tests/explore3.spec`) ; le mode tout
interprété passe (99 600 frames). La trace (`PBW_ITRACE=1`) montre du code
interprété qui reprend après `bl FUN_0202A9F4` dans FUN_0202A4B4 (traduit) :
le retour n'a pas été reconnu comme la fin de l'appel natif. Piste : retours
d'une course d'interprète lancée par une fonction traduite entrée par un saut
(lr périmé). La bissection d'adresses est inutilisable ici (zones
interprétées trop lentes pour atteindre la frame) : essayer une bissection
par fichier ou une trace différentielle.

Ensuite : choix du starter, premier combat, sauvegarde/rechargement,
paquet de Blanche (`-DPBW_VERSION=white`), essai manette et son.

## Journal du 2026-11-28 (reprise sur le nouveau PC)

Machine : projet dans `D:\data\LUC\pokemonall`, utilisateur Windows
`lucfk`. Anciens chemins corrigés (`tools/build_all.sh`, `tests/README.md`) ;
anciens dossiers de build déplacés dans `build/old_prevpc/` (caches CMake aux
anciens chemins, à ne pas réutiliser). `build_all.sh` passe
`-DFETCHCONTENT_SOURCE_DIR_SDL2` (source SDL2 du dossier HGSS, `$SDL2_SRC`
pour une autre). Dans Git Bash, `python` est l'alias du Microsoft Store :
`export PATH="/c/Users/lucfk/AppData/Local/Programs/Python/Python312:$PATH"`.
Première configuration de `build/pc` : 73 min (deux configurations lancées
par erreur en même temps dans le même dossier) ; `build/pc_w` : 2 min 20.

Défauts corrigés (tous dans le traducteur sauf le dernier) :

1. **lr périmé sur une « chute » dans la fonction suivante** : une fonction
   coupée par le désassembleur qui continue dans la suivante après des `bl`
   lui passait comme lr l'adresse après le dernier `bl` ; la suite se servait
   de ce lr comme adresse de retour (`ret_`) pour ses entrées secondaires et
   l'interpréteur. Maintenant `LR = ret_` avant l'appel de la suite, comme
   pour un saut (15 768 sites).
2. **fonction coupée entre deux fichiers asm** : pokeblack découpe ses
   fichiers n'importe où ; `FUN_020185B0` = `push {r4, lr}` + 1 instruction à
   la fin de `unk_02017FB0.s`, la suite au début de `unk_020185B4.s`. La
   traduction empilait 8 octets et rendait la main : sp de l'appelant décalé
   (`FUN_0202A9F4` puis `FUN_0202A4B4` lisaient leurs variables 8 octets à
   côté ; plantage à 20 812, ouverture de la boîte cadeau). La dernière
   fonction d'un fichier qui « tombe » dans le suivant (même module, adresse
   suivante exacte) est reliée à la première du fichier suivant (3 cas :
   `FUN_0201555c`, `FUN_020185B0`, `FUN_0201D6C4`) ; les groupes de morceaux
   d'une fonction ne sont plus limités à un fichier ; un `bl` Thumb depuis une
   telle suite vers un autre morceau est un saut long.
3. **veneur `bx pc`** (Thumb, passe en ARM sur le mot suivant : `ldr ip,
   =cible ; bx ip`) traduit en `call_addr(R(15))` avec R15 = 0 : saut à
   l'adresse 0 (plantage à 21 141, début du premier combat, appel vers
   l'overlay 95 chargé en VRAM à 0x06898020). Traduit en saut vers
   l'adresse (pc + 4) & ~3 (506 veneurs).
4. **interpréteur : `bl` vers un morceau de fonction** (`whole = 0`) : appelé
   en natif, le morceau dépilait le cadre du code interprété (un `bl` Thumb
   y est un saut long) puis l'interpréteur reprenait après le `bl` sans
   cadre. Les morceaux sont maintenant toujours interprétés (le traducteur
   faisait déjà ainsi pour ses propres appels).

5. **Blanche FR plantait à la frame 12** : pour Blanche, pokeblack écrit
   certains appels en octets bruts (`.byte`, encodage de Blanche EN) ; la
   cible était décodée de ces octets à l'adresse de la ROM visée (décalée
   pour le français), donc fausse de 0x20E (`SVC_WaitByLoop` appelé à
   0x020046B6, pas du code, au lieu de 0x020044A8). Le traducteur relit
   maintenant l'instruction dans la ROM visée (`--rom`).

Méthode qui a marché : `PBW_ITRACE=1` (anneau porté à 16 384 entrées) montre
sp à l'entrée de chaque fonction traduite : une fonction appelée avec
`sp=02FE3568` dont l'appelante continue à `02FE3560` désigne la fuite ;
`PBW_WATCHADDR` (+ `PBW_WATCHMAX`, nouveau) sur la case écrasée confirme.
La bissection par adresses reste trop lente quand de grandes zones sont
interprétées (la première moitié n'atteint pas la frame dans le délai).

Résultat (`tests/explore3.spec`, sans plantage jusqu'à la fin du délai) :

| Version | Atteint en code traduit |
|---|---|
| Noire EN | boîte cadeau, starter, combat contre Bianca, puis contre Tcheren, chambre saccagée, joueur libre, menu ; 99 900 frames |
| Blanche EN | idem, combat contre Bianca vérifié ; 48 900 frames |
| Noire FR | idem, combat (barre d'état « SANS FIL ») ; 58 200 frames |
| Blanche FR | idem, combat (« SANS FIL ») ; 25 000 frames (arrêt demandé) |

Sauvegarde (Noire EN, `tests/save1.spec`) : menu X → Sauvegarder → Oui,
« Saving... », fiche « Nuvema Town, 0 badge, 0:10 » ; le fichier contient
281 056 octets écrits. Rechargement (`tests/reload1.spec`, même fichier,
`PBW_KEEP_SAVE=1`) : Start, Continuer → chambre du joueur, sans plantage.
Le premier appui sur une flèche dans le menu X n'y fait qu'afficher le
curseur (sur POKÉMON).

Paquets : builds `build/release_black`, `build/release_white`
(`-DPBW_RELEASE=ON`, `-DCMAKE_AR=llvm-ar -DCMAKE_RANLIB=llvm-ranlib` car
WinLibs installe aussi `ar`/`ranlib` GNU). `dist/PokemonNoire-PC-2026-11-28.zip`
(17,7 Mio) extrait dans un dossier neuf : ROM trouvée par `rom_dir`, langue
de Windows (français), chambre avec Tcheren et Bianca en français,
`pokeblack_fr.sav` créé à côté de l'exe.

`dist/PokemonBlanche-PC-2026-11-28.zip` (17,7 Mio), `language = en` :
chambre du joueur en anglais, `pokewhite.sav` créé.

Bruit connu : `sound: track param offset A = FFFFFFFF ... ignored` pendant
les combats (pilote son, sans effet visible ; à regarder avec le son).

Ajouts : `PBW_EXIT_AT=frame` (arrêt propre, sauvegarde écrite),
`PBW_WATCHMAX`, `tools/run_test.sh` repart d'une sauvegarde neuve
(`PBW_KEEP_SAVE=1` pour la garder : l'ancien `test.sav` réutilisé changeait le
déroulement d'une partie à l'autre), `tests/save1.spec`.

## Ensuite (état au 2026-11-28)

- jouer plus loin : sortie de Renouet, Route 1, Arabelle, premier
  dresseur, Centre Pokémon, capture ; écrire les scénarios de touches
  (`tests/*.spec`) avec de la marge (le déroulement varie un peu) ;
- sauvegarde/rechargement en Blanche et en français (seul Noire EN testé) ;
- son (tests muets jusqu'ici) et manette, en vrai, par l'utilisateur ;
- Linux (WSL pas encore installé sur ce PC) ;
- `sound: track param offset ... ignored` à comprendre.

## Commandes

```
python tools/recomp/recomp.py ../pokeblack build/rc --rom <ROM Noire>
python tools/recomp/waddr.py <ROM Noire> <ROM Blanche> ../pokeblack build/waddr.json
python tools/recomp/recomp.py ../pokeblack build/rc_w --version white --addr-map build/waddr.json --rom <ROM Blanche>
cmake -S . -B build/pc -G Ninja -DCMAKE_C_COMPILER=clang   (PBW_VERSION=black|white)
cmake --build build/pc
```
