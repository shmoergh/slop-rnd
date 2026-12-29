#!/usr/bin/env bash
# Keep Linux from moving memory that the sound is using. Run on the Pi, after deploy.sh:
#   sudo bash slop2/bench/09-steady-memory.sh        now and at every start
#   sudo bash slop2/bench/09-steady-memory.sh undo   back to the usual settings
#
# Linux tidies the memory in the background (kcompactd). A program has to wait
# while a page that it uses is moved, and the sound can't wait: dropouts, for a
# while after big jobs such as an update. Locked memory is moved too, unless told not to.
set -euo pipefail

if [[ $EUID -ne 0 ]]; then
  echo "Run this with sudo." >&2
  exit 1
fi
file=/etc/sysctl.d/90-slop2.conf
if [[ ${1:-} == undo ]]; then
  rm -f "$file"
  sysctl -q vm.compact_unevictable_allowed=1 vm.compaction_proactiveness=20
else
  cat > "$file" <<'CONF'
# Written by slop2/bench/09-steady-memory.sh
vm.compact_unevictable_allowed = 0
vm.compaction_proactiveness = 0
CONF
  sysctl -q -p "$file"
fi
sysctl vm.compact_unevictable_allowed vm.compaction_proactiveness
