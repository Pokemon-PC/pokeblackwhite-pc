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
| B4 Blanche | `tools/recomp/waddr.py` (décalages mesurés) → `build/rc_w`, `build/rc_wfr` ; `tools/build_all.sh white` | traduit, compilation en cours |
| B5 Écran titre (Noire EN) | intro, titre | ✅ frame ~5 000 |
| B6 Jeu | nouvelle partie, terrain, combat, sauvegarde/rechargement | en cours : nouvelle partie jusqu'au terrain 3D ; plantage (code traduit) vers 12 850 |
| B7 Français | ROM FR du joueur (IRBF, IRAF) ; décalages EN→FR mesurés, code FR traduit et lié dans le même exe ; `language = auto\|fr\|en` | compilé, à tester |
| B8 Paquet | exe sans symboles + LISEZMOI bilingue (`tools/package.py`), manette SDL | outil prêt, paquet à faire |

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

## Où j'en suis (2026-11-26, publication de l'état en cours)

Noire anglaise : nouvelle partie jusqu'à l'arrivée sur le terrain 3D
(Renouet) en code traduit ; plantage vers la frame 12 850 (défaut de
traduction à trouver, tout-interprété passe : chambre, Bianca et Tcheren).
Blanche : écran titre (Zekrom) en tout-interprété ; en code traduit,
plantage à la frame 13. Noire française : même plantage à la frame 13.

Dernière correction (traduite, **compilation en cours, non testée**) : dans
pokeblack, des appels écrivent un nom avec une autre casse que sa définition
(`bl FUN_0202FDC4` / `FUN_0202fdc4:`) ; le traducteur prenait alors l'adresse
écrite dans le nom, celle de Noire anglaise, fausse pour Blanche et pour les
ROM françaises. Désormais : recherche insensible à la casse, et toute adresse
tirée d'un nom passe par la carte d'adresses (`to_target`). Aussi corrigé :
l'ITCM n'est plus déplacée par `waddr.py` (identique dans les 4 ROM).
Contrôle : `tools/recomp/wcheck.py` (littéraux trouvés dans la ROM visée).

Prochaines étapes, dans l'ordre :
1. `tools/build_all.sh white` et `black`, puis tester Blanche EN et Noire FR
   jusqu'au titre (`tools/run_test.sh`, `PBW_LANG=fr`).
2. Plantage de Noire EN vers 12 850 : `PBW_ITRACE=1` (trace commune des
   fonctions traduites « C0DEC0DE » et des instructions interprétées), puis
   `tools/bisect.sh` avec `tests/explore1.spec`.
3. Chambre -> premier combat -> sauvegarde et rechargement (nouveaux `.spec`).
4. Paquets joueur (`tools/package.py`), essai de la manette et du son par
   l'utilisateur.

## Commandes

```
python tools/recomp/recomp.py ../pokeblack build/rc --rom <ROM Noire>
python tools/recomp/waddr.py <ROM Noire> <ROM Blanche> ../pokeblack build/waddr.json
python tools/recomp/recomp.py ../pokeblack build/rc_w --version white --addr-map build/waddr.json --rom <ROM Blanche>
cmake -S . -B build/pc -G Ninja -DCMAKE_C_COMPILER=clang   (PBW_VERSION=black|white)
cmake --build build/pc
```
