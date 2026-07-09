#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Submit field-debug seed-replay Condor jobs over an entire seed catalog.

This reads a seed catalog JSONL, counts the available seeds, and automatically
submits enough replay jobs to cover all seeds using:

  --seed-count = number of seeds per job

For example:
  total seeds = 87
  --seed-count 10

will submit 9 jobs with ranges:
  0-9, 10-19, ..., 80-86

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
  --run-tag TAG
  --seed-catalog-input PATH
  --seed-count INT

Output:
  --output-dir DIR
      Normal mode: per-batch outputs are written directly under:
        DIR/seed_batches/batch_<start>_<end>/

      If --eos-output-dir is also set, this becomes only a local/logical
      fallback and per-batch jobs instead write to worker-local scratch.

  --eos-output-dir /eos/... OR root://eosuser.cern.ch//eos/...
      EOS stage-out mode. The Condor submit file will not contain direct
      /eos output paths. Each worker writes locally, then xrdcp's files to:
        EOS_OUTPUT_DIR/seed_batches/batch_<start>_<end>/

  --local-job-output-base NAME
      Worker-local output base used with --eos-output-dir.
      Default: _field_debug_job_output

Optional geometry/radius:
  --outer-radius-cm VALUE
  --half-length-cm VALUE
  --sensor-radius-cm VALUE
  --primary-readout-wire-label NAME

  IMPORTANT:
    These radius options are only forwarded if explicitly provided.
    This avoids accidentally overriding preset geometry with default 5 cm values.

Seed catalog / replay:
  --seed-catalog-filename NAME
  --seed-start-idx INT
      Optional starting seed index. Default: 0.
      Useful if you want to replay only a suffix of the catalog.

Avalanche display/export:
  --draw-avalanche-lines
  --max-plotted-avalanche-seeds INT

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

Single-electron avalanche debug:
  --single-electron-avalanche
  --seed-x-cm VALUE
  --seed-y-cm VALUE
  --seed-z-cm VALUE
  --seed-t-ns VALUE
  --seed-energy-eV VALUE
  --seed-dx VALUE
  --seed-dy VALUE
  --seed-dz VALUE

Plot/runtime:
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

Plot toggles:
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

count_seed_rows() {
  local catalog_path="$1"
  python3 - "$catalog_path" <<'PY'
import sys

path = sys.argv[1]
count = 0
with open(path, "r", encoding="utf-8") as f:
    for line in f:
        if '"record_type":"seed"' in line:
            count += 1
print(count)
PY
}

eos_to_xrootd_url() {
  local p="$1"

  # Canonicalize lxplus FUSE home alias to EOS user namespace for xrootd.
  # /eos/home-c/cglenn/... works interactively in some lxplus contexts,
  # but xrdcp/xrdfs should use /eos/user/c/cglenn/...
  if [[ "$p" == /eos/home-c/cglenn/* ]]; then
    p="/eos/user/c/cglenn/${p#/eos/home-c/cglenn/}"
  fi

  if [[ "$p" == root://* ]]; then
    printf '%s\n' "$p"
  elif [[ "$p" == /eos/* ]]; then
    printf 'root://eosuser.cern.ch/%s\n' "$p"
  else
    printf '%s\n' "$p"
  fi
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
EOS_OUTPUT_DIR=""
LOCAL_JOB_OUTPUT_BASE="_field_debug_job_output"
RUN_TAG=""

# Empty defaults are intentional: do not override preset dimensions unless
# the caller explicitly asks for it.
OUTER_RADIUS_CM=""
HALF_LENGTH_CM=""
SENSOR_RADIUS_CM=""

SEED_CATALOG_FILENAME="seed_catalog.jsonl"
SEED_CATALOG_INPUT=""
SEED_START_IDX="0"
SEED_COUNT=""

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

EXPORT_AVALANCHE_ENDPOINTS=0
EXPORT_AVALANCHE_COLLISIONS=0
EXPORT_AVALANCHE_DRIFT_LINES=0
AVALANCHE_ENDPOINTS_FILENAME="avalanche_endpoints.csv"
AVALANCHE_COLLISIONS_FILENAME="avalanche_collisions.jsonl"
AVALANCHE_DRIFT_LINES_FILENAME="avalanche_drift_lines.jsonl"
AVALANCHE_DRIFT_LINE_SOURCE="micro"
AVALANCHE_EXPORT_MICRO_ONLY=0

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
    --eos-output-dir) EOS_OUTPUT_DIR="$2"; shift 2 ;;
    --local-job-output-base) LOCAL_JOB_OUTPUT_BASE="$2"; shift 2 ;;
    --run-tag) RUN_TAG="$2"; shift 2 ;;

    --outer-radius-cm) OUTER_RADIUS_CM="$2"; shift 2 ;;
    --half-length-cm) HALF_LENGTH_CM="$2"; shift 2 ;;
    --sensor-radius-cm) SENSOR_RADIUS_CM="$2"; shift 2 ;;

    --seed-catalog-filename) SEED_CATALOG_FILENAME="$2"; shift 2 ;;
    --seed-catalog-input) SEED_CATALOG_INPUT="$2"; shift 2 ;;
    --seed-start-idx) SEED_START_IDX="$2"; shift 2 ;;
    --seed-count) SEED_COUNT="$2"; shift 2 ;;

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

    --export-avalanche-endpoints) EXPORT_AVALANCHE_ENDPOINTS=1; shift ;;
    --export-avalanche-collisions) EXPORT_AVALANCHE_COLLISIONS=1; shift ;;
    --export-avalanche-drift-lines) EXPORT_AVALANCHE_DRIFT_LINES=1; shift ;;
    --avalanche-endpoints-filename) AVALANCHE_ENDPOINTS_FILENAME="$2"; shift 2 ;;
    --avalanche-collisions-filename) AVALANCHE_COLLISIONS_FILENAME="$2"; shift 2 ;;
    --avalanche-drift-lines-filename) AVALANCHE_DRIFT_LINES_FILENAME="$2"; shift 2 ;;
    --avalanche-drift-line-source) AVALANCHE_DRIFT_LINE_SOURCE="$2"; shift 2 ;;
    --avalanche-export-micro-only) AVALANCHE_EXPORT_MICRO_ONLY=1; shift ;;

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

[[ -n "$RUN_TAG" ]] || usage_die "Missing required --run-tag"

if [[ -z "$OUTPUT_DIR" && -z "$EOS_OUTPUT_DIR" ]]; then
  usage_die "Missing output target: provide --output-dir, --eos-output-dir, or both"
fi
if [[ -z "$OUTPUT_DIR" ]]; then
  OUTPUT_DIR="$LOCAL_JOB_OUTPUT_BASE"
fi

[[ -n "$SEED_CATALOG_INPUT" ]] || usage_die "Missing required --seed-catalog-input"
[[ -f "$SEED_CATALOG_INPUT" ]] || usage_die "Seed catalog input not found: $SEED_CATALOG_INPUT"
[[ -n "$SEED_COUNT" ]] || usage_die "Missing required --seed-count"

case "$AVALANCHE_DRIFT_LINE_SOURCE" in
  micro|micro_physical|drift|both) ;;
  *) usage_die "--avalanche-drift-line-source must be one of: micro, micro_physical, drift, both" ;;
esac

if ! [[ "$SEED_START_IDX" =~ ^[0-9]+$ ]]; then
  usage_die "--seed-start-idx must be a non-negative integer"
fi
if ! [[ "$SEED_COUNT" =~ ^[0-9]+$ ]]; then
  usage_die "--seed-count must be a positive integer"
fi
if [[ "$SEED_COUNT" -le 0 ]]; then
  usage_die "--seed-count must be > 0"
fi

TOTAL_SEEDS="$(count_seed_rows "$SEED_CATALOG_INPUT")"
if ! [[ "$TOTAL_SEEDS" =~ ^[0-9]+$ ]]; then
  usage_die "Failed to determine total seed count from catalog: $SEED_CATALOG_INPUT"
fi

if [[ "$SEED_START_IDX" -ge "$TOTAL_SEEDS" ]]; then
  usage_die "--seed-start-idx ($SEED_START_IDX) is >= total seeds in catalog ($TOTAL_SEEDS)"
fi

REPLAYABLE_SEEDS=$(( TOTAL_SEEDS - SEED_START_IDX ))
NJOBS=$(( (REPLAYABLE_SEEDS + SEED_COUNT - 1) / SEED_COUNT ))

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
RUN_WRAPPER="$REPO_ROOT/scripts/condor/run_field_debug_point_job.sh"
chmod +x "$RUN_WRAPPER"

timestamp="$(date +%Y%m%d_%H%M%S)"
if [[ -z "$LOGDIR" ]]; then
  LOGDIR="$REPO_ROOT/condor_logs/${RUN_TAG}_seed_replay_${timestamp}"
fi
mkdir -p "$LOGDIR"

submit_file="$LOGDIR/submit_seed_replay.sub"
args_file="$LOGDIR/arguments.txt"
: > "$args_file"

EOS_OUTPUT_XROOTD=""
if [[ -n "$EOS_OUTPUT_DIR" ]]; then
  EOS_OUTPUT_XROOTD="$(eos_to_xrootd_url "$EOS_OUTPUT_DIR")"
fi

for (( job_idx=0; job_idx<NJOBS; ++job_idx )); do
  batch_seed_start=$(( SEED_START_IDX + job_idx * SEED_COUNT ))
  remaining=$(( TOTAL_SEEDS - batch_seed_start ))
  batch_seed_count=$SEED_COUNT
  if [[ "$remaining" -lt "$batch_seed_count" ]]; then
    batch_seed_count=$remaining
  fi

  batch_name="$(printf "batch_%05d_%05d" \
    "$batch_seed_start" "$((batch_seed_start + batch_seed_count - 1))")"

  batch_run_tag=$(printf "%s__seedbatch_%05d_%05d" \
    "$RUN_TAG" "$batch_seed_start" "$((batch_seed_start + batch_seed_count - 1))")

  if [[ -n "$EOS_OUTPUT_XROOTD" ]]; then
    batch_output_dir="${LOCAL_JOB_OUTPUT_BASE}/${batch_name}"
    stageout_dir="${EOS_OUTPUT_XROOTD}/seed_batches/${batch_name}"
  else
    batch_output_dir="$OUTPUT_DIR/seed_batches/${batch_name}"
    stageout_dir=""
  fi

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
    --output-dir "$batch_output_dir"
    --run-tag "$batch_run_tag"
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
    --seed-catalog-input "$SEED_CATALOG_INPUT"
    --seed-start-idx "$batch_seed_start"
    --seed-count "$batch_seed_count"
    --avalanche-endpoints-filename "$AVALANCHE_ENDPOINTS_FILENAME"
    --avalanche-collisions-filename "$AVALANCHE_COLLISIONS_FILENAME"
    --avalanche-drift-lines-filename "$AVALANCHE_DRIFT_LINES_FILENAME"
    --avalanche-drift-line-source "$AVALANCHE_DRIFT_LINE_SOURCE"
  )

  if [[ -n "$stageout_dir" ]]; then
    wrapper_args+=(--stageout-dir "$stageout_dir")
  fi
  if [[ -n "$FIELD_VOLTAGE_V" ]]; then
    wrapper_args+=(--field-voltage-V "$FIELD_VOLTAGE_V")
  fi
  if [[ -n "$PRIMARY_READOUT_WIRE_LABEL" ]]; then
    wrapper_args+=(--primary-readout-wire-label "$PRIMARY_READOUT_WIRE_LABEL")
  fi
  if [[ -n "$OUTER_RADIUS_CM" ]]; then
    wrapper_args+=(--outer-radius-cm "$OUTER_RADIUS_CM")
  fi
  if [[ -n "$HALF_LENGTH_CM" ]]; then
    wrapper_args+=(--half-length-cm "$HALF_LENGTH_CM")
  fi
  if [[ -n "$SENSOR_RADIUS_CM" ]]; then
    wrapper_args+=(--sensor-radius-cm "$SENSOR_RADIUS_CM")
  fi

  if [[ "$DRAW_AVALANCHE_LINES" -eq 1 ]]; then wrapper_args+=(--draw-avalanche-lines); fi
  if [[ "$SINGLE_ELECTRON_AVALANCHE" -eq 1 ]]; then wrapper_args+=(--single-electron-avalanche); fi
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
  if [[ "$NO_RADIAL_PROFILES" -eq 1 ]]; then wrapper_args+=(--no-radial-profiles); fi
  if [[ "$NO_JSON_SUMMARY" -eq 1 ]]; then wrapper_args+=(--no-json-summary); fi
  if [[ "$DEBUG_FLAG" -eq 1 ]]; then wrapper_args+=(--debug); fi

  printf '%q ' "${wrapper_args[@]}" >> "$args_file"
  printf '\n' >> "$args_file"
done

cat > "$submit_file" <<EOF
universe = vanilla
executable = ${RUN_WRAPPER}
arguments = \$(ARGS)
output = ${LOGDIR}/\$(ClusterId).\$(ProcId).out
error = ${LOGDIR}/\$(ClusterId).\$(ProcId).err
log = ${LOGDIR}/seed_replay.log
request_memory = ${REQUEST_MEMORY}
request_cpus = ${REQUEST_CPUS}
+JobFlavour = "${JOB_FLAVOUR}"
should_transfer_files = NO
queue ARGS from ${args_file}
EOF

echo "[seed-replay-submit] submit file: $submit_file"
echo "[seed-replay-submit] log dir     : $LOGDIR"
echo "[seed-replay-submit] catalog     : $SEED_CATALOG_INPUT"
echo "[seed-replay-submit] total_seeds : $TOTAL_SEEDS"
echo "[seed-replay-submit] start_idx   : $SEED_START_IDX"
echo "[seed-replay-submit] seeds/job   : $SEED_COUNT"
echo "[seed-replay-submit] n_jobs      : $NJOBS"
echo "[seed-replay-submit] threads/job : $THREADS"
echo "[seed-replay-submit] drift source: $AVALANCHE_DRIFT_LINE_SOURCE"
if [[ -n "$EOS_OUTPUT_DIR" ]]; then
  echo "[seed-replay-submit] EOS output : $EOS_OUTPUT_DIR/seed_batches"
  echo "[seed-replay-submit] xrootd out : $EOS_OUTPUT_XROOTD/seed_batches"
  echo "[seed-replay-submit] local out  : $LOCAL_JOB_OUTPUT_BASE/<batch>"
else
  echo "[seed-replay-submit] output root : $OUTPUT_DIR/seed_batches"
fi

condor_submit "$submit_file"