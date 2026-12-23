#!/usr/bin/env bash
# Route playback to the WM8960 HAT's speakers and headphones at a safe level.
#   ./wm8960-mixer.sh [SPEAKER_DB] [HEADPHONE_DB]     default: -10dB -24dB
set -euo pipefail
speaker=${1:--10dB} headphone=${2:--24dB}
mix() { amixer -q -c wm8960soundcard -- sset "$@"; }

mix 'Speaker' "$speaker"
mix 'Headphone' "$headphone"
mix 'Playback' 0dB                  # digital level; volume is set above
mix 'Left Output Mixer PCM' on
mix 'Right Output Mixer PCM' on
