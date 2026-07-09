#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Submit field-debug jobs for geometry/gas/voltage/distance/orientation families.

This mirrors the core input style of submit_visibility_family.sh, but submits
one field-debug plotting job per scan point.

Required:
  --exe /abs/path/to/field_debug_visualizer

Core scan options:
  --mode macro|micro
  --gases CSV
  --geometries CSV
  --field-voltages CSV
  --volt-start FLOAT
  --volt-stop FLOAT
  --volt-step FLOAT
  --distances CSV
  --batch-prefix NAME

Condor:
  --job-flavour NAME
  --request-memory "8 GB"
  --request-cpus N
  --logdir DIR
  --output-root DIR

Readout:
  --primary-readout-wire-label NAME
      Optional explicit primary readout override for multisense geometries.

Plot options:
  --view-radius-cm FLOAT
  --n-field-samples INT
  --events INT
  --threads INT
  --max-plotted-electrons INT
  --n-field-line-seeds INT
  --field-line-max-steps INT
  --field-line-step-cm FLOAT

New diagnostic options:
  --n-radial-samples INT
  --radial-rmax-cm FLOAT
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
  --avalanche-export-micro-only
  --no-json-summary

Orientation selection:
  Use one or both explicitly:
    --add-parallel
    --include-transverse

Per-orientation explicit track configuration:
  Parallel:
    --parallel-x0-cm VALUE
    --parallel-y0-cm VALUE
    --parallel-z0-cm VALUE
    --parallel-dx VALUE
    --parallel-dy VALUE
    --parallel-dz VALUE
    --parallel-track-length-cm VALUE
    --parallel-distance-axis none|x|y|z     (default: none)
    --parallel-distance-sign VALUE          (default: 1)

  Transverse:
    --transverse-x0-cm VALUE
    --transverse-y0-cm VALUE
    --transverse-z0-cm VALUE
    --transverse-dx VALUE
    --transverse-dy VALUE
    --transverse-dz VALUE
    --transverse-track-length-cm VALUE
    --transverse-distance-axis none|x|y|z   (default: none)
    --transverse-distance-sign VALUE        (default: 1)

Notes:
  - The per-orientation x0/y0/z0 values are the base coordinates.
  - If the corresponding distance-axis is not "none", each distance value is
    applied as:
      coord = base_coord + (distance_sign * distance)
    along that chosen axis.
  - This removes the previous hidden hard-coded geometry assumptions.
  - Seed replay mode still uses the explicit orientation/track metadata here for
    output organization and reproducible job definitions.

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
MODE="macro"
GASES="arco2_85_15"
GEOMETRIES=""
FIELD_VOLTAGES="0"
VOLT_START=""
VOLT_STOP=""
VOLT_STEP=""
DISTANCES=""
ADD_PARALLEL=""
INCLUDE_TRANSVERSE=""
BATCH_PREFIX="field_debug"
JOB_FLAVOUR="nextweek"
REQUEST_MEMORY="8 GB"
REQUEST_CPUS=""
LOGDIR=""
OUTPUT_ROOT_BASE="/eos/user/c/cglenn/garfield_OUT"

PRIMARY_READOUT_WIRE_LABEL=""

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

# Explicit per-orientation base track definitions.
PARALLEL_X0_CM=""
PARALLEL_Y0_CM=""
PARALLEL_Z0_CM=""
PARALLEL_DX=""
PARALLEL_DY=""
PARALLEL_DZ=""
PARALLEL_TRACK_LENGTH_CM=""
PARALLEL_DISTANCE_AXIS="none"
PARALLEL_DISTANCE_SIGN="1"

TRANSVERSE_X0_CM=""
TRANSVERSE_Y0_CM=""
TRANSVERSE_Z0_CM=""
TRANSVERSE_DX=""
TRANSVERSE_DY=""
TRANSVERSE_DZ=""
TRANSVERSE_TRACK_LENGTH_CM=""
TRANSVERSE_DISTANCE_AXIS="none"
TRANSVERSE_DISTANCE_SIGN="1"

usage_die() { echo "$1" >&2; usage; exit 1; }

validate_distance_axis() {
  local axis="$1"
  case "$axis" in
    none|x|y|z) ;;
    *)
      echo "Invalid distance axis: $axis (allowed: none, x, y, z)" >&2
      exit 1
      ;;
  esac
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --exe) EXE="$2"; shift 2 ;;
    --mode) MODE="$2"; shift 2 ;;
    --gases) GASES="$2"; shift 2 ;;
    --geometries) GEOMETRIES="$2"; shift 2 ;;
    --field-voltages) FIELD_VOLTAGES="$2"; shift 2 ;;
    --volt-start) VOLT_START="$2"; shift 2 ;;
    --volt-stop) VOLT_STOP="$2"; shift 2 ;;
    --volt-step) VOLT_STEP="$2"; shift 2 ;;
    --distances) DISTANCES="$2"; shift 2 ;;
    --add-parallel) ADD_PARALLEL="1"; shift ;;
    --include-transverse) INCLUDE_TRANSVERSE="1"; shift ;;
    --batch-prefix) BATCH_PREFIX="$2"; shift 2 ;;
    --job-flavour) JOB_FLAVOUR="$2"; shift 2 ;;
    --request-memory) REQUEST_MEMORY="$2"; shift 2 ;;
    --request-cpus) REQUEST_CPUS="$2"; shift 2 ;;
    --logdir) LOGDIR="$2"; shift 2 ;;
    --output-root) OUTPUT_ROOT_BASE="$2"; shift 2 ;;

    --primary-readout-wire-label) PRIMARY_READOUT_WIRE_LABEL="$2"; shift 2 ;;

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

    --parallel-x0-cm) PARALLEL_X0_CM="$2"; shift 2 ;;
    --parallel-y0-cm) PARALLEL_Y0_CM="$2"; shift 2 ;;
    --parallel-z0-cm) PARALLEL_Z0_CM="$2"; shift 2 ;;
    --parallel-dx) PARALLEL_DX="$2"; shift 2 ;;
    --parallel-dy) PARALLEL_DY="$2"; shift 2 ;;
    --parallel-dz) PARALLEL_DZ="$2"; shift 2 ;;
    --parallel-track-length-cm) PARALLEL_TRACK_LENGTH_CM="$2"; shift 2 ;;
    --parallel-distance-axis) PARALLEL_DISTANCE_AXIS="$2"; shift 2 ;;
    --parallel-distance-sign) PARALLEL_DISTANCE_SIGN="$2"; shift 2 ;;

    --transverse-x0-cm) TRANSVERSE_X0_CM="$2"; shift 2 ;;
    --transverse-y0-cm) TRANSVERSE_Y0_CM="$2"; shift 2 ;;
    --transverse-z0-cm) TRANSVERSE_Z0_CM="$2"; shift 2 ;;
    --transverse-dx) TRANSVERSE_DX="$2"; shift 2 ;;
    --transverse-dy) TRANSVERSE_DY="$2"; shift 2 ;;
    --transverse-dz) TRANSVERSE_DZ="$2"; shift 2 ;;
    --transverse-track-length-cm) TRANSVERSE_TRACK_LENGTH_CM="$2"; shift 2 ;;
    --transverse-distance-axis) TRANSVERSE_DISTANCE_AXIS="$2"; shift 2 ;;
    --transverse-distance-sign) TRANSVERSE_DISTANCE_SIGN="$2"; shift 2 ;;

    --help|-h) usage; exit 0 ;;
    *) usage_die "Unknown argument: $1" ;;
  esac
done

[[ -n "$EXE" ]] || usage_die "Missing required --exe"
[[ -x "$EXE" ]] || usage_die "Executable not found or not executable: $EXE"
[[ -n "$GEOMETRIES" ]] || usage_die "Missing required --geometries"
[[ "$MODE" == "macro" || "$MODE" == "micro" ]] || usage_die "--mode must be macro or micro"
[[ -n "$OUTPUT_ROOT_BASE" ]] || usage_die "--output-root must be non-empty"
[[ -n "$VOLT_START" && -n "$VOLT_STOP" && -n "$VOLT_STEP" ]] || usage_die "Provide --volt-start/--volt-stop/--volt-step"

validate_distance_axis "$PARALLEL_DISTANCE_AXIS"
validate_distance_axis "$TRANSVERSE_DISTANCE_AXIS"

if [[ "$SEED_CATALOG_ONLY" -eq 1 && -n "$SEED_CATALOG_INPUT" ]]; then
  usage_die "Cannot combine --seed-catalog-only with --seed-catalog-input"
fi

if [[ -z "$REQUEST_CPUS" ]]; then
  REQUEST_CPUS="$THREADS"
fi

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
RUN_WRAPPER="$REPO_ROOT/scripts/condor/run_field_debug_point_job.sh"
chmod +x "$RUN_WRAPPER"

timestamp="$(date +%Y%m%d_%H%M%S)"
if [[ -z "$LOGDIR" ]]; then
  LOGDIR="$REPO_ROOT/condor_logs/${BATCH_PREFIX}_field_debug_${timestamp}"
fi
mkdir -p "$LOGDIR"

gas_file_for_gas() {
  case "$1" in
    air) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/air.gas" ;;
    arco2_70_30) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_70_30.gas" ;;
    arco2_75_25) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_75_25.gas" ;;
    arco2_80_20) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_80_20.gas" ;;
    arco2_85_15) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_85_15.gas" ;;
    arco2_90_10) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_90_10.gas" ;;
    arco2_92_8) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_92_8.gas" ;;
    arco2_93_7) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_93_7.gas" ;;
    arco2_95_5) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_95_5.gas" ;;
    arco2_97_3) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_97_3.gas" ;;
    arco2_98_2) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_98_2.gas" ;;
    *) echo "Unknown gas key: $1" >&2; exit 1 ;;
  esac
}

default_distances() {
  if [[ -n "$DISTANCES" ]]; then
    echo "$DISTANCES"
    return
  fi
  if [[ "$MODE" == "macro" ]]; then
    echo "0.1,0.5"
  else
    echo "0.02,0.05,0.1"
  fi
}

include_parallel_for_mode() {
  if [[ -n "$ADD_PARALLEL" ]]; then
    echo "1"
  else
    echo "0"
  fi
}

include_transverse_for_mode() {
  if [[ -n "$INCLUDE_TRANSVERSE" ]]; then
    echo "1"
  else
    echo "0"
  fi
}

build_orientations_list() {
  local add_parallel="$1"
  local add_transverse="$2"

  if [[ "$add_parallel" != "1" && "$add_transverse" != "1" ]]; then
    echo "No orientations selected. Use --add-parallel and/or --include-transverse." >&2
    exit 1
  fi

  if [[ "$add_parallel" == "1" ]]; then echo "parallel_to_wire"; fi
  if [[ "$add_transverse" == "1" ]]; then echo "transverse_crossing"; fi
}

track_params_for_orientation() {
  local name="$1"
  if [[ "$name" == "parallel_to_wire" ]]; then
    echo "$PARALLEL_X0_CM $PARALLEL_Y0_CM $PARALLEL_Z0_CM \
$PARALLEL_DX $PARALLEL_DY $PARALLEL_DZ \
$PARALLEL_TRACK_LENGTH_CM $PARALLEL_DISTANCE_AXIS $PARALLEL_DISTANCE_SIGN"
  elif [[ "$name" == "transverse_crossing" ]]; then
    echo "$TRANSVERSE_X0_CM $TRANSVERSE_Y0_CM $TRANSVERSE_Z0_CM \
$TRANSVERSE_DX $TRANSVERSE_DY $TRANSVERSE_DZ \
$TRANSVERSE_TRACK_LENGTH_CM $TRANSVERSE_DISTANCE_AXIS $TRANSVERSE_DISTANCE_SIGN"
  else
    echo "Unknown orientation: $name" >&2
    exit 1
  fi
}

apply_distance_offset() {
  local base_x="$1"
  local base_y="$2"
  local base_z="$3"
  local axis="$4"
  local sign="$5"
  local distance="$6"

  python3 - "$base_x" "$base_y" "$base_z" "$axis" "$sign" "$distance" <<'PY'
import sys
x = float(sys.argv[1])
y = float(sys.argv[2])
z = float(sys.argv[3])
axis = sys.argv[4]
sign = float(sys.argv[5])
distance = float(sys.argv[6])

if axis == "none":
    pass
elif axis == "x":
    x += sign * distance
elif axis == "y":
    y += sign * distance
elif axis == "z":
    z += sign * distance
else:
    raise SystemExit(f"Unsupported distance axis: {axis}")

print(f"{x} {y} {z}")
PY
}

IFS=',' read -r -a GEOM_LIST <<< "$GEOMETRIES"
IFS=',' read -r -a GAS_LIST <<< "$GASES"
IFS=',' read -r -a FIELD_LIST <<< "$FIELD_VOLTAGES"
IFS=',' read -r -a DIST_LIST <<< "$(default_distances)"

add_parallel="$(include_parallel_for_mode)"
add_transverse="$(include_transverse_for_mode)"
mapfile -t ORIENTATIONS < <(build_orientations_list "$add_parallel" "$add_transverse")

if [[ "$add_parallel" == "1" ]]; then
  [[ -n "$PARALLEL_X0_CM" ]] || usage_die "parallel_to_wire selected but --parallel-x0-cm is missing"
  [[ -n "$PARALLEL_Y0_CM" ]] || usage_die "parallel_to_wire selected but --parallel-y0-cm is missing"
  [[ -n "$PARALLEL_Z0_CM" ]] || usage_die "parallel_to_wire selected but --parallel-z0-cm is missing"
  [[ -n "$PARALLEL_DX" ]] || usage_die "parallel_to_wire selected but --parallel-dx is missing"
  [[ -n "$PARALLEL_DY" ]] || usage_die "parallel_to_wire selected but --parallel-dy is missing"
  [[ -n "$PARALLEL_DZ" ]] || usage_die "parallel_to_wire selected but --parallel-dz is missing"
  [[ -n "$PARALLEL_TRACK_LENGTH_CM" ]] || usage_die "parallel_to_wire selected but --parallel-track-length-cm is missing"
fi

if [[ "$add_transverse" == "1" ]]; then
  [[ -n "$TRANSVERSE_X0_CM" ]] || usage_die "transverse_crossing selected but --transverse-x0-cm is missing"
  [[ -n "$TRANSVERSE_Y0_CM" ]] || usage_die "transverse_crossing selected but --transverse-y0-cm is missing"
  [[ -n "$TRANSVERSE_Z0_CM" ]] || usage_die "transverse_crossing selected but --transverse-z0-cm is missing"
  [[ -n "$TRANSVERSE_DX" ]] || usage_die "transverse_crossing selected but --transverse-dx is missing"
  [[ -n "$TRANSVERSE_DY" ]] || usage_die "transverse_crossing selected but --transverse-dy is missing"
  [[ -n "$TRANSVERSE_DZ" ]] || usage_die "transverse_crossing selected but --transverse-dz is missing"
  [[ -n "$TRANSVERSE_TRACK_LENGTH_CM" ]] || usage_die "transverse_crossing selected but --transverse-track-length-cm is missing"
fi

submit_file="$LOGDIR/submit_field_debug.sub"
args_file="$LOGDIR/arguments.txt"
: > "$args_file"

python3 - "$VOLT_START" "$VOLT_STOP" "$VOLT_STEP" > "$LOGDIR/voltages.txt" <<'PY'
import sys
start = float(sys.argv[1]); stop = float(sys.argv[2]); step = float(sys.argv[3])
vals = []
x = start
eps = abs(step)*1e-9 + 1e-12
if step == 0:
    raise SystemExit("step must be non-zero")
if step > 0:
    while x <= stop + eps:
        vals.append(x)
        x += step
else:
    while x >= stop - eps:
        vals.append(x)
        x += step
for v in vals:
    if abs(v-round(v)) < 1e-9:
        print(int(round(v)))
    else:
        print(f"{v:.6f}".rstrip("0").rstrip("."))
PY

while read -r SENSE_V; do
  for gas in "${GAS_LIST[@]}"; do
    gas="$(echo "$gas" | xargs)"
    gas_file="$(gas_file_for_gas "$gas")"
    for geom in "${GEOM_LIST[@]}"; do
      geom="$(echo "$geom" | xargs)"
      for field_v in "${FIELD_LIST[@]}"; do
        field_v="$(echo "$field_v" | xargs)"
        for distance in "${DIST_LIST[@]}"; do
          distance="$(echo "$distance" | xargs)"
          for orientation in "${ORIENTATIONS[@]}"; do
            read -r BASE_X0 BASE_Y0 BASE_Z0 DX DY DZ TRACK_LEN DIST_AXIS DIST_SIGN <<< \
              "$(track_params_for_orientation "$orientation")"

            read -r X0 Y0 Z0 <<< \
              "$(apply_distance_offset "$BASE_X0" "$BASE_Y0" "$BASE_Z0" "$DIST_AXIS" "$DIST_SIGN" "$distance")"

            sv_tag="$(echo "$SENSE_V" | sed 's/-/m/g; s/\./p/g')"
            fv_tag="$(echo "$field_v" | sed 's/-/m/g; s/\./p/g')"
            r_tag="$(echo "$distance" | sed 's/-/m/g; s/\./p/g')"
            run_tag="field_debug__${gas}__${geom}__${orientation}__Vs${sv_tag}__Vf${fv_tag}__r${r_tag}"

            point_out="${OUTPUT_ROOT_BASE}/field_debug/${BATCH_PREFIX}/${geom}/${gas}/${orientation}/${run_tag}"

            wrapper_args=(
              --exe "$EXE"
              --gas-name "$gas"
              --gas-file "$gas_file"
              --geometry-name "$geom"
              --sense-voltage-V "$SENSE_V"
              --field-voltage-V "$field_v"
              --x0-cm "$X0"
              --y0-cm "$Y0"
              --z0-cm "$Z0"
              --dx "$DX"
              --dy "$DY"
              --dz "$DZ"
              --track-length-cm "$TRACK_LEN"
              --outer-radius-cm "5.0"
              --half-length-cm "5.0"
              --sensor-radius-cm "5.0"
              --output-dir "$point_out"
              --run-tag "$run_tag"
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
            )

            if [[ -n "$PRIMARY_READOUT_WIRE_LABEL" ]]; then
              wrapper_args+=(--primary-readout-wire-label "$PRIMARY_READOUT_WIRE_LABEL")
            fi
            if [[ "$NO_RADIAL_PROFILES" -eq 1 ]]; then wrapper_args+=(--no-radial-profiles); fi
            if [[ "$DRAW_AVALANCHE_LINES" -eq 1 ]]; then wrapper_args+=(--draw-avalanche-lines); fi
            if [[ "$SINGLE_ELECTRON_AVALANCHE" -eq 1 ]]; then wrapper_args+=(--single-electron-avalanche); fi
            if [[ "$SEED_CATALOG_ONLY" -eq 1 ]]; then wrapper_args+=(--seed-catalog-only); fi
            if [[ -n "$SEED_CATALOG_INPUT" ]]; then wrapper_args+=(--seed-catalog-input "$SEED_CATALOG_INPUT"); fi
            if [[ "$EXPORT_AVALANCHE_ENDPOINTS" -eq 1 ]]; then wrapper_args+=(--export-avalanche-endpoints); fi
            if [[ "$EXPORT_AVALANCHE_COLLISIONS" -eq 1 ]]; then wrapper_args+=(--export-avalanche-collisions); fi
            if [[ "$EXPORT_AVALANCHE_DRIFT_LINES" -eq 1 ]]; then wrapper_args+=(--export-avalanche-drift-lines); fi
            if [[ "$AVALANCHE_EXPORT_MICRO_ONLY" -eq 1 ]]; then wrapper_args+=(--avalanche-export-micro-only); fi
            if [[ "$NO_CELL" -eq 1 ]]; then wrapper_args+=(--no-cell); fi
            if [[ "$NO_EQUIPOTENTIALS" -eq 1 ]]; then wrapper_args+=(--no-equipotentials); fi
            if [[ "$NO_FIELD_MAP" -eq 1 ]]; then wrapper_args+=(--no-field-map); fi
            if [[ "$NO_POTENTIAL_MAP" -eq 1 ]]; then wrapper_args+=(--no-potential-map); fi
            if [[ "$NO_FIELD_LINES" -eq 1 ]]; then wrapper_args+=(--no-field-lines); fi
            if [[ "$NO_DRIFT_LINES" -eq 1 ]]; then wrapper_args+=(--no-drift-lines); fi
            if [[ "$NO_DRIFT_BACKGROUND" -eq 1 ]]; then wrapper_args+=(--no-drift-background); fi
            if [[ "$NO_JSON_SUMMARY" -eq 1 ]]; then wrapper_args+=(--no-json-summary); fi
            if [[ "$DEBUG_FLAG" -eq 1 ]]; then wrapper_args+=(--debug); fi

            printf '%q ' "${wrapper_args[@]}" >> "$args_file"
            printf '\n' >> "$args_file"
          done
        done
      done
    done
  done
done < "$LOGDIR/voltages.txt"

cat > "$submit_file" <<EOF
universe = vanilla
executable = ${RUN_WRAPPER}
arguments = \$(ARGS)
output = ${LOGDIR}/\$(ClusterId).\$(ProcId).out
error = ${LOGDIR}/\$(ClusterId).\$(ProcId).err
log = ${LOGDIR}/field_debug.log
request_memory = ${REQUEST_MEMORY}
request_cpus = ${REQUEST_CPUS}
+JobFlavour = "${JOB_FLAVOUR}"
should_transfer_files = NO
queue ARGS from ${args_file}
EOF

echo "[field-debug-submit] submit file: $submit_file"
echo "[field-debug-submit] log dir     : $LOGDIR"
echo "[field-debug-submit] output root : ${OUTPUT_ROOT_BASE}/field_debug/${BATCH_PREFIX}"
if [[ -n "$PRIMARY_READOUT_WIRE_LABEL" ]]; then
  echo "[field-debug-submit] primary_readout_wire_label : ${PRIMARY_READOUT_WIRE_LABEL}"
fi
echo "[field-debug-submit] seed_catalog_only          : ${SEED_CATALOG_ONLY}"
echo "[field-debug-submit] seed_catalog_filename      : ${SEED_CATALOG_FILENAME}"
echo "[field-debug-submit] seed_catalog_input         : ${SEED_CATALOG_INPUT}"
echo "[field-debug-submit] seed_start_idx             : ${SEED_START_IDX}"
echo "[field-debug-submit] seed_count                 : ${SEED_COUNT}"
if [[ "$EXPORT_AVALANCHE_COLLISIONS" -eq 1 ]]; then
  echo "[field-debug-submit] note        : current JSONL export includes run_header, geometry_header, event_header, seed, electron_header, and electron_point records"
fi
if [[ "$EXPORT_AVALANCHE_DRIFT_LINES" -eq 1 ]]; then
  echo "[field-debug-submit] note        : current drift-line JSONL export includes drift_line_header and drift_line_point records from ViewDrift"
fi

condor_submit "$submit_file"