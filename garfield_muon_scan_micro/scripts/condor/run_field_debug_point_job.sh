#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Run one field-debug point inside an lxplus/Condor job.

Required:
  --exe /abs/path/to/field_debug_visualizer
  --gas-name NAME
  --gas-file /abs/path/to/file.gas
  --geometry-name NAME
  --sense-voltage-V VALUE
  [--field-voltage-V VALUE]
  --x0-cm VALUE
  --y0-cm VALUE
  --z0-cm VALUE
  --dx VALUE
  --dy VALUE
  --dz VALUE
  --track-length-cm VALUE
  --output-dir PATH
  --run-tag TAG

Optional geometry/radius:
  --outer-radius-cm VALUE
  --half-length-cm VALUE
  --sensor-radius-cm VALUE
  --primary-readout-wire-label NAME

Optional EOS stage-out:
  --stageout-dir root://eosuser.cern.ch//eos/...
      After a successful executable run, copy files in --output-dir to this
      remote directory using xrdcp. This keeps large outputs off AFS while
      avoiding direct /eos paths in the Condor submit file.

Optional:
  --view-radius-cm VALUE
  --n-field-samples INT
  --events INT
  --threads INT
  --max-plotted-electrons INT
  --n-field-line-seeds INT
  --field-line-max-steps INT
  --field-line-step-cm VALUE

  Diagnostic options:
  --n-radial-samples INT
  --radial-rmax-cm VALUE
  --field-thresholds-kvcm CSV
  --no-radial-profiles

  Avalanche:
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

  Seed catalog / replay:
  --seed-catalog-only
  --seed-catalog-filename NAME
  --seed-catalog-input PATH
  --seed-start-idx INT
  --seed-count INT

  Export:
  --export-avalanche-endpoints
  --export-avalanche-collisions
  --export-avalanche-drift-lines
  --avalanche-endpoints-filename NAME
  --avalanche-collisions-filename NAME
  --avalanche-drift-lines-filename NAME
  --avalanche-drift-line-source micro|micro_physical|drift|both
      micro = export AvalancheMicroscopic ViewDrift branch lines.
              This is the old-style visible avalanche branch product.
              It is spatial-only and does not include physical t_ns.
      micro_physical = export AvalancheMicroscopic stored electron paths
              as drift-line rows with physical t_ns. Use this for
              physical-time WebGL trail/cumulative animation.
      drift = export separate AvalancheMC drift-only lines.
      both  = export drift-only lines first, then microscopic ViewDrift branch lines.
      Default: micro.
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
EOF
}

EXE=""
GAS_NAME=""
GAS_FILE=""
GEOMETRY_NAME=""
SENSE_VOLTAGE_V=""
FIELD_VOLTAGE_V=""
PRIMARY_READOUT_WIRE_LABEL=""
X0_CM=""
Y0_CM=""
Z0_CM=""
DX=""
DY=""
DZ=""
TRACK_LENGTH_CM=""
OUTER_RADIUS_CM=""
HALF_LENGTH_CM=""
SENSOR_RADIUS_CM=""
OUTPUT_DIR=""
RUN_TAG=""
STAGEOUT_DIR=""

VIEW_RADIUS_CM="2.0"
N_FIELD_SAMPLES="300"
EVENTS="1"
THREADS="1"
MAX_PLOTTED_ELECTRONS="120"
N_FIELD_LINE_SEEDS="28"
FIELD_LINE_MAX_STEPS="2500"
FIELD_LINE_STEP_CM="0.01"

N_RADIAL_SAMPLES="600"
RADIAL_RMAX_CM="0.8"
FIELD_THRESHOLDS_KVCM="20,30,40,50"
NO_RADIAL_PROFILES=0

DRAW_AVALANCHE_LINES=0
MAX_PLOTTED_AVALANCHE_SEEDS="8"

SINGLE_ELECTRON_AVALANCHE=0
SEED_X_CM="0.005"
SEED_Y_CM="0.0"
SEED_Z_CM="0.0"
SEED_T_NS="0.0"
SEED_ENERGY_EV="0.1"
SEED_DX="-1.0"
SEED_DY="0.0"
SEED_DZ="0.0"

SEED_CATALOG_ONLY=0
SEED_CATALOG_FILENAME="seed_catalog.jsonl"
SEED_CATALOG_INPUT=""
SEED_START_IDX="0"
SEED_COUNT="-1"

EXPORT_AVALANCHE_ENDPOINTS=0
EXPORT_AVALANCHE_COLLISIONS=0
EXPORT_AVALANCHE_DRIFT_LINES=0
AVALANCHE_ENDPOINTS_FILENAME="avalanche_endpoints.csv"
AVALANCHE_COLLISIONS_FILENAME="avalanche_collisions.jsonl"
AVALANCHE_DRIFT_LINES_FILENAME="avalanche_drift_lines.jsonl"
AVALANCHE_DRIFT_LINE_SOURCE="micro"
AVALANCHE_EXPORT_MICRO_ONLY=0

NO_CELL=0
NO_EQUIPOTENTIALS=0
NO_FIELD_MAP=0
NO_POTENTIAL_MAP=0
NO_FIELD_LINES=0
NO_DRIFT_LINES=0
NO_DRIFT_BACKGROUND=0
NO_JSON_SUMMARY=0
DEBUG_FLAG=0

while [[ $# -gt 0 ]]; do
  case "$1" in
    --exe) EXE="$2"; shift 2 ;;
    --gas-name) GAS_NAME="$2"; shift 2 ;;
    --gas-file) GAS_FILE="$2"; shift 2 ;;
    --geometry-name) GEOMETRY_NAME="$2"; shift 2 ;;
    --sense-voltage-V) SENSE_VOLTAGE_V="$2"; shift 2 ;;
    --field-voltage-V) FIELD_VOLTAGE_V="$2"; shift 2 ;;
    --primary-readout-wire-label) PRIMARY_READOUT_WIRE_LABEL="$2"; shift 2 ;;
    --x0-cm) X0_CM="$2"; shift 2 ;;
    --y0-cm) Y0_CM="$2"; shift 2 ;;
    --z0-cm) Z0_CM="$2"; shift 2 ;;
    --dx) DX="$2"; shift 2 ;;
    --dy) DY="$2"; shift 2 ;;
    --dz) DZ="$2"; shift 2 ;;
    --track-length-cm) TRACK_LENGTH_CM="$2"; shift 2 ;;
    --outer-radius-cm) OUTER_RADIUS_CM="$2"; shift 2 ;;
    --half-length-cm) HALF_LENGTH_CM="$2"; shift 2 ;;
    --sensor-radius-cm) SENSOR_RADIUS_CM="$2"; shift 2 ;;
    --output-dir) OUTPUT_DIR="$2"; shift 2 ;;
    --run-tag) RUN_TAG="$2"; shift 2 ;;
    --stageout-dir) STAGEOUT_DIR="$2"; shift 2 ;;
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
    --no-radial-profiles) NO_RADIAL_PROFILES=1; shift ;;

    --draw-avalanche-lines) DRAW_AVALANCHE_LINES=1; shift ;;
    --max-plotted-avalanche-seeds) MAX_PLOTTED_AVALANCHE_SEEDS="$2"; shift 2 ;;

    --single-electron-avalanche) SINGLE_ELECTRON_AVALANCHE=1; shift ;;
    --seed-x-cm) SEED_X_CM="$2"; shift 2 ;;
    --seed-y-cm) SEED_Y_CM="$2"; shift 2 ;;
    --seed-z-cm) SEED_Z_CM="$2"; shift 2 ;;
    --seed-t-ns) SEED_T_NS="$2"; shift 2 ;;
    --seed-energy-eV) SEED_ENERGY_EV="$2"; shift 2 ;;
    --seed-dx) SEED_DX="$2"; shift 2 ;;
    --seed-dy) SEED_DY="$2"; shift 2 ;;
    --seed-dz) SEED_DZ="$2"; shift 2 ;;

    --seed-catalog-only) SEED_CATALOG_ONLY=1; shift ;;
    --seed-catalog-filename) SEED_CATALOG_FILENAME="$2"; shift 2 ;;
    --seed-catalog-input) SEED_CATALOG_INPUT="$2"; shift 2 ;;
    --seed-start-idx) SEED_START_IDX="$2"; shift 2 ;;
    --seed-count) SEED_COUNT="$2"; shift 2 ;;

    --export-avalanche-endpoints) EXPORT_AVALANCHE_ENDPOINTS=1; shift ;;
    --export-avalanche-collisions) EXPORT_AVALANCHE_COLLISIONS=1; shift ;;
    --export-avalanche-drift-lines) EXPORT_AVALANCHE_DRIFT_LINES=1; shift ;;
    --avalanche-endpoints-filename) AVALANCHE_ENDPOINTS_FILENAME="$2"; shift 2 ;;
    --avalanche-collisions-filename) AVALANCHE_COLLISIONS_FILENAME="$2"; shift 2 ;;
    --avalanche-drift-lines-filename) AVALANCHE_DRIFT_LINES_FILENAME="$2"; shift 2 ;;
    --avalanche-drift-line-source) AVALANCHE_DRIFT_LINE_SOURCE="$2"; shift 2 ;;
    --avalanche-export-micro-only) AVALANCHE_EXPORT_MICRO_ONLY=1; shift ;;

    --no-cell) NO_CELL=1; shift ;;
    --no-equipotentials) NO_EQUIPOTENTIALS=1; shift ;;
    --no-field-map) NO_FIELD_MAP=1; shift ;;
    --no-potential-map) NO_POTENTIAL_MAP=1; shift ;;
    --no-field-lines) NO_FIELD_LINES=1; shift ;;
    --no-drift-lines) NO_DRIFT_LINES=1; shift ;;
    --no-drift-background) NO_DRIFT_BACKGROUND=1; shift ;;
    --no-json-summary) NO_JSON_SUMMARY=1; shift ;;
    --debug) DEBUG_FLAG=1; shift ;;
    --help|-h) usage; exit 0 ;;
    *) echo "Unknown argument: $1" >&2; usage; exit 1 ;;
  esac
done

required_vars=(
  EXE GAS_NAME GAS_FILE GEOMETRY_NAME SENSE_VOLTAGE_V
  X0_CM Y0_CM Z0_CM DX DY DZ TRACK_LENGTH_CM
  OUTPUT_DIR RUN_TAG
)
for var_name in "${required_vars[@]}"; do
  if [[ -z "${!var_name}" ]]; then
    echo "Missing required argument: ${var_name}" >&2
    usage
    exit 1
  fi
done

case "$AVALANCHE_DRIFT_LINE_SOURCE" in
  micro|micro_physical|drift|both) ;;
  *)
    echo "--avalanche-drift-line-source must be one of: micro, micro_physical, drift, both" >&2
    exit 1
    ;;
esac

if [[ ! -x "$EXE" ]]; then
  echo "Executable not found or not executable: $EXE" >&2
  exit 1
fi
if [[ ! -f "$GAS_FILE" ]]; then
  echo "Gas file not found: $GAS_FILE" >&2
  exit 1
fi

if [[ "$SEED_CATALOG_ONLY" -eq 1 && -n "$SEED_CATALOG_INPUT" ]]; then
  echo "Cannot combine --seed-catalog-only with --seed-catalog-input" >&2
  exit 1
fi

mkdir -p "$OUTPUT_DIR"

set +u
source /cvmfs/sft.cern.ch/lcg/views/LCG_104c/x86_64-el9-gcc13-opt/setup.sh
export GARFIELD_HOME=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp
source "$GARFIELD_HOME/install/share/Garfield/setupGarfield.sh"
set -u

echo "[field-job] host=$(hostname)"
echo "[field-job] pwd=$(pwd)"
echo "[field-job] exe=$EXE"
echo "[field-job] gas_name=$GAS_NAME"
echo "[field-job] gas_file=$GAS_FILE"
echo "[field-job] geometry_name=$GEOMETRY_NAME"
echo "[field-job] sense_voltage_V=$SENSE_VOLTAGE_V"
echo "[field-job] field_voltage_V=${FIELD_VOLTAGE_V:-0}"
if [[ -n "$PRIMARY_READOUT_WIRE_LABEL" ]]; then
  echo "[field-job] primary_readout_wire_label=$PRIMARY_READOUT_WIRE_LABEL"
fi
if [[ -n "$OUTER_RADIUS_CM" ]]; then echo "[field-job] outer_radius_cm=$OUTER_RADIUS_CM"; fi
if [[ -n "$HALF_LENGTH_CM" ]]; then echo "[field-job] half_length_cm=$HALF_LENGTH_CM"; fi
if [[ -n "$SENSOR_RADIUS_CM" ]]; then echo "[field-job] sensor_radius_cm=$SENSOR_RADIUS_CM"; fi
echo "[field-job] output_dir=$OUTPUT_DIR"
echo "[field-job] stageout_dir=$STAGEOUT_DIR"
echo "[field-job] run_tag=$RUN_TAG"
echo "[field-job] threads=$THREADS events=$EVENTS"
echo "[field-job] n_radial_samples=$N_RADIAL_SAMPLES radial_rmax_cm=$RADIAL_RMAX_CM"
echo "[field-job] field_thresholds_kvcm=$FIELD_THRESHOLDS_KVCM"
echo "[field-job] draw_avalanche_lines=$DRAW_AVALANCHE_LINES"
echo "[field-job] max_plotted_avalanche_seeds=$MAX_PLOTTED_AVALANCHE_SEEDS"
echo "[field-job] single_electron_avalanche=$SINGLE_ELECTRON_AVALANCHE"
echo "[field-job] seed_x_cm=$SEED_X_CM"
echo "[field-job] seed_y_cm=$SEED_Y_CM"
echo "[field-job] seed_z_cm=$SEED_Z_CM"
echo "[field-job] seed_t_ns=$SEED_T_NS"
echo "[field-job] seed_energy_eV=$SEED_ENERGY_EV"
echo "[field-job] seed_dx=$SEED_DX"
echo "[field-job] seed_dy=$SEED_DY"
echo "[field-job] seed_dz=$SEED_DZ"
echo "[field-job] seed_catalog_only=$SEED_CATALOG_ONLY"
echo "[field-job] seed_catalog_filename=$SEED_CATALOG_FILENAME"
echo "[field-job] seed_catalog_input=$SEED_CATALOG_INPUT"
echo "[field-job] seed_start_idx=$SEED_START_IDX"
echo "[field-job] seed_count=$SEED_COUNT"
echo "[field-job] export_avalanche_endpoints=$EXPORT_AVALANCHE_ENDPOINTS"
echo "[field-job] export_avalanche_collisions=$EXPORT_AVALANCHE_COLLISIONS"
echo "[field-job] export_avalanche_drift_lines=$EXPORT_AVALANCHE_DRIFT_LINES"
echo "[field-job] avalanche_endpoints_filename=$AVALANCHE_ENDPOINTS_FILENAME"
echo "[field-job] avalanche_collisions_filename=$AVALANCHE_COLLISIONS_FILENAME"
echo "[field-job] avalanche_drift_lines_filename=$AVALANCHE_DRIFT_LINES_FILENAME"
echo "[field-job] avalanche_drift_line_source=$AVALANCHE_DRIFT_LINE_SOURCE"
echo "[field-job] avalanche_export_micro_only=$AVALANCHE_EXPORT_MICRO_ONLY"
echo "[field-job] no_json_summary=$NO_JSON_SUMMARY"
if [[ "$EXPORT_AVALANCHE_COLLISIONS" -eq 1 ]]; then
  echo "[field-job] export_note=current JSONL contains run/event/geometry/electron headers plus electron_point records with local field and potential payloads"
fi
if [[ "$EXPORT_AVALANCHE_DRIFT_LINES" -eq 1 ]]; then
  echo "[field-job] export_note=drift-line JSONL source is controlled by --avalanche-drift-line-source"
fi

export OMP_NUM_THREADS="$THREADS"
unset OMP_THREAD_LIMIT || true
unset GOMP_CPU_AFFINITY || true

cmd=(
  "$EXE"
  --gas-file "$GAS_FILE"
  --gas-name "$GAS_NAME"
  --geometry-name "$GEOMETRY_NAME"
  --sense-voltage-V "$SENSE_VOLTAGE_V"
  --x0-cm "$X0_CM"
  --y0-cm "$Y0_CM"
  --z0-cm "$Z0_CM"
  --dx "$DX"
  --dy "$DY"
  --dz "$DZ"
  --track-length-cm "$TRACK_LENGTH_CM"
  --output-dir "$OUTPUT_DIR"
  --run-tag "$RUN_TAG"
  --view-radius-cm "$VIEW_RADIUS_CM"
  --n-field-samples "$N_FIELD_SAMPLES"
  --events "$EVENTS"
  --threads "$THREADS"
  --mt
  --max-plotted-electrons "$MAX_PLOTTED_ELECTRONS"
  --n-field-line-seeds "$N_FIELD_LINE_SEEDS"
  --field-line-max-steps "$FIELD_LINE_MAX_STEPS"
  --field-line-step-cm "$FIELD_LINE_STEP_CM"
  --n-radial-samples "$N_RADIAL_SAMPLES"
  --radial-rmax-cm "$RADIAL_RMAX_CM"
  --field-thresholds-kvcm "$FIELD_THRESHOLDS_KVCM"
  --max-plotted-avalanche-seeds "$MAX_PLOTTED_AVALANCHE_SEEDS"
  --seed-x-cm "$SEED_X_CM"
  --seed-y-cm "$SEED_Y_CM"
  --seed-z-cm "$SEED_Z_CM"
  --seed-t-ns "$SEED_T_NS"
  --seed-energy-eV "$SEED_ENERGY_EV"
  --seed-dx "$SEED_DX"
  --seed-dy "$SEED_DY"
  --seed-dz "$SEED_DZ"
  --seed-catalog-filename "$SEED_CATALOG_FILENAME"
  --seed-start-idx "$SEED_START_IDX"
  --seed-count "$SEED_COUNT"
  --avalanche-endpoints-filename "$AVALANCHE_ENDPOINTS_FILENAME"
  --avalanche-collisions-filename "$AVALANCHE_COLLISIONS_FILENAME"
  --avalanche-drift-lines-filename "$AVALANCHE_DRIFT_LINES_FILENAME"
  --avalanche-drift-line-source "$AVALANCHE_DRIFT_LINE_SOURCE"
)

if [[ -n "$FIELD_VOLTAGE_V" ]]; then
  cmd+=(--field-voltage-V "$FIELD_VOLTAGE_V")
fi
if [[ -n "$PRIMARY_READOUT_WIRE_LABEL" ]]; then
  cmd+=(--primary-readout-wire-label "$PRIMARY_READOUT_WIRE_LABEL")
fi
if [[ -n "$OUTER_RADIUS_CM" ]]; then
  cmd+=(--outer-radius-cm "$OUTER_RADIUS_CM")
fi
if [[ -n "$HALF_LENGTH_CM" ]]; then
  cmd+=(--half-length-cm "$HALF_LENGTH_CM")
fi
if [[ -n "$SENSOR_RADIUS_CM" ]]; then
  cmd+=(--sensor-radius-cm "$SENSOR_RADIUS_CM")
fi

if [[ "$NO_RADIAL_PROFILES" -eq 1 ]]; then cmd+=(--no-radial-profiles); fi
if [[ "$DRAW_AVALANCHE_LINES" -eq 1 ]]; then cmd+=(--draw-avalanche-lines); fi
if [[ "$SINGLE_ELECTRON_AVALANCHE" -eq 1 ]]; then cmd+=(--single-electron-avalanche); fi
if [[ "$SEED_CATALOG_ONLY" -eq 1 ]]; then cmd+=(--seed-catalog-only); fi
if [[ -n "$SEED_CATALOG_INPUT" ]]; then cmd+=(--seed-catalog-input "$SEED_CATALOG_INPUT"); fi
if [[ "$EXPORT_AVALANCHE_ENDPOINTS" -eq 1 ]]; then cmd+=(--export-avalanche-endpoints); fi
if [[ "$EXPORT_AVALANCHE_COLLISIONS" -eq 1 ]]; then cmd+=(--export-avalanche-collisions); fi
if [[ "$EXPORT_AVALANCHE_DRIFT_LINES" -eq 1 ]]; then cmd+=(--export-avalanche-drift-lines); fi
if [[ "$AVALANCHE_EXPORT_MICRO_ONLY" -eq 1 ]]; then cmd+=(--avalanche-export-micro-only); fi
if [[ "$NO_CELL" -eq 1 ]]; then cmd+=(--no-cell); fi
if [[ "$NO_EQUIPOTENTIALS" -eq 1 ]]; then cmd+=(--no-equipotentials); fi
if [[ "$NO_FIELD_MAP" -eq 1 ]]; then cmd+=(--no-field-map); fi
if [[ "$NO_POTENTIAL_MAP" -eq 1 ]]; then cmd+=(--no-potential-map); fi
if [[ "$NO_FIELD_LINES" -eq 1 ]]; then cmd+=(--no-field-lines); fi
if [[ "$NO_DRIFT_LINES" -eq 1 ]]; then cmd+=(--no-drift-lines); fi
if [[ "$NO_DRIFT_BACKGROUND" -eq 1 ]]; then cmd+=(--no-drift-background); fi
if [[ "$NO_JSON_SUMMARY" -eq 1 ]]; then cmd+=(--no-json-summary); fi
if [[ "$DEBUG_FLAG" -eq 1 ]]; then cmd+=(--verbose); fi

printf '[field-job] command='
printf ' %q' "${cmd[@]}"
printf '\n'

set +e
"${cmd[@]}"
rc=$?
set -e

echo "[field-job] exit_code=$rc"

if [[ "$rc" -ne 0 ]]; then
  echo "[field-job] executable failed; skipping stage-out" >&2
  exit "$rc"
fi

if [[ -n "$STAGEOUT_DIR" ]]; then
  echo "[field-job] stage-out requested: $STAGEOUT_DIR"

  if ! command -v xrdcp >/dev/null 2>&1; then
    echo "[field-job] ERROR: xrdcp not found in PATH" >&2
    exit 3
  fi

  # Create remote EOS directory if xrdfs is available. The remote path for
  # root://eosuser.cern.ch//eos/... is /eos/...
  if command -v xrdfs >/dev/null 2>&1; then
    remote_path="${STAGEOUT_DIR#root://eosuser.cern.ch/}"
    echo "[field-job] creating remote EOS directory: $remote_path"
    xrdfs eosuser.cern.ch mkdir -p "$remote_path" || true
  fi

  if [[ ! -d "$OUTPUT_DIR" ]]; then
    echo "[field-job] ERROR: output directory missing before stage-out: $OUTPUT_DIR" >&2
    exit 4
  fi

  n_files=0
  while IFS= read -r -d '' f; do
    base="$(basename "$f")"
    echo "[field-job] xrdcp -f $f $STAGEOUT_DIR/$base"
    xrdcp -f "$f" "$STAGEOUT_DIR/$base"
    n_files=$((n_files + 1))
  done < <(find "$OUTPUT_DIR" -maxdepth 1 -type f -print0)

  echo "[field-job] staged files: $n_files"
fi

exit 0