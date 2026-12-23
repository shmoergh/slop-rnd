#!/usr/bin/env python3
"""Touch test: tap the five squares, which turn green, then draw with several
fingers. Runs for 15 minutes and logs to ~/logs/touch.log. Needs the video and
input groups, not root."""
import fcntl
import glob
import os
import select
import struct
import time

FB = "/sys/class/graphics/fb0/"
W, H = map(int, open(FB + "virtual_size").read().split(","))
STRIDE = int(open(FB + "stride").read())
assert open(FB + "bits_per_pixel").read().strip() == "32"

SLOT, POS_X, POS_Y, TRACKING = 0x2F, 0x35, 0x36, 0x39
EV_SYN, EV_ABS = 0, 3
EVENT = struct.Struct("llHHi")
DIGITS = {
    1: ["00100", "01100", "00100", "00100", "01110"],
    2: ["11110", "00001", "01110", "10000", "11111"],
    3: ["11110", "00001", "01110", "00001", "11110"],
    4: ["10010", "10010", "11111", "00010", "00010"],
    5: ["11111", "10000", "11110", "00001", "11110"],
}
FINGERS = [(255, 255, 255), (255, 210, 0), (0, 200, 255), (255, 90, 90), (190, 120, 255),
           (120, 255, 120), (255, 150, 220), (255, 160, 60), (150, 180, 255), (200, 200, 120)]
SIZE = 140
TARGETS = {1: (0, 0), 2: (W - SIZE, 0), 3: ((W - SIZE) // 2, (H - SIZE) // 2),
           4: (0, H - SIZE), 5: (W - SIZE, H - SIZE)}

fb = open("/dev/fb0", "r+b", buffering=0)
log = open(os.path.expanduser("~/logs/touch.log"), "w", buffering=1)


def rect(x0, y0, x1, y1, colour):
    x0, y0, x1, y1 = max(0, x0), max(0, y0), min(W, x1), min(H, y1)
    if x0 >= x1:
        return
    row = bytes((colour[2], colour[1], colour[0], 255)) * (x1 - x0)
    for y in range(y0, y1):
        fb.seek(y * STRIDE + x0 * 4)
        fb.write(row)


def target(number, colour):
    x, y = TARGETS[number]
    rect(x, y, x + SIZE, y + SIZE, colour)
    for r, line in enumerate(DIGITS[number]):
        for c, on in enumerate(line):
            if on == "1":
                rect(x + 30 + c * 16, y + 30 + r * 16, x + 46 + c * 16, y + 46 + r * 16, (255, 255, 255))


def find_touch():
    for path in glob.glob("/sys/class/input/event*/device/name"):
        if "Goodix" in open(path).read():
            return "/dev/input/" + path.split("/")[4]
    raise SystemExit("No touchscreen found")


def axis_max(fd, axis):
    data = fcntl.ioctl(fd, 0x80184540 + axis, bytes(24))    # EVIOCGABS
    return struct.unpack("6i", data)[2]


touch = os.open(find_touch(), os.O_RDONLY | os.O_NONBLOCK)
max_x, max_y = axis_max(touch, POS_X), axis_max(touch, POS_Y)
log.write(f"screen {W}x{H} touch range {max_x}x{max_y}\n")

rect(0, 0, W, H, (15, 20, 30))
for n in TARGETS:
    target(n, (30, 70, 160))

slot, points, hit, most = 0, {}, set(), 0
end = time.time() + 900
while time.time() < end:
    if not select.select([touch], [], [], 1)[0]:
        continue
    data = os.read(touch, EVENT.size * 64)
    for _, _, kind, code, value in EVENT.iter_unpack(data):
        if kind == EV_ABS and code == SLOT:
            slot = value
        elif kind == EV_ABS and code == TRACKING:
            if value < 0:
                points.pop(slot, None)
            else:
                points[slot] = [None, None, True]
        elif kind == EV_ABS and code in (POS_X, POS_Y):
            points.setdefault(slot, [None, None, True])[code - POS_X] = value
        elif kind == EV_SYN:
            if len(points) > most:
                most = len(points)
                log.write(f"fingers at once: {most}\n")
            for s, point in points.items():
                if None in point[:2]:
                    continue
                x, y = point[0] * W // (max_x + 1), point[1] * H // (max_y + 1)
                if point[2]:
                    point[2] = False
                    log.write(f"tap at {x},{y}\n")
                    for n, (tx, ty) in TARGETS.items():
                        if tx <= x < tx + SIZE and ty <= y < ty + SIZE and n not in hit:
                            hit.add(n)
                            target(n, (30, 150, 70))
                            log.write(f"target {n} hit\n")
                rect(x - 7, y - 7, x + 7, y + 7, FINGERS[s % len(FINGERS)])
log.write("ended\n")
