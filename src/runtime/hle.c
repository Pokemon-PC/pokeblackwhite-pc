/* hle.c - game/SDK routines replaced by the runtime: in translated code
 * (tools/recomp/recomp.py, table HLE: hle_<role>) and in interpreted code
 * (interp_hook, by address): what only makes sense with a real ARM7 or
 * banked registers.
 *
 * Addresses are the Black ones (pokeblack disassembly); for White they go
 * through pb2_addr (the measured shifts, rc_addrmap.c). */
#include "rt.h"
#include "game.h"

#include <stdio.h>
#include "dispatch.h"

/* PXI_IsCallbackReady(tag, proc): the ARM9 spins until the other CPU has
 * registered its service for a tag. The ARM7 here serves every tag. */
void hle_pxi_is_callback_ready(void) {
    u32 tag = R(0), proc = R(1);
    if (proc == 1) {
        R(0) = 1;
        return;
    }
    u32 bits = *(volatile u32 *)(uintptr_t)(0x027FFF88 + 4 * proc);
    R(0) = (bits >> tag) & 1;
}

void hle_os_load_context(void) {
    thread_load_context(R(0));
}

/* OS_Terminate: the game stops for good (on the DS: halt with interrupts
 * off). Logged with the scheduler state, then halted. */
void hle_os_terminate(void) {
    void thread_dump(void);
    rt_log("OS_Terminate (lr 0x%08X, cpsr %08X)", LR, cpsr_read());
    thread_dump();
    for (;;) {
        time_wait_irq();
    }
}

/* Routines met by the interpreter (raw bytes of the disassembly). Returns 1
 * with *next = where execution goes on. */
int gInterpAll = -1;      /* PBW_INTERPALL=1: everything interpreted (translation check) */

int interp_hook(u32 pc, u32 *next) {
    u32 a = pc & ~1u;
    if ((a >> 16) == 0x01FF) {
        int boot_snippet(u32 addr);
        if (boot_snippet(pc)) {           /* crt0's ITCM boot routines (dispatch.c) */
            *next = LR;
            return 1;
        }
    }
    if (gInterpAll) {
        /* the routines the translated code replaces (table HLE of recomp.py) */
        static const struct { u32 addr; void (*fn)(void); } k[] = {
            { 0x020885EC, hle_pxi_is_callback_ready },
            { 0x02085C54, hle_os_load_context },
            { 0x02085C08, hle_os_save_context },
            { 0x02088234, hle_os_terminate },
        };
        for (unsigned i = 0; i < sizeof k / sizeof k[0]; i++) {
            if (a == pb2_addr(k[i].addr)) {
                u32 lr = LR;
                k[i].fn();
                *next = lr;
                return 1;
            }
        }
    }
    if (a == ITCM_IRQ_SWITCH) {
        /* end of the interrupt handler: the thread switch (context save and
         * load with banked registers). The handler pushed its lr; the
         * original pops it with its final "ldmia sp!, {pc}". */
        u32 ret = rd32(SP);
        SP += 4;
        thread_switch_context(R(0), R(1));
        *next = ret;
        return 1;
    }
    return 0;
}
