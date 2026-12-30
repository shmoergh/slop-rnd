#!/usr/bin/env bash
# Runs the whole screen program on a Mac, with stand-ins for the screen, the
# touch, the keyboard and the sound engine, and looks at what it does:
#   ui/screen-tests/run.sh                 all tests
#   ui/screen-tests/run.sh mixer scenes    only these
#   ui/screen-tests/run.sh --address       all, looking for wrong use of memory too
# Pictures and everything else go to a folder outside the project.
set -uo pipefail
cd "$(dirname "$0")"
export SLOP_TESTS_OUT=${SLOP_TESTS_OUT:-${TMPDIR:-/tmp}/slop2-screen-tests}
mkdir -p "$SLOP_TESTS_OUT"
program=ui_plain flags=()
[[ ${1:-} == --address ]] && { shift; program=ui_asan; flags=(-g -fsanitize=address,undefined); }
clang++ -std=c++17 -O1 -Wall -Wextra ${flags[@]+"${flags[@]}"} -I stand-in -I .. -include stand-in/shim.hpp ../main.cpp -o "$SLOP_TESTS_OUT/$program" || exit 1

tests=("$@")
if [[ ${#tests[@]} == 0 ]]; then
  for f in *.py; do case $f in common.py|drive.py|engine.py|png.py) ;; *) tests+=("${f%.py}") ;; esac; done
fi
# Twelve side by side, the next one starts when one is done. Each has ports of its own.
# A second run at the same time needs another SLOP_TESTS_OUT, and SLOP_PORTS_FROM=1000.
export program
for ((k = 0; k < ${#tests[@]}; k++)); do echo "$((k * 20 + 20 + ${SLOP_PORTS_FROM:-0})) ${tests[k]}"; done |
  xargs -P 12 -n 2 bash -c 'SLOP_PORTS=$0 PYTHONDONTWRITEBYTECODE=1 perl -e "alarm 110; exec @ARGV" python3 -u "$1.py" "$program" > "$SLOP_TESTS_OUT/$1.txt" 2>&1 || echo "FAIL it ended with $?" >> "$SLOP_TESTS_OUT/$1.txt"'
bad=0
for t in "${tests[@]}"; do
  if grep -E '^(NOT OK|FAIL|Traceback|stderr:)|Sanitizer|runtime error' "$SLOP_TESTS_OUT/$t.txt" > /dev/null; then
    bad=$((bad + 1)); echo "== $t"; tail -30 "$SLOP_TESTS_OUT/$t.txt"
  else echo "ok $t"; fi
done
echo "$((${#tests[@]} - bad)) of ${#tests[@]} passed. Pictures: $SLOP_TESTS_OUT"
[[ $bad == 0 ]]
