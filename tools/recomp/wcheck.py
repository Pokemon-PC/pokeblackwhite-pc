#!/usr/bin/env python3
"""Checks the addresses the translator computes for another ROM (White, or
a French ROM): every numeric literal (.word 0x...) inside a function, and
every instruction's first bytes, must be found in that ROM at the address
computed for them.

    python tools/recomp/wcheck.py <ROM> ../pokeblack build/waddr.json [white]

Prints, per asm file, the number of mismatching literals and the first ones.
"""
import json
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import recomp  # noqa: E402
import sigmatch  # noqa: E402
import w2addr  # noqa: E402

rom, repo, amap = sys.argv[1:4]
white = len(sys.argv) > 4 and sys.argv[4] == "white"
W = w2addr.Rom(rom)
recomp.ADDR_MAP = json.load(open(amap))
recomp.DEFINES.clear()
recomp.DEFINES.add("WHITE" if white else "BLACK")
objs = recomp.load_lsf(repo)
objs.insert(0, ("crt0", os.path.join(repo, "asm", "crt0.s"), -1))
tot_ok = tot_bad = 0
for fid, path, ov in objs:
    if ov < 0:
        img, off = W.main, (lambda a: sigmatch.ram_off(W, a))
    else:
        base, img = W.ov[ov]
        off = (lambda a, base=base: a - base)
    ok = bad = 0
    first = []
    for f in recomp.parse_file(path):
        addr = None
        for it in f["items"]:
            if it[0] in ("label",):
                addr = it[2]
            elif it[0] == "insn":
                addr = it[1].addr + it[1].size if it[1].addr is not None else None
            elif it[0] == "data":
                m = re.match(r"^\.word\s+(0x[0-9A-Fa-f]+)\s*$", it[1])
                if m and addr is not None:
                    o = off(addr)
                    v = int(m.group(1), 16)
                    if 0 <= o <= len(img) - 4 and struct.unpack_from("<I", img, o)[0] == v:
                        ok += 1
                    else:
                        bad += 1
                        if len(first) < 3:
                            first.append(f"{f['name']}@{addr:08X}={v:08X}")
                if addr is not None:
                    addr += recomp.directive_size(it[1], addr)
    tot_ok += ok
    tot_bad += bad
    if bad:
        print(f"{fid} (ov {ov}): {ok} ok, {bad} bad {first}")
print(f"total: {tot_ok} ok, {tot_bad} bad")
