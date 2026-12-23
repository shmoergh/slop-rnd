#!/usr/bin/env bash
# Start GHCi with Tidal loaded in the tmux session "ghci". Start audio first.
# Attach with: tmux attach -t ghci   (leave with Ctrl+B, then D)
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
rm -f /tmp/tidal-ready
tmux new-session -d -s ghci -x 200 -y 50 "ghci -v0 -ghci-script $here/BootTidal.hs"
