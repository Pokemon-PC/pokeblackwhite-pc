/*
 * main.c - boots the recompiled Pokemon Black 2 like the DS boot loader:
 * the ARM9 binary (still compressed: the game's crt0 unpacks it) at its RAM
 * address, the cartridge header at 0x027FFE00, then the game's _start.
 *
 * Usage: pokeblack2 [rom.nds] [--rom-dir DIR]   (Pokemon Black 2 USA/Europe, IREO;
 *        without a path the ROM is looked for next to the exe, then in the
 *        rom_dir of config.ini or PBW_ROM_DIR: see config.c)
 * Env:   PBW_TRACE=1   log the first access to each I/O register
 */
#include "rt.h"
#include "version.h"
#include "dispatch.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

int main(int argc, char **argv) {
    void config_load(void);
    const char *config_find_rom(int argc, char **argv);
    const char *config_rom_dir(void);
    config_load();
    const char *rom = config_find_rom(argc, argv);
    if (!rom) {
        void config_message(const char *msg);
        char msg[1600];
        snprintf(msg, sizeof msg,
                 "ROM introuvable : " PBW_GAME_NAME_FR " (francaise) ou " PBW_GAME_NAME " (anglaise,\n"
                 "USA/Europe), votre propre copie (.nds). Placez-la a cote de " PBW_FILE_BASE ".exe ou\n"
                 "indiquez son dossier dans config.ini : rom_dir = <dossier>   (actuellement : \"%s\").\n\n"
                 PBW_GAME_NAME " ROM not found (English USA/Europe, or French): your own copy, .nds.\n"
                 "Put it next to " PBW_FILE_BASE ".exe, or write its folder in config.ini:\n"
                 "rom_dir = <folder>   (now: \"%s\").", config_rom_dir(), config_rom_dir());
        config_message(msg);
        return 2;
    }
    /* the translated code of that ROM's language */
    char config_lang(void);
    extern const GameCode gCode_en, gCode_fr;
    gCode = config_lang() == 'F' ? &gCode_fr : &gCode_en;
    if (!gCode->start) {
        void config_message(const char *msg);
        config_message("Cet exe a ete compile sans la version francaise (build/rc_fr).\n"
                       "This exe was built without the French version: use an English ROM.");
        return 2;
    }
    gTrace = getenv("PBW_TRACE") != NULL;
    void watchdog_start(void);
    watchdog_start();
    mem_init();
    rom_load(rom);
    cpu_init();
    io_init();
    arm7_init();
    void snd_init(void);
    snd_init();

    u32 a9off = rom_r32(0x20), a9entry = rom_r32(0x24), a9ram = rom_r32(0x28), a9size = rom_r32(0x2C);
    memcpy((void *)(uintptr_t)a9ram, gRom + a9off, a9size);
    memcpy((void *)(uintptr_t)0x027FFE00, gRom, 0x170);          /* DS cartridge header (not more: system work area follows) */
    *(u32 *)(uintptr_t)0x027FF800 = 0x00003FC2;                  /* card chip ID */
    *(u32 *)(uintptr_t)0x027FFC00 = 0x00003FC2;
    *(u16 *)(uintptr_t)0x027FFC10 = 0x5835;                      /* boot indicator */
    rt_log("ARM9 binary: 0x%X bytes at 0x%08X, entry 0x%08X", a9size, a9ram, a9entry);

    R(13) = 0x02FE3F00;
    LR = 0;
    if (getenv("PBW_INTERP_RANGE")) {
        extern u32 gInterpLo, gInterpHi;
        sscanf(getenv("PBW_INTERP_RANGE"), "%x-%x", &gInterpLo, &gInterpHi);
        rt_log("PBW_INTERP_RANGE: %08X-%08X interpreted", gInterpLo, gInterpHi);
    }
    extern int gSpRule;
    gSpRule = getenv("PBW_SPRULE") != NULL;
    extern int gITrace;
    gITrace = getenv("PBW_ITRACE") != NULL;
    extern int gInterpAll;
    gInterpAll = getenv("PBW_INTERPALL") != NULL;
    if (gInterpAll) {
        rt_log("PBW_INTERPALL: the whole game is interpreted");
        void interp_boot(u32 addr);
        interp_boot(a9entry);
    } else {
        rt_log("code: %s", gCode->name);
        gCode->start();
    }
    rt_log("_start returned");
    return 0;
}
