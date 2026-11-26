#!/usr/bin/env python3
"""Builds a PBW_KEYS script from a compact spec (one step per word):

    FRAME:KEYS          press KEYS at FRAME for 6 frames
    FRAME:KEYS*N/GAP    press KEYS N times, every GAP frames
    FRAME:KEYS~HOLD     hold KEYS for HOLD frames
    +DELTA:...          FRAME relative to the end of the previous step

Keys: A B X Y L R S (start) E (select) U D < > (directions).
    python tools/keys.py tests/new_game.spec > tests/new_game.keys
Lines starting with # are comments."""
import sys


def build(spec):
    out, t = [], 0
    for word in spec.split():
        if word.startswith("#"):
            continue
        f, keys = word.split(":", 1)
        f = t + int(f[1:]) if f.startswith("+") else int(f)
        n, gap, hold = 1, 0, 6
        if "*" in keys:
            keys, rest = keys.split("*")
            n, gap = (int(v) for v in rest.split("/"))
        if "~" in keys:
            keys, hold = keys.split("~")
            hold = int(hold)
        for i in range(n):
            a = f + i * gap
            out.append(f"{a}:{keys}")
            out.append(f"{a + hold}:")
        t = f + (n - 1) * gap + hold
    return ",".join(out)


if __name__ == "__main__":
    text = open(sys.argv[1]).read()
    text = "\n".join(l.split("#")[0] for l in text.splitlines())
    print(build(text))
