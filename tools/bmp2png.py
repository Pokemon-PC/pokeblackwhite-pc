#!/usr/bin/env python3
"""Screenshots (24/32-bit BMP) -> PNG, no dependency: tools/bmp2png.py a.bmp [b.bmp ...]
Prints the number of distinct colours of each image (1 = blank)."""
import struct
import sys
import zlib


def convert(path):
    d = open(path, "rb").read()
    off, = struct.unpack_from("<I", d, 10)
    w, h, _, bpp = struct.unpack_from("<iiHH", d, 18)
    bot = h > 0
    h = abs(h)
    stride = (w * bpp // 8 + 3) & ~3
    rows, colors = [], set()
    for y in range(h):
        sy = h - 1 - y if bot else y
        r = d[off + sy * stride: off + sy * stride + w * bpp // 8]
        px = bytearray()
        for x in range(w):
            b, g, rr = r[x * bpp // 8: x * bpp // 8 + 3]
            px += bytes((rr, g, b))
            colors.add((rr, g, b))
        rows.append(b"\0" + bytes(px))
    raw = zlib.compress(b"".join(rows))

    def chunk(t, c):
        return struct.pack(">I", len(c)) + t + c + struct.pack(">I", zlib.crc32(t + c) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) \
        + chunk(b"IDAT", raw) + chunk(b"IEND", b"")
    out = path[:-4] + ".png"
    open(out, "wb").write(png)
    print(out, len(colors))


for p in sys.argv[1:]:
    convert(p)
