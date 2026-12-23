#!/usr/bin/env python3
"""Static mockup of the instrument's screen: an amber text grid in Terminus.
Run on the Pi. Saves a PNG and, with --show, puts it on the screen.
    python3 mockup.py mockup.png [--show]"""
import gzip
import struct
import sys
import zlib

W, H = 800, 1280
FONT = "/usr/share/consolefonts/Uni2-Terminus{}28x14.psf.gz"

BACK = (10, 6, 0)
DIM = (140, 88, 0)        # muted, unset, labels
AMBER = (232, 150, 0)     # normal text
BRIGHT = (255, 200, 80)   # what you are working on


def load(path):
    data = gzip.open(path).read()
    _, _, header, _, count, size, height, width = struct.unpack("<8I", data[:32])
    table = data[header + count * size:].split(b"\xff")
    glyphs = {}
    for i in range(count):
        raw = data[header + i * size:header + (i + 1) * size]
        for char in table[i].split(b"\xfe")[0].decode("utf8", "ignore"):
            glyphs[char] = raw
    return glyphs, width, height


regular, CW, CH = load(FONT.format(""))
bold, _, _ = load(FONT.format("Bold"))
COLS, ROWS = W // CW, H // CH
OX, OY = (W - COLS * CW) // 2, (H - ROWS * CH) // 2
image = bytearray(bytes(BACK) * (W * H))


def text(col, row, string, colour=AMBER, font=regular, inverse=False):
    """Draw a string at a grid position. Fails if it does not fit."""
    assert 0 <= col and col + len(string) <= COLS and 0 <= row < ROWS, string
    ink, paper = (BACK, colour) if inverse else (colour, BACK)
    step = (CW + 7) // 8
    for i, char in enumerate(string):
        raw = font[char]
        for y in range(CH):
            bits = int.from_bytes(raw[y * step:(y + 1) * step], "big") >> (step * 8 - CW)
            line = b"".join(bytes(ink if bits >> (CW - 1 - x) & 1 else paper) for x in range(CW))
            start = ((OY + row * CH + y) * W + OX + (col + i) * CW) * 3
            image[start:start + len(line)] = line


LEFT, RIGHT = 2, COLS - 2

# Status
text(LEFT, 1, "slop2", BRIGHT, bold)
status = "0.56 cps   cpu 12%"
text(RIGHT - len(status), 1, status, DIM)

# Patterns: a dot marks what is playing, dim text is muted.
patterns = [
    ("d1", "on", ['$ sound "bd*2 [~ cp]"', "# room 0.2"]),
    ("d2", "on", ['$ fast 2 $ sound "hh*8"', "# gain 0.8"]),
    ("d3", "edit", ['$ n "0 .. 7" # sound "arpy"', "# cutoff 1200", "# room 0.3"]),
    ("d4", "muted", ["$ jux rev $ chop 8", '$ sound "breaks125*2"']),
]
row = 5
for name, state, lines in patterns:
    colour = {"on": AMBER, "edit": BRIGHT, "muted": DIM}[state]
    if state != "muted":
        text(LEFT, row, "●", colour)
    text(LEFT + 2, row, name, colour, bold)
    for line in lines:
        text(LEFT + 5, row, line, colour)
        if line == "# cutoff 1200":
            text(LEFT + 5 + len(line), row, " ", BRIGHT, inverse=True)   # cursor
        row += 1
    row += 1

# Knobs: act on the pattern being edited. Unset ones stay dim.
top = ROWS - 11
text(LEFT, top, "d3 ", BRIGHT, bold)
text(LEFT + 3, top, "─" * (RIGHT - LEFT - 3), DIM)
knobs = [
    ("cutoff", "1200", 0.55), ("res", None, 0), ("room", "0.3", 0.3), ("size", None, 0),
    ("gain", None, 0), ("pan", None, 0), ("speed", None, 0), ("delay", None, 0),
]
BAR, STEP = 11, 14
for i, (label, value, amount) in enumerate(knobs):
    col, line = LEFT + (i % 4) * STEP, top + 2 + (i // 4) * 4
    text(col, line, label, AMBER if value else DIM)
    if value:
        text(col + BAR - len(value), line, value, BRIGHT)
    filled = round(amount * BAR)
    text(col, line + 1, "─" * BAR, DIM)
    text(col, line + 1, "━" * filled, BRIGHT)


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


rows = b"".join(b"\0" + image[y * W * 3:(y + 1) * W * 3] for y in range(H))
with open(sys.argv[1], "wb") as f:
    f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">2I5B", W, H, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))

if "--show" in sys.argv:
    frame = bytearray(W * H * 4)
    frame[0::4], frame[1::4], frame[2::4] = image[2::3], image[1::3], image[0::3]
    with open("/dev/fb0", "r+b", buffering=0) as fb:
        fb.write(frame)
