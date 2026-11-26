#!/usr/bin/env python3
"""Where each function of the pokeblack disassembly really is in White.

The disassembly names its labels after their Black addresses; its
"#ifdef WHITE" blocks change the size of a few functions (and every overlay
starts 0x20 later), so in White the code after them is shifted. For each
module (static ARM9, each overlay) this decompresses the Black and White
images and finds every function of Black (its first bytes, relative branches
masked) in White near its Black address.

    python tools/recomp/waddr.py <Black ROM> <White ROM> ../pokeblack build/waddr.json

Output: {"<asm file id>": {"FUN_...": white address, ...}, "main": {...all
static-module functions...}, "_bss": [start, end, delta]}. recomp.py
--version white --addr-map build/waddr.json starts each function there.
"""
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import recomp  # noqa: E402
import sigmatch  # noqa: E402
import w2addr  # noqa: E402


def r32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def module(rom, ov):
    """(base, image, function to turn an address into an image offset)"""
    if ov < 0:
        return rom.a9ram, rom.main, lambda a: sigmatch.ram_off(rom, a)
    base, img = rom.ov[ov]
    return base, img, lambda a, base=base: a - base


def main():
    bpath, wpath, repo, out = sys.argv[1:5]
    B, W = w2addr.Rom(bpath), w2addr.Rom(wpath)
    result, report = {"main": {}}, []
    objs = recomp.load_lsf(repo)
    objs.insert(0, ("secure", os.path.join(repo, "lib", "syscall", "asm", "_secure_IRBO.s"), -1))
    objs.insert(1, ("crt0", os.path.join(repo, "asm", "crt0.s"), -1))
    recomp.DEFINES.clear()
    recomp.DEFINES.add("BLACK")
    delta_of = {}                    # module -> last delta (functions are in address order per file)
    for fid, path, ov in objs:
        bbase, bimg, boff = module(B, ov)
        wbase, wimg, woff = module(W, ov)
        funcs = [f for f in recomp.parse_file(path) if f["addr"] is not None]
        addrs, missing = {}, []
        delta = delta_of.get(ov, wbase - bbase)
        for f in funcs:
            if f["addr"] < 0x02000000:
                addrs[f["name"]] = f["addr"]   # ITCM: identical in every ROM
                continue
            a = boff(f["addr"])
            found = None
            if 0 <= a < len(bimg):
                ln = 0
                for it in f["items"]:
                    if it[0] in ("data", "rawstart") and not (it[0] == "data" and it[1].startswith((".balign", ".align"))):
                        break
                    if it[0] == "insn":
                        ln += it[1].size
                    if ln >= 32:
                        break
                ln = min(ln, 32, len(bimg) - a)
                if ln < 8:                        # raw function start: its own first bytes
                    ln = min(16, len(bimg) - a)
                key = bimg[a:a + ln]
                care = [True] * ln
                if f["thumb"]:
                    for o in range(0, ln - 3, 2):
                        h1, h2 = key[o] | key[o + 1] << 8, key[o + 2] | key[o + 3] << 8
                        if (h1 & 0xF800) == 0xF000 and (h2 & 0xE800) == 0xE800:
                            care[o:o + 4] = [False] * 4
                        if (h1 & 0xF800) == 0x4800:   # ldr rX, [pc, #n]: the pool may move
                            care[o] = False
                else:
                    for o in range(0, ln - 3, 4):
                        w = r32(key, o)
                        if (w & 0x0E000000) == 0x0A000000:
                            care[o:o + 4] = [False] * 4
                        if (w & 0x0F7F0000) == 0x051F0000:   # ldr rX, [pc, #n]
                            care[o] = care[o + 1] = False
                idx = [i for i in range(ln) if care[i]]
                if len(idx) >= 2:
                    # d: shift of the offset in the module image (delta - base change)
                    want = delta - (wbase - bbase)
                    for d in sorted(range(-0x200, 0x201, 2), key=lambda x: (abs(x - want), abs(x))):
                        o = a + d
                        if 0 <= o and o + ln <= len(wimg) and all(wimg[o + i] == key[i] for i in idx):
                            waddr_ = sigmatch.image_addr(W, o) if ov < 0 else wbase + o
                            found = waddr_ - f["addr"]
                            break
            if found is None:
                missing.append(f["name"])
                found = delta
            delta = found
            addrs[f["name"]] = f["addr"] + found
        delta_of[ov] = delta
        result[fid] = addrs
        if ov < 0:
            result["main"].update(addrs)
        moved = sum(1 for f in funcs if addrs.get(f["name"], f["addr"]) != f["addr"])
        if moved or missing:
            report.append(f"{fid} (ov {ov}): {len(funcs)} functions, {moved} moved, "
                          f"{len(missing)} inferred {missing[:3]}")
    result["_bss"] = [B.bss[0], B.bss[1], W.bss[0] - B.bss[0]]
    report.append(f"static bss {B.bss[0]:08X}-{B.bss[1]:08X} -> {W.bss[0]:08X}-{W.bss[1]:08X}")
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    json.dump(result, open(out, "w"), indent=0)
    print("\n".join(report))


if __name__ == "__main__":
    main()
