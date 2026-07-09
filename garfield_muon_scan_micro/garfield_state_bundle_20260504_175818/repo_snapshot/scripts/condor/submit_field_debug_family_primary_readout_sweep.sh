#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Submit one field-debug family job per primary readout label for a multisense geometry.

This is a thin wrapper around:
  scripts/condor/submit_field_debug_family.sh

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
  --exe /abs/path/to/field_debug_visualizer
  --geometry-name NAME

Optional:
  --readout-labels CSV
      Explicit CSV list of readout labels to sweep.
      Default for 3x3 IDEA grids:
        sense_r0_c0,sense_r0_c1,sense_r0_c2,
        sense_r1_c0,sense_r1_c1,sense_r1_c2,
        sense_r2_c0,sense_r2_c1,sense_r2_c2

Core scan options:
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
  --request-cpus N
  --logdir DIR

Orientation flags:
  --add-parallel
  --include-transverse

Field-debug options:
  --view-radius-cm FLOAT
  --n-field-samples INT
  --events INT
  --threads INT
  --max-plotted-electrons INT
  --n-field-line-seeds INT
  --field-line-max-steps INT
  --field-line-step-cm FLOAT

Radial/profile options:
  --n-radial-samples INT
  --radial-rmax-cm FLOAT
  --field-thresholds-kvcm CSV
  --no-radial-profiles

Avalanche options:
  --draw-avalanche-lines
  --max-plotted-avalanche-seeds INT

Single-electron avalanche seed:
  --single-electron-avalanche
  --seed-x-cm VALUE
  --seed-y-cm VALUE
  --seed-z-cm VALUE
  --seed-t-ns VALUE
  --seed-energy-eV VALUE
  --seed-dx VALUE
  --seed-dy VALUE
  --seed-dz VALUE

Export options:
  --export-avalanche-endpoints
  --export-avalanche-collisions
  --export-avalanche-drift-lines
  --avalanche-endpoints-filename NAME
  --avalanche-collisions-filename NAME
  --avalanche-drift-lines-filename NAME
  --avalanche-export-micro-only
  --no-json-summary

Plot toggles:
  --no-cell
  --no-equipotentials
  --no-field-map
  --no-potential-map
  --no-field-lines
  --no-drift-lines
  --no-drift-background

Misc:
  --debug

Example:
  bash scripts/condor/submit_field_debug_family_primary_readout_sweep.sh \
    --exe ./build/field_debug_visualizer \
    --geometry-name idea_cells_3x3 \
    --mode micro \
    --gases arco2_85_15 \
    --field-voltages -300 \
    --volt-start 1000 \
    --volt-stop 1000 \
    --volt-step 100 \
    --distances 0.01 \
    --batch-prefix idea3x3_fd_readout_sweep \
    --output-root /eos/user/c/cglenn/garfield_OUT \
    --view-radius-cm 2.5 \
    --export-avalanche-drift-lines
EOF
}

EXE=""
GEOMETRY_NAME=""
READOUT_LABELS="sense_r0_c0,sense_r0_c1,sense_r0_c2,sense_r1_c0,sense_r1_c1,sense_r1_c2,sense_r2_c0,sense_r2_c1,sense_r2_c2"

MODE="macro"
GASES="arco2_85_15"
FIELD_VOLTAGES="0"
VOLT_START=""
VOLT_STOP=""
VOLT_STEP=""
DISTANCES=""
BATCH_PREFIX="field_debug_primary_readout_sweep"
OUTPUT_ROOT_BASE="/eos/user/c/cglenn/garfield_OUT"
JOB_FLAVOUR="nextweek"
REQUEST_MEMORY="8 GB"
REQUEST_CPUS=""
LOGDIR=""

ADD_PARALLEL=""
INCLUDE_TRANSVERSE=""

VIEW_RADIUS_CM=""
N_FIELD_SAMPLES=""
EVENTS=""
THREADS=""
MAX_PLOTTED_ELECTRONS=""
N_FIELD_LINE_SEEDS=""
FIELD_LINE_MAX_STEPS=""
FIELD_LINE_STEP_CM=""

N_RADIAL_SAMPLES=""
RADIAL_RMAX_CM=""
FIELD_THRESHOLDS_KVCM=""
NO_RADIAL_PROFILES=""

DRAW_AVALANCHE_LINES=""
MAX_PLOTTED_AVALANCHE_SEEDS=""

SINGLE_ELECTRON_AVALANCHE=""
SEED_X_CM=""
SEED_Y_CM=""
SEED_Z_CM=""
SEED_T_NS=""
SEED_ENERGY_EV=""
SEED_DX=""
SEED_DY=""
SEED_DZ=""

EXPORT_AVALANCHE_ENDPOINTS=""
EXPORT_AVALANCHE_COLLISIONS=""
EXPORT_AVALANCHE_DRIFT_LINES=""
AVALANCHE_ENDPOINTS_FILENAME=""
AVALANCHE_COLLISIONS_FILENAME=""
AVALANCHE_DRIFT_LINES_FILENAME=""
AVALANCHE_EXPORT_MICRO_ONLY=""
NO_JSON_SUMMARY=""

NO_CELL=""
NO_EQUIPOTENTIALS=""
NO_FIELD_MAP=""
NO_POTENTIAL_MAP=""
NO_FIELD_LINES=""
NO_DRIFT_LINES=""
NO_DRIFT_BACKGROUND=""

DEBUG_FLAG=""

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BASE_SUBMITTER="$REPO_ROOT/scripts/condor/submit_field_debug_family.sh"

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
    --request-cpus) REQUEST_CPUS="$2"; shift 2 ;;
    --logdir) LOGDIR="$2"; shift 2 ;;

    --add-parallel) ADD_PARALLEL="1"; shift ;;
    --include-transverse) INCLUDE_TRANSVERSE="1"; shift ;;

    --view-radius-cm) VIEW_RADIUS_CM="$2"; shift 2 ;;
    --n-field-samples) N_FIELD_SAMPLES="$2"; shift 2 ;;
    --events) EVENTS="$2"; shift 2 ;;
    --threads) THREADS="$2"; shift 2 ;;
    --max-plotted-electrons) MAX_PLOTTED_ELECTRONS="$2"; shift 2 ;;
    --n-field-line-seeds) N_FIELD_LINE_SEEDS="$2"; shift 2 ;;
    --field-line-max-steps) FIELD_LINE_MAX_STEPS="$2"; shift 2 ;;
    --field-line-step-cm) FIELD_LINE_STEP_CM="$2"; shift 2 ;;

    --n-radial-samples) N_RADIAL_SAMPLES="$2"; shift 2 ;;
    --radial-rmax-cm) RADIAL_RMAX_CM="$2"; shift 2 ;;
    --field-thresholds-kvcm) FIELD_THRESHOLDS_KVCM="$2"; shift 2 ;;
    --no-radial-profiles) NO_RADIAL_PROFILES="1"; shift ;;

    --draw-avalanche-lines) DRAW_AVALANCHE_LINES="1"; shift ;;
    --max-plotted-avalanche-seeds) MAX_PLOTTED_AVALANCHE_SEEDS="$2"; shift 2 ;;

    --single-electron-avalanche) SINGLE_ELECTRON_AVALANCHE="1"; shift ;;
    --seed-x-cm) SEED_X_CM="$2"; shift 2 ;;
    --seed-y-cm) SEED_Y_CM="$2"; shift 2 ;;
    --seed-z-cm) SEED_Z_CM="$2"; shift 2 ;;
    --seed-t-ns) SEED_T_NS="$2"; shift 2 ;;
    --seed-energy-eV) SEED_ENERGY_EV="$2"; shift 2 ;;
    --seed-dx) SEED_DX="$2"; shift 2 ;;
    --seed-dy) SEED_DY="$2"; shift 2 ;;
    --seed-dz) SEED_DZ="$2"; shift 2 ;;

    --export-avalanche-endpoints) EXPORT_AVALANCHE_ENDPOINTS="1"; shift ;;
    --export-avalanche-collisions) EXPORT_AVALANCHE_COLLISIONS="1"; shift ;;
    --export-avalanche-drift-lines) EXPORT_AVALANCHE_DRIFT_LINES="1"; shift ;;
    --avalanche-endpoints-filename) AVALANCHE_ENDPOINTS_FILENAME="$2"; shift 2 ;;
    --avalanche-collisions-filename) AVALANCHE_COLLISIONS_FILENAME="$2"; shift 2 ;;
    --avalanche-drift-lines-filename) AVALANCHE_DRIFT_LINES_FILENAME="$2"; shift 2 ;;
    --avalanche-export-micro-only) AVALANCHE_EXPORT_MICRO_ONLY="1"; shift ;;
    --no-json-summary) NO_JSON_SUMMARY="1"; shift ;;

    --no-cell) NO_CELL="1"; shift ;;
    --no-equipotentials) NO_EQUIPOTENTIALS="1"; shift ;;
    --no-field-map) NO_FIELD_MAP="1"; shift ;;
    --no-potential-map) NO_POTENTIAL_MAP="1"; shift ;;
    --no-field-lines) NO_FIELD_LINES="1"; shift ;;
    --no-drift-lines) NO_DRIFT_LINES="1"; shift ;;
    --no-drift-background) NO_DRIFT_BACKGROUND="1"; shift ;;

    --debug) DEBUG_FLAG="1"; shift ;;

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
    --field-voltages "$FIELD_VOLTAGES"
    --volt-start "$VOLT_START"
    --volt-stop "$VOLT_STOP"
    --volt-step "$VOLT_STEP"
    --batch-prefix "$LABEL_BATCH_PREFIX"
    --output-root "$LABEL_OUTPUT_ROOT"
    --job-flavour "$JOB_FLAVOUR"
    --request-memory "$REQUEST_MEMORY"
    --logdir "$LABEL_LOGDIR"
    --primary-readout-wire-label "$READOUT_LABEL"
  )

  if [[ -n "$REQUEST_CPUS" ]]; then
    CMD+=(--request-cpus "$REQUEST_CPUS")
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

  if [[ -n "$VIEW_RADIUS_CM" ]]; then
    CMD+=(--view-radius-cm "$VIEW_RADIUS_CM")
  fi
  if [[ -n "$N_FIELD_SAMPLES" ]]; then
    CMD+=(--n-field-samples "$N_FIELD_SAMPLES")
  fi
  if [[ -n "$EVENTS" ]]; then
    CMD+=(--events "$EVENTS")
  fi
  if [[ -n "$THREADS" ]]; then
    CMD+=(--threads "$THREADS")
  fi
  if [[ -n "$MAX_PLOTTED_ELECTRONS" ]]; then
    CMD+=(--max-plotted-electrons "$MAX_PLOTTED_ELECTRONS")
  fi
  if [[ -n "$N_FIELD_LINE_SEEDS" ]]; then
    CMD+=(--n-field-line-seeds "$N_FIELD_LINE_SEEDS")
  fi
  if [[ -n "$FIELD_LINE_MAX_STEPS" ]]; then
    CMD+=(--field-line-max-steps "$FIELD_LINE_MAX_STEPS")
  fi
  if [[ -n "$FIELD_LINE_STEP_CM" ]]; then
    CMD+=(--field-line-step-cm "$FIELD_LINE_STEP_CM")
  fi

  if [[ -n "$N_RADIAL_SAMPLES" ]]; then
    CMD+=(--n-radial-samples "$N_RADIAL_SAMPLES")
  fi
  if [[ -n "$RADIAL_RMAX_CM" ]]; then
    CMD+=(--radial-rmax-cm "$RADIAL_RMAX_CM")
  fi
  if [[ -n "$FIELD_THRESHOLDS_KVCM" ]]; then
    CMD+=(--field-thresholds-kvcm "$FIELD_THRESHOLDS_KVCM")
  fi
  if [[ -n "$NO_RADIAL_PROFILES" ]]; then
    CMD+=(--no-radial-profiles)
  fi

  if [[ -n "$DRAW_AVALANCHE_LINES" ]]; then
    CMD+=(--draw-avalanche-lines)
  fi
  if [[ -n "$MAX_PLOTTED_AVALANCHE_SEEDS" ]]; then
    CMD+=(--max-plotted-avalanche-seeds "$MAX_PLOTTED_AVALANCHE_SEEDS")
  fi

  if [[ -n "$SINGLE_ELECTRON_AVALANCHE" ]]; then
    CMD+=(--single-electron-avalanche)
  fi
  if [[ -n "$SEED_X_CM" ]]; then
    CMD+=(--seed-x-cm "$SEED_X_CM")
  fi
  if [[ -n "$SEED_Y_CM" ]]; then
    CMD+=(--seed-y-cm "$SEED_Y_CM")
  fi
  if [[ -n "$SEED_Z_CM" ]]; then
    CMD+=(--seed-z-cm "$SEED_Z_CM")
  fi
  if [[ -n "$SEED_T_NS" ]]; then
    CMD+=(--seed-t-ns "$SEED_T_NS")
  fi
  if [[ -n "$SEED_ENERGY_EV" ]]; then
    CMD+=(--seed-energy-eV "$SEED_ENERGY_EV")
  fi
  if [[ -n "$SEED_DX" ]]; then
    CMD+=(--seed-dx "$SEED_DX")
  fi
  if [[ -n "$SEED_DY" ]]; then
    CMD+=(--seed-dy "$SEED_DY")
  fi
  if [[ -n "$SEED_DZ" ]]; then
    CMD+=(--seed-dz "$SEED_DZ")
  fi

  if [[ -n "$EXPORT_AVALANCHE_ENDPOINTS" ]]; then
    CMD+=(--export-avalanche-endpoints)
  fi
  if [[ -n "$EXPORT_AVALANCHE_COLLISIONS" ]]; then
    CMD+=(--export-avalanche-collisions)
  fi
  if [[ -n "$EXPORT_AVALANCHE_DRIFT_LINES" ]]; then
    CMD+=(--export-avalanche-drift-lines)
  fi
  if [[ -n "$AVALANCHE_ENDPOINTS_FILENAME" ]]; then
    CMD+=(--avalanche-endpoints-filename "$AVALANCHE_ENDPOINTS_FILENAME")
  fi
  if [[ -n "$AVALANCHE_COLLISIONS_FILENAME" ]]; then
    CMD+=(--avalanche-collisions-filename "$AVALANCHE_COLLISIONS_FILENAME")
  fi
  if [[ -n "$AVALANCHE_DRIFT_LINES_FILENAME" ]]; then
    CMD+=(--avalanche-drift-lines-filename "$AVALANCHE_DRIFT_LINES_FILENAME")
  fi
  if [[ -n "$AVALANCHE_EXPORT_MICRO_ONLY" ]]; then
    CMD+=(--avalanche-export-micro-only)
  fi
  if [[ -n "$NO_JSON_SUMMARY" ]]; then
    CMD+=(--no-json-summary)
  fi

  if [[ -n "$NO_CELL" ]]; then
    CMD+=(--no-cell)
  fi
  if [[ -n "$NO_EQUIPOTENTIALS" ]]; then
    CMD+=(--no-equipotentials)
  fi
  if [[ -n "$NO_FIELD_MAP" ]]; then
    CMD+=(--no-field-map)
  fi
  if [[ -n "$NO_POTENTIAL_MAP" ]]; then
    CMD+=(--no-potential-map)
  fi
  if [[ -n "$NO_FIELD_LINES" ]]; then
    CMD+=(--no-field-lines)
  fi
  if [[ -n "$NO_DRIFT_LINES" ]]; then
    CMD+=(--no-drift-lines)
  fi
  if [[ -n "$NO_DRIFT_BACKGROUND" ]]; then
    CMD+=(--no-drift-background)
  fi

  if [[ -n "$DEBUG_FLAG" ]]; then
    CMD+=(--debug)
  fi

  echo
  echo "[field-debug-readout-sweep] submitting for primary readout: $READOUT_LABEL"
  echo "[field-debug-readout-sweep] batch-prefix : $LABEL_BATCH_PREFIX"
  echo "[field-debug-readout-sweep] output-root  : $LABEL_OUTPUT_ROOT"
  echo "[field-debug-readout-sweep] logdir       : $LABEL_LOGDIR"

  "${CMD[@]}"
done

echo
echo "[field-debug-readout-sweep] completed submissions"
echo "[field-debug-readout-sweep] top-level logdir: $LOGDIR"