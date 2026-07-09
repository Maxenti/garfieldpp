#!/usr/bin/env bash
set -euo pipefail

export REPO="${REPO:-/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro}"
export FD_EXE="${FD_EXE:-$REPO/build/field_debug_visualizer}"
SUBMIT_SCRIPT="$REPO/scripts/condor/submit_field_debug_family.sh"

if [[ ! -x "$FD_EXE" ]]; then
  echo "[error] field_debug_visualizer not found or not executable: $FD_EXE" >&2
  exit 1
fi

if [[ ! -f "$SUBMIT_SCRIPT" ]]; then
  echo "[error] submit script not found: $SUBMIT_SCRIPT" >&2
  exit 1
fi

# -----------------------------
# Scan axes you can edit
# -----------------------------
GEOMETRIES=(
  idea_single_cell_25um_carbon_sense
  # idea_single_cell_7p7um_carbon_0p3um_nickel_sense
)

GASES=(
  arco2_85_15
)

FIELD_VOLTAGES=(
  -300
  # 0
  # 300
)

DISTANCES=(
  0.01
  # 0.02
  # 0.05
)

SEED_X_VALUES=(
  0.01
  # 0.005
  # 0.015
)

SEED_Y_VALUES=(
  0.0
  # -0.002
  # 0.002
)

SEED_Z_VALUES=(
  0.0
  # -0.05
  # 0.05
)

# Sense-voltage family sweep
VOLT_START=1000
VOLT_STOP=1000
VOLT_STEP=100

# -----------------------------
# Shared runtime / condor settings
# -----------------------------
OUTPUT_ROOT="$REPO/OUT/Avalanche_vis/IDEA"
JOB_FLAVOUR="nextweek"
REQUEST_MEMORY="8 GB"
REQUEST_CPUS=1
THREADS=1
EVENTS=1
VIEW_RADIUS_CM=0.01

MAX_PLOTTED_AVALANCHE_SEEDS=1

SEED_T_NS=0.0
SEED_ENERGY_EV=0.1
SEED_DX=-1.0
SEED_DY=0.0
SEED_DZ=0.0

AVALANCHE_ENDPOINTS_FILENAME="avalanche_endpoints_test.csv"
AVALANCHE_DRIFT_LINES_FILENAME="avalanche_drift_lines_test.jsonl"

PRIMARY_READOUT_WIRE_LABEL=""

ORIENTATION_FLAGS=(
  --include-transverse
  # --add-parallel
)

COMMON_FLAGS=(
  --mode micro
  --job-flavour "$JOB_FLAVOUR"
  --request-memory "$REQUEST_MEMORY"
  --request-cpus "$REQUEST_CPUS"
  --threads "$THREADS"
  --events "$EVENTS"
  --view-radius-cm "$VIEW_RADIUS_CM"

  --draw-avalanche-lines
  --max-plotted-avalanche-seeds "$MAX_PLOTTED_AVALANCHE_SEEDS"

  --single-electron-avalanche
  --seed-t-ns "$SEED_T_NS"
  --seed-energy-eV "$SEED_ENERGY_EV"
  --seed-dx "$SEED_DX"
  --seed-dy "$SEED_DY"
  --seed-dz "$SEED_DZ"

  --export-avalanche-endpoints
  --export-avalanche-drift-lines
  --avalanche-endpoints-filename "$AVALANCHE_ENDPOINTS_FILENAME"
  --avalanche-drift-lines-filename "$AVALANCHE_DRIFT_LINES_FILENAME"
  --avalanche-export-micro-only

  --no-cell
  --no-field-map
  --no-potential-map
  --no-field-lines
  --no-drift-lines
  --no-radial-profiles

  --debug
)

if [[ -n "$PRIMARY_READOUT_WIRE_LABEL" ]]; then
  COMMON_FLAGS+=(--primary-readout-wire-label "$PRIMARY_READOUT_WIRE_LABEL")
fi

# -----------------------------
# Helpers
# -----------------------------
sanitize_tag() {
  local s="$1"
  s="${s//./p}"
  s="${s// /_}"
  s="${s//-/_minus_}"
  s="${s//+/_plus_}"
  s="${s//\//_}"
  echo "$s"
}

submit_count=0

# -----------------------------
# Submission loop
# -----------------------------
for geometry in "${GEOMETRIES[@]}"; do
  for gas in "${GASES[@]}"; do
    for field_v in "${FIELD_VOLTAGES[@]}"; do
      for dist in "${DISTANCES[@]}"; do
        for seed_x in "${SEED_X_VALUES[@]}"; do
          for seed_y in "${SEED_Y_VALUES[@]}"; do
            for seed_z in "${SEED_Z_VALUES[@]}"; do

              dist_tag="$(sanitize_tag "${dist}dist")"
              vf_tag="$(sanitize_tag "vf${field_v}")"
              vs_tag="$(sanitize_tag "vs${VOLT_START}_to_${VOLT_STOP}_step_${VOLT_STEP}")"
              sx_tag="$(sanitize_tag "sx${seed_x}")"
              sy_tag="$(sanitize_tag "sy${seed_y}")"
              sz_tag="$(sanitize_tag "sz${seed_z}")"

              batch_prefix="fd_micro_${geometry}_driftlines_${vs_tag}_${vf_tag}_${dist_tag}_${sx_tag}_${sy_tag}_${sz_tag}"

              echo
              echo "[submit] geometry=${geometry} gas=${gas} fieldV=${field_v} dist=${dist} seed=(${seed_x},${seed_y},${seed_z})"
              echo "[submit] batch_prefix=${batch_prefix}"

              bash "$SUBMIT_SCRIPT" \
                --exe "$FD_EXE" \
                --geometries "$geometry" \
                --gases "$gas" \
                --volt-start "$VOLT_START" \
                --volt-stop "$VOLT_STOP" \
                --volt-step "$VOLT_STEP" \
                --field-voltages "$field_v" \
                --distances "$dist" \
                --batch-prefix "$batch_prefix" \
                --output-root "$OUTPUT_ROOT" \
                "${ORIENTATION_FLAGS[@]}" \
                "${COMMON_FLAGS[@]}" \
                --seed-x-cm "$seed_x" \
                --seed-y-cm "$seed_y" \
                --seed-z-cm "$seed_z"

              submit_count=$((submit_count + 1))
            done
          done
        done
      done
    done
  done
done

echo
echo "[done] submitted ${submit_count} family job(s)"