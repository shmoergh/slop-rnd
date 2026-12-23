#!/usr/bin/env python3
"""Simulate a finger, for testing: fake-touch.py X,Y [X,Y ...]
One point is a tap, more are a drag. Needs the input group."""
import glob
import struct
import sys
import time

path = next("/dev/input/" + p.split("/")[4] for p in glob.glob("/sys/class/input/event*/device/name")
            if "ouch" in open(p).read())
dev = open(path, "wb", buffering=0)


def emit(*events):
    for kind, code, value in events + ((0, 0, 0),):
        dev.write(struct.pack("llHHi", 0, 0, kind, code, value))


points = [tuple(map(int, a.split(","))) for a in sys.argv[1:]]
emit((3, 0, points[0][0]), (3, 1, points[0][1]), (1, 330, 1))
for (x0, y0), (x1, y1) in zip(points, points[1:]):
    for i in range(1, 21):
        emit((3, 0, x0 + (x1 - x0) * i // 20), (3, 1, y0 + (y1 - y0) * i // 20))
        time.sleep(0.02)
time.sleep(0.05)
emit((1, 330, 0))
