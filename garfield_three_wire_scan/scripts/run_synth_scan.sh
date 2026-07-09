#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/../build"
make -j4

OUT="../outputs/synth_scan.root"

./three_wire_synth_scan \
  --out "$OUT" \
  --vmin 0 --vmax 2000 --vstep 50 \
  --nevents 50 \
  --dt_ns 0.5 --nbins 8000 \
  --mean_clusters_per_cm 4.0 \
  --track_length_cm 8.0 \
  --e_per_cluster_mode uniform_1_5 \
  --placement nearwire \
  --inject_offset_um 50 \
  --max_primary_electrons 500 \
  --max_avalanches 200 \
  --scale_waveform 1 \
  --seed 12345 \
  --field_mode sense0_fieldneg

echo "Wrote: $OUT"