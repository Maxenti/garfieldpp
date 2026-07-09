#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Submit one field-debug seed-catalog Condor job.

This runs field_debug_visualizer in:
  --seed-catalog-only

and writes a seed catalog JSONL for a single geometry / gas / voltage / track setup.

Required:
  --exe /abs/path/to/field_debug_visualizer
  --geometry-name NAME
  --gas-name NAME
  --gas-file /abs/path/to/file.gas
  --sense-voltage-V VALUE
  [--field-voltage-V VALUE]
  --x0-cm VALUE
  --y0-cm VALUE
  --z0-cm VALUE
  --dx VALUE
  --dy VALUE
  --dz VALUE
  --track-length-cm VALUE
  --output-dir DIR
  --run-tag TAG

Optional:
  --outer-radius-cm VALUE
  --half-length-cm VALUE
  --sensor-radius-cm VALUE
  --primary-readout-wire-label NAME

  --seed-catalog-filename NAME
  --max-plotted-avalanche-seeds INT

  --view-radius-cm VALUE
  --n-field-samples INT
  --events INT
  --threads INT
  --max-plotted-electrons INT
  --n-field-line-seeds INT
  --field-line-max-steps INT
  --field-line-step-cm VALUE
  --n-radial-samples INT
  --radial-rmax-cm VALUE
  --field-thresholds-kvcm CSV

  --no-cell
  --no-equipotentials
  --no-field-map
  --no-potential-map
  --no-field-lines
  --no-drift-lines
  --no-drift-background
  --no-radial-profiles
  --no-json-summary

Condor:
  --job-flavour NAME
  --request-memory "8 GB"
  --request-cpus N
  --logdir DIR

Misc:
  --debug
EOF
}

usage_die() {
  echo "$1" >&2
  usage
  exit 1
}

EXE=""
GEOMETRY_NAME=""
GAS_NAME=""
GAS_FILE=""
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

OUTPUT_DIR=""
RUN_TAG=""

OUTER_RADIUS_CM="5.0"
HALF_LENGTH_CM="5.0"
SENSOR_RADIUS_CM="5.0"

SEED_CATALOG_FILENAME="seed_catalog.jsonl"
MAX_PLOTTED_AVALANCHE_SEEDS="100"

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

NO_CELL=0
NO_EQUIPOTENTIALS=0
NO_FIELD_MAP=0
NO_POTENTIAL_MAP=0
NO_FIELD_LINES=0
NO_DRIFT_LINES=0
NO_DRIFT_BACKGROUND=0
NO_RADIAL_PROFILES=0
NO_JSON_SUMMARY=0

JOB_FLAVOUR="nextweek"
REQUEST_MEMORY="8 GB"
REQUEST_CPUS="1"
LOGDIR=""
DEBUG_FLAG=0

while [[ $# -gt 0 ]]; do
  case "$1" in
    --exe) EXE="$2"; shift 2 ;;
    --geometry-name) GEOMETRY_NAME="$2"; shift 2 ;;
    --gas-name) GAS_NAME="$2"; shift 2 ;;
    --gas-file) GAS_FILE="$2"; shift 2 ;;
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

    --output-dir) OUTPUT_DIR="$2"; shift 2 ;;
    --run-tag) RUN_TAG="$2"; shift 2 ;;

    --outer-radius-cm) OUTER_RADIUS_CM="$2"; shift 2 ;;
    --half-length-cm) HALF_LENGTH_CM="$2"; shift 2 ;;
    --sensor-radius-cm) SENSOR_RADIUS_CM="$2"; shift 2 ;;

    --seed-catalog-filename) SEED_CATALOG_FILENAME="$2"; shift 2 ;;
    --max-plotted-avalanche-seeds) MAX_PLOTTED_AVALANCHE_SEEDS="$2"; shift 2 ;;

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

    --no-cell) NO_CELL=1; shift ;;
    --no-equipotentials) NO_EQUIPOTENTIALS=1; shift ;;
    --no-field-map) NO_FIELD_MAP=1; shift ;;
    --no-potential-map) NO_POTENTIAL_MAP=1; shift ;;
    --no-field-lines) NO_FIELD_LINES=1; shift ;;
    --no-drift-lines) NO_DRIFT_LINES=1; shift ;;
    --no-drift-background) NO_DRIFT_BACKGROUND=1; shift ;;
    --no-radial-profiles) NO_RADIAL_PROFILES=1; shift ;;
    --no-json-summary) NO_JSON_SUMMARY=1; shift ;;

    --job-flavour) JOB_FLAVOUR="$2"; shift 2 ;;
    --request-memory) REQUEST_MEMORY="$2"; shift 2 ;;
    --request-cpus) REQUEST_CPUS="$2"; shift 2 ;;
    --logdir) LOGDIR="$2"; shift 2 ;;

    --debug) DEBUG_FLAG=1; shift ;;
    --help|-h) usage; exit 0 ;;
    *) usage_die "Unknown argument: $1" ;;
  esac
done

[[ -n "$EXE" ]] || usage_die "Missing required --exe"
[[ -x "$EXE" ]] || usage_die "Executable not found or not executable: $EXE"
[[ -n "$GEOMETRY_NAME" ]] || usage_die "Missing required --geometry-name"
[[ -n "$GAS_NAME" ]] || usage_die "Missing required --gas-name"
[[ -n "$GAS_FILE" ]] || usage_die "Missing required --gas-file"
[[ -f "$GAS_FILE" ]] || usage_die "Gas file not found: $GAS_FILE"
[[ -n "$SENSE_VOLTAGE_V" ]] || usage_die "Missing required --sense-voltage-V"

[[ -n "$X0_CM" ]] || usage_die "Missing required --x0-cm"
[[ -n "$Y0_CM" ]] || usage_die "Missing required --y0-cm"
[[ -n "$Z0_CM" ]] || usage_die "Missing required --z0-cm"
[[ -n "$DX" ]] || usage_die "Missing required --dx"
[[ -n "$DY" ]] || usage_die "Missing required --dy"
[[ -n "$DZ" ]] || usage_die "Missing required --dz"
[[ -n "$TRACK_LENGTH_CM" ]] || usage_die "Missing required --track-length-cm"

[[ -n "$OUTPUT_DIR" ]] || usage_die "Missing required --output-dir"
[[ -n "$RUN_TAG" ]] || usage_die "Missing required --run-tag"

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
RUN_WRAPPER="$REPO_ROOT/scripts/condor/run_field_debug_point_job.sh"
chmod +x "$RUN_WRAPPER"

timestamp="$(date +%Y%m%d_%H%M%S)"
if [[ -z "$LOGDIR" ]]; then
  LOGDIR="$REPO_ROOT/condor_logs/${RUN_TAG}_seed_catalog_${timestamp}"
fi
mkdir -p "$LOGDIR"

submit_file="$LOGDIR/submit_seed_catalog.sub"
args_file="$LOGDIR/arguments.txt"
: > "$args_file"

wrapper_args=(
  --exe "$EXE"
  --gas-name "$GAS_NAME"
  --gas-file "$GAS_FILE"
  --geometry-name "$GEOMETRY_NAME"
  --sense-voltage-V "$SENSE_VOLTAGE_V"
  --x0-cm "$X0_CM"
  --y0-cm "$Y0_CM"
  --z0-cm "$Z0_CM"
  --dx "$DX"
  --dy "$DY"
  --dz "$DZ"
  --track-length-cm "$TRACK_LENGTH_CM"
  --outer-radius-cm "$OUTER_RADIUS_CM"
  --half-length-cm "$HALF_LENGTH_CM"
  --sensor-radius-cm "$SENSOR_RADIUS_CM"
  --output-dir "$OUTPUT_DIR"
  --run-tag "$RUN_TAG"
  --view-radius-cm "$VIEW_RADIUS_CM"
  --n-field-samples "$N_FIELD_SAMPLES"
  --events "$EVENTS"
  --threads "$THREADS"
  --max-plotted-electrons "$MAX_PLOTTED_ELECTRONS"
  --n-field-line-seeds "$N_FIELD_LINE_SEEDS"
  --field-line-max-steps "$FIELD_LINE_MAX_STEPS"
  --field-line-step-cm "$FIELD_LINE_STEP_CM"
  --n-radial-samples "$N_RADIAL_SAMPLES"
  --radial-rmax-cm "$RADIAL_RMAX_CM"
  --field-thresholds-kvcm "$FIELD_THRESHOLDS_KVCM"
  --max-plotted-avalanche-seeds "$MAX_PLOTTED_AVALANCHE_SEEDS"
  --seed-catalog-only
  --seed-catalog-filename "$SEED_CATALOG_FILENAME"
)

if [[ -n "$FIELD_VOLTAGE_V" ]]; then
  wrapper_args+=(--field-voltage-V "$FIELD_VOLTAGE_V")
fi
if [[ -n "$PRIMARY_READOUT_WIRE_LABEL" ]]; then
  wrapper_args+=(--primary-readout-wire-label "$PRIMARY_READOUT_WIRE_LABEL")
fi

if [[ "$NO_CELL" -eq 1 ]]; then wrapper_args+=(--no-cell); fi
if [[ "$NO_EQUIPOTENTIALS" -eq 1 ]]; then wrapper_args+=(--no-equipotentials); fi
if [[ "$NO_FIELD_MAP" -eq 1 ]]; then wrapper_args+=(--no-field-map); fi
if [[ "$NO_POTENTIAL_MAP" -eq 1 ]]; then wrapper_args+=(--no-potential-map); fi
if [[ "$NO_FIELD_LINES" -eq 1 ]]; then wrapper_args+=(--no-field-lines); fi
if [[ "$NO_DRIFT_LINES" -eq 1 ]]; then wrapper_args+=(--no-drift-lines); fi
if [[ "$NO_DRIFT_BACKGROUND" -eq 1 ]]; then wrapper_args+=(--no-drift-background); fi
if [[ "$NO_RADIAL_PROFILES" -eq 1 ]]; then wrapper_args+=(--no-radial-profiles); fi
if [[ "$NO_JSON_SUMMARY" -eq 1 ]]; then wrapper_args+=(--no-json-summary); fi
if [[ "$DEBUG_FLAG" -eq 1 ]]; then wrapper_args+=(--debug); fi

printf '%q ' "${wrapper_args[@]}" >> "$args_file"
printf '\n' >> "$args_file"

cat > "$submit_file" <<EOF
universe = vanilla
executable = ${RUN_WRAPPER}
arguments = \$(ARGS)
output = ${LOGDIR}/\$(ClusterId).\$(ProcId).out
error = ${LOGDIR}/\$(ClusterId).\$(ProcId).err
log = ${LOGDIR}/seed_catalog.log
request_memory = ${REQUEST_MEMORY}
request_cpus = ${REQUEST_CPUS}
+JobFlavour = "${JOB_FLAVOUR}"
should_transfer_files = NO
queue ARGS from ${args_file}
EOF

echo "[seed-catalog-submit] submit file: $submit_file"
echo "[seed-catalog-submit] log dir     : $LOGDIR"
echo "[seed-catalog-submit] output dir  : $OUTPUT_DIR"
echo "[seed-catalog-submit] run_tag     : $RUN_TAG"
echo "[seed-catalog-submit] catalog     : $SEED_CATALOG_FILENAME"

condor_submit "$submit_file"