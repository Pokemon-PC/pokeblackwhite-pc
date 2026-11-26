/* version.h - what differs between the Black and White builds (CMake
 * PBW_VERSION=black|white defines PBW_WHITE for White; the recompiled code
 * itself comes from tools/recomp/recomp.py --version, one per language). */
#ifndef PBW_VERSION_H
#define PBW_VERSION_H

#ifdef PBW_WHITE
#define PBW_GAME_NAME    "Pokemon White"
#define PBW_GAME_NAME_FR "Pokemon Version Blanche"
#define PBW_GAME_TITLE   "POKEMON W"       /* ROM header, offset 0 (12 bytes, 0-padded) */
#define PBW_GAME_CODE3   "IRA"             /* ROM header, offset 0x0C, + O (English) or F (French) */
#define PBW_FILE_BASE    "pokewhite"       /* pokewhite.exe / .sav / .log */
#else
#define PBW_GAME_NAME    "Pokemon Black"
#define PBW_GAME_NAME_FR "Pokemon Version Noire"
#define PBW_GAME_TITLE   "POKEMON B"
#define PBW_GAME_CODE3   "IRB"
#define PBW_FILE_BASE    "pokeblack"
#endif

#endif
