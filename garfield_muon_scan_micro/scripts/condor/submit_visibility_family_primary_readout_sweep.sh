#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Submit one visibility-family job per primary readout label for a multisense geometry.

This is a thin wrapper around:
  scripts/condor/submit_visibility_family.sh

It is intended for geometries like:
  - idea_cells_3x3
  - idea_stereo_plus_cells_3x3
  - idea_stereo_minus_cells_3x3

Each readout label gets:
  - its own batch prefix
  - its own output-root subdirectory
  - its own log directory

so that nothing overwrites and every submission/output tree remains separate.

Required:
  --exe /abs/path/to/garfield_cosmic_scope_scan
  --geometry-name NAME

Optional:
  --readout-labels CSV
      Explicit CSV list of readout labels to sweep.
      Default for 3x3 IDEA grids:
        sense_r0_c0,sense_r0_c1,sense_r0_c2,
        sense_r1_c0,sense_r1_c1,sense_r1_c2,
        sense_r2_c0,sense_r2_c1,sense_r2_c2

  --mode macro|micro
  --gases CSV
  --field-voltages CSV
  --volt-start FLOAT
  --volt-stop FLOAT
  --volt-step FLOAT
  --distances CSV
  --batch-prefix NAME
  --output-root DIR
  --job-flavour NAME
  --request-memory MEM
  --logdir DIR

Parallel options:
  --mt
  --threads N
  --events N
  --chunk-size N
  --no-average-events

Orientation flags:
  --add-parallel
  --include-transverse

Examples:
  bash scripts/condor/submit_visibility_family_primary_readout_sweep.sh \
    --exe ./build/garfield_cosmic_scope_scan \
    --geometry-name idea_cells_3x3 \
    --mode micro \
    --gases arco2_85_15 \
    --field-voltages -300 \
    --volt-start 1000 \
    --volt-stop 1000 \
    --volt-step 100 \
    --distances 0.01 \
    --batch-prefix idea3x3_readout_sweep \
    --output-root /eos/user/c/cglenn/garfield_OUT
EOF
}

EXE=""
GEOMETRY_NAME=""
READOUT_LABELS="sense_r0_c0,sense_r0_c1,sense_r0_c2,sense_r1_c0,sense_r1_c1,sense_r1_c2,sense_r2_c0,sense_r2_c1,sense_r2_c2"

MODE="macro"
GASES="air,arco2_70_30,arco2_75_25"
FIELD_VOLTAGES=""
VOLT_START=""
VOLT_STOP=""
VOLT_STEP=""
DISTANCES=""
BATCH_PREFIX="primary_readout_sweep"
OUTPUT_ROOT_BASE="/eos/user/c/cglenn/garfield_OUT"
JOB_FLAVOUR="nextweek"
REQUEST_MEMORY="8 GB"
LOGDIR=""

ADD_PARALLEL=""
INCLUDE_TRANSVERSE=""

MT_ENABLE=""
MT_THREADS=""
MT_EVENTS=""
MT_CHUNK_SIZE=""
MT_AVERAGE_EVENTS=""

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BASE_SUBMITTER="$REPO_ROOT/scripts/condor/submit_visibility_family.sh"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --exe) EXE="$2"; shift 2 ;;
    --geometry-name) GEOMETRY_NAME="$2"; shift 2 ;;
    --readout-labels) READOUT_LABELS="$2"; shift 2 ;;

    --mode) MODE="$2"; shift 2 ;;
    --gases) GASES="$2"; shift 2 ;;
    --field-voltages) FIELD_VOLTAGES="$2"; shift 2 ;;
    --volt-start) VOLT_START="$2"; shift 2 ;;
    --volt-stop) VOLT_STOP="$2"; shift 2 ;;
    --volt-step) VOLT_STEP="$2"; shift 2 ;;
    --distances) DISTANCES="$2"; shift 2 ;;
    --batch-prefix) BATCH_PREFIX="$2"; shift 2 ;;
    --output-root) OUTPUT_ROOT_BASE="$2"; shift 2 ;;
    --job-flavour) JOB_FLAVOUR="$2"; shift 2 ;;
    --request-memory) REQUEST_MEMORY="$2"; shift 2 ;;
    --logdir) LOGDIR="$2"; shift 2 ;;

    --add-parallel) ADD_PARALLEL="1"; shift ;;
    --include-transverse) INCLUDE_TRANSVERSE="1"; shift ;;

    --mt) MT_ENABLE="1"; shift ;;
    --threads) MT_THREADS="$2"; shift 2 ;;
    --events) MT_EVENTS="$2"; shift 2 ;;
    --chunk-size) MT_CHUNK_SIZE="$2"; shift 2 ;;
    --no-average-events) MT_AVERAGE_EVENTS="1"; shift ;;

    --help|-h) usage; exit 0 ;;
    *)
      echo "Unknown argument: $1" >&2
      usage
      exit 1
      ;;
  esac
done

if [[ -z "$EXE" ]]; then
  echo "Missing required --exe" >&2
  usage
  exit 1
fi

if [[ -z "$GEOMETRY_NAME" ]]; then
  echo "Missing required --geometry-name" >&2
  usage
  exit 1
fi

if [[ ! -x "$EXE" ]]; then
  echo "Executable not found or not executable: $EXE" >&2
  exit 1
fi

if [[ ! -x "$BASE_SUBMITTER" ]]; then
  chmod +x "$BASE_SUBMITTER"
fi

timestamp="$(date +%Y%m%d_%H%M%S)"
if [[ -z "$LOGDIR" ]]; then
  LOGDIR="$REPO_ROOT/condor_logs/${BATCH_PREFIX}_${GEOMETRY_NAME}_${timestamp}"
fi
mkdir -p "$LOGDIR"

IFS=',' read -r -a LABEL_ARRAY <<< "$READOUT_LABELS"

for RAW_LABEL in "${LABEL_ARRAY[@]}"; do
  READOUT_LABEL="$(echo "$RAW_LABEL" | xargs)"
  if [[ -z "$READOUT_LABEL" ]]; then
    continue
  fi

  LABEL_BATCH_PREFIX="${BATCH_PREFIX}__${READOUT_LABEL}"
  LABEL_OUTPUT_ROOT="${OUTPUT_ROOT_BASE}/${BATCH_PREFIX}/${GEOMETRY_NAME}/${READOUT_LABEL}"
  LABEL_LOGDIR="${LOGDIR}/${READOUT_LABEL}"

  CMD=(
    bash "$BASE_SUBMITTER"
    --exe "$EXE"
    --mode "$MODE"
    --geometries "$GEOMETRY_NAME"
    --gases "$GASES"
    --batch-prefix "$LABEL_BATCH_PREFIX"
    --output-root "$LABEL_OUTPUT_ROOT"
    --job-flavour "$JOB_FLAVOUR"
    --request-memory "$REQUEST_MEMORY"
    --logdir "$LABEL_LOGDIR"
    --readout-mode primary
    --primary-readout-wire-label "$READOUT_LABEL"
  )

  if [[ -n "$FIELD_VOLTAGES" ]]; then
    CMD+=(--field-voltages "$FIELD_VOLTAGES")
  fi
  if [[ -n "$VOLT_START" ]]; then
    CMD+=(--volt-start "$VOLT_START")
  fi
  if [[ -n "$VOLT_STOP" ]]; then
    CMD+=(--volt-stop "$VOLT_STOP")
  fi
  if [[ -n "$VOLT_STEP" ]]; then
    CMD+=(--volt-step "$VOLT_STEP")
  fi
  if [[ -n "$DISTANCES" ]]; then
    CMD+=(--distances "$DISTANCES")
  fi
  if [[ -n "$ADD_PARALLEL" ]]; then
    CMD+=(--add-parallel)
  fi
  if [[ -n "$INCLUDE_TRANSVERSE" ]]; then
    CMD+=(--include-transverse)
  fi

  if [[ -n "$MT_ENABLE" ]]; then
    CMD+=(--mt)
  fi
  if [[ -n "$MT_THREADS" ]]; then
    CMD+=(--threads "$MT_THREADS")
  fi
  if [[ -n "$MT_EVENTS" ]]; then
    CMD+=(--events "$MT_EVENTS")
  fi
  if [[ -n "$MT_CHUNK_SIZE" ]]; then
    CMD+=(--chunk-size "$MT_CHUNK_SIZE")
  fi
  if [[ -n "$MT_AVERAGE_EVENTS" ]]; then
    CMD+=(--no-average-events)
  fi

  echo
  echo "[readout-sweep] submitting for primary readout: $READOUT_LABEL"
  echo "[readout-sweep] batch-prefix : $LABEL_BATCH_PREFIX"
  echo "[readout-sweep] output-root  : $LABEL_OUTPUT_ROOT"
  echo "[readout-sweep] logdir       : $LABEL_LOGDIR"

  "${CMD[@]}"
done

echo
echo "[readout-sweep] completed submissions"
echo "[readout-sweep] top-level logdir: $LOGDIR"