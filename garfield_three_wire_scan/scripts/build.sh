#!/usr/bin/env bash
set -euo pipefail

mkdir -p build
cd build
cmake .. -DGarfield_DIR="$GARFIELD_HOME/install/lib/cmake/Garfield"
cmake --build . -j 8
echo "[OK] Build finished."
