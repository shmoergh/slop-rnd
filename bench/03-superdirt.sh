#!/usr/bin/env bash
# Phase 1, step 3: install SuperDirt, Vowel and Dirt-Samples as SuperCollider
# quarks. Run on the Pi as your normal user.
set -euo pipefail

export QT_QPA_PLATFORM=offscreen
script=$(mktemp --suffix=.scd)
trap 'rm -f "$script"' EXIT
echo 'Quarks.install("SuperDirt"); "QUARKS_DONE".postln; 0.exit;' > "$script"
timeout 1800 sclang "$script"

quarks="$HOME/.local/share/SuperCollider/downloaded-quarks"
for q in SuperDirt Vowel Dirt-Samples; do
  echo "$q $(git -C "$quarks/$q" describe --tags --always)"
done
du -sh "$quarks/Dirt-Samples"
echo "SUPERDIRT_DONE"
