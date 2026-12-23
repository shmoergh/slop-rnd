#!/usr/bin/env bash
# Start JACK and SuperDirt in tmux sessions "jack" and "superdirt".
#   ./start-audio.sh            no hardware (JACK dummy driver)
#   ./start-audio.sh hw:NAME    an ALSA device, see "aplay -l"
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
dev=${1:-dummy}
rate=${RATE:-48000} frames=${FRAMES:-256}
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

tmux new-session -d -s jack "jackd -R -P 80 $driver > $HOME/logs/jack.log 2>&1"
sleep 2
tmux new-session -d -s superdirt \
  "QT_QPA_PLATFORM=offscreen sclang $here/superdirt.scd > $HOME/logs/superdirt.log 2>&1"
