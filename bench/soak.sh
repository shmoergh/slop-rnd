#!/usr/bin/env bash
# Dropout test: play a dense pattern with the output muted and log the state of
# the Pi every minute. Start everything first, then:
#   tmux new-session -d -s soak "bash soak.sh 60"     minutes, default 60
# Results go to ~/logs/soak.csv; the volume is restored at the end.
set -euo pipefail
cd "$(dirname "$0")"
minutes=${1:-60}
card=wm8960soundcard
out="$HOME/logs/soak.csv"

level() { amixer -c "$card" sget "$1" | sed -nE 's/.*Front Left: Playback ([0-9]+).*/\1/p'; }
speaker=$(level Speaker) headphone=$(level Headphone)
finish() {
  kill "$player" 2>/dev/null || true
  sleep 2
  amixer -q -c "$card" sset Speaker "$speaker"
  amixer -q -c "$card" sset Headphone "$headphone"
}
player=
trap finish EXIT
xruns() { grep -ci xrun "$HOME/logs/jack.log" || true; }

amixer -q -c "$card" sset Speaker 0
amixer -q -c "$card" sset Headphone 0

../ui/ui --play soak.slop $((minutes * 60 + 60)) > "$HOME/logs/soak-player.log" 2>&1 &
player=$!

start=$(xruns)
echo "minute,time,dropouts,sc_cpu,ram_used_mb,swap_used_mb,temp_c,throttled" > "$out"
for ((m = 1; m <= minutes; m++)); do
  sleep 59
  if ! pgrep -x scsynth >/dev/null || ! pgrep -x jackd >/dev/null; then
    echo "STOPPED: scsynth or jackd exited in minute $m" >> "$out"
    exit 1
  fi
  python3 bench.py cpu
  sleep 1
  cpu=$(grep BENCH_CPU "$HOME/logs/superdirt.log" | tail -1 | awk '{print $3}')
  read -r ram swap < <(free -m | awk '/Mem/{r=$3} /Swap/{print r, $3}')
  echo "$m,$(date +%T),$(($(xruns) - start)),$cpu,$ram,$swap,$(vcgencmd measure_temp | tr -dc 0-9.),$(vcgencmd get_throttled | cut -d= -f2)" >> "$out"
done
echo "FINISHED" >> "$out"
