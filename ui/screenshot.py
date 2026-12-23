#!/usr/bin/env python3
"""Save what is on the Pi's screen: screenshot.py FILE.png"""
import struct
import sys
import zlib

FB = "/sys/class/graphics/fb0/"
W, H = map(int, open(FB + "virtual_size").read().split(","))
STRIDE = int(open(FB + "stride").read())
raw = open("/dev/fb0", "rb").read(STRIDE * H)
rows = []
for y in range(H):
    line = raw[y * STRIDE:y * STRIDE + W * 4]
    rgb = bytearray(W * 3)
    rgb[0::3], rgb[1::3], rgb[2::3] = line[2::4], line[1::4], line[0::4]
    rows.append(b"\0" + rgb)


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


with open(sys.argv[1], "wb") as f:
    f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">2I5B", W, H, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(b"".join(rows))) + chunk(b"IEND", b""))
