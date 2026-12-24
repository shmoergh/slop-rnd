#!/usr/bin/env bash
# Stop the UI, SuperDirt and JACK, and wait until they are really gone.
for s in ui superdirt; do tmux kill-session -t "$s" 2>/dev/null; done
pkill -x scsynth
sleep 1
pkill -x jackd
for _ in $(seq 50); do
  pgrep -x "jackd|scsynth|sclang" >/dev/null || exit 0
  sleep 0.2
done
echo "Still running:" >&2
pgrep -a -x "jackd|scsynth|sclang" >&2
exit 1
