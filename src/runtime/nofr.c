/* nofr.c - built without the French translation (no build/rc_fr): the exe
 * then plays English ROMs only (main.c refuses a French one). */
#include "cpu.h"
#include "dispatch.h"

const GameCode gCode_fr = { "none", 0, 0, 0, 0, 0, 0, 0, 0 };
