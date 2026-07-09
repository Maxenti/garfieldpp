#!/usr/bin/env bash
set -euo pipefail

# DOC:
# Summary:
#   Local/manual runner for the idea_response_map executable.
#
# Status:
#   authoritative
#
# Usage:
#   bash scripts/run_idea_response_map.sh
#
#   BUILD_FIRST=1 \
#   GAS_NAME=arco2_85_15 \
#   GEOMETRY_NAME=idea_single_cell_25um_carbon_sense \
#   SENSE_VOLTAGE_V=1000 \
#   FIELD_VOLTAGE_V=-300 \
#   R_BINS=4 \
#   PHI_BINS=8 \
#   TRIALS_PER_BIN=10 \
#   WRITE_TRIAL_JSONL=1 \
#   bash scripts/run_idea_response_map.sh
#
#   # Local test of one statistical shard:
#   TRIAL_SHARDS=20 \
#   TRIALS_PER_SHARD=5 \
#   SHARD_INDEX=0 \
#   BASE_RNG_SEED=123456789 \
#   APPEND_SHARD_TO_RUN_TAG=1 \
#   RUN_TAG=local_sharded_test \
#   bash scripts/run_idea_response_map.sh
#
#   # Run shard 7 manually:
#   TRIAL_SHARDS=20 \
#   TRIALS_PER_SHARD=5 \
#   SHARD_INDEX=7 \
#   BASE_RNG_SEED=123456789 \
#   APPEND_SHARD_TO_RUN_TAG=1 \
#   RUN_TAG=local_sharded_test \
#   bash scripts/run_idea_response_map.sh
#
# Inputs:
#   Environment variables listed in --help.
#
# Outputs:
#   Writes idea_response_map output under OUTPUT_ROOT/RUN_TAG or the executable's
#   internally generated run directory convention.
#
# Connects-To:
#   src/idea_response_map.cc
#   scripts/condor/submit_idea_response_map_family.sh
#   scripts/condor/submit_idea_response_map_grid.sh
#   scripts/collect/collect_idea_response_map_results.py
#   scripts/collect/aggregate_idea_response_map_shards.py
#
# Notes:
#   This script does not submit Condor jobs. It is for local/manual runs and
#   local debugging of the same argument surface used by Condor jobs.
# DOC_END

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd "${script_dir}/.." && pwd)"

EXE="${EXE:-${repo_root}/build/idea_response_map}"
OUTPUT_ROOT="${OUTPUT_ROOT:-${repo_root}/OUT/idea_response_map}"
RUN_TAG="${RUN_TAG:-idea_response_map}"
BUILD_FIRST="${BUILD_FIRST:-0}"

GEOMETRY_NAME="${GEOMETRY_NAME:-idea_single_cell_25um_carbon_sense}"
GAS_NAME="${GAS_NAME:-arco2_85_15}"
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

# Non-sharded mode:
#   TRIALS_PER_BIN is passed directly to idea_response_map.
#
# Sharded/manual-test mode:
#   Set TRIAL_SHARDS>1, TRIALS_PER_SHARD, and SHARD_INDEX.
#   The executable still receives --trials-per-bin = TRIALS_PER_SHARD.
#   The final effective trials/bin after external aggregation is:
#     TRIAL_SHARDS * TRIALS_PER_SHARD
TRIALS_PER_BIN="${TRIALS_PER_BIN:-100}"
TRIAL_SHARDS="${TRIAL_SHARDS:-1}"
TRIALS_PER_SHARD="${TRIALS_PER_SHARD:-}"
SHARD_INDEX="${SHARD_INDEX:-}"
BASE_RNG_SEED="${BASE_RNG_SEED:-${RNG_SEED:-123456789}}"
SHARD_SEED_STRIDE="${SHARD_SEED_STRIDE:-1000003}"
APPEND_SHARD_TO_RUN_TAG="${APPEND_SHARD_TO_RUN_TAG:-1}"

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

Purpose:
  Local/manual runner for build/idea_response_map.

Environment overrides:
  Paths / run identity:
    EXE
    OUTPUT_ROOT
    RUN_TAG
    BUILD_FIRST=1

  Geometry / gas:
    GEOMETRY_NAME
    GAS_NAME
    GAS_FILE

  Voltages / scan labels:
    SENSE_VOLTAGE_V
    FIELD_VOLTAGE_V
    BFIELD_LIST_T
    TRACK_ANGLE_DEG_LIST

  Response-map binning:
    R_MIN_CM
    R_MAX_CM
    R_BINS
    PHI_MIN_DEG
    PHI_MAX_DEG
    PHI_BINS
    TRIALS_PER_BIN
    SAMPLING_LINE_LENGTH_CM

  Local statistical sharding test:
    TRIAL_SHARDS
      Number of external shard jobs/runs expected. Default: 1.

    TRIALS_PER_SHARD
      Trials/bin to run in this local shard. If unset, uses TRIALS_PER_BIN.

    SHARD_INDEX
      Optional shard index for local shard testing. If set, RNG seed is computed as:
        BASE_RNG_SEED + SHARD_SEED_STRIDE * SHARD_INDEX

    BASE_RNG_SEED
      Default: RNG_SEED if set, otherwise 123456789.

    SHARD_SEED_STRIDE
      Default: 1000003.

    APPEND_SHARD_TO_RUN_TAG=1
      If SHARD_INDEX is set, append __shardXXXX to RUN_TAG. Default: 1.

  Seed / transport:
    RNG_SEED
    SEED_Z_CM
    SEED_ENERGY_EV
    SEED_DX
    SEED_DY
    SEED_DZ

  Gas-table / runtime:
    FIELD_GRID_MIN_V_PER_CM
    FIELD_GRID_MAX_V_PER_CM
    FIELD_GRID_BINS
    BFIELD_GRID_BINS
    ANGLE_GRID_BINS
    MAX_ELECTRON_ENERGY_EV
    DEAD_REGION_SUCCESS_THRESHOLD
    USE_LINEAR_FIELD_GRID=1
    WRITE_TRIAL_JSONL=1
    DEBUG_FLAG=1

Examples:
  # Small local smoke run:
  R_BINS=4 \
  PHI_BINS=8 \
  TRIALS_PER_BIN=10 \
  GAS_NAME=arco2_85_15 \
  SENSE_VOLTAGE_V=1000 \
  FIELD_VOLTAGE_V=-300 \
  WRITE_TRIAL_JSONL=1 \
  bash scripts/run_idea_response_map.sh

  # One local shard matching the Condor sharding model:
  RUN_TAG=local_sharded_test \
  TRIAL_SHARDS=20 \
  TRIALS_PER_SHARD=5 \
  SHARD_INDEX=0 \
  BASE_RNG_SEED=123456789 \
  GAS_NAME=arco2_85_15 \
  SENSE_VOLTAGE_V=1000 \
  FIELD_VOLTAGE_V=-300 \
  bash scripts/run_idea_response_map.sh

  # Pass through extra executable options:
  bash scripts/run_idea_response_map.sh -- --debug
EOF
}

is_uint_ge_1() {
  local value="$1"
  [[ "$value" =~ ^[0-9]+$ ]] && [[ "$value" -ge 1 ]]
}

is_uint_ge_0() {
  local value="$1"
  [[ "$value" =~ ^[0-9]+$ ]]
}

if [[ "${1:-}" == "--help" || "${1:-}" == "-h" ]]; then
  usage
  exit 0
fi

# Allow optional separator:
#   bash scripts/run_idea_response_map.sh -- --debug
# Without this, the literal "--" would be passed to the executable.
if [[ "${1:-}" == "--" ]]; then
  shift
fi

if ! is_uint_ge_1 "$TRIALS_PER_BIN"; then
  echo "[error] TRIALS_PER_BIN must be an integer >= 1, got: $TRIALS_PER_BIN" >&2
  exit 1
fi

if ! is_uint_ge_1 "$TRIAL_SHARDS"; then
  echo "[error] TRIAL_SHARDS must be an integer >= 1, got: $TRIAL_SHARDS" >&2
  exit 1
fi

if [[ -z "$TRIALS_PER_SHARD" ]]; then
  TRIALS_PER_SHARD="$TRIALS_PER_BIN"
fi

if ! is_uint_ge_1 "$TRIALS_PER_SHARD"; then
  echo "[error] TRIALS_PER_SHARD must be an integer >= 1, got: $TRIALS_PER_SHARD" >&2
  exit 1
fi

if ! is_uint_ge_0 "$BASE_RNG_SEED"; then
  echo "[error] BASE_RNG_SEED must be a non-negative integer, got: $BASE_RNG_SEED" >&2
  exit 1
fi

if ! is_uint_ge_1 "$SHARD_SEED_STRIDE"; then
  echo "[error] SHARD_SEED_STRIDE must be an integer >= 1, got: $SHARD_SEED_STRIDE" >&2
  exit 1
fi

if [[ -n "$SHARD_INDEX" ]]; then
  if ! is_uint_ge_0 "$SHARD_INDEX"; then
    echo "[error] SHARD_INDEX must be a non-negative integer when set, got: $SHARD_INDEX" >&2
    exit 1
  fi

  if [[ "$SHARD_INDEX" -ge "$TRIAL_SHARDS" ]]; then
    echo "[error] SHARD_INDEX=$SHARD_INDEX is outside TRIAL_SHARDS=$TRIAL_SHARDS" >&2
    exit 1
  fi

  RNG_SEED=$((BASE_RNG_SEED + SHARD_SEED_STRIDE * SHARD_INDEX))

  if [[ "$APPEND_SHARD_TO_RUN_TAG" == "1" ]]; then
    printf -v shard_suffix "__shard%04d" "$SHARD_INDEX"
    case "$RUN_TAG" in
      *"$shard_suffix") ;;
      *) RUN_TAG="${RUN_TAG}${shard_suffix}" ;;
    esac
  fi
fi

EFFECTIVE_TRIALS_PER_BIN=$((TRIAL_SHARDS * TRIALS_PER_SHARD))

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
  --trials-per-bin "$TRIALS_PER_SHARD"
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

echo "[run] repo_root=$repo_root"
echo "[run] output_root=$OUTPUT_ROOT"
echo "[run] run_tag=$RUN_TAG"
echo "[run] geometry=$GEOMETRY_NAME"
echo "[run] gas=$GAS_NAME"
echo "[run] sense_voltage_V=$SENSE_VOLTAGE_V"
echo "[run] field_voltage_V=$FIELD_VOLTAGE_V"
echo "[run] bfield_list_T=$BFIELD_LIST_T"
echo "[run] track_angle_deg_list=$TRACK_ANGLE_DEG_LIST"
echo "[run] r_bins=$R_BINS phi_bins=$PHI_BINS"
echo "[run] trial_shards=$TRIAL_SHARDS"
echo "[run] trials_per_shard=$TRIALS_PER_SHARD"
echo "[run] effective_trials_per_bin_after_external_aggregation=$EFFECTIVE_TRIALS_PER_BIN"
if [[ -n "$SHARD_INDEX" ]]; then
  echo "[run] shard_index=$SHARD_INDEX"
  echo "[run] base_rng_seed=$BASE_RNG_SEED"
  echo "[run] shard_seed_stride=$SHARD_SEED_STRIDE"
fi
echo "[run] rng_seed=$RNG_SEED"
echo "[run] command:"
printf '  %q' "${cmd[@]}"
echo

"${cmd[@]}"