#ifndef PBW_DISPATCH_H
#define PBW_DISPATCH_H

typedef struct DispatchEntry {
    unsigned addr;     /* | 1 for Thumb */
    int overlay;       /* -1: main / ITCM / DTCM / extended main */
    void (*fn)(void);
    int whole;         /* 1: a whole function (own frame or none); 0: a piece of one */
} DispatchEntry;

/* the translated function at addr in what is loaded, or NULL; *whole: 1 if
 * it can be entered by a register jump (dispatch.c) */
void (*dispatch_find2(unsigned addr, int *whole))(void);

/* the translated code of one ROM (tools/recomp/recomp.py --lang: rc_dispatch.c) */
typedef struct GameCode {
    const char *name;
    const DispatchEntry *dispatch;
    unsigned dispatch_count;
    const unsigned (*addr_map)[2];   /* Black (English) address -> this game's */
    unsigned addr_map_count;
    unsigned bss_start, bss_end;      /* static bss of Black (English), shifted by: */
    int bss_delta;
    void (*start)(void);              /* _start */
} GameCode;

extern const GameCode *gCode;

#endif
