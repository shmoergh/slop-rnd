#!/usr/bin/env bash
# Lets the instrument turn itself off and use USB sticks from its screen. Run
# on the Pi, after deploy.sh:
#   sudo bash slop2/bench/10-from-the-screen.sh        once, it stays
#   sudo bash slop2/bench/10-from-the-screen.sh undo   take it back
#
# Linux only lets someone who is logged in at the machine do these two things.
# The instrument starts without a login, so it needs a rule of its own. The rule
# is for these two things only, and for your user only.
set -euo pipefail

if [[ $EUID -ne 0 || -z "${SUDO_USER:-}" ]]; then
  echo "Run this with sudo from your normal user." >&2
  exit 1
fi
rule=/etc/polkit-1/rules.d/50-slop2.rules
if [[ ${1:-} == undo ]]; then
  rm -f "$rule"
  echo "Taken back."
  exit 0
fi
cat > "$rule" <<RULE
// Written by slop2/bench/10-from-the-screen.sh
polkit.addRule(function(action, subject) {
    var may = ["org.freedesktop.login1.power-off",
               "org.freedesktop.login1.power-off-multiple-sessions",
               "org.freedesktop.udisks2.filesystem-mount",
               "org.freedesktop.udisks2.filesystem-mount-other-seat"];
    if (subject.user == "$SUDO_USER" && may.indexOf(action.id) >= 0) return polkit.Result.YES;
});
RULE
chmod 644 "$rule"
sleep 1
answer=$(runuser -u "$SUDO_USER" -- busctl call org.freedesktop.login1 /org/freedesktop/login1 org.freedesktop.login1.Manager CanPowerOff)
if [[ $answer == *yes* ]]; then echo "Done. The sign at the top right of the screen turns it off now."
else echo "The rule is there, but the Pi still says: $answer" >&2; exit 1; fi
