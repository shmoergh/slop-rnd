#!/usr/bin/env bash
# Phase 1, step 2: build Tidal for GHCi. Run on the Pi as your normal user.
# One job at a time, so the build fits in 2 GB of RAM.
set -euo pipefail

cabal update
cabal install --lib tidal --jobs=1 --ghc-options=-j1
ghc-pkg --package-db="$(ls -d "$HOME"/.local/state/cabal/store/ghc-*/package.db "$HOME"/.cabal/store/ghc-*/package.db 2>/dev/null | head -1)" list 2>/dev/null | grep -i tidal
echo "TIDAL_DONE"
