/*
 * interp.c - ARMv5TE (ARM + Thumb) interpreter for the code the recompiler
 * could not translate.
 *
 * The pokeblack disassembly leaves part of the game as raw bytes (functions
 * its disassembler did not find, the ITCM interrupt handler, code written in
 * C in the repository, instructions it could not express for White). The
 * recompiled C hands those over to this interpreter:
 *   - call_addr() of an address without a translated function;
 *   - a branch or fall-through of a translated function into raw bytes.
 * The interpreter runs on the same CPU state (g) and memory; it stops when
 * the code returns to "ret" (the return address of the C frame that handed
 * over). A transfer to the start of a translated function calls it natively
 * (bl: then continues after the bl; tail branch: then returns to lr).
 *
 * PBW_INTERPLOG=1 logs each new address entered.
 */
#include "rt.h"
#include "dispatch.h"

#include <stdlib.h>
#include <string.h>

void (*dispatch_find(u32 addr))(void);
int interp_hook(u32 pc, u32 *next);       /* game.c: replaced routines */

u64 gInterpCount;
/* PBW_ITRACE=1: the last interpreted instructions (pc, r0-r4, sp, lr), shown on a crash */
#define ITRACE_N 16384
int gITrace;
static u32 gIRing[ITRACE_N][8];
static unsigned gIPos;
/* a translated function starts (FN_ENTER): in the same trace, marked "C" */
void interp_note_fn(u32 addr) {
    u32 *e = gIRing[gIPos++ % ITRACE_N];
    e[0] = addr; e[1] = R(0); e[2] = R(1); e[3] = R(2); e[4] = R(3);
    e[5] = 0xC0DEC0DE; e[6] = R(13); e[7] = LR;
}

void interp_dump(void (*out)(const char *fmt, ...)) {
    unsigned n = gIPos < ITRACE_N ? gIPos : ITRACE_N;
    for (unsigned i = gIPos - n; i != gIPos; i++) {
        u32 *e = gIRing[i % ITRACE_N];
        out("[pb2:it] %08X r0=%08X r1=%08X r2=%08X r3=%08X r4=%08X sp=%08X lr=%08X\n", e[0], e[1], e[2], e[3], e[4], e[5], e[6], e[7]);
    }
}
u32 gInterpLo, gInterpHi;
int gSpRule;            /* PBW_SPRULE=1: also stop on leaving the frame (experimental) */
static int sLog = -1;

static void log_enter(u32 pc) {
    if (sLog < 0) {
        sLog = getenv("PBW_INTERPLOG") != NULL;
    }
    if (!sLog) {
        return;
    }
    enum { N = 1 << 14 };
    static u32 seen[N];
    u32 h = (pc * 2654435761u) >> 18;
    for (u32 i = 0; i < 64; i++) {
        u32 k = (h + i) & (N - 1);
        if (seen[k] == pc) {
            return;
        }
        if (!seen[k]) {
            seen[k] = pc;
            rt_log("interp: enter 0x%08X (lr 0x%08X)", pc, LR);
            return;
        }
    }
}

static inline int cond_ok(u32 c) {
    switch (c) {
    case 0x0: return C_EQ;
    case 0x1: return C_NE;
    case 0x2: return C_HS;
    case 0x3: return C_LO;
    case 0x4: return C_MI;
    case 0x5: return C_PL;
    case 0x6: return C_VS;
    case 0x7: return C_VC;
    case 0x8: return C_HI;
    case 0x9: return C_LS;
    case 0xA: return C_GE;
    case 0xB: return C_LT;
    case 0xC: return C_GT;
    case 0xD: return C_LE;
    case 0xE: return 1;
    default: return 0;
    }
}

/* ARM shifter operand for data processing: register forms */
static u32 shift_op(u32 op, u32 pc8, int setc) {
    u32 rm = op & 15;
    u32 v = rm == 15 ? pc8 : R(rm);
    u32 type = (op >> 5) & 3;
    if (op & 0x10) {                          /* register-specified shift */
        u32 rs = (op >> 8) & 15;
        if (rm == 15) {
            v += 4;
        }
        u32 s = R(rs) & 0xFF;
        switch (type) {
        case 0: return lsl_c(v, s, setc);
        case 1: return lsr_c(v, s, setc);
        case 2: return asr_c(v, s, setc);
        default: return ror_c(v, s, setc);
        }
    }
    u32 s = (op >> 7) & 31;
    switch (type) {
    case 0: return lsl_c(v, s, setc);
    case 1: return lsr_i(v, s, setc);
    case 2: return asr_i(v, s, setc);
    default: return s ? ror_c(v, s, setc) : rrx_c(v, setc);
    }
}

typedef struct {
    u32 pc;          /* next instruction address */
    int thumb;
    u32 ret;         /* stop when control reaches this address */
    u32 rsp;         /* ... or leaves the stack frame that started at this sp */
    int done;
    /* return addresses of the calls made inside this run (interpreted
     * callees): a jump to one of them is a return, never a call */
    u32 calls[64];
    int ncalls;
} Ix;

/* a write to pc: decides where execution goes on.
 * kind: J_CALL (bl/blx, lr already set), J_B (immediate branch: stays
 * interpreted, the disassembly sometimes cut a raw function in two), J_REG
 * (bx, pop/ldr pc...: a return or a tail call through a register) */
enum { J_REG = 0, J_B = 1, J_CALL = 2, J_RET = 3 };   /* J_RET: pop/ldm/ldr pc from sp, bx lr */
static void jump(Ix *x, u32 target, int kind) {
    u32 a = target & ~1u;
    if ((x->ret & ~1u) == a) {
        x->done = 1;
        return;
    }
    if (kind != J_CALL && kind != J_B) {
        for (int k = x->ncalls - 1; k >= 0 && k >= x->ncalls - 8; k--) {
            if ((x->calls[k] & ~1u) == a) {
                x->ncalls = k;                  /* returning (maybe past a few frames) */
                x->thumb = target & 1;
                x->pc = a;
                return;
            }
        }
    }
    /* a return (pop/ldr pc, bx) with the frame popped: back to the C caller,
     * even when lr was stale (translated code that branched into raw bytes
     * without a call). A tail call goes to the start of a function instead. */
    if (kind == J_RET && x->rsp && SP >= x->rsp && SP - x->rsp < 0x800 && gSpRule && !dispatch_find(target)) {
        x->done = 1;
        return;
    }
    u32 next;
    if (interp_hook(target, &next)) {
        jump(x, next, J_B);              /* where it returns (may be hooked too) */
        return;
    }
    extern int gInterpAll;
    int whole = 0;
    void (*fn)(void) = (kind == J_B || gInterpAll) ? NULL : dispatch_find2(target, &whole);
    if (fn && !whole) {
        /* a piece of a function: its frame is ours, interpreted. Also for a
         * bl: from Thumb it is often a long branch inside the function (the
         * pieces pop the frame of the code that branched; called natively,
         * the interpreter would go on after the bl with that frame gone) */
        fn = NULL;
    }
    if (fn) {
        /* a translated function: called natively, then back to its return
         * address (lr: set by bl, or the caller's for a tail branch) */
        u32 back = LR;
        fn();
        jump(x, back, J_B);
        return;
    }
    if (kind == J_CALL) {
        if (x->ncalls == 64) {
            memmove(x->calls, x->calls + 1, 63 * sizeof x->calls[0]);
            x->ncalls = 63;
        }
        x->calls[x->ncalls++] = LR;
    }
    if (a <= x->pc) {
        LOOP_TICK();
    }
    x->thumb = target & 1;
    x->pc = a;
}

static void jump_arm_mode(Ix *x, u32 target) {     /* mov pc, ...: no interworking */
    jump(x, x->thumb ? (target | 1) : (target & ~1u), J_REG);
}

/* ------------------------------------------------------------------- ARM */

static void arm_dp(Ix *x, u32 op, u32 pc8) {
    u32 opc = (op >> 21) & 15;
    int s = (op >> 20) & 1;
    u32 rn = (op >> 16) & 15, rd = (op >> 12) & 15;
    int logical = (opc == 0 || opc == 1 || opc == 8 || opc == 9 || opc == 12 || opc == 13 || opc == 14 || opc == 15);
    u32 b;
    if (op & 0x02000000) {
        u32 imm = op & 0xFF, rot = ((op >> 8) & 15) * 2;
        b = rot ? (imm >> rot) | (imm << (32 - rot)) : imm;
        if (s && logical && rot) {
            g.c = b >> 31;
        }
    } else {
        b = shift_op(op, pc8, s && logical);
    }
    u32 a = rn == 15 ? pc8 : R(rn);
    if (rn == 15 && !(op & 0x02000000) && (op & 0x10)) {
        a += 4;
    }
    u32 r = 0;
    int write = 1;
    int sf = s && rd != 15;
    switch (opc) {
    case 0x0: r = a & b; break;
    case 0x1: r = a ^ b; break;
    case 0x2: r = sf ? sub_f(a, b) : a - b; break;
    case 0x3: r = sf ? sub_f(b, a) : b - a; break;
    case 0x4: r = sf ? add_f(a, b) : a + b; break;
    case 0x5: r = sf ? adc_f(a, b) : adc(a, b); break;
    case 0x6: r = sf ? sbc_f(a, b) : sbc(a, b); break;
    case 0x7: r = sf ? sbc_f(b, a) : sbc(b, a); break;
    case 0x8: SET_NZ(a & b); write = 0; break;
    case 0x9: SET_NZ(a ^ b); write = 0; break;
    case 0xA: sub_f(a, b); write = 0; break;
    case 0xB: add_f(a, b); write = 0; break;
    case 0xC: r = a | b; break;
    case 0xD: r = b; break;
    case 0xE: r = a & ~b; break;
    case 0xF: r = ~b; break;
    }
    if (!write) {
        return;
    }
    if (sf && logical) {
        SET_NZ(r);
    }
    if (rd == 15) {
        if (s) {                         /* exception return: cpsr = spsr */
            u32 sp = g.spsr;
            cpsr_write(sp, 0xFFFFFFFFu);
            jump(x, (r & ~1u) | ((sp >> 5) & 1), 0);
        } else {
            if (rn == 15) {                  /* add pc, pc, ...: jump table */
                jump(x, r & ~1u, J_B);
            } else {
                jump_arm_mode(x, r);
            }
        }
        return;
    }
    R(rd) = r;
}

static u32 ldst_offset_reg(u32 op, u32 pc8) {
    u32 rm = op & 15;
    u32 v = rm == 15 ? pc8 : R(rm);
    u32 s = (op >> 7) & 31;
    switch ((op >> 5) & 3) {
    case 0: return v << s;
    case 1: return s ? v >> s : 0;
    case 2: return s ? (u32)((s32)v >> s) : (u32)((s32)v >> 31);
    default: return s ? (v >> s) | (v << (32 - s)) : ((g.c << 31) | (v >> 1));
    }
}

static void arm_step(Ix *x) {
    u32 at = x->pc;
    u32 op = rd32(at);
    u32 pc8 = at + 8;
    x->pc = at + 4;
    u32 cond = op >> 28;
    if (cond == 0xF) {
        if ((op & 0x0E000000) == 0x0A000000) {               /* blx imm */
            s32 off = ((s32)(op << 8) >> 6) | (((op >> 24) & 1) << 1);
            LR = at + 4;
            jump(x, (pc8 + (u32)off) | 1, J_CALL);
            return;
        }
        if ((op & 0x0D70F000) == 0x0550F000) {               /* pld */
            return;
        }
        rt_fatal("interp: ARM 0x%08X at 0x%08X", op, at);
    }
    if (!cond_ok(cond)) {
        return;
    }
    u32 t = (op >> 25) & 7;
    switch (t) {
    case 0:
        if ((op & 0x0FFFFFF0) == 0x012FFF10) {                /* bx */
            jump(x, (op & 15) == 15 ? pc8 : R(op & 15), (op & 15) == 14 ? J_RET : J_REG);
            return;
        }
        if ((op & 0x0FFFFFF0) == 0x012FFF30) {                /* blx reg */
            u32 tgt = R(op & 15);
            LR = at + 4;
            jump(x, tgt, J_CALL);
            return;
        }
        if ((op & 0x0FFF0FF0) == 0x016F0F10) {                /* clz */
            R((op >> 12) & 15) = clz32(R(op & 15));
            return;
        }
        if ((op & 0x0FC000F0) == 0x00000090) {                /* mul / mla */
            u32 rd = (op >> 16) & 15, rn = (op >> 12) & 15, rs = (op >> 8) & 15, rm = op & 15;
            u32 r = R(rm) * R(rs) + ((op >> 21) & 1 ? R(rn) : 0);
            R(rd) = r;
            if ((op >> 20) & 1) {
                SET_NZ(r);
            }
            return;
        }
        if ((op & 0x0F8000F0) == 0x00800090) {                /* long multiply */
            u32 hi = (op >> 16) & 15, lo = (op >> 12) & 15, rs = (op >> 8) & 15, rm = op & 15;
            int sgn = (op >> 22) & 1, acc = (op >> 21) & 1;
            u64 p = sgn ? (u64)((s64)(s32)R(rm) * (s64)(s32)R(rs)) : (u64)R(rm) * R(rs);
            if (acc) {
                p += ((u64)R(hi) << 32) | R(lo);
            }
            R(lo) = (u32)p;
            R(hi) = (u32)(p >> 32);
            if ((op >> 20) & 1) {
                g.n = R(hi) >> 31;
                g.z = p == 0;
            }
            return;
        }
        if ((op & 0x0FB00FF0) == 0x01000090) {                /* swp / swpb */
            u32 rn = (op >> 16) & 15, rd = (op >> 12) & 15, rm = op & 15;
            u32 a = R(rn);
            if (op & 0x00400000) {
                u32 tv = rd8(a);
                wr8(a, R(rm));
                R(rd) = tv;
            } else {
                u32 tv = rd32r(a);
                wr32(a, R(rm));
                R(rd) = tv;
            }
            return;
        }
        if ((op & 0x0E000090) == 0x00000090 && (op & 0x60)) { /* halfword / signed / doubleword */
            u32 rn = (op >> 16) & 15, rd = (op >> 12) & 15;
            int pre = (op >> 24) & 1, up = (op >> 23) & 1, wb = (op >> 21) & 1, ld = (op >> 20) & 1;
            u32 off = (op >> 22) & 1 ? (((op >> 4) & 0xF0) | (op & 15)) : R(op & 15);
            u32 base = rn == 15 ? pc8 : R(rn);
            u32 a = pre ? (up ? base + off : base - off) : base;
            u32 sh = (op >> 5) & 3;
            if (!ld && sh == 2) {                             /* ldrd */
                R(rd) = rd32(a);
                R(rd + 1) = rd32(a + 4);
            } else if (!ld && sh == 3) {                      /* strd */
                wr32(a, R(rd));
                wr32(a + 4, R(rd + 1));
            } else if (ld) {
                u32 v = sh == 1 ? rd16(a) : sh == 2 ? (u32)rds8(a) : (u32)rds16(a);
                if (!pre) {
                    R(rn) = up ? base + off : base - off;
                } else if (wb) {
                    R(rn) = a;
                }
                R(rd) = v;
                return;
            } else {
                wr16(a, rd == 15 ? at + 12 : R(rd));
            }
            if (!pre) {
                R(rn) = up ? base + off : base - off;
            } else if (wb) {
                R(rn) = a;
            }
            return;
        }
        if ((op & 0x0FBF0FFF) == 0x010F0000) {                /* mrs */
            R((op >> 12) & 15) = (op & 0x00400000) ? g.spsr : cpsr_read();
            return;
        }
        if ((op & 0x0FB0FFF0) == 0x0120F000) {                /* msr reg */
            u32 mask = 0;
            for (int i = 0; i < 4; i++) {
                if (op & (1u << (16 + i))) {
                    mask |= 0xFFu << (8 * i);
                }
            }
            if (op & 0x00400000) {
                g.spsr = (g.spsr & ~mask) | (R(op & 15) & mask);
            } else {
                cpsr_write(R(op & 15), mask);
            }
            return;
        }
        if ((op & 0x0F900090) == 0x01000080) {                /* smulxy / smlaxy / smulwy / smlawy / smlalxy */
            u32 rd = (op >> 16) & 15, rn = (op >> 12) & 15, rs = (op >> 8) & 15, rm = op & 15;
            int xx = (op >> 5) & 1, yy = (op >> 6) & 1;
            u32 kind = (op >> 21) & 3;
            s32 hs = (s16)(yy ? R(rs) >> 16 : R(rs));
            if (kind == 1) {                                  /* smulw / smlaw */
                u32 r = (u32)(((s64)(s32)R(rm) * hs) >> 16);
                if (!xx) {
                    r += R(rn);
                }
                R(rd) = r;
                return;
            }
            s32 hm = (s16)(xx ? R(rm) >> 16 : R(rm));
            s32 p = hm * hs;
            if (kind == 0) {
                R(rd) = (u32)p + R(rn);
            } else if (kind == 3) {
                R(rd) = (u32)p;
            } else {                                          /* smlal xy: rdhi = rd, rdlo = rn */
                u64 acc = ((u64)R(rd) << 32) | R(rn);
                acc += (u64)(s64)p;
                R(rn) = (u32)acc;
                R(rd) = (u32)(acc >> 32);
            }
            return;
        }
        if ((op & 0x0F900FF0) == 0x01000050) {                /* qadd / qsub / qdadd / qdsub */
            u32 rn = (op >> 16) & 15, rd = (op >> 12) & 15, rm = op & 15;
            s64 b = (s32)R(rn);
            if (op & 0x00400000) {
                b = sat32(2 * b);
            }
            R(rd) = (u32)sat32((op & 0x00200000) ? (s64)(s32)R(rm) - b : (s64)(s32)R(rm) + b);
            return;
        }
        arm_dp(x, op, pc8);
        return;
    case 1:
        if ((op & 0x0FB0F000) == 0x0320F000) {                /* msr imm */
            u32 imm = op & 0xFF, rot = ((op >> 8) & 15) * 2;
            u32 v = rot ? (imm >> rot) | (imm << (32 - rot)) : imm;
            u32 mask = 0;
            for (int i = 0; i < 4; i++) {
                if (op & (1u << (16 + i))) {
                    mask |= 0xFFu << (8 * i);
                }
            }
            if (op & 0x00400000) {
                g.spsr = (g.spsr & ~mask) | (v & mask);
            } else {
                cpsr_write(v, mask);
            }
            return;
        }
        arm_dp(x, op, pc8);
        return;
    case 2:
    case 3: {                                                 /* ldr / str */
        u32 rn = (op >> 16) & 15, rd = (op >> 12) & 15;
        int pre = (op >> 24) & 1, up = (op >> 23) & 1, byte = (op >> 22) & 1, wb = (op >> 21) & 1, ld = (op >> 20) & 1;
        u32 off = (op & 0x02000000) ? ldst_offset_reg(op, pc8) : (op & 0xFFF);
        u32 base = rn == 15 ? pc8 : R(rn);
        u32 a = pre ? (up ? base + off : base - off) : base;
        if (ld) {
            u32 v = byte ? rd8(a) : rd32r(a);
            if (!pre) {
                R(rn) = up ? base + off : base - off;
            } else if (wb) {
                R(rn) = a;
            }
            if (rd == 15) {
                jump(x, v, rn == 13 ? J_RET : J_REG);
            } else {
                R(rd) = v;
            }
            return;
        }
        u32 v = rd == 15 ? at + 12 : R(rd);
        if (byte) {
            wr8(a, v);
        } else {
            wr32(a, v);
        }
        if (!pre) {
            R(rn) = up ? base + off : base - off;
        } else if (wb) {
            R(rn) = a;
        }
        return;
    }
    case 4: {                                                 /* ldm / stm */
        u32 rn = (op >> 16) & 15;
        int pre = (op >> 24) & 1, up = (op >> 23) & 1, sbit = (op >> 22) & 1, wb = (op >> 21) & 1, ld = (op >> 20) & 1;
        u32 list = op & 0xFFFF;
        u32 n = (u32)__builtin_popcount(list);
        u32 base = R(rn);
        u32 start = up ? base + (pre ? 4 : 0) : base - 4 * n + (pre ? 0 : 4);
        u32 nb = up ? base + 4 * n : base - 4 * n;
        u32 a = start;
        if (sbit && !(ld && (list & 0x8000))) {
            rt_fatal("interp: user-bank ldm/stm 0x%08X at 0x%08X", op, at);
        }
        if (ld) {
            u32 newpc = 0;
            int haspc = 0;
            if (wb) {
                R(rn) = nb;
            }
            for (int i = 0; i < 16; i++) {
                if (list & (1u << i)) {
                    u32 v = rd32(a);
                    a += 4;
                    if (i == 15) {
                        newpc = v;
                        haspc = 1;
                    } else {
                        R(i) = v;
                    }
                }
            }
            if (haspc) {
                if (sbit) {
                    u32 sp = g.spsr;
                    cpsr_write(sp, 0xFFFFFFFFu);
                    newpc = (newpc & ~1u) | ((sp >> 5) & 1);
                }
                jump(x, newpc, rn == 13 ? J_RET : J_REG);
            }
        } else {
            for (int i = 0; i < 16; i++) {
                if (list & (1u << i)) {
                    wr32(a, i == 15 ? at + 12 : R(i));
                    a += 4;
                }
            }
            if (wb) {
                R(rn) = nb;
            }
        }
        return;
    }
    case 5: {                                                 /* b / bl */
        s32 off = (s32)(op << 8) >> 6;
        if (op & 0x01000000) {
            LR = at + 4;
        }
        jump(x, pc8 + (u32)off, (op & 0x01000000) ? J_CALL : J_B);
        return;
    }
    case 7:
        if ((op & 0x0F000000) == 0x0F000000) {                /* swi */
            swi_call((op >> 16) & 0xFF);
            return;
        }
        if ((op & 0x0F000010) == 0x0E000010) {                /* mcr / mrc */
            u32 rd = (op >> 12) & 15, crn = (op >> 16) & 15, crm = op & 15, op2 = (op >> 5) & 7;
            if (op & 0x00100000) {
                R(rd) = cp15_read(crn, crm, op2);
            } else {
                cp15_write(crn, crm, op2, R(rd));
            }
            return;
        }
        break;
    }
    rt_fatal("interp: ARM 0x%08X at 0x%08X", op, at);
}

/* ----------------------------------------------------------------- Thumb */

static void thumb_step(Ix *x) {
    u32 at = x->pc;
    u32 op = rd16(at);
    u32 pc4 = at + 4;
    x->pc = at + 2;
    switch (op >> 11) {
    case 0x00: case 0x01: case 0x02: {                        /* shift by immediate */
        u32 rd = op & 7, rm = (op >> 3) & 7, s = (op >> 6) & 31;
        u32 r;
        switch (op >> 11) {
        case 0: r = lsl_c(R(rm), s, 1); break;
        case 1: r = lsr_i(R(rm), s, 1); break;
        default: r = asr_i(R(rm), s, 1); break;
        }
        R(rd) = r;
        SET_NZ(r);
        return;
    }
    case 0x03: {                                              /* add / sub */
        u32 rd = op & 7, rn = (op >> 3) & 7, v = (op >> 6) & 7;
        u32 b = (op & 0x400) ? v : R(v);
        R(rd) = (op & 0x200) ? sub_f(R(rn), b) : add_f(R(rn), b);
        return;
    }
    case 0x04: R((op >> 8) & 7) = op & 0xFF; SET_NZ(op & 0xFF); return;        /* mov */
    case 0x05: sub_f(R((op >> 8) & 7), op & 0xFF); return;                       /* cmp */
    case 0x06: R((op >> 8) & 7) = add_f(R((op >> 8) & 7), op & 0xFF); return;   /* add */
    case 0x07: R((op >> 8) & 7) = sub_f(R((op >> 8) & 7), op & 0xFF); return;   /* sub */
    case 0x08:
        if (!(op & 0x400)) {                                  /* ALU */
            u32 rd = op & 7, rm = (op >> 3) & 7;
            u32 a = R(rd), b = R(rm), r;
            switch ((op >> 6) & 15) {
            case 0x0: r = a & b; R(rd) = r; SET_NZ(r); return;
            case 0x1: r = a ^ b; R(rd) = r; SET_NZ(r); return;
            case 0x2: r = lsl_c(a, b & 0xFF, 1); R(rd) = r; SET_NZ(r); return;
            case 0x3: r = lsr_c(a, b & 0xFF, 1); R(rd) = r; SET_NZ(r); return;
            case 0x4: r = asr_c(a, b & 0xFF, 1); R(rd) = r; SET_NZ(r); return;
            case 0x5: R(rd) = adc_f(a, b); return;
            case 0x6: R(rd) = sbc_f(a, b); return;
            case 0x7: r = ror_c(a, b & 0xFF, 1); R(rd) = r; SET_NZ(r); return;
            case 0x8: SET_NZ(a & b); return;
            case 0x9: R(rd) = sub_f(0, b); return;
            case 0xA: sub_f(a, b); return;
            case 0xB: add_f(a, b); return;
            case 0xC: r = a | b; R(rd) = r; SET_NZ(r); return;
            case 0xD: r = a * b; R(rd) = r; SET_NZ(r); return;
            case 0xE: r = a & ~b; R(rd) = r; SET_NZ(r); return;
            default: r = ~b; R(rd) = r; SET_NZ(r); return;
            }
        } else {                                              /* hi registers, bx, blx */
            u32 rd = (op & 7) | ((op >> 4) & 8), rm = (op >> 3) & 15;
            u32 b = rm == 15 ? pc4 : R(rm);
            switch ((op >> 8) & 3) {
            case 0:
                if (rd == 15) {
                    jump(x, (pc4 + b) | 1, J_B);           /* add pc, rm: jump table */
                } else {
                    R(rd) = (rd == 15 ? pc4 : R(rd)) + b;
                }
                return;
            case 1: sub_f(rd == 15 ? pc4 : R(rd), b); return;
            case 2:
                if (rd == 15) {
                    jump(x, b | 1, 0);
                } else {
                    R(rd) = b;
                }
                return;
            default:
                if (op & 0x80) {                              /* blx rm */
                    LR = (at + 2) | 1;
                    jump(x, b, J_CALL);
                } else {
                    jump(x, b, rm == 14 ? J_RET : J_REG);
                }
                return;
            }
        }
    case 0x09:                                                /* ldr rd, [pc, #imm] */
        R((op >> 8) & 7) = rd32((pc4 & ~3u) + (op & 0xFF) * 4);
        return;
    case 0x0A: case 0x0B: {                                   /* register offset */
        u32 rd = op & 7, a = R((op >> 3) & 7) + R((op >> 6) & 7);
        switch ((op >> 9) & 7) {
        case 0: wr32(a, R(rd)); return;
        case 1: wr16(a, R(rd)); return;
        case 2: wr8(a, R(rd)); return;
        case 3: R(rd) = (u32)rds8(a); return;
        case 4: R(rd) = rd32r(a); return;
        case 5: R(rd) = rd16(a); return;
        case 6: R(rd) = rd8(a); return;
        default: R(rd) = (u32)rds16(a); return;
        }
    }
    case 0x0C: wr32(R((op >> 3) & 7) + ((op >> 6) & 31) * 4, R(op & 7)); return;
    case 0x0D: R(op & 7) = rd32r(R((op >> 3) & 7) + ((op >> 6) & 31) * 4); return;
    case 0x0E: wr8(R((op >> 3) & 7) + ((op >> 6) & 31), R(op & 7)); return;
    case 0x0F: R(op & 7) = rd8(R((op >> 3) & 7) + ((op >> 6) & 31)); return;
    case 0x10: wr16(R((op >> 3) & 7) + ((op >> 6) & 31) * 2, R(op & 7)); return;
    case 0x11: R(op & 7) = rd16(R((op >> 3) & 7) + ((op >> 6) & 31) * 2); return;
    case 0x12: wr32(SP + (op & 0xFF) * 4, R((op >> 8) & 7)); return;
    case 0x13: R((op >> 8) & 7) = rd32r(SP + (op & 0xFF) * 4); return;
    case 0x14: R((op >> 8) & 7) = (pc4 & ~3u) + (op & 0xFF) * 4; return;
    case 0x15: R((op >> 8) & 7) = SP + (op & 0xFF) * 4; return;
    case 0x16: case 0x17:
        if ((op & 0xFF00) == 0xB000) {                        /* add/sub sp */
            u32 v = (op & 0x7F) * 4;
            SP = (op & 0x80) ? SP - v : SP + v;
            return;
        }
        if ((op & 0xF600) == 0xB400) {                        /* push / pop */
            u32 list = op & 0xFF;
            int r = (op >> 8) & 1;
            if (op & 0x0800) {
                u32 a = SP;
                for (int i = 0; i < 8; i++) {
                    if (list & (1u << i)) {
                        R(i) = rd32(a);
                        a += 4;
                    }
                }
                if (r) {
                    u32 v = rd32(a);
                    a += 4;
                    SP = a;
                    jump(x, v, J_RET);                           /* ARMv5: interworking */
                    return;
                }
                SP = a;
            } else {
                u32 n = (u32)__builtin_popcount(list) + (u32)r;
                u32 a = SP - 4 * n;
                SP = a;
                for (int i = 0; i < 8; i++) {
                    if (list & (1u << i)) {
                        wr32(a, R(i));
                        a += 4;
                    }
                }
                if (r) {
                    wr32(a, LR);
                }
            }
            return;
        }
        if ((op & 0xFF00) == 0xBE00) {                        /* bkpt */
            rt_fatal("interp: bkpt at 0x%08X", at);
        }
        break;
    case 0x18: case 0x19: {                                   /* stmia / ldmia */
        u32 rn = (op >> 8) & 7, list = op & 0xFF, a = R(rn);
        if (op & 0x0800) {
            for (int i = 0; i < 8; i++) {
                if (list & (1u << i)) {
                    R(i) = rd32(a);
                    a += 4;
                }
            }
            if (!(list & (1u << rn))) {
                R(rn) = a;
            }
        } else {
            for (int i = 0; i < 8; i++) {
                if (list & (1u << i)) {
                    wr32(a, R(i));
                    a += 4;
                }
            }
            R(rn) = a;
        }
        return;
    }
    case 0x1A: case 0x1B: {                                   /* conditional branch, swi */
        u32 c = (op >> 8) & 15;
        if (c == 0xF) {
            swi_call(op & 0xFF);
            return;
        }
        if (c == 0xE) {
            break;
        }
        if (cond_ok(c)) {
            jump(x, (pc4 + (u32)((s32)(s8)(op & 0xFF) * 2)) | 1, J_B);
        }
        return;
    }
    case 0x1C:                                                /* b */
        jump(x, (pc4 + (u32)(((s32)(op << 21)) >> 20)) | 1, J_B);
        return;
    case 0x1E: {                                              /* bl / blx prefix + suffix */
        u32 op2 = rd16(at + 2);
        s32 hi = ((s32)(op << 21)) >> 9;
        u32 base = pc4 + (u32)hi;
        x->pc = at + 4;
        if ((op2 & 0xF800) == 0xF800) {                       /* bl */
            LR = (at + 4) | 1;
            jump(x, (base + (op2 & 0x7FF) * 2) | 1, J_CALL);
            return;
        }
        if ((op2 & 0xF800) == 0xE800) {                       /* blx */
            LR = (at + 4) | 1;
            jump(x, (base + (op2 & 0x7FF) * 2) & ~3u, J_CALL);
            return;
        }
        break;
    }
    case 0x1D: case 0x1F:
        /* a lone suffix: the prefix was executed as its own instruction
         * (lr = target high part) */
        if ((op & 0xF800) == 0xF800) {
            u32 tgt = LR + (op & 0x7FF) * 2;
            LR = (at + 2) | 1;
            jump(x, tgt | 1, J_CALL);
            return;
        }
        break;
    }
    rt_fatal("interp: Thumb 0x%04X at 0x%08X", op, at);
}

static void run(u32 addr, u32 ret, u32 rsp) {
    Ix x;
    x.thumb = addr & 1;
    x.pc = addr & ~1u;
    x.ret = ret;
    x.rsp = rsp;
    x.ncalls = 0;
    if ((addr & ~1u) == (ret & ~1u)) {
        return;                       /* a jump straight to the return address */
    }
    x.done = 0;
    log_enter(addr);
    /* the start may itself be replaced or translated */
    u32 next;
    if (interp_hook(addr, &next)) {
        if ((ret & ~1u) == (next & ~1u)) {
            return;
        }
        x.thumb = next & 1;
        x.pc = next & ~1u;
    }
    while (!x.done) {
        gInterpCount++;
        if (gITrace) {
            u32 *e = gIRing[gIPos++ % ITRACE_N];
            e[0] = x.pc | (u32)x.thumb; e[1] = R(0); e[2] = R(1); e[3] = R(2); e[4] = R(3);
            e[5] = R(4); e[6] = R(13); e[7] = LR;
        }
        if (x.thumb) {
            thumb_step(&x);
        } else {
            arm_step(&x);
        }
    }
}

/* call_addr of an address without translation: a call, back to lr */
void interp_call(u32 addr) {
    run(addr, LR, SP);
}

/* the whole game from its entry point (PBW_INTERPALL): no frame to leave */
void interp_boot(u32 addr) {
    run(addr, LR, 0);
}

/* a translated function goes on in raw bytes; ret: its own return address */
void interp_goto(u32 addr, u32 ret, u32 rsp) {
    run(addr, ret, rsp);
}
