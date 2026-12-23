#!/usr/bin/env python3
"""Fill the screen with a test image: an A and a B, each upright in one of the
two landscape positions. Needs the video group, not root."""
import struct

FB = "/sys/class/graphics/fb0/"
W, H = map(int, open(FB + "virtual_size").read().split(","))
BPP = int(open(FB + "bits_per_pixel").read()) // 8
STRIDE = int(open(FB + "stride").read())
GLYPHS = {
    "A": ["01110", "10001", "10001", "11111", "10001", "10001", "10001"],
    "B": ["11110", "10001", "10001", "11110", "10001", "10001", "11110"],
}


def pixel(r, g, b):
    if BPP == 2:
        return struct.pack("<H", (r >> 3) << 11 | (g >> 2) << 5 | b >> 3)
    return bytes((b, g, r, 255))


def rect(x0, y0, x1, y1, colour):
    row = pixel(*colour) * (x1 - x0)
    for y in range(y0, y1):
        start = y * STRIDE + x0 * BPP
        image[start:start + len(row)] = row


def glyph(char, top_is_left, colour, cell=40):
    # Landscape position (u, v) of the letter, centred in its half.
    u0, v0 = (H - 5 * cell) // 2, 60
    for r, line in enumerate(GLYPHS[char]):
        for c, on in enumerate(line):
            if on == "0":
                continue
            u, v = u0 + c * cell, v0 + r * cell
            if top_is_left:
                rect(v, H - u - cell, v + cell, H - u, colour)
            else:
                rect(W - v - cell, u, W - v, u + cell, colour)


image = bytearray(STRIDE * H)
rect(0, 0, W // 2, H, (20, 60, 160))
rect(W // 2, 0, W, H, (190, 70, 20))
glyph("A", True, (255, 255, 255))
glyph("B", False, (255, 255, 255))
with open("/dev/fb0", "r+b", buffering=0) as fb:
    fb.write(image)
print(f"{W}x{H}, {BPP * 8} bits per pixel")
