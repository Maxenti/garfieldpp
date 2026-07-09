#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 8 ]]; then
  cat >&2 <<'USAGE'
Usage:
  run_cosmic_scope_seed_replay_job.sh \
    REPO EXE CATALOG OUTROOT RUN_TAG_BASE SHARD_INDEX SEED_START SEED_COUNT \
    [extra garfield_cosmic_scope_scan args...]

Required positional args:
  REPO          repository root
  EXE           path to build/garfield_cosmic_scope_scan
  CATALOG       seed catalog JSONL
  OUTROOT       output root for replay shards
  RUN_TAG_BASE  base run tag
  SHARD_INDEX   shard number
  SEED_START    flattened seed start index
  SEED_COUNT    number of seeds for this shard

Extra args:
  All remaining args are forwarded to garfield_cosmic_scope_scan before
  seed-catalog replay args are appended.

Example:
  run_cosmic_scope_seed_replay_job.sh "$REPO" "$EXE" "$CATALOG" "$OUTROOT" tag 0 0 25 \
    --geometry-name five_wire_basic_25um_carbon_sense \
    --gas-name arco2_85_15 \
    --sense-voltage-V 1000 \
    --field-voltage-V 0
USAGE
  exit 2
fi

REPO="$1"
EXE="$2"
CATALOG="$3"
OUTROOT="$4"
RUN_TAG_BASE="$5"
SHARD_INDEX="$6"
SEED_START="$7"
SEED_COUNT="$8"
shift 8

printf -v SHARD_TAG "shard_%04d" "$SHARD_INDEX"
RUN_TAG="${RUN_TAG_BASE}_${SHARD_TAG}"
SHARD_OUTROOT="${OUTROOT}/replay_shards/${SHARD_TAG}"

echo "[job] host=$(hostname)"
echo "[job] date=$(date)"
echo "[job] repo=${REPO}"
echo "[job] exe=${EXE}"
echo "[job] catalog=${CATALOG}"
echo "[job] outroot=${OUTROOT}"
echo "[job] shard_index=${SHARD_INDEX}"
echo "[job] seed_start=${SEED_START}"
echo "[job] seed_count=${SEED_COUNT}"
echo "[job] run_tag=${RUN_TAG}"
echo "[job] shard_outroot=${SHARD_OUTROOT}"

if [[ ! -d "$REPO" ]]; then
  echo "[job:error] REPO does not exist: $REPO" >&2
  exit 10
fi

if [[ ! -x "$EXE" ]]; then
  echo "[job:error] EXE not executable: $EXE" >&2
  exit 11
fi

if [[ ! -f "$CATALOG" ]]; then
  echo "[job:error] CATALOG not found: $CATALOG" >&2
  exit 12
fi

mkdir -p "$SHARD_OUTROOT"

# Keep memory/threading controlled on Condor slots.
export OMP_NUM_THREADS="${OMP_NUM_THREADS:-1}"
export MKL_NUM_THREADS="${MKL_NUM_THREADS:-1}"
export OPENBLAS_NUM_THREADS="${OPENBLAS_NUM_THREADS:-1}"
export BLAS_NUM_THREADS="${BLAS_NUM_THREADS:-1}"
export MALLOC_ARENA_MAX="${MALLOC_ARENA_MAX:-2}"

# Force event diagnostics for replay jobs.
export GCSS_WRITE_EVENT_STATS_CSV=1

# Source Garfield environment if available. Keep this non-fatal because some
# interactive shells may already be configured differently.
set +u
if [[ -f /cvmfs/sft.cern.ch/lcg/views/LCG_104c/x86_64-el9-gcc13-opt/setup.sh ]]; then
  source /cvmfs/sft.cern.ch/lcg/views/LCG_104c/x86_64-el9-gcc13-opt/setup.sh
fi

if [[ -z "${GARFIELD_HOME:-}" ]]; then
  export GARFIELD_HOME=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp
fi

if [[ -f "${GARFIELD_HOME}/install/share/Garfield/setupGarfield.sh" ]]; then
  source "${GARFIELD_HOME}/install/share/Garfield/setupGarfield.sh"
fi
set -u

CMD=(
  "$EXE"
  "$@"
  --output-root "$SHARD_OUTROOT"
  --run-tag "$RUN_TAG"
  --seed-catalog-input "$CATALOG"
  --seed-start-idx "$SEED_START"
  --seed-count "$SEED_COUNT"
)

echo "[job] command:"
printf '  %q' "${CMD[@]}"
echo

START_S=$(date +%s)
"${CMD[@]}"
RC=$?
END_S=$(date +%s)

echo "[job] exit_code=${RC}"
echo "[job] elapsed_s=$((END_S - START_S))"

echo "[job] output files:"
find "$SHARD_OUTROOT" -maxdepth 5 -type f | sort || true

exit "$RC"
