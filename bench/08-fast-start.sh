#!/usr/bin/env bash
# Phase 4: a faster power-on. Run on the Pi, after deploy.sh:
#   sudo bash slop2/bench/08-fast-start.sh try     use it for one start only
#   sudo bash slop2/bench/08-fast-start.sh keep    make it permanent
#   sudo bash slop2/bench/08-fast-start.sh undo    back to the normal start
#
# "try" uses the Pi's one-time boot (tryboot.txt). If that start fails, unplug
# the Pi and plug it in again: it then starts the old way.
set -euo pipefail

if [[ $EUID -ne 0 || -z "${SUDO_USER:-}" ]]; then
  echo "Run this with sudo from your normal user." >&2
  exit 1
fi
here=$(cd "$(dirname "$0")" && pwd)
boot=/boot/firmware
logs=$(getent passwd "$SUDO_USER" | cut -d: -f6)/logs
generator=/etc/systemd/system-generators/cloud-init-generator

save_bootloader_log() {
  vclog --msg > "$logs/bootloader-$1.log" 2>&1 || true
  chown "$SUDO_USER:" "$logs/bootloader-$1.log"
}

restart() {   # restart [SYSTEMCTL_OPTION]
  sync
  echo "Rebooting in 5 seconds."
  sleep 5
  systemctl reboot "$@"
}

case ${1:-} in
try)
  save_bootloader_log before
  rm -f "$logs/fast-start-worked"
  install -m 755 "$here/slop2-init" /usr/local/sbin/slop2-init
  bash "$here/07-ui.sh" --no-reboot

  # cloud-init did the first-time setup from Raspberry Pi Imager, long done.
  touch /etc/cloud/cloud-init.disabled
  mkdir -p "$(dirname "$generator")"
  ln -sfn /dev/null "$generator"
  systemctl disable NetworkManager-wait-online.service

  # No initramfs (the kernel reads the card itself), no probing for cameras and
  # displays, and no kernel messages over the slow serial port.
  sed -E -e 's/^(auto_initramfs|camera_auto_detect|display_auto_detect)=1/\1=0/' \
    "$boot/config.txt" > "$boot/tryboot.txt"
  printf '\n[all]\ncmdline=cmdline-fast.txt\n' >> "$boot/tryboot.txt"
  sed -E -e 's/console=serial0,[0-9]+ *//' \
    -e 's|[[:space:]]*$| quiet loglevel=3 logo.nologo vt.global_cursor_default=0 panic=10 init=/usr/local/sbin/slop2-init|' \
    "$boot/cmdline.txt" > "$boot/cmdline-fast.txt"
  echo
  echo "Trying the fast start once."
  restart --reboot-argument="0 tryboot"
  ;;
keep)
  [[ -f $boot/tryboot.txt ]] || { echo "Nothing to keep. Use 'try' first." >&2; exit 1; }
  # start-all.sh writes this file when a fast start got as far as the sound.
  [[ -f $logs/fast-start-worked ]] || { echo "No fast start has worked yet. Use 'try' first." >&2; exit 1; }
  save_bootloader_log before-keep
  cp "$boot/config.txt" "$boot/config.txt.before-fast"
  mv "$boot/tryboot.txt" "$boot/config.txt"

  # Bootloader: no network-install check, no debug output on the serial port.
  rpi-eeprom-config > "$boot/bootloader.before-fast"
  {
    grep -vE '^(BOOT_UART|NET_INSTALL_AT_POWER_ON|NET_INSTALL_ENABLED)=' "$boot/bootloader.before-fast"
    printf 'BOOT_UART=0\nNET_INSTALL_AT_POWER_ON=0\nNET_INSTALL_ENABLED=0\n'
  } > /tmp/bootloader.conf
  rpi-eeprom-config --apply /tmp/bootloader.conf
  echo
  echo "Permanent now. DO NOT UNPLUG THE PI until the editor is back:"
  echo "the bootloader is being updated."
  restart
  ;;
undo)
  if [[ -f $boot/config.txt.before-fast ]]; then
    mv "$boot/config.txt.before-fast" "$boot/config.txt"
  fi
  rm -f "$boot/tryboot.txt" "$boot/cmdline-fast.txt" "$generator" /etc/cloud/cloud-init.disabled
  systemctl enable NetworkManager-wait-online.service
  if [[ -f $boot/bootloader.before-fast ]]; then
    rpi-eeprom-config --apply "$boot/bootloader.before-fast"
    rm "$boot/bootloader.before-fast"
  fi
  restart
  ;;
*)
  sed -n '2,8p' "$0" | sed 's/^# \{0,1\}//'
  exit 2
  ;;
esac
