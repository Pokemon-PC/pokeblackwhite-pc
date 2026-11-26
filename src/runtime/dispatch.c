/*
 * dispatch.c - indirect calls (function pointers, interrupt handlers...).
 *
 * gDispatch (generated) maps each function's address (| 1 for Thumb) to its
 * C translation. Overlays share address ranges: among several candidates the
 * one whose overlay is loaded is chosen by comparing the bytes in memory with
 * that overlay's image from the ROM.
 */
#include "rt.h"
#include "dispatch.h"

void interp_goto(u32 addr, u32 ret, u32 rsp);

#include <string.h>

/* how many bytes at addr match that overlay's image (up to 512): overlays
 * share addresses and often start alike, the longest match is the one loaded */
static int overlay_loaded_at(int ov, u32 addr) {
    u32 size;
    const u8 *img = overlay_image(ov, &size);
    RomOverlay *o = &gOverlays[ov];
    u32 off = (addr & ~1u) - o->ram;
    if (!img || off >= size) {
        return 0;
    }
    u32 n = size - off < 512 ? size - off : 512;
    const u8 *m = (const u8 *)(uintptr_t)(addr & ~1u);
    u32 k = 0;
    while (k < n && m[k] == img[off + k]) {
        k++;
    }
    return k >= 16 || k == n ? (int)k : 0;
}

/* the loaded overlay (known from the card reads) whose code covers addr, or -1 */
static int overlay_owner(u32 addr) {
    addr &= ~1u;
    for (int i = 0; i < gOverlayCount; i++) {
        if (gOverlayLoaded[i] && addr - gOverlays[i].ram < gOverlays[i].size) {
            return i;
        }
    }
    return -1;
}

/* crt0 copies tiny ARM routines into ITCM and runs them to synchronize the
 * boot with the ARM7 (lib/asm/crt0.s, _02004FD4 / _02004F94 / _02004FFC):
 * they are data for the recompiler, so they are reproduced here, with the
 * ARM7's part of the handshake. */
int boot_snippet(u32 addr) {
    if ((addr & ~1u) == 0x01FF8000) {
        u32 w = *(volatile u32 *)(uintptr_t)0x01FF8000;
        if (w == 0xE1D120B0) {               /* counters: ARM9 +1, wait ARM7, ARM9 +1 */
            volatile u16 *a9 = (volatile u16 *)(uintptr_t)R(0), *a7 = (volatile u16 *)(uintptr_t)R(1);
            *a9 = (u16)(*a9 + 1);
            *a7 = (u16)(*a7 + 1);            /* the ARM7 answers */
            *a9 = (u16)(*a9 + 1);
            return 1;
        }
        if (w == 0xE1D020B0) {               /* wait until [r0] == r1 (boot stage) */
            *(volatile u16 *)(uintptr_t)R(0) = (u16)R(1);
            return 1;
        }
        rt_fatal("unknown boot routine in ITCM (0x%08X)", w);
    }
    if ((addr & ~1u) == 0x01FF801C) {        /* DSi clock switch: DS mode, nothing */
        R(0) &= 1;
        return 1;
    }
    return 0;
}

static int find_exact(u32 addr) {
    unsigned lo = 0, hi = gCode->dispatch_count;              /* first entry with this address */
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (gCode->dispatch[mid].addr < addr) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo < gCode->dispatch_count && gCode->dispatch[lo].addr == addr ? (int)lo : -1;
}

/* the translated function at addr (| 1: Thumb) in what is loaded, or NULL */
static const DispatchEntry *find_entry(u32 addr);
/* a piece of a function (whole = 0) is never called: interpreted instead */
void (*dispatch_find(u32 addr))(void) {
    const DispatchEntry *e = find_entry(addr);
    return e && e->whole ? e->fn : NULL;
}

void (*dispatch_find2(u32 addr, int *whole))(void) {
    const DispatchEntry *e = find_entry(addr);
    *whole = e ? e->whole : 0;
    return e ? e->fn : NULL;
}

static const DispatchEntry *find_entry(u32 addr) {
    int lo = find_exact(addr);
    if (lo < 0) {
        return NULL;
    }
    if ((unsigned)lo + 1 >= gCode->dispatch_count || gCode->dispatch[lo + 1].addr != addr) {
        const DispatchEntry *e = &gCode->dispatch[lo];
        int owner = e->overlay < 0 ? -1 : overlay_owner(addr);
        if (owner >= 0 && owner != e->overlay) {
            return NULL;
        }
        if (e->overlay < 0 || owner == e->overlay || overlay_loaded_at(e->overlay, addr)) {
            return e;
        }
        return NULL;
    }
    /* the overlay the game loaded last at this place (card reads): only its
     * translation (none: raw bytes there, interpreted) */
    int owner = overlay_owner(addr);
    if (owner >= 0) {
        for (unsigned i = (unsigned)lo; i < gCode->dispatch_count && gCode->dispatch[i].addr == addr; i++) {
            int ov = gCode->dispatch[i].overlay;
            if (ov < 0 || ov == owner) {
                return &gCode->dispatch[i];
            }
        }
        return NULL;
    }
    for (unsigned i = (unsigned)lo; i < gCode->dispatch_count && gCode->dispatch[i].addr == addr; i++) {
        if (gCode->dispatch[i].overlay < 0) {
            return &gCode->dispatch[i];
        }
    }
    const DispatchEntry *best = NULL;
    int bestn = 0;
    for (unsigned i = (unsigned)lo; i < gCode->dispatch_count && gCode->dispatch[i].addr == addr; i++) {
        if (gCode->dispatch[i].overlay < 0) {
            return &gCode->dispatch[i];
        }
        int n = overlay_loaded_at(gCode->dispatch[i].overlay, addr);
        if (n > bestn) {
            bestn = n;
            best = &gCode->dispatch[i];
        }
    }
    return best;
}

void interp_call(u32 addr);

void call_addr(u32 addr) {
    if ((addr >> 16) == 0x01FF && boot_snippet(addr)) {
        return;
    }
    extern int gInterpAll;
    void (*fn)(void) = gInterpAll ? NULL : dispatch_find(addr);
    if (fn) {
        fn();
        return;
    }
    u32 next;
    int interp_hook(u32 pc, u32 *next);
    if (interp_hook(addr, &next)) {
        if ((next & ~1u) != (LR & ~1u)) {
            interp_goto(next, LR, SP);
        }
        return;
    }
    /* no translation (raw bytes of the disassembly, code written in C in
     * the repository, the overlay of a translation not loaded): interpreted */
    interp_call(addr);
}

/* Black 2 addresses known to the runtime (thread info, ARM7 handshake...)
 * in the game that was compiled: identity for Black 2; for White 2 the code
 * moved after the version blocks (tools/recomp/w2addr.py, rc_addrmap.c) */
const GameCode *gCode;

u32 pb2_addr(u32 b2) {
    if (b2 >= gCode->bss_start && b2 < gCode->bss_end) {
        return (u32)((s32)b2 + gCode->bss_delta);
    }
    unsigned lo = 0, hi = gCode->addr_map_count;            /* last function starting at or before b2 */
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (gCode->addr_map[mid][0] <= b2) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo ? b2 + (gCode->addr_map[lo - 1][1] - gCode->addr_map[lo - 1][0]) : b2;
}

u32 pb2_b2addr(u32 a) {                             /* the other way (code addresses) */
    unsigned lo = 0, hi = gCode->addr_map_count;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (gCode->addr_map[mid][1] <= a) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo ? a - (gCode->addr_map[lo - 1][1] - gCode->addr_map[lo - 1][0]) : a;
}
