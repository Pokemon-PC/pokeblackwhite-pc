/*
 * config.c - config.ini next to the exe, finding the player's ROM, language.
 *
 * config.ini (created with defaults when missing):
 *     rom_dir  =           folder holding the player's ROMs (the launcher sets it)
 *     language = auto      auto | fr | en (auto: the Windows display language)
 *
 * The game exists in English (USA/Europe, code IRBO / IRAO) and French
 * (IRBF / IRAF); the exe holds the translated code of both. The ROM of the
 * chosen language is searched, in this order:
 *     1. the path given on the command line (pokeblack <rom.nds>): its
 *        language is then the ROM's own,
 *     2. the .nds files in the exe's folder,
 *     3. the .nds files in rom_dir (overridden by --rom-dir DIR or PBW_ROM_DIR).
 * Without a ROM of that language, the other language is taken. A file is
 * recognised by its header (title and game code), never by its name.
 * Language: --lang fr|en, else PBW_LANG, else config.ini.
 */
#include "rt.h"
#include "version.h"

#include <stdlib.h>
#include <string.h>
#include <windows.h>

static char sExeDir[MAX_PATH];
static char sRomDir[MAX_PATH];
static char sLangSetting[16] = "auto";
static char sLang = 'O';             /* game code letter of the ROM in use: O English, F French */

static void trim(char *s) {
    char *p = s;
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    memmove(s, p, strlen(p) + 1);
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) {
        s[--n] = 0;
    }
    if (n >= 2 && s[0] == '"' && s[n - 1] == '"') {
        s[n - 1] = 0;
        memmove(s, s + 1, n - 1);
    }
}

static const char kDefaultIni[] =
    "; " PBW_GAME_NAME " (PC) - settings / reglages\n"
    "\n"
    "; Folder holding your ROM (English USA/Europe or French). Empty: the ROM\n"
    "; is looked for next to this exe. The file is recognised by its header,\n"
    "; whatever its name. Example: rom_dir = D:\\Games\\roms\n"
    "; Dossier de votre ROM (anglaise ou francaise). Vide : a cote de l'exe.\n"
    "rom_dir =\n"
    "\n"
    "; Language / langue : auto (Windows language), fr, en. The ROM of that\n"
    "; language is used; without it, the other one.\n"
    "language = auto\n";

static void read_ini(const char *ini) {
    FILE *f = fopen(ini, "r");
    if (!f) {
        return;
    }
    char line[1024];
    while (fgets(line, sizeof line, f)) {
        trim(line);
        if (!line[0] || line[0] == ';' || line[0] == '#' || line[0] == '[') {
            continue;
        }
        char *eq = strchr(line, '=');
        if (!eq) {
            continue;
        }
        *eq = 0;
        char *key = line, *val = eq + 1;
        trim(key);
        trim(val);
        if (_stricmp(key, "rom_dir") == 0) {
            snprintf(sRomDir, sizeof sRomDir, "%s", val);
        } else if (_stricmp(key, "language") == 0 || _stricmp(key, "langue") == 0) {
            snprintf(sLangSetting, sizeof sLangSetting, "%s", val[0] ? val : "auto");
        }
    }
    fclose(f);
}

void config_load(void) {
    GetModuleFileNameA(NULL, sExeDir, sizeof sExeDir);
    char *slash = strrchr(sExeDir, '\\');
    if (slash) {
        *slash = 0;
    }
    char ini[MAX_PATH + 16];
    snprintf(ini, sizeof ini, "%s\\config.ini", sExeDir);
    FILE *f = fopen(ini, "r");
    if (!f) {
        FILE *w = fopen(ini, "w");
        if (w) {
            fputs(kDefaultIni, w);
            fclose(w);
        }
        return;
    }
    fclose(f);
    read_ini(ini);
}

/* the language letter of a candidate (O or F), 0 if it is not this game */
static char rom_lang(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        return 0;
    }
    u8 h[0x10];
    size_t n = fread(h, 1, sizeof h, f);
    fclose(f);
    if (n != sizeof h || memcmp(h, PBW_GAME_TITLE, sizeof PBW_GAME_TITLE) != 0 || memcmp(h + 0x0C, PBW_GAME_CODE3, 3) != 0) {
        return 0;
    }
    return (h[0x0F] == 'O' || h[0x0F] == 'F') ? (char)h[0x0F] : 0;
}

static int search_dir(const char *dir, char want, char *out, size_t outsz) {
    if (!dir || !dir[0]) {
        return 0;
    }
    char pat[MAX_PATH + 8];
    snprintf(pat, sizeof pat, "%s\\*.nds", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        return 0;
    }
    int found = 0;
    do {
        char p[MAX_PATH * 2];
        snprintf(p, sizeof p, "%s\\%s", dir, fd.cFileName);
        if (rom_lang(p) == want) {
            snprintf(out, outsz, "%s", p);
            found = 1;
        }
    } while (!found && FindNextFileA(h, &fd));
    FindClose(h);
    return found;
}

static char wanted_lang(void) {
    const char *s = sLangSetting;
    if (_stricmp(s, "fr") == 0 || _stricmp(s, "francais") == 0 || _stricmp(s, "french") == 0) {
        return 'F';
    }
    if (_stricmp(s, "en") == 0 || _stricmp(s, "english") == 0 || _stricmp(s, "anglais") == 0) {
        return 'O';
    }
    /* auto: the Windows display language */
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH ? 'F' : 'O';
}

/* argv: [rom.nds] [--rom-dir DIR] [--lang fr|en]; returns the ROM path or NULL */
const char *config_find_rom(int argc, char **argv) {
    static char path[MAX_PATH * 2];
    const char *explicit_rom = NULL;
    const char *env = getenv("PBW_ROM_DIR");          /* overrides config.ini */
    if (env && env[0]) {
        snprintf(sRomDir, sizeof sRomDir, "%s", env);
    }
    env = getenv("PBW_LANG");
    if (env && env[0]) {
        snprintf(sLangSetting, sizeof sLangSetting, "%s", env);
    }
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--rom-dir") == 0 && i + 1 < argc) {   /* overrides both */
            snprintf(sRomDir, sizeof sRomDir, "%s", argv[++i]);
        } else if (strcmp(argv[i], "--lang") == 0 && i + 1 < argc) {
            snprintf(sLangSetting, sizeof sLangSetting, "%s", argv[++i]);
        } else if (argv[i][0] != '-') {
            explicit_rom = argv[i];
        }
    }
    if (explicit_rom) {
        char l = rom_lang(explicit_rom);
        if (!l) {
            rt_log("warning: %s is not " PBW_GAME_NAME " (English " PBW_GAME_CODE3 "O or French " PBW_GAME_CODE3 "F)",
                   explicit_rom);
            l = 'O';
        }
        sLang = l;
        return explicit_rom;
    }
    char want = wanted_lang();
    for (int pass = 0; pass < 2; pass++) {
        char l = pass == 0 ? want : (want == 'F' ? 'O' : 'F');
        if (search_dir(sExeDir, l, path, sizeof path) || search_dir(sRomDir, l, path, sizeof path)) {
            if (pass) {
                rt_log("no %s ROM found: the %s one is used", want == 'F' ? "French" : "English",
                       l == 'F' ? "French" : "English");
            }
            sLang = l;
            return path;
        }
    }
    return NULL;
}

/* 'F' French, 'O' English: the ROM in use */
char config_lang(void) {
    return sLang;
}

const char *config_rom_dir(void) {
    return sRomDir;
}

const char *config_exe_dir(void) {
    if (!sExeDir[0]) {
        GetModuleFileNameA(NULL, sExeDir, sizeof sExeDir);
        char *slash = strrchr(sExeDir, '\\');
        if (slash) {
            *slash = 0;
        }
    }
    return sExeDir;
}

/* an error the player must see: console, or a message box without one */
void config_message(const char *msg) {
    fputs(msg, stderr);
    fputc('\n', stderr);
    if (!GetConsoleWindow() && !getenv("PBW_HEADLESS")) {
        MessageBoxA(NULL, msg, PBW_GAME_NAME " (PC)", MB_OK | MB_ICONERROR);
    }
}
