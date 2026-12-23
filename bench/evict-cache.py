#!/usr/bin/env python3
"""Drop the stack's files from the disk cache, to imitate a first start after
power-on. Stop the stack first. Needs no root."""
import os

ROOTS = [
    "~/.local/share/SuperCollider", "~/.local/state/cabal", "/usr/share/SuperCollider",
    "/usr/lib/SuperCollider", "/usr/lib/ghc", "/usr/lib/aarch64-linux-gnu",
    "/usr/bin/sclang", "/usr/bin/scsynth", "/usr/bin/jackd",
]
for root in map(os.path.expanduser, ROOTS):
    paths = [root] if os.path.isfile(root) else (
        os.path.join(d, f) for d, _, files in os.walk(root) for f in files)
    for path in paths:
        try:
            fd = os.open(path, os.O_RDONLY)
        except OSError:
            continue
        os.posix_fadvise(fd, 0, 0, os.POSIX_FADV_DONTNEED)
        os.close(fd)
