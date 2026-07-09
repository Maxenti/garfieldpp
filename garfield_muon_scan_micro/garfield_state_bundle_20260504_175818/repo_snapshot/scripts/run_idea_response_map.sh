#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd "${script_dir}/.." && pwd)"

EXE="${EXE:-${repo_root}/build/idea_response_map}"
OUTPUT_ROOT="${OUTPUT_ROOT:-${repo_root}/OUT/idea_response_map}"
RUN_TAG="${RUN_TAG:-idea_response_map}"
BUILD_FIRST="${BUILD_FIRST:-0}"

GEOMETRY_NAME="${GEOMETRY_NAME:-idea_single_cell_25um_carbon_sense}"
GAS_NAME="${GAS_NAME:-air}"
GAS_FILE="${GAS_FILE:-}"

SENSE_VOLTAGE_V="${SENSE_VOLTAGE_V:-1000}"
FIELD_VOLTAGE_V="${FIELD_VOLTAGE_V:-0}"

BFIELD_LIST_T="${BFIELD_LIST_T:-0}"
TRACK_ANGLE_DEG_LIST="${TRACK_ANGLE_DEG_LIST:-0}"

R_MIN_CM="${R_MIN_CM:-0.01}"
R_MAX_CM="${R_MAX_CM:-0.70}"
R_BINS="${R_BINS:-20}"

PHI_MIN_DEG="${PHI_MIN_DEG:--180}"
PHI_MAX_DEG="${PHI_MAX_DEG:-180}"
PHI_BINS="${PHI_BINS:-36}"

TRIALS_PER_BIN="${TRIALS_PER_BIN:-100}"
SAMPLING_LINE_LENGTH_CM="${SAMPLING_LINE_LENGTH_CM:-0.0}"
RNG_SEED="${RNG_SEED:-123456789}"

SEED_Z_CM="${SEED_Z_CM:-0.0}"
SEED_ENERGY_EV="${SEED_ENERGY_EV:-0.1}"
SEED_DX="${SEED_DX:--1.0}"
SEED_DY="${SEED_DY:-0.0}"
SEED_DZ="${SEED_DZ:-0.0}"

FIELD_GRID_MIN_V_PER_CM="${FIELD_GRID_MIN_V_PER_CM:-0.1}"
FIELD_GRID_MAX_V_PER_CM="${FIELD_GRID_MAX_V_PER_CM:-5.0e5}"
FIELD_GRID_BINS="${FIELD_GRID_BINS:-120}"
BFIELD_GRID_BINS="${BFIELD_GRID_BINS:-3}"
ANGLE_GRID_BINS="${ANGLE_GRID_BINS:-3}"
MAX_ELECTRON_ENERGY_EV="${MAX_ELECTRON_ENERGY_EV:-200.0}"
DEAD_REGION_SUCCESS_THRESHOLD="${DEAD_REGION_SUCCESS_THRESHOLD:-0.50}"

WRITE_TRIAL_JSONL="${WRITE_TRIAL_JSONL:-0}"
USE_LINEAR_FIELD_GRID="${USE_LINEAR_FIELD_GRID:-0}"
DEBUG_FLAG="${DEBUG_FLAG:-0}"

usage() {
  cat <<'EOF'
Usage:
  bash scripts/run_idea_response_map.sh [-- extra args for idea_response_map]

Environment overrides:
  EXE, OUTPUT_ROOT, RUN_TAG
  GEOMETRY_NAME, GAS_NAME, GAS_FILE
  SENSE_VOLTAGE_V, FIELD_VOLTAGE_V
  BFIELD_LIST_T, TRACK_ANGLE_DEG_LIST
  R_MIN_CM, R_MAX_CM, R_BINS
  PHI_MIN_DEG, PHI_MAX_DEG, PHI_BINS
  TRIALS_PER_BIN, SAMPLING_LINE_LENGTH_CM, RNG_SEED
  SEED_Z_CM, SEED_ENERGY_EV, SEED_DX, SEED_DY, SEED_DZ
  FIELD_GRID_MIN_V_PER_CM, FIELD_GRID_MAX_V_PER_CM, FIELD_GRID_BINS
  BFIELD_GRID_BINS, ANGLE_GRID_BINS, MAX_ELECTRON_ENERGY_EV
  DEAD_REGION_SUCCESS_THRESHOLD
  WRITE_TRIAL_JSONL=1
  USE_LINEAR_FIELD_GRID=1
  DEBUG_FLAG=1
  BUILD_FIRST=1
EOF
}

if [[ "${1:-}" == "--help" || "${1:-}" == "-h" ]]; then
  usage
  exit 0
fi

if [[ "$BUILD_FIRST" == "1" ]]; then
  cmake -S "$repo_root" -B "$repo_root/build"
  cmake --build "$repo_root/build" -j8
fi

if [[ ! -x "$EXE" ]]; then
  echo "[error] executable not found: $EXE" >&2
  exit 1
fi

mkdir -p "$OUTPUT_ROOT"

cmd=(
  "$EXE"
  --geometry-name "$GEOMETRY_NAME"
  --gas-name "$GAS_NAME"
  --output-root "$OUTPUT_ROOT"
  --run-tag "$RUN_TAG"
  --sense-voltage-V "$SENSE_VOLTAGE_V"
  --field-voltage-V "$FIELD_VOLTAGE_V"
  --bfield-list-T "$BFIELD_LIST_T"
  --track-angle-deg-list "$TRACK_ANGLE_DEG_LIST"
  --r-min-cm "$R_MIN_CM"
  --r-max-cm "$R_MAX_CM"
  --r-bins "$R_BINS"
  --phi-min-deg "$PHI_MIN_DEG"
  --phi-max-deg "$PHI_MAX_DEG"
  --phi-bins "$PHI_BINS"
  --trials-per-bin "$TRIALS_PER_BIN"
  --sampling-line-length-cm "$SAMPLING_LINE_LENGTH_CM"
  --rng-seed "$RNG_SEED"
  --seed-z-cm "$SEED_Z_CM"
  --seed-energy-eV "$SEED_ENERGY_EV"
  --seed-dx "$SEED_DX"
  --seed-dy "$SEED_DY"
  --seed-dz "$SEED_DZ"
  --field-grid-min-V-per-cm "$FIELD_GRID_MIN_V_PER_CM"
  --field-grid-max-V-per-cm "$FIELD_GRID_MAX_V_PER_CM"
  --field-grid-bins "$FIELD_GRID_BINS"
  --bfield-grid-bins "$BFIELD_GRID_BINS"
  --angle-grid-bins "$ANGLE_GRID_BINS"
  --max-electron-energy-eV "$MAX_ELECTRON_ENERGY_EV"
  --dead-region-success-threshold "$DEAD_REGION_SUCCESS_THRESHOLD"
)

if [[ -n "$GAS_FILE" ]]; then
  cmd+=(--gas-file "$GAS_FILE")
fi
if [[ "$WRITE_TRIAL_JSONL" == "1" ]]; then
  cmd+=(--write-trial-jsonl)
fi
if [[ "$USE_LINEAR_FIELD_GRID" == "1" ]]; then
  cmd+=(--linear-field-grid)
fi
if [[ "$DEBUG_FLAG" == "1" ]]; then
  cmd+=(--debug)
fi

if [[ $# -gt 0 ]]; then
  cmd+=("$@")
fi

echo "[run] ${cmd[*]}"
"${cmd[@]}"