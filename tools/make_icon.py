#!/usr/bin/env python3
"""Generate the app icon PNGs (no dependencies). Usage: make_icon.py [OUTDIR]

Blue disc with three candlesticks (up, down, up) on a dark panel.
"""
import math
import os
import struct
import sys
import zlib

SIZES = [86, 108, 128, 172]
NAME = "harbour-crypto-charts"


def png(path, w, h, rgba):
    raw = b"".join(b"\x00" + bytes(rgba[y * w * 4:(y + 1) * w * 4]) for y in range(h))

    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def box(u, v, x0, x1, y0, y1):
    return x0 <= u <= x1 and y0 <= v <= y1


BLUE = (33, 118, 210)
PANEL = (16, 28, 44)
UP = (38, 166, 154)
DOWN = (239, 83, 80)

# (x centre, wick top, body top, body bottom, wick bottom, colour)
CANDLES = [
    (0.33, 0.42, 0.47, 0.64, 0.70, UP),
    (0.50, 0.30, 0.36, 0.55, 0.62, DOWN),
    (0.67, 0.26, 0.31, 0.46, 0.54, UP),
]


def shade(u, v):
    if math.hypot(u - 0.5, v - 0.5) > 0.48:
        return (0, 0, 0), 0.0
    if not box(u, v, 0.22, 0.78, 0.22, 0.78):
        return BLUE, 1.0
    for xc, wt, bt, bb, wb, col in CANDLES:
        if box(u, v, xc - 0.055, xc + 0.055, bt, bb) or box(u, v, xc - 0.012, xc + 0.012, wt, wb):
            return col, 1.0
    return PANEL, 1.0


def render(size):
    ss = 4
    out = bytearray(size * size * 4)
    for y in range(size):
        for x in range(size):
            acc = [0.0, 0.0, 0.0]
            a_acc = 0.0
            for sy in range(ss):
                for sx in range(ss):
                    u = (x + (sx + 0.5) / ss) / size
                    v = (y + (sy + 0.5) / ss) / size
                    c, a = shade(u, v)
                    acc = [p + q * a for p, q in zip(acc, c)]
                    a_acc += a
            i = (y * size + x) * 4
            if a_acc > 0:
                out[i:i + 3] = bytes(int(min(255, c / a_acc)) for c in acc)
            out[i + 3] = int(255 * a_acc / (ss * ss))
    return out


def main():
    outdir = sys.argv[1] if len(sys.argv) > 1 else "icons"
    for s in SIZES:
        d = os.path.join(outdir, "%dx%d" % (s, s))
        os.makedirs(d, exist_ok=True)
        png(os.path.join(d, NAME + ".png"), s, s, render(s))


if __name__ == "__main__":
    main()
