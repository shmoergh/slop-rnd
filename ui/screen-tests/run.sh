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
# Ten side by side. Each has ports of its own.
for ((i = 0; i < ${#tests[@]}; i += 10)); do
  for ((k = i; k < i + 10 && k < ${#tests[@]}; k++)); do
    t=${tests[k]}
    SLOP_PORTS=$((k * 20 + 20)) PYTHONDONTWRITEBYTECODE=1 perl -e 'alarm 110; exec @ARGV' python3 -u "$t.py" "$program" > "$SLOP_TESTS_OUT/$t.txt" 2>&1 || echo "FAIL it ended with $?" >> "$SLOP_TESTS_OUT/$t.txt" &
  done
  wait
done
bad=0
for t in "${tests[@]}"; do
  if grep -E '^(NOT OK|FAIL|Traceback|stderr:)|Sanitizer|runtime error' "$SLOP_TESTS_OUT/$t.txt" > /dev/null; then
    bad=$((bad + 1)); echo "== $t"; tail -30 "$SLOP_TESTS_OUT/$t.txt"
  else echo "ok $t"; fi
done
echo "$((${#tests[@]} - bad)) of ${#tests[@]} passed. Pictures: $SLOP_TESTS_OUT"
[[ $bad == 0 ]]
