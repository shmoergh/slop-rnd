#!/usr/bin/env bash
# Start JACK, the SuperCollider server and SuperDirt in tmux sessions "jack",
# "scsynth" and "superdirt", all at the same time as far as possible.
#   ./start-audio.sh            no hardware (JACK dummy driver)
#   ./start-audio.sh hw:NAME    an ALSA device, see "aplay -l"
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
dev=${1:-dummy}
rate=${RATE:-48000} frames=${FRAMES:-128}
mkdir -p "$HOME/logs"

if pgrep -x jackd >/dev/null; then
  echo "JACK is already running. Run stop.sh first." >&2
  exit 1
fi

if [[ $dev == dummy ]]; then
  driver="-d dummy -r $rate -p $frames"
else
  driver="-d alsa -P $dev -r $rate -p $frames -n 3"
fi

rm -f /tmp/superdirt-ready
# The slowest part, and it waits for the server by itself.
tmux new-session -d -s superdirt \
  "PRELOAD=${PRELOAD:-0} QT_QPA_PLATFORM=offscreen sclang $here/superdirt.scd > $HOME/logs/superdirt.log 2>&1"

# At power-on the sound card may not be there yet.
if [[ $dev == hw:* ]]; then
  for _ in $(seq 500); do
    amixer -c "${dev#hw:}" info >/dev/null 2>&1 && break
    sleep 0.02
  done
fi
# This socket appears once JACK accepts programs. One left by a crash would lie.
socket=/dev/shm/jack_default_$(id -u)_0
rm -f "$socket"
# Claiming the card over D-Bus fails without a login session, as at boot.
# Each line gets the time, to see what else was going on at a dropout (XRun).
tmux new-session -d -s jack "JACK_NO_AUDIO_RESERVATION=1 jackd -R -P 80 $driver 2>&1 |
  while IFS= read -r line; do printf '%(%F %T)T %s\n' -1 \"\$line\"; done > $HOME/logs/jack.log"
for _ in $(seq 250); do
  [[ -S $socket ]] && break
  sleep 0.02
done
# Keep the options in step with superdirt.scd. Without the default outputs it
# would not be connected to the speakers, and without JACK_NO_START_SERVER it
# could start a second JACK with the wrong settings. -L locks its memory in place,
# see 09-steady-memory.sh.
tmux new-session -d -s scsynth "JACK_NO_START_SERVER=1 SC_JACK_DEFAULT_OUTPUTS=system scsynth -u 57110 -a 1022 -i 0 -o 2 \
  -b 262144 -n 32768 -m 262144 -w 128 -R 0 -C 1 -l 1 -L > $HOME/logs/scsynth.log 2>&1"
