#!/usr/bin/env bash
# Phase 1, step 1: everything that needs root. Run on the Pi:
#   sudo bash 01-system.sh
# Updates the OS, installs the audio and Haskell packages, then reboots.
set -euo pipefail

if [[ $EUID -ne 0 || -z "${SUDO_USER:-}" ]]; then
  echo "Run this with sudo from your normal user." >&2
  exit 1
fi

export DEBIAN_FRONTEND=noninteractive

apt-get update
apt-get -y full-upgrade

# Let the audio group use real-time priority (jackd2 asks this on install).
echo "jackd2 jackd/tweak_rt_limits boolean true" | debconf-set-selections

apt-get -y install --no-install-recommends \
  supercollider-server supercollider-language \
  sc3-plugins-server sc3-plugins-language strace \
  jackd2 alsa-utils xvfb xauth \
  ghc cabal-install build-essential pkg-config zlib1g-dev \
  git tmux

usermod -aG audio "$SUDO_USER"

echo
echo "Done. Rebooting in 5 seconds."
sleep 5
systemctl reboot
