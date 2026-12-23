#!/usr/bin/env bash
# Phase 2: enable the Waveshare 10.1-DSI-TOUCH-A (SKU 30052). Run on the Pi:
#   sudo bash 06-display.sh 1     screen cable in CAM/DISP 1
#   sudo bash 06-display.sh 0     screen cable in CAM/DISP 0
# Uses the driver built into Raspberry Pi OS, then reboots. Run it again with
# the other number to switch ports.
set -euo pipefail

if [[ $EUID -ne 0 ]]; then
  echo "Run this with sudo." >&2
  exit 1
fi
case "${1:-}" in
  1) line='dtoverlay=vc4-kms-dsi-waveshare-panel-v2,10_1_inch_a' ;;
  0) line='dtoverlay=vc4-kms-dsi-waveshare-panel-v2,10_1_inch_a,dsi0' ;;
  *) echo "Say which port the cable is in: 0 or 1 (CAM/DISP 0 or 1)." >&2; exit 1 ;;
esac

config=/boot/firmware/config.txt
[[ -f $config.before-display ]] || cp "$config" "$config.before-display"
sed -i '/^dtoverlay=vc4-kms-dsi-waveshare-panel-v2/d' "$config"
printf '%s\n' "$line" >> "$config"

echo "The end of $config is now:"
tail -4 "$config"
echo
echo "Done. Rebooting in 5 seconds."
sleep 5
systemctl reboot
