#!/usr/bin/env bash
# Phase 1, step 5: start the instrument at power-on. Run on the Pi:
#   sudo bash 05-autostart.sh
# Shuts the Pi down at the end, ready for a cold-start test.
# Undo with: sudo systemctl disable slop2.service
set -euo pipefail

if [[ $EUID -ne 0 || -z "${SUDO_USER:-}" ]]; then
  echo "Run this with sudo from your normal user." >&2
  exit 1
fi
here=$(cd "$(dirname "$0")" && pwd)

cat > /etc/systemd/system/slop2.service <<UNIT
[Unit]
Description=slop2 live-coding instrument
# Deliberately not waiting for the network.
Wants=sound.target
After=sound.target

[Service]
Type=oneshot
RemainAfterExit=yes
User=$SUDO_USER
LimitRTPRIO=95
LimitMEMLOCK=infinity
ExecStart=/usr/bin/bash $here/start-all.sh
ExecStop=/usr/bin/bash $here/stop.sh
TimeoutStartSec=90

[Install]
WantedBy=multi-user.target
UNIT

systemctl daemon-reload
systemctl enable slop2.service

echo
echo "Done. Shutting down in 5 seconds."
sleep 5
systemctl poweroff
