#!/usr/bin/env bash
# Phase 2: start the UI at power-on and give it the Pi's screen and USB
# keyboard. Run on the Pi, after deploy.sh:
#   sudo bash slop2/bench/07-ui.sh [--no-reboot]
# Undo with: sudo systemctl disable slop2 slop2-console
#            sudo systemctl enable getty@tty1
set -euo pipefail

if [[ $EUID -ne 0 || -z "${SUDO_USER:-}" ]]; then
  echo "Run this with sudo from your normal user." >&2
  exit 1
fi
root=$(cd "$(dirname "$0")/.." && pwd)
[[ -x $root/ui/ui ]] || { echo "Build the UI first: make -C $root/ui" >&2; exit 1; }

cat > /etc/systemd/system/slop2.service <<UNIT
[Unit]
Description=slop2 live-coding instrument
# Starts as soon as the disk is writable, ahead of the usual system startup.
# start-all.sh waits for the screen and the sound card itself.
DefaultDependencies=no
After=systemd-remount-fs.service tmp.mount
Conflicts=shutdown.target
Before=shutdown.target

[Service]
Type=oneshot
RemainAfterExit=yes
User=$SUDO_USER
LimitRTPRIO=95
LimitMEMLOCK=infinity
ExecStart=/usr/bin/bash $root/bench/start-all.sh
ExecStop=/usr/bin/bash $root/bench/stop.sh
TimeoutStartSec=90

[Install]
WantedBy=multi-user.target
UNIT

cat > /etc/systemd/system/slop2-console.service <<UNIT
[Unit]
Description=slop2 screen and keyboard
DefaultDependencies=no
Conflicts=getty@tty1.service shutdown.target
After=systemd-remount-fs.service tmp.mount getty@tty1.service
Before=shutdown.target

[Service]
User=$SUDO_USER
Environment=TERM=linux
StandardInput=tty
StandardOutput=tty
StandardError=journal
TTYPath=/dev/tty1
TTYReset=yes
ExecStart=$root/ui/ui --console
Restart=always
RestartSec=1

[Install]
WantedBy=multi-user.target
UNIT

systemctl daemon-reload
systemctl disable getty@tty1.service
systemctl enable slop2.service slop2-console.service

[[ ${1:-} == --no-reboot ]] && exit 0
echo
echo "Done. Rebooting in 5 seconds."
sleep 5
systemctl reboot
