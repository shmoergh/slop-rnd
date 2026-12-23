#!/usr/bin/env bash
# Start the UI (which runs Tidal) and the audio on the WM8960 HAT. The UI plays
# three notes when everything is ready. Logs seconds since the kernel started
# to ~/logs/startup.csv (date, begin, sound ready, first picture). slop2.service
# runs this at power-on, see 07-ui.sh.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p "$HOME/logs" "$HOME/patterns"
up() { cut -d' ' -f1 /proc/uptime; }
begin=$(up)

# At power-on this runs before the drivers are ready, so wait for the screen.
wait_for() { for _ in $(seq 500); do "$@" 2>/dev/null && return; sleep 0.02; done; echo "Gave up on: $*" >&2; }

rm -f /tmp/slop2-screen /tmp/slop2-ready /tmp/superdirt-ready /tmp/tidal-ready
wait_for test -w /dev/fb0
tmux new-session -d -s ui -x 80 -y 24 \
  "../ui/ui BootTidal.hs $HOME/patterns/session.tidal --chime 2> $HOME/logs/ui.log"

# Read what comes next from the card in one go, but let the UI draw first.
list=$HOME/.cache/slop2/readahead.txt
if [[ -f $list ]]; then
  (wait_for test -f /tmp/slop2-screen; ../ui/ui --readahead "$list") &
fi

bash start-audio.sh hw:wm8960soundcard
bash wm8960-mixer.sh   # long before the first sound

for _ in $(seq 600); do [[ -f /tmp/slop2-ready ]] && break; sleep 0.1; done
if [[ ! -f /tmp/slop2-ready ]]; then
  echo "Not ready after 60 seconds, see $HOME/logs" >&2
  exit 1
fi
bash wm8960-mixer.sh   # again, in case the system restored old levels meanwhile
if grep -q slop2-init /proc/cmdline; then touch "$HOME/logs/fast-start-worked"; fi
echo "$(date +%F_%T),$begin,$(up),$(cat /tmp/slop2-screen)" >> "$HOME/logs/startup.csv"
