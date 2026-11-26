#!/usr/bin/env python3
"""Finds functions of Black 2 in Black / White by byte signature.

The two games use the same SDK and much of the same engine; the Black 2
disassembly (nds197/pokeblack2) knows a few functions the runtime replaces or
calls (OS context, PXI, assertion, divisions...). For each one: its bytes in
the Black 2 ROM (relative branches and literal pool words masked), searched
in the ARM9 binary (and ITCM image) of the other ROM. The literal pool words
of both are printed side by side: that maps data addresses (thread info...).

    python tools/recomp/sigmatch.py <Black 2 ROM> <other ROM> <pokeblack2 repo> FUN_0207AB70 ...
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import recomp  # noqa: E402
import w2addr  # noqa: E402


def r32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def b2_functions(repo, files=("main", "itcm")):
    recomp.DEFINES.clear()
    recomp.DEFINES.add("BLACK2")
    out = {}
    for fid in files:
        fs = [f for f in recomp.parse_file(os.path.join(repo, "asm", fid + ".s")) if f["addr"] is not None]
        fs.sort(key=lambda f: f["addr"])
        for i, f in enumerate(fs):
            end = fs[i + 1]["addr"] if i + 1 < len(fs) else f["addr"] + 0x40
            code = 0
            for it in f["items"]:
                if it[0] == "insn" and it[1].addr is not None:
                    code = max(code, it[1].addr + it[1].size - f["addr"])
            out[f["name"]] = (f["addr"], end - f["addr"], code, f["thumb"], fid)
    return out


def autoloads(rom):
    """[(ram, offset in the decompressed main image, size)] of the ARM9 autoloads"""
    img = rom.main
    k = img.find(bytes.fromhex("2106c0dedec00621"))
    # module params: autoload list start, end, autoload data start (RAM addresses)
    lst, lend, data = r32(img, k - 0x1C), r32(img, k - 0x18), r32(img, k - 0x14)
    res, off = [], data - rom.a9ram
    for p in range(lst - rom.a9ram, lend - rom.a9ram, 16):     # ram, size, sinit, bss size
        ram, size = struct.unpack_from("<II", img, p)
        res.append((ram, off, size))
        off += size
    return res


def image_addr(rom, off):
    """RAM address of an offset of the decompressed main image (autoloads mapped)"""
    for ram, o, size in autoloads(rom):
        if o <= off < o + size:
            return ram + off - o
    return rom.a9ram + off


def ram_off(rom, addr):
    for ram, o, size in autoloads(rom):
        if ram <= addr < ram + size:
            return o + addr - ram
    return addr - rom.a9ram


def find(b2rom, other, info):
    addr, size, code, thumb, fid = info
    a = ram_off(b2rom, addr)
    key = b2rom.main[a:a + size]
    code = min(code, len(key))
    care = [True] * len(key)
    for o in range(code, len(key)):          # literal pool
        care[o] = False
    if thumb:
        for o in range(0, code - 3, 2):
            h1, h2 = key[o] | key[o + 1] << 8, key[o + 2] | key[o + 3] << 8
            if (h1 & 0xF800) == 0xF000 and (h2 & 0xE800) == 0xE800:
                care[o:o + 4] = [False] * 4
    else:
        for o in range(0, code - 3, 4):
            if (r32(key, o) & 0x0E000000) == 0x0A000000:
                care[o:o + 4] = [False] * 4
    idx = [i for i in range(len(key)) if care[i]]
    first = idx[0]
    hits = []
    img = other.main
    start = 0
    while True:
        p = img.find(key[first:first + 4], start)
        if p < 0:
            break
        start = p + 1
        o = p - first
        if o < 0 or o + len(key) > len(img) or (o & (1 if thumb else 3)):
            continue
        if all(img[o + i] == key[i] for i in idx):
            hits.append(o)
    return key, hits


def main():
    b2, oth, repo = sys.argv[1:4]
    names = sys.argv[4:]
    B, O = w2addr.Rom(b2), w2addr.Rom(oth)
    funcs = b2_functions(repo)
    for n in names:
        if n not in funcs:
            print(f"{n}: not in the Black 2 disassembly")
            continue
        info = funcs[n]
        key, hits = find(B, O, info)
        where = " ".join(f"0x{image_addr(O, h) | (1 if info[3] else 0):08X}" for h in hits) or "NOT FOUND"
        print(f"{n} (0x{info[0]:08X}, {info[1]} bytes, {'thumb' if info[3] else 'arm'}): {where}")
        if len(hits) == 1:
            h = hits[0]
            for o in range(info[2], info[1] - 3, 4):
                if (info[0] + o) & 3:
                    continue
                bw, ow = r32(key, o), r32(O.main, h + o)
                if bw != ow:
                    print(f"    pool +0x{o:X}: 0x{bw:08X} -> 0x{ow:08X}")


if __name__ == "__main__":
    main()
