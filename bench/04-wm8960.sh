#!/usr/bin/env bash
# Phase 1, step 4: enable the Waveshare WM8960 sound HAT. Run on the Pi:
#   sudo bash 04-wm8960.sh
# Uses the driver built into Raspberry Pi OS, then reboots.
set -euo pipefail

if [[ $EUID -ne 0 ]]; then
  echo "Run this with sudo." >&2
  exit 1
fi

# Also covers cards set up before this package was added to 01-system.sh.
DEBIAN_FRONTEND=noninteractive apt-get -y install --no-install-recommends \
  sc3-plugins-language

config=/boot/firmware/config.txt
if grep -q '^dtoverlay=wm8960-soundcard' "$config"; then
  echo "The HAT is already enabled in $config."
else
  cp "$config" "$config.before-wm8960"
  printf '\n[all]\ndtoverlay=wm8960-soundcard\n' >> "$config"
  echo "Enabled the HAT. The old config is saved as $config.before-wm8960."
fi

echo
echo "Done. Rebooting in 5 seconds."
sleep 5
systemctl reboot
