#!/usr/bin/env bash
# Start everything on the WM8960 HAT, then play three notes through Tidal when
# it is ready. Logs seconds since the kernel started to ~/logs/startup.csv.
# slop2.service runs this at power-on, see 05-autostart.sh.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p "$HOME/logs"
up() { cut -d' ' -f1 /proc/uptime; }
begin=$(up)

bash wm8960-mixer.sh
bash start-tidal.sh
bash start-audio.sh hw:wm8960soundcard

for _ in $(seq 600); do
  [[ -f /tmp/tidal-ready && -f /tmp/superdirt-ready ]] && break
  sleep 0.1
done
if [[ ! -f /tmp/tidal-ready || ! -f /tmp/superdirt-ready ]]; then
  echo "Not ready after 60 seconds, see $HOME/logs" >&2
  exit 1
fi

tmux send-keys -t ghci -l 'once $ n "0 2 4" # sound "arpy" # gain 0.9'
tmux send-keys -t ghci Enter
echo "$(date +%F_%T),$begin,$(up)" >> "$HOME/logs/startup.csv"
