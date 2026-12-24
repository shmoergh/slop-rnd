#!/usr/bin/env bash
# List the files that SuperCollider reads while starting, for
# start-all.sh to read in one go at power-on. Run it again after updating them;
# an old list only makes the start slower. Safe while the instrument is running.
set -euo pipefail
cd "$(dirname "$0")"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
trace() { { timeout 40 strace -f -qq -e trace=openat,execve -o "$work/$1" "${@:2}" || true; } >/dev/null 2>&1; }

echo '0.exit' > "$work/exit.scd"
QT_QPA_PLATFORM=offscreen trace 1 sclang "$work/exit.scd"
JACK_NO_START_SERVER=1 JACK_DEFAULT_SERVER=none trace 2 scsynth -u 57199

mkdir -p "$HOME/.cache/slop2"
python3 - "$work" > "$HOME/.cache/slop2/readahead.txt" <<'P'
import os, re, sys
seen = set()
for n in "12":
    for line in open(f"{sys.argv[1]}/{n}", errors="replace"):
        m = re.search(r'"(/[^"]+)"', line)
        if not m or "ENOENT" in line:
            continue
        path = os.path.realpath(m[1])
        if path in seen or not os.path.isfile(path) or path.startswith(("/proc", "/sys", "/dev", "/tmp", "/run")):
            continue
        seen.add(path)
        # Of the biggest libraries only a little is used.
        if os.path.getsize(path) < 8e6:
            print(path)
P
echo "$(wc -l < "$HOME/.cache/slop2/readahead.txt") files, $(xargs -d '\n' cat < "$HOME/.cache/slop2/readahead.txt" | wc -c | awk '{print int($1/1e6)}') MB"
