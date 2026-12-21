#!/usr/bin/env python3
"""Placeholder icon until the user picks a cover option.
Blue field + gold ring, drawn programmatically, no game art.
Usage: make_icon.py OUT.png SIZE"""
import sys, struct, zlib, math
out, size = sys.argv[1], int(sys.argv[2])
rows = []
for y in range(size):
    row = bytearray()
    for x in range(size):
        dx, dy = x - size/2, y - size/2
        d = math.hypot(dx, dy)
        if size*0.30 < d < size*0.40:
            r, g, b = 255, 200, 40      # gold ring
        elif d <= size*0.30:
            r, g, b = 20, 60, 200       # blue center
        else:
            r, g, b = 8, 16, 64
        row += bytes([r, g, b, 255])
    rows.append(b"\x00" + bytes(row))
raw = b"".join(rows)
def chunk(tag, data):
    c = struct.pack(">I", len(data)) + tag + data
    return c + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)
png = b"\x89PNG\r\n\x1a\n"
png += chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0))
png += chunk(b"IDAT", zlib.compress(raw))
png += chunk(b"IEND", b"")
open(out, "wb").write(png)
print(out, size)
