#!/usr/bin/env bash
# Start the UI (which runs Tidal) and the audio on the WM8960 HAT. The UI plays
# three notes when everything is ready. Logs seconds since the kernel started
# to ~/logs/startup.csv. slop2.service runs this at power-on, see 07-ui.sh.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p "$HOME/logs" "$HOME/patterns"
up() { cut -d' ' -f1 /proc/uptime; }
begin=$(up)

rm -f /tmp/slop2-ready /tmp/superdirt-ready /tmp/tidal-ready
for _ in $(seq 50); do [[ -e /dev/fb0 ]] && break; sleep 0.1; done
tmux new-session -d -s ui -x 80 -y 24 \
  "../ui/ui BootTidal.hs $HOME/patterns/session.tidal --chime 2> $HOME/logs/ui.log"

bash wm8960-mixer.sh
bash start-audio.sh hw:wm8960soundcard

for _ in $(seq 600); do [[ -f /tmp/slop2-ready ]] && break; sleep 0.1; done
if [[ ! -f /tmp/slop2-ready ]]; then
  echo "Not ready after 60 seconds, see $HOME/logs" >&2
  exit 1
fi
echo "$(date +%F_%T),$begin,$(up)" >> "$HOME/logs/startup.csv"
