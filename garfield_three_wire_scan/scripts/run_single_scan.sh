#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/../build"
make -j4

OUT="../outputs/singlee_scan.root"

./three_wire_scan \
  --out "$OUT" \
  --vmin 0 --vmax 2000 --vstep 50 \
  --nevents 200 \
  --dt_ns 0.2 --nbins 5000 \
  --inject_offset_um 50 \
  --field_mode sense0_fieldneg

echo "Wrote: $OUT"