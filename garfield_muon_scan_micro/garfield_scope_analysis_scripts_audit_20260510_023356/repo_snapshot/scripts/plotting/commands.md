export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export EOS_BASE=/eos/user/c/cglenn
export MERGED_DIR=$EOS_BASE/garfield_OUT/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local_rerun1000/merged
export OUTDIR=$EOS_BASE/garfield_OUT/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local_rerun1000/webgl_drift_scene_v4_wires

python3 "$REPO/scripts/plotting/export_avalanche_webgl_scene.py" \
  --input "$MERGED_DIR/merged_avalanche_drift_lines.jsonl" \
  --outdir "$OUTDIR" \
  --track-kind drift_line \
  --time-mode auto \
  --mode trail \
  --trail-window 0.05 \
  --n-frames 500 \
  --fps 60 \
  --max-tracks 1000 \
  --track-stride 1 \
  --point-stride 2 \
  --min-points 2 \
  --color-mode terminal_wire \
  --unit-scale mm \
  --show-wires \
  --wire-source geometry_header \
  --wire-z-mode track_bounds \
  --wire-line-width 2 \
  --title "IDEA 3x3 drift-line WebGL scene with geometry-header wires" \
  --verbose



export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export EOS_BASE=/eos/user/c/cglenn
export MERGED_DIR=$EOS_BASE/garfield_OUT/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_rightshift_rerun1000/merged
export OUTDIR=$EOS_BASE/garfield_OUT/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_rightshift_rerun1000/webgl_drift_scene_v4_wires_terminal_wire

python3 "$REPO/scripts/plotting/export_avalanche_webgl_scene.py" \
  --input "$MERGED_DIR/merged_avalanche_drift_lines.jsonl" \
  --outdir "$OUTDIR" \
  --track-kind drift_line \
  --time-mode auto \
  --mode trail \
  --trail-window 0.05 \
  --n-frames 500 \
  --fps 60 \
  --max-tracks 1000 \
  --track-stride 1 \
  --point-stride 2 \
  --min-points 2 \
  --color-mode terminal_wire \
  --unit-scale mm \
  --show-wires \
  --wire-source geometry_header \
  --wire-z-mode track_bounds \
  --wire-line-width 3 \
  --title "IDEA 3x3 right-shifted drift-line WebGL scene with geometry-header wires" \
  --verbose




cd "$OUTDIR"
python3 -m http.server 8000 --bind 127.0.0.1








export EXE="$REPO/build/field_debug_visualizer"
export GAS_FILE="$REPO/gas_cache/arco2_85_15.gas"
export SEED_CATALOG="$REPO/OUT/field_debug/idea_cells_7x7_diag_offset_corner_to_corner_vs1000_vfminus300_seed2000/seed_catalog.jsonl"

export RUN_TAG="idea_cells_7x7_diag_offset_corner_to_corner_vs1000_vfminus300_seed2000_microbranches_R8"
export EOS_RUN_ROOT="/eos/home-c/cglenn/garfield_OUT/$RUN_TAG"
export EOS_REPLAY_ROOT="$EOS_RUN_ROOT/replay"
export LOGDIR="$REPO/condor_logs/${RUN_TAG}_$(date +%Y%m%d_%H%M%S)"

mkdir -p "$LOGDIR"

bash "$REPO/scripts/condor/submit_field_debug_seed_replay_job.sh" \
  --exe "$EXE" \
  --geometry-name idea_cells_7x7 \
  --gas-name arco2_85_15 \
  --gas-file "$GAS_FILE" \
  --sense-voltage-V 1000 \
  --field-voltage-V -300 \
  --x0-cm -3.9 \
  --y0-cm -3.9 \
  --z0-cm 0.0 \
  --dx 0.70710678 \
  --dy 0.70710678 \
  --dz 0.0 \
  --track-length-cm 11.03086579 \
  --outer-radius-cm 8 \
  --sensor-radius-cm 8 \
  --view-radius-cm 6 \
  --output-dir "_unused_local_submit_output" \
  --eos-output-dir "$EOS_REPLAY_ROOT" \
  --run-tag "$RUN_TAG" \
  --seed-catalog-input "$SEED_CATALOG" \
  --seed-count 1 \
  --export-avalanche-drift-lines \
  --avalanche-drift-line-source micro \
  --avalanche-export-micro-only \
  --n-field-samples 100 \
  --events 1 \
  --threads 1 \
  --no-cell \
  --no-equipotentials \
  --no-field-map \
  --no-potential-map \
  --no-field-lines \
  --no-drift-lines \
  --no-radial-profiles \
  --job-flavour nextweek \
  --request-memory "12 GB" \
  --request-cpus 1 \
  --logdir "$LOGDIR"




export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export FD_EXE=$REPO/build/field_debug_visualizer
export OUT=$REPO/OUT/field_debug/geometry_smoke/idea_cells_5x5

"$FD_EXE" \
  --gas-file "$REPO/gas_cache/arco2_85_15.gas" \
  --gas-name arco2_85_15 \
  --geometry-name idea_cells_5x5 \
  --sense-voltage-V 1000 \
  --field-voltage-V -300 \
  --output-dir "$OUT" \
  --run-tag idea_cells_5x5_smoke \
  --view-radius-cm 4.8 \
  --n-field-samples 600 \
  --x0-cm -0.8 \
  --y0-cm 0.0 \
  --z0-cm 0.0 \
  --dx 1 \
  --dy 0 \
  --dz 0 \
  --track-length-cm 1.6 \
  --events 1 \
  --max-plotted-avalanche-seeds 20 \
  --no-radial-profiles \
  --debug


  mkdir -p "$LOCAL_CATALOG_DIR"

bash "$REPO/scripts/condor/submit_field_debug_seed_catalog_job.sh" \
  --exe "$FD_EXE" \
  --geometry-name "$GEOM" \
  --gas-name arco2_85_15 \
  --gas-file "$REPO/gas_cache/arco2_85_15.gas" \
  --sense-voltage-V 1000 \
  --field-voltage-V -300 \
  --outer-radius-cm 8.0 \
  --sensor-radius-cm 8.0 \
  --x0-cm -3.9 \
  --y0-cm -3.9 \
  --z0-cm 0.0 \
  --dx 0.70710678118 \
  --dy 0.70710678118 \
  --dz 0.0 \
  --track-length-cm 11.0 \
  --output-dir "$LOCAL_CATALOG_DIR" \
  --run-tag "$RUN_TAG" \
  --seed-catalog-filename seed_catalog.jsonl \
  --max-plotted-avalanche-seeds 1000 \
  --threads 1 \
  --no-cell \
  --no-equipotentials \
  --no-field-map \
  --no-potential-map \
  --no-field-lines \
  --no-drift-lines \
  --no-radial-profiles \
  --debug



python3 "$WEBGL_SCRIPT" \
  --input "$MERGED_DIR/merged_avalanche_drift_lines.jsonl" \
  --outdir "$OUTDIR" \
  --track-kind drift_line \
  --time-mode auto \
  --mode trail \
  --trail-window 0.03 \
  --n-frames 220 \
  --fps 20 \
  --max-tracks 1000 \
  --track-stride 1 \
  --point-stride 2 \
  --min-points 2 \
  --color-mode terminal_wire \
  --unit-scale mm \
  --show-wires \
  --wire-source geometry_header \
  --wire-z-mode track_bounds \
  --wire-line-width 2 \
  --title "IDEA 7x7 diagonal drift-line WebGL" \
  --verbose








export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export EXE="$REPO/build/field_debug_visualizer"
export GAS_FILE="$REPO/gas_cache/arco2_85_15.gas"

export SEED_CATALOG="$REPO/OUT/field_debug/idea_cells_7x7_diag_offset_corner_to_corner_vs1000_vfminus300_seed2000/seed_catalog.jsonl"

export RUN_TAG="idea_cells_7x7_diag_offset_corner_to_corner_vs1000_vfminus300_seed2000_microbranches_R8"
export RUN_ROOT="$REPO/OUT/field_debug/$RUN_TAG"
export REPLAY_ROOT="$RUN_ROOT/replay"
export LOGDIR="$REPO/condor_logs/${RUN_TAG}_$(date +%Y%m%d_%H%M%S)"

rm -rf "$REPLAY_ROOT"
mkdir -p "$REPLAY_ROOT" "$LOGDIR"

bash "$REPO/scripts/condor/submit_field_debug_seed_replay_job.sh" \
  --exe "$EXE" \
  --geometry-name idea_cells_7x7 \
  --gas-name arco2_85_15 \
  --gas-file "$GAS_FILE" \
  --sense-voltage-V 1000 \
  --field-voltage-V -300 \
  --x0-cm -3.9 \
  --y0-cm -3.9 \
  --z0-cm 0.0 \
  --dx 0.70710678 \
  --dy 0.70710678 \
  --dz 0.0 \
  --track-length-cm 11.03086579 \
  --outer-radius-cm 8 \
  --sensor-radius-cm 8 \
  --view-radius-cm 6 \
  --output-dir "$REPLAY_ROOT" \
  --run-tag "$RUN_TAG" \
  --seed-catalog-input "$SEED_CATALOG" \
  --seed-count 1 \
  --export-avalanche-drift-lines \
  --avalanche-drift-line-source micro \
  --avalanche-export-micro-only \
  --n-field-samples 100 \
  --events 1 \
  --threads 1 \
  --no-cell \
  --no-equipotentials \
  --no-field-map \
  --no-potential-map \
  --no-field-lines \
  --no-drift-lines \
  --no-radial-profiles \
  --job-flavour nextweek \
  --request-memory "12 GB" \
  --request-cpus 1 \
  --logdir "$LOGDIR"






Yes. For the new run:

```bash
export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro

export RUN_ROOT=/eos/home-c/cglenn/garfield_OUT/idea_cells_7x7_diag_offset_corner_to_corner_vs1500_vfminus1500_seed2000
export REPLAY_ROOT="$RUN_ROOT/replay"
export MERGED_DIR="$REPLAY_ROOT/merged"

export WEBGL_DRIFT_DIR="$REPLAY_ROOT/webgl_drift_lines"
export WEBGL_DRIFT_STATIC_DIR="$REPLAY_ROOT/webgl_drift_lines_static_cloud"
export WEBGL_ELECTRON_DIR="$REPLAY_ROOT/webgl_electron_tracks"
```

## 1. Check job outputs first

```bash
find "$REPLAY_ROOT/seed_batches" -maxdepth 2 -type d | head -50
find "$REPLAY_ROOT/seed_batches" -maxdepth 2 -type f | head -50

# Count expected batch output files
find "$REPLAY_ROOT/seed_batches" -name "avalanche_drift_lines.jsonl" | wc -l
find "$REPLAY_ROOT/seed_batches" -name "avalanche_collisions.jsonl" | wc -l
find "$REPLAY_ROOT/seed_batches" -name "avalanche_endpoints.csv" | wc -l
```

With `1103` seeds and `--seed-count 100`, you should eventually have **12 batch directories/files**.

## 2. Merge the seed batches

```bash
python3 "$REPO/scripts/analysis/merge_seed_replay_batches.py" \
  --input-root "$REPLAY_ROOT" \
  --output-dir "$MERGED_DIR" \
  --allow-missing-per-batch-files \
  --verbose
```

Check merged outputs:

```bash
ls -lh "$MERGED_DIR"

grep -c '"record_type":"seed"' "$MERGED_DIR/merged_avalanche_drift_lines.jsonl"
grep -c '"record_type":"drift_line_point"' "$MERGED_DIR/merged_avalanche_drift_lines.jsonl"
grep -c '"record_type":"electron_point"' "$MERGED_DIR/merged_avalanche_collisions.jsonl"
```

## 3. Create the main WebGL drift-line viewer

This is the one matching your old useful static/trajectory view, based on `merged_avalanche_drift_lines.jsonl`.

```bash
python3 "$REPO/scripts/plotting/export_avalanche_webgl_scene.py" \
  --input "$MERGED_DIR/merged_avalanche_drift_lines.jsonl" \
  --outdir "$WEBGL_DRIFT_DIR" \
  --track-kind drift_line \
  --time-mode auto \
  --mode trail \
  --trail-window 0.10 \
  --n-frames 240 \
  --fps 20 \
  --unit-scale mm \
  --color-mode terminal_wire \
  --show-wires \
  --wire-source geometry_header \
  --wire-z-mode track_bounds \
  --show-seeds \
  --show-heads \
  --title "IDEA 7x7 diagonal offset, Vs=1500 V, Vf=-1500 V, drift lines" \
  --verbose
```

Serve it:

```bash
cd "$WEBGL_DRIFT_DIR"
python3 -m http.server 8000
```

Local tunnel:

```bash
ssh -L 8000:localhost:8000 cglenn@lxplus987.cern.ch
```

Open:

```text
http://localhost:8000/viewer.html
```

## 4. Create a static cumulative drift-line WebGL viewer

This is usually closest to the old static ROOT-style avalanche view.

```bash
python3 "$REPO/scripts/plotting/export_avalanche_webgl_scene.py" \
  --input "$MERGED_DIR/merged_avalanche_drift_lines.jsonl" \
  --outdir "$WEBGL_DRIFT_STATIC_DIR" \
  --track-kind drift_line \
  --time-mode auto \
  --mode cumulative \
  --n-frames 2 \
  --fps 1 \
  --unit-scale mm \
  --color-mode terminal_wire \
  --show-wires \
  --wire-source geometry_header \
  --wire-z-mode track_bounds \
  --show-seeds \
  --show-heads \
  --title "IDEA 7x7 diagonal offset, Vs=1500 V, Vf=-1500 V, static drift-line cloud" \
  --verbose
```

Serve it on a separate port:

```bash
cd "$WEBGL_DRIFT_STATIC_DIR"
python3 -m http.server 8002
```

Tunnel:

```bash
ssh -L 8002:localhost:8002 cglenn@lxplus987.cern.ch
```

Open:

```text
http://localhost:8002/viewer.html
```

Move the slider to the final frame.

## 5. Optional electron/collision viewer

This is mainly useful for collision/electron segment inspection, not the old full trajectory view.

```bash
python3 "$REPO/scripts/plotting/export_avalanche_webgl_scene.py" \
  --input "$MERGED_DIR/merged_avalanche_collisions.jsonl" \
  --outdir "$WEBGL_ELECTRON_DIR" \
  --track-kind electron \
  --time-mode auto \
  --mode cumulative \
  --n-frames 2 \
  --fps 1 \
  --unit-scale mm \
  --color-mode terminal_wire \
  --show-wires \
  --wire-source geometry_header \
  --wire-z-mode track_bounds \
  --show-seeds \
  --show-heads \
  --title "IDEA 7x7 diagonal offset, Vs=1500 V, Vf=-1500 V, electron/collision segments" \
  --verbose
```

Serve:

```bash
cd "$WEBGL_ELECTRON_DIR"
python3 -m http.server 8001
```

Tunnel:

```bash
ssh -L 8001:localhost:8001 cglenn@lxplus987.cern.ch
```

Open:

```text
http://localhost:8001/viewer.html
```

## Quick summary

For the comparison you care about most, use:

```text
Vs1000/Vf-300:
  .../idea_cells_7x7_diag_offset_corner_to_corner_vs1000_vfminus300_seed2000/replay/merged/merged_avalanche_drift_lines.jsonl

Vs1500/Vf-1500:
  .../idea_cells_7x7_diag_offset_corner_to_corner_vs1500_vfminus1500_seed2000/replay/merged/merged_avalanche_drift_lines.jsonl
```

and compare the `webgl_drift_lines_static_cloud` viewers first.





```````````````````````````````````````````````````````````````````````




export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export EXE="$REPO/build/field_debug_visualizer"
export GAS_FILE="$REPO/gas_cache/arco2_85_15.gas"
export SEED_CATALOG="$REPO/OUT/field_debug/idea_cells_7x7_diag_offset_corner_to_corner_vs1000_vfminus300_seed2000/seed_catalog.jsonl"

export RUN_TAG="idea_cells_7x7_diag_offset_corner_to_corner_vs1000_vfminus300_seed2000_microbranches_R8"
export EOS_RUN_ROOT="/eos/user/c/cglenn/garfield_OUT/$RUN_TAG"
export EOS_REPLAY_ROOT="$EOS_RUN_ROOT/replay"
export LOGDIR="$REPO/condor_logs/${RUN_TAG}_$(date +%Y%m%d_%H%M%S)"

mkdir -p "$LOGDIR"
mkdir -p "$EOS_REPLAY_ROOT"










bash "$REPO/scripts/condor/submit_field_debug_seed_replay_job.sh" \
  --exe "$EXE" \
  --geometry-name idea_cells_7x7 \
  --gas-name arco2_85_15 \
  --gas-file "$GAS_FILE" \
  --sense-voltage-V 1000 \
  --field-voltage-V -300 \
  --x0-cm -3.9 \
  --y0-cm -3.9 \
  --z0-cm 0.0 \
  --dx 0.70710678 \
  --dy 0.70710678 \
  --dz 0.0 \
  --track-length-cm 11.03086579 \
  --outer-radius-cm 8 \
  --sensor-radius-cm 8 \
  --view-radius-cm 6 \
  --output-dir "_unused_local_submit_output" \
  --eos-output-dir "$EOS_REPLAY_ROOT" \
  --run-tag "$RUN_TAG" \
  --seed-catalog-input "$SEED_CATALOG" \
  --seed-count 1 \
  --export-avalanche-drift-lines \
  --avalanche-drift-line-source micro \
  --avalanche-export-micro-only \
  --n-field-samples 100 \
  --events 1 \
  --threads 1 \
  --no-cell \
  --no-equipotentials \
  --no-field-map \
  --no-potential-map \
  --no-field-lines \
  --no-drift-lines \
  --no-radial-profiles \
  --job-flavour nextweek \
  --request-memory "12 GB" \
  --request-cpus 1 \
  --logdir "$LOGDIR"











export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro

export RUN_TAG="idea_cells_7x7_diag_offset_corner_to_corner_vs1000_vfminus300_seed2000_microbranches_R8"
export EOS_RUN_ROOT="/eos/home-c/cglenn/garfield_OUT/$RUN_TAG"
export EOS_REPLAY_ROOT="$EOS_RUN_ROOT/replay"
export MERGED_DIR="$EOS_REPLAY_ROOT/merged"

echo "Replay root:"
echo "$EOS_REPLAY_ROOT"

echo
echo "Batch dirs:"
find "$EOS_REPLAY_ROOT/seed_batches" -mindepth 1 -maxdepth 1 -type d | wc -l

echo
echo "Drift-line JSONL batch files:"
find "$EOS_REPLAY_ROOT/seed_batches" -mindepth 2 -maxdepth 2 -name "avalanche_drift_lines.jsonl" | wc -l

echo
echo "Example batch files:"
find "$EOS_REPLAY_ROOT/seed_batches" -mindepth 2 -maxdepth 2 -name "avalanche_drift_lines.jsonl" | sort | head -5










mkdir -p "$MERGED_DIR"

python3 "$REPO/scripts/analysis/merge_seed_replay_batches.py" \
  --input-root "$EOS_REPLAY_ROOT" \
  --output-dir "$MERGED_DIR" \
  --skip-collisions \
  --skip-endpoints \
  --allow-missing-per-batch-files \
  --no-sort-payload-records \
  --verbose



echo "=== merged microscopic branch drift-line file ==="
ls -lh "$MERGED_DIR/merged_avalanche_drift_lines.jsonl"

grep -c '"record_type":"seed"' "$MERGED_DIR/merged_avalanche_drift_lines.jsonl"
grep -c '"record_type":"drift_line_header"' "$MERGED_DIR/merged_avalanche_drift_lines.jsonl"
grep -c '"record_type":"drift_line_point"' "$MERGED_DIR/merged_avalanche_drift_lines.jsonl"




python3 - <<'PY'
import json
import os
from pathlib import Path
from collections import defaultdict, Counter

p = Path(os.environ["MERGED_DIR"]) / "merged_avalanche_drift_lines.jsonl"

tracks_by_seed = defaultdict(set)
points_by_track = Counter()

for line in p.open():
    if '"record_type":"drift_line_point"' not in line:
        continue
    r = json.loads(line)
    tracks_by_seed[(r["event_idx"], r["seed_idx"])].add(r["drift_line_idx"])
    points_by_track[(r["event_idx"], r["seed_idx"], r["drift_line_idx"])] += 1

hist = Counter(len(v) for v in tracks_by_seed.values())
print("seeds with drift-line points:", len(tracks_by_seed))
print("tracks per seed histogram:")
for n, c in sorted(hist.items())[:80]:
    print(f"  {n:6d} tracks/seed : {c}")

vals = list(points_by_track.values())
print()
print("unique drift-line tracks:", len(vals))
print("points per track min/max/sum:",
      min(vals) if vals else None,
      max(vals) if vals else None,
      sum(vals))
PY










export WEBGL_DIR="$EOS_REPLAY_ROOT/webgl_qol_microbranches_first5000"

python3 "$REPO/scripts/plotting/export_avalanche_webgl_scene_qol.py" \
  --input "$MERGED_DIR/merged_avalanche_drift_lines.jsonl" \
  --outdir "$WEBGL_DIR" \
  --track-kind drift_line \
  --max-tracks 5000 \
  --time-mode normalized \
  --mode cumulative \
  --n-frames 2 \
  --fps 1 \
  --unit-scale mm \
  --color-mode track \
  --show-wires \
  --wire-source geometry_header \
  --wire-z-mode track_bounds \
  --wire-render-mode cylinder \
  --wire-radius-mode visible \
  --wire-visible-radius-scale 50 \
  --wire-min-visible-radius 0.05 \
  --show-heads \
  --show-seeds \
  --title "IDEA 7x7 Vs=1000 Vf=-300 microscopic avalanche branches, first 5000 tracks" \
  --verbose

cd "$WEBGL_DIR"
python3 -m http.server 8031









export WEBGL_NEAR_DIR="$EOS_REPLAY_ROOT/webgl_qol_microbranches_near_terminal_1mm_first5000"

python3 "$REPO/scripts/plotting/export_avalanche_webgl_scene_qol.py" \
  --input "$MERGED_DIR/merged_avalanche_drift_lines.jsonl" \
  --outdir "$WEBGL_NEAR_DIR" \
  --track-kind drift_line \
  --max-tracks 5000 \
  --time-mode normalized \
  --mode cumulative \
  --n-frames 2 \
  --fps 1 \
  --unit-scale mm \
  --color-mode track \
  --near-terminal-window 1.0 \
  --show-wires \
  --wire-source geometry_header \
  --wire-z-mode track_bounds \
  --wire-render-mode cylinder \
  --wire-radius-mode visible \
  --wire-visible-radius-scale 50 \
  --wire-min-visible-radius 0.05 \
  --show-heads \
  --title "IDEA 7x7 Vs=1000 Vf=-300 microscopic avalanche branches, near-terminal 1 mm" \
  --verbose

cd "$WEBGL_NEAR_DIR"
python3 -m http.server 8032






export WEBGL_SMALL_DIR="$EOS_REPLAY_ROOT/webgl_qol_microbranches_first500"

python3 "$REPO/scripts/plotting/export_avalanche_webgl_scene_qol.py" \
  --input "$MERGED_DIR/merged_avalanche_drift_lines.jsonl" \
  --outdir "$WEBGL_SMALL_DIR" \
  --track-kind drift_line \
  --max-tracks 500 \
  --time-mode normalized \
  --mode cumulative \
  --n-frames 2 \
  --fps 1 \
  --unit-scale mm \
  --color-mode track \
  --show-wires \
  --wire-source geometry_header \
  --wire-z-mode track_bounds \
  --wire-render-mode cylinder \
  --wire-radius-mode visible \
  --wire-visible-radius-scale 50 \
  --wire-min-visible-radius 0.05 \
  --show-heads \
  --show-seeds \
  --title "IDEA 7x7 Vs=1000 Vf=-300 microscopic avalanche branches, first 500 tracks" \
  --verbose

cd "$WEBGL_SMALL_DIR"
python3 -m http.server 8033



















export WEBGL_TRAIL_DIR="$EOS_REPLAY_ROOT/webgl_microbranches_partial_trail_first300_wide"

python3 "$REPO/scripts/plotting/export_avalanche_webgl_scene_qol.py" \
  --input "$MERGED_DIR/merged_avalanche_drift_lines.jsonl" \
  --outdir "$WEBGL_TRAIL_DIR" \
  --track-kind drift_line \
  --max-tracks 5000 \
  --time-mode normalized \
  --mode trail \
  --trail-window 0.20 \
  --n-frames 540 \
  --fps 60 \
  --unit-scale mm \
  --color-mode track \
  --show-wires \
  --wire-source geometry_header \
  --wire-z-mode track_bounds \
  --wire-render-mode line \
  --wire-radius-mode realistic \
  --show-heads \
  --show-seeds \
  --title "Partial microscopic avalanche branches, trail mode, wider trail" \
  --verbose




export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export EXE="$REPO/build/field_debug_visualizer"
export GAS_FILE="$REPO/gas_cache/arco2_85_15.gas"

export SEED_CATALOG="$REPO/OUT/field_debug/idea_cells_7x7_diag_offset_corner_to_corner_vs1000_vfminus300_seed2000/seed_catalog.jsonl"

export RUN_TAG="idea_cells_7x7_diag_offset_corner_to_corner_vs1000_vfminus300_seed2000_microphysical_R8_start0fix"
export EOS_RUN_ROOT="/eos/home-c/cglenn/garfield_OUT/$RUN_TAG"
export EOS_REPLAY_ROOT="$EOS_RUN_ROOT/replay"
export LOGDIR="$REPO/condor_logs/${RUN_TAG}_$(date +%Y%m%d_%H%M%S)"

mkdir -p "$LOGDIR"
mkdir -p "$EOS_REPLAY_ROOT"

bash "$REPO/scripts/condor/submit_field_debug_seed_replay_job.sh" \
  --exe "$EXE" \
  --geometry-name idea_cells_7x7 \
  --gas-name arco2_85_15 \
  --gas-file "$GAS_FILE" \
  --sense-voltage-V 1000 \
  --field-voltage-V -300 \
  --x0-cm -3.9 \
  --y0-cm -3.9 \
  --z0-cm 0.0 \
  --dx 0.70710678 \
  --dy 0.70710678 \
  --dz 0.0 \
  --track-length-cm 11.03086579 \
  --outer-radius-cm 8 \
  --sensor-radius-cm 8 \
  --view-radius-cm 6 \
  --output-dir "_unused_local_submit_output" \
  --eos-output-dir "$EOS_REPLAY_ROOT" \
  --run-tag "$RUN_TAG" \
  --seed-catalog-input "$SEED_CATALOG" \
  --seed-count 1 \
  --export-avalanche-drift-lines \
  --avalanche-drift-line-source micro_physical \
  --avalanche-export-micro-only \
  --n-field-samples 100 \
  --events 1 \
  --threads 1 \
  --no-cell \
  --no-equipotentials \
  --no-field-map \
  --no-potential-map \
  --no-field-lines \
  --no-drift-lines \
  --no-radial-profiles \
  --job-flavour nextweek \
  --request-memory "1 GB" \
  --request-cpus 1 \
  --logdir "$LOGDIR"





export WEBGL_TRAIL_DIR="$EOS_REPLAY_ROOT/webgl_microphysical_trail_first500_w0p5ns"

python3 "$REPO/scripts/plotting/export_avalanche_webgl_scene_qol.py" \
  --input "$MERGED_DIR/merged_avalanche_drift_lines.jsonl" \
  --outdir "$WEBGL_TRAIL_DIR" \
  --track-kind drift_line \
  --max-tracks 500000 \
  --time-mode physical \
  --mode trail \
  --trail-window 100 \
  --n-frames 3000 \
  --fps 20 \
  --unit-scale mm \
  --color-mode track \
  --show-wires \
  --wire-source geometry_header \
  --wire-z-mode track_bounds \
  --wire-render-mode line \
  --wire-radius-mode realistic \
  --show-heads \
  --show-seeds \
  --title "7x7 corner-to-corner microscopic avalanche, physical-time trail, first 500 tracks, 0.5 ns" \
  --verbose



cd /eos/user/c/cglenn/garfield_OUT/idea_cells_7x7_diag_offset_corner_to_corner_vs1000_vfminus300_seed2000_microphysical_R8_start0fix/replay/webgl_microphysical_trail_first500_w0p5ns/
python3 -m http.server 8061


export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro

export RUN_TAG="idea_cells_7x7_diag_offset_corner_to_corner_vs1000_vfminus300_seed2000_microbranches_R8"
export EOS_RUN_ROOT="/eos/home-c/cglenn/garfield_OUT/$RUN_TAG"
export EOS_REPLAY_ROOT="$EOS_RUN_ROOT/replay"
export MERGED_DIR="$EOS_REPLAY_ROOT/merged"

mkdir -p "$MERGED_DIR"








export TAG="cosmic_scope_replay_160seeds_1perjob_filtered_gasfile_$(date +%Y%m%d_%H%M%S)"
export OUTROOT="/eos/home-c/cglenn/garfield_OUT/cosmic_scope_seed_replay/$TAG"
export LOGROOT="$REPO/condor_logs/$TAG"

mkdir -p "$OUTROOT" "$LOGROOT"

echo "TAG=$TAG"
echo "OUTROOT=$OUTROOT"
echo "LOGROOT=$LOGROOT"
echo "CATALOG=$CATALOG"
echo "GAS_FILE=$GAS_FILE"

bash "$REPO/scripts/condor/submit_cosmic_scope_seed_replay_jobs.sh" \
  --repo "$REPO" \
  --exe "$EXE" \
  --catalog "$CATALOG" \
  --output-root "$OUTROOT" \
  --run-tag-base "$TAG" \
  --seeds-per-job 1 \
  --logdir "$LOGROOT" \
  --job-flavour tomorrow \
  --request-memory "24 GB" \
  --request-cpus 1 \
  -- \
  --geometry-name five_wire_basic_25um_carbon_sense \
  --gas-name arco2_85_15 \
  --gas-file "$GAS_FILE" \
  --sense-voltage-V 1000 \
  --field-voltage-V 0 \
  --x0-cm 0.0 \
  --y0-cm 0.20 \
  --z0-cm 0.0 \
  --dx 1.0 \
  --dy 0.0 \
  --dz 0.0 \
  --track-length-cm 1.0 \
  --disable-auto-track-length \
  --electron-transport-mode microscopic \
  --enable-multithreading false \
  --n-threads 1 \
  --mt-chunk-size 1 \
  --average-events false \
  --seed 123456789 \
  --t-start-ns 0 \
  --t-end-ns 500 \
  --t-step-ns 1.0 \
  --termination-ohm 50 \
  --bandwidth-Hz 500000000 \
  --noise-rms-V 0.001 \
  --minimum-visible-peak-V 0.002 \
  --minimum-visible-snr 5 \
  --debug






















-----------------------------------------------------------------------------------------------------------------------

export TAG="cfdch_cf_ground_wire_distance_scan_v1_$(date +%Y%m%d_%H%M%S)"
export OUTROOT="/eos/home-c/cglenn/garfield_OUT/cfdch_ground_wire_signal/$TAG"
export LOGROOT="$REPO/condor_logs/$TAG"

mkdir -p "$OUTROOT" "$LOGROOT"

bash "$REPO/scripts/condor/submit_visibility_family.sh" \
  --exe "$EXE" \
  --mode macro \
  --geometries "single_wire_centered_25um_carbon_fiber,three_wire_basic_25um_carbon_sense,five_wire_basic_25um_carbon_sense,seven_wire_basic_25um_carbon_sense,three_wire_tight_25um_carbon_sense,five_wire_tight_25um_carbon_sense,seven_wire_tight_25um_carbon_sense" \
  --gases arco2_85_15 \
  --field-voltages 0 \
  --volt-start 1000 \
  --volt-stop 1000 \
  --volt-step 1 \
  --distances "0.05,0.10,0.15,0.20,0.30,0.40,0.50,0.70" \
  --include-transverse \
  --readout-mode primary \
  --mt \
  --threads 4 \
  --events 100 \
  --chunk-size 4 \
  --batch-prefix "$TAG" \
  --output-root "$OUTROOT" \
  --logdir "$LOGROOT" \
  --job-flavour tomorrow \
  --request-memory "8 GB"









cd /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro

export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export EXE="$REPO/build/garfield_cosmic_scope_scan"

cmake -S "$REPO" -B "$REPO/build"
cmake --build "$REPO/build" -j4

chmod +x "$REPO/scripts/condor/submit_visibility_family.sh"
chmod +x "$REPO/scripts/condor/submit_visibility_grid.sh"
chmod +x "$REPO/scripts/condor/run_visibility_point_job.sh"

export TAG="cfdch_cf_ground_wire_baseline_condor_v1_$(date +%Y%m%d_%H%M%S)"
export OUTROOT="/eos/home-c/cglenn/garfield_OUT/cfdch_ground_wire_signal/$TAG"
export LOGROOT="$REPO/condor_logs/$TAG"

mkdir -p "$OUTROOT" "$LOGROOT"

bash "$REPO/scripts/condor/submit_visibility_family.sh" \
  --exe "$EXE" \
  --mode macro \
  --geometries "single_wire_centered_25um_carbon_fiber,five_wire_basic_25um_carbon_sense" \
  --gases arco2_85_15 \
  --field-voltages 0 \
  --volt-start 1000 \
  --volt-stop 1000 \
  --volt-step 1 \
  --distances 0.20 \
  --include-transverse \
  --readout-mode primary \
  --mt \
  --threads 8 \
  --events 100 \
  --chunk-size 2 \
  --batch-prefix "$TAG" \
  --output-root "$OUTROOT" \
  --logdir "$LOGROOT" \
  --job-flavour tomorrow \
  --request-memory "8 GB"













cd /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro

export REPO="$PWD"
export EXE="$REPO/build/garfield_cosmic_scope_scan"

export CATALOG="$REPO/OUT/cosmic_scope_seed_replay_smoke_20260507_202547/catalog/primary_seeds.jsonl"

export TAG="cosmic_scope_replay_637seeds_25perjob_$(date +%Y%m%d_%H%M%S)"
export OUTROOT="/eos/home-c/cglenn/garfield_OUT/cosmic_scope_seed_replay/$TAG"
export LOGROOT="$REPO/condor_logs/$TAG"

mkdir -p "$OUTROOT" "$LOGROOT"

echo "CATALOG=$CATALOG"
ls -lh "$CATALOG"
grep -c '"record_type":"seed"\|"record_type": "seed"' "$CATALOG"

bash "$REPO/scripts/condor/submit_cosmic_scope_seed_replay_jobs.sh" \
  --repo "$REPO" \
  --exe "$EXE" \
  --catalog "$CATALOG" \
  --output-root "$OUTROOT" \
  --run-tag-base "$TAG" \
  --seeds-per-job 1 \
  --logdir "$LOGROOT" \
  --job-flavour tomorrow \
  --request-memory "8 GB" \
  --request-cpus 1 \
  -- \
  --geometry-name five_wire_basic_25um_carbon_sense \
  --gas-name arco2_85_15 \
  --sense-voltage-V 1000 \
  --field-voltage-V 0 \
  --x0-cm 0.0 \
  --y0-cm 0.20 \
  --z0-cm 0.0 \
  --dx 1.0 \
  --dy 0.0 \
  --dz 0.0 \
  --track-length-cm 1.0 \
  --disable-auto-track-length \
  --electron-transport-mode microscopic \
  --enable-multithreading true \
  --n-threads 1 \
  --mt-chunk-size 2 \
  --average-events true \
  --seed 123456789 \
  --t-start-ns 0 \
  --t-end-ns 2000 \
  --t-step-ns 0.5 \
  --termination-ohm 50 \
  --bandwidth-Hz 500000000 \
  --noise-rms-V 0.001 \
  --minimum-visible-peak-V 0.002 \
  --minimum-visible-snr 5