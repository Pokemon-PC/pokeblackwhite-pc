/* game.h - addresses of the game the runtime knows, as in Black (the
 * pokeblack disassembly). Static-module addresses go through pb2_addr()
 * (identity for Black, the measured shifts for White: rc_addrmap.c). Found
 * by byte signature from Black 2 (tools/recomp/sigmatch.py). */
#ifndef PBW_GAME_H
#define PBW_GAME_H

/* ITCM (autoload, same in both games) */
#define ITCM_IRQ_HANDLER   0x01FF80F0u   /* OS_IrqHandler (raw bytes: interpreted) */
#define ITCM_IRQ_SWITCH    0x01FF8148u   /* its thread switch (replaced: interp_hook) */

/* OS */
#define OS_THREAD_INFO     0x02150FECu   /* OSThreadInfo: need-reschedule, current, list, callback */
#define OS_WORK            0x02150FD0u   /* OS work area before it (only logged) */
#define OS_SAVE_CP_CONTEXT 0x020775B8u   /* CP context save (divider/sqrt state), ARM, raw bytes */
#define OS_LOAD_CP_CONTEXT 0x020775F8u   /* CP context load, ARM, raw bytes */

/* ARM7 handshake (shared-memory counter exchange at boot), ARM */
#define HANDSHAKE_START    0x02084AB0u
#define HANDSHAKE_END      0x02084B98u
#define HANDSHAKE_A_ECHO   0x02084AE4u   /* return address of WaitByLoop: ARM9 is A, waits for the echo */
#define HANDSHAKE_B_COUNT  0x02084B50u   /* ARM9 is B, waits for a new counter */
#define HANDSHAKE_B_ACK    0x02084B80u   /* ARM9 (B) waits for the ack */

#endif
