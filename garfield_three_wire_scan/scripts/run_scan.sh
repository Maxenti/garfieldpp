#!/usr/bin/env bash
set -euo pipefail

OUTDIR="${1:-outputs}"
mkdir -p "$OUTDIR"

cd build

./three_wire_scan \
  --out "../$OUTDIR/three_wire_scan.root" \
  --vmin 0 --vmax 2000 --vstep 100 \
  --nevents 200 \
  --sense_d_um 8 \
  --field_d_mm 2 \
  --gap_mm 7 \
  --field_mode sense0_fieldneg \
  --chamber_half_cm 5 \
  --gas arco2_75_25

if [ -x ./three_wire_trackheed ]; then
  ./three_wire_trackheed \
    --out "../$OUTDIR/three_wire_trackheed.root" \
    --vmin 0 --vmax 2000 --vstep 100 \
    --nevents 50 \
    --beta_mev 1.0 \
    --sense_d_um 8 \
    --field_d_mm 2 \
    --gap_mm 7 \
    --field_mode sense0_fieldneg \
    --chamber_half_cm 5 \
    --gas arco2_75_25 \
    --max_primaries 2000
else
  echo "[WARN] three_wire_trackheed not built (Heed/TrackHeed unavailable)."
fi

echo "[OK] Outputs in $OUTDIR/"
