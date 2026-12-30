#!/usr/bin/env bash
# Copy the code to the Pi and build it there: ./deploy.sh USER@HOST
set -euo pipefail
cd "$(dirname "$0")"
host=${1:?Usage: ./deploy.sh USER@HOST}
COPYFILE_DISABLE=1 tar czf - --exclude recordings --exclude '*.png' --exclude test-language --exclude screen-tests bench ui examples |
  ssh "$host" 'mkdir -p slop2 && tar xzf - -C slop2 && make -s -C slop2/ui &&
    { [ -f .cache/slop2/readahead.txt ] || bash slop2/bench/make-readahead.sh; }'
