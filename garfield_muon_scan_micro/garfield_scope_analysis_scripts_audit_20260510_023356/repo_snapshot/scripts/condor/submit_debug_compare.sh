#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Create paired single-wire / three-wire diagnostic visibility configs and submit
them to HTCondor through scripts/condor/submit_visibility_grid.sh.

This script writes configs under:
  ./configs/debug_compare/

and submits both geometry families:
  - single-wire reference
  - three-wire comparison

Outputs go under:
  ./OUT/debug_compare/<output-label>/

Logs go under:
  ./condor_logs/debug_compare_<timestamp>/

Usage:
  bash scripts/condor/submit_debug_compare.sh [options]

Options:
  --exe PATH                    Path to garfield_cosmic_scope_scan executable
                                default: ./build/garfield_cosmic_scope_scan
  --gas-name NAME               default: arco2_70_30

  --wire-key KEY                one of:
                                  20um_tungsten_0p3um_gold
                                  7p7um_carbon_0p3um_nickel
                                  25um_carbon
                                default: 20um_tungsten_0p3um_gold

  --sense-voltages CSV          explicit voltage list, e.g. 1600,1800,2000
  --volt-start V                start voltage if not using --sense-voltages
  --volt-stop V                 stop voltage if not using --sense-voltages
  --volt-step V                 step voltage if not using --sense-voltages
                                defaults: start=1000 stop=1000 step=100

  --field-voltage V             default: 0
  --distance CM                 default: 0.5
  --orientation NAME            parallel_to_wire or transverse_crossing
                                default: transverse_crossing

  --output-label LABEL          output subdirectory under OUT/debug_compare
                                default: baseline

  --job-flavour FLAVOUR         default: tomorrow
  --request-memory MEM          default: 8 GB
  --limit N                     Optional point limit passed to submit_visibility_grid.sh
  --debug                       Force submitter debug flag

  --mt                          Enable multithreading in generated configs
  --threads N                   parallel.n_threads
                                If omitted with --mt, auto-tuned per geometry/events.
  --events N                    parallel.n_events  (default: 1)
  --chunk-size N                parallel.chunk_size
                                If omitted with --mt, auto-tuned per geometry/events.
  --no-average-events           parallel.average_events=false

  --help, -h                    Show this help

Auto-tuning heuristic used when --mt is enabled and threads/chunk are not
explicitly supplied:

  single-wire:
    events <= 1  -> threads=8,  chunk=2
    events >= 2  -> threads=16, chunk=4

  three-wire:
    events <= 2  -> threads=8,  chunk=4
    events >= 4  -> threads=16, chunk=2

Examples:
  bash scripts/condor/submit_debug_compare.sh

  bash scripts/condor/submit_debug_compare.sh \
    --wire-key 7p7um_carbon_0p3um_nickel \
    --sense-voltages 1600,1800,2000 \
    --distance 1.0 \
    --orientation transverse_crossing

  bash scripts/condor/submit_debug_compare.sh \
    --wire-key 7p7um_carbon_0p3um_nickel \
    --sense-voltages 1600,1800,2000 \
    --distance 1.0 \
    --orientation transverse_crossing \
    --mt --events 4 \
    --output-label MT
EOF
}

EXE="./build/garfield_cosmic_scope_scan"
GAS_NAME="arco2_70_30"
WIRE_KEY="20um_tungsten_0p3um_gold"

SENSE_VOLTAGES=""
VOLT_START="1000"
VOLT_STOP="1000"
VOLT_STEP="100"

FIELD_VOLTAGE="0"
DISTANCE_CM="0.5"
ORIENTATION_NAME="transverse_crossing"
OUTPUT_LABEL="baseline"

JOB_FLAVOUR="tomorrow"
REQUEST_MEMORY="8 GB"
LIMIT=""
FORCE_DEBUG=0

MT_ENABLE=0
MT_THREADS="1"
MT_EVENTS="1"
MT_CHUNK_SIZE="8"
MT_AVERAGE_EVENTS="true"

THREADS_EXPLICIT=0
CHUNK_EXPLICIT=0

while [[ $# -gt 0 ]]; do
  case "$1" in
    --exe) EXE="$2"; shift 2 ;;
    --gas-name) GAS_NAME="$2"; shift 2 ;;
    --wire-key) WIRE_KEY="$2"; shift 2 ;;

    --sense-voltages) SENSE_VOLTAGES="$2"; shift 2 ;;
    --volt-start) VOLT_START="$2"; shift 2 ;;
    --volt-stop) VOLT_STOP="$2"; shift 2 ;;
    --volt-step) VOLT_STEP="$2"; shift 2 ;;

    --field-voltage) FIELD_VOLTAGE="$2"; shift 2 ;;
    --distance) DISTANCE_CM="$2"; shift 2 ;;
    --orientation) ORIENTATION_NAME="$2"; shift 2 ;;
    --output-label) OUTPUT_LABEL="$2"; shift 2 ;;

    --job-flavour) JOB_FLAVOUR="$2"; shift 2 ;;
    --request-memory) REQUEST_MEMORY="$2"; shift 2 ;;
    --limit) LIMIT="$2"; shift 2 ;;
    --debug) FORCE_DEBUG=1; shift ;;

    --mt) MT_ENABLE=1; shift ;;
    --threads) MT_THREADS="$2"; THREADS_EXPLICIT=1; shift 2 ;;
    --events) MT_EVENTS="$2"; shift 2 ;;
    --chunk-size) MT_CHUNK_SIZE="$2"; CHUNK_EXPLICIT=1; shift 2 ;;
    --no-average-events) MT_AVERAGE_EVENTS="false"; shift ;;

    --help|-h) usage; exit 0 ;;
    *)
      echo "Unknown argument: $1" >&2
      usage
      exit 1
      ;;
  esac
done

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
SUBMITTER="$REPO_ROOT/scripts/condor/submit_visibility_grid.sh"

EXE_ABS="$(readlink -f "$EXE")"
if [[ ! -x "$EXE_ABS" ]]; then
  echo "Executable not found or not executable: $EXE" >&2
  exit 1
fi

if [[ ! -x "$SUBMITTER" ]]; then
  chmod +x "$SUBMITTER"
fi

GAS_FILE="$REPO_ROOT/gas_cache/${GAS_NAME}.gas"
if [[ ! -f "$GAS_FILE" ]]; then
  echo "Gas file not found: $GAS_FILE" >&2
  exit 1
fi

case "$WIRE_KEY" in
  20um_tungsten_0p3um_gold)
    SINGLE_GEOMETRY="single_wire_centered_20um_tungsten_0p3um_gold"
    THREE_GEOMETRY="three_wire_basic_20um_tungsten_0p3um_gold_sense"
    WIRE_FAMILY="20um_tungsten_0p3um_gold"
    ;;
  7p7um_carbon_0p3um_nickel)
    SINGLE_GEOMETRY="single_wire_centered_7p7um_carbon_0p3um_nickel"
    THREE_GEOMETRY="three_wire_basic_7p7um_carbon_0p3um_nickel_sense"
    WIRE_FAMILY="7p7um_carbon_0p3um_nickel"
    ;;
  25um_carbon)
    SINGLE_GEOMETRY="single_wire_centered"
    THREE_GEOMETRY="three_wire_basic_25um_carbon_sense"
    WIRE_FAMILY="25um_carbon"
    ;;
  *)
    echo "Unsupported --wire-key: $WIRE_KEY" >&2
    exit 1
    ;;
esac

CONFIG_DIR="$REPO_ROOT/configs/debug_compare"
mkdir -p "$CONFIG_DIR"

case "$ORIENTATION_NAME" in
  transverse_crossing)
    ORIENTATIONS_JSON=$(cat <<'EOF'
[
  {
    "name": "transverse_crossing",
    "dx": 1.0,
    "dy": 0.0,
    "dz": 0.0,
    "track_length_cm": 10.0,
    "disable_auto_track_length": false,
    "x0_reference_cm": 0.0,
    "y0_reference_cm": 0.0,
    "z0_reference_cm": 0.0,
    "distance_axis": "y",
    "distance_sign": 1
  }
]
EOF
)
    ;;
  parallel_to_wire)
    ORIENTATIONS_JSON=$(cat <<'EOF'
[
  {
    "name": "parallel_to_wire",
    "dx": 0.0,
    "dy": 0.0,
    "dz": 1.0,
    "track_length_cm": 0.02,
    "disable_auto_track_length": true,
    "x0_reference_cm": 0.0,
    "y0_reference_cm": 0.0,
    "z0_reference_cm": 0.0,
    "distance_axis": "x",
    "distance_sign": -1
  }
]
EOF
)
    ;;
  *)
    echo "Unsupported orientation: $ORIENTATION_NAME" >&2
    echo "Use transverse_crossing or parallel_to_wire." >&2
    exit 1
    ;;
esac

if [[ -n "$SENSE_VOLTAGES" ]]; then
  VOLTAGE_BLOCK=$(cat <<EOF
  "voltages_V": {
    "values": [$(echo "$SENSE_VOLTAGES" | sed 's/,/, /g')]
  },
EOF
)
  VOLTAGE_TAG="$(echo "$SENSE_VOLTAGES" | tr ',' '_')"
else
  VOLTAGE_BLOCK=$(cat <<EOF
  "voltages_V": {
    "start": ${VOLT_START},
    "stop": ${VOLT_STOP},
    "step": ${VOLT_STEP}
  },
EOF
)
  VOLTAGE_TAG="${VOLT_START}to${VOLT_STOP}step${VOLT_STEP}"
fi

OUTPUT_LABEL_SAFE="$(echo "$OUTPUT_LABEL" | sed 's#[^A-Za-z0-9._-]#_#g')"
SAFE_WIRE_KEY="$(echo "$WIRE_KEY" | sed 's#[^A-Za-z0-9._-]#_#g')"
SAFE_GAS_NAME="$(echo "$GAS_NAME" | sed 's#[^A-Za-z0-9._-]#_#g')"
SAFE_VOLTAGE_TAG="$(echo "$VOLTAGE_TAG" | sed 's#[^A-Za-z0-9._-]#_#g')"
SAFE_FIELD_VOLTAGE="$(echo "$FIELD_VOLTAGE" | sed 's#[^A-Za-z0-9._-]#_#g')"
SAFE_DISTANCE_CM="$(echo "$DISTANCE_CM" | sed 's#[^A-Za-z0-9._-]#_#g')"
SAFE_ORIENTATION_NAME="$(echo "$ORIENTATION_NAME" | sed 's#[^A-Za-z0-9._-]#_#g')"

TIMESTAMP="$(date +%Y%m%d_%H%M%S)"
LOGDIR_LABEL="${TIMESTAMP}__${SAFE_WIRE_KEY}__${SAFE_GAS_NAME}__${SAFE_VOLTAGE_TAG}__field${SAFE_FIELD_VOLTAGE}__r${SAFE_DISTANCE_CM}__${SAFE_ORIENTATION_NAME}__${OUTPUT_LABEL_SAFE}"
LOGDIR_BASE="$REPO_ROOT/condor_logs/${LOGDIR_LABEL}"
mkdir -p "$LOGDIR_BASE"

SINGLE_CONFIG="$CONFIG_DIR/compare_single_${WIRE_KEY}_${VOLTAGE_TAG}_r${DISTANCE_CM}_${ORIENTATION_NAME}_${OUTPUT_LABEL_SAFE}.json"
THREE_CONFIG="$CONFIG_DIR/compare_three_${WIRE_KEY}_${VOLTAGE_TAG}_r${DISTANCE_CM}_${ORIENTATION_NAME}_${OUTPUT_LABEL_SAFE}.json"

is_truthy_mt_request() {
  if [[ "$MT_ENABLE" -eq 1 ]]; then
    return 0
  fi
  if [[ "$THREADS_EXPLICIT" -eq 1 && "$MT_THREADS" != "1" ]]; then
    return 0
  fi
  if [[ "$MT_EVENTS" != "1" ]]; then
    return 0
  fi
  return 1
}

make_parallel_block() {
  local enable_json="$1"
  local threads="$2"
  local events="$3"
  local chunk="$4"
  local avg="$5"

  cat <<EOF
  "parallel": {
    "enable_multithreading": ${enable_json},
    "n_threads": ${threads},
    "n_events": ${events},
    "chunk_size": ${chunk},
    "average_events": ${avg}
  },
EOF
}

auto_tune_mt_for_geometry() {
  local geometry_name="$1"
  local events="$2"

  local tuned_threads=""
  local tuned_chunk=""
  local tuned_reason=""

  if [[ "$geometry_name" == *three_wire* ]]; then
    if (( events <= 2 )); then
      tuned_threads="8"
      tuned_chunk="4"
      tuned_reason="three-wire heuristic: events<=2 -> threads=8, chunk=4"
    else
      tuned_threads="16"
      tuned_chunk="2"
      tuned_reason="three-wire heuristic: events>=4 -> threads=16, chunk=2"
    fi
  else
    if (( events <= 1 )); then
      tuned_threads="8"
      tuned_chunk="2"
      tuned_reason="single-wire heuristic: events<=1 -> threads=8, chunk=2"
    else
      tuned_threads="16"
      tuned_chunk="4"
      tuned_reason="single-wire heuristic: events>=2 -> threads=16, chunk=4"
    fi
  fi

  printf '%s|%s|%s\n' "$tuned_threads" "$tuned_chunk" "$tuned_reason"
}

emit_mt_summary() {
  local label="$1"
  local geometry="$2"
  local enable_json="$3"
  local threads="$4"
  local events="$5"
  local chunk="$6"
  local avg="$7"
  local reason="$8"

  echo "[debug-compare] ${label} MT summary:"
  echo "  geometry              : ${geometry}"
  echo "  enable_multithreading : ${enable_json}"
  echo "  n_threads             : ${threads}"
  echo "  n_events              : ${events}"
  echo "  chunk_size            : ${chunk}"
  echo "  average_events        : ${avg}"
  echo "  threads_explicit      : ${THREADS_EXPLICIT}"
  echo "  chunk_explicit        : ${CHUNK_EXPLICIT}"
  echo "  reason                : ${reason}"
}

MT_REQUESTED=0
if is_truthy_mt_request; then
  MT_REQUESTED=1
fi

if [[ "$MT_REQUESTED" -eq 1 ]]; then
  MT_ENABLE_JSON="true"
else
  MT_ENABLE_JSON="false"
fi

SINGLE_MT_THREADS="$MT_THREADS"
SINGLE_MT_CHUNK_SIZE="$MT_CHUNK_SIZE"
THREE_MT_THREADS="$MT_THREADS"
THREE_MT_CHUNK_SIZE="$MT_CHUNK_SIZE"

SINGLE_TUNE_REASON="manual/default values preserved"
THREE_TUNE_REASON="manual/default values preserved"

if [[ "$MT_REQUESTED" -eq 1 ]]; then
  IFS='|' read -r AUTO_SINGLE_THREADS AUTO_SINGLE_CHUNK AUTO_SINGLE_REASON \
    <<< "$(auto_tune_mt_for_geometry "$SINGLE_GEOMETRY" "$MT_EVENTS")"
  IFS='|' read -r AUTO_THREE_THREADS AUTO_THREE_CHUNK AUTO_THREE_REASON \
    <<< "$(auto_tune_mt_for_geometry "$THREE_GEOMETRY" "$MT_EVENTS")"

  if [[ "$THREADS_EXPLICIT" -eq 0 ]]; then
    SINGLE_MT_THREADS="$AUTO_SINGLE_THREADS"
    THREE_MT_THREADS="$AUTO_THREE_THREADS"
  fi
  if [[ "$CHUNK_EXPLICIT" -eq 0 ]]; then
    SINGLE_MT_CHUNK_SIZE="$AUTO_SINGLE_CHUNK"
    THREE_MT_CHUNK_SIZE="$AUTO_THREE_CHUNK"
  fi

  if [[ "$THREADS_EXPLICIT" -eq 1 && "$CHUNK_EXPLICIT" -eq 1 ]]; then
    SINGLE_TUNE_REASON="user override: explicit --threads and --chunk-size"
    THREE_TUNE_REASON="user override: explicit --threads and --chunk-size"
  elif [[ "$THREADS_EXPLICIT" -eq 1 && "$CHUNK_EXPLICIT" -eq 0 ]]; then
    SINGLE_TUNE_REASON="mixed: explicit --threads, auto chunk | ${AUTO_SINGLE_REASON}"
    THREE_TUNE_REASON="mixed: explicit --threads, auto chunk | ${AUTO_THREE_REASON}"
  elif [[ "$THREADS_EXPLICIT" -eq 0 && "$CHUNK_EXPLICIT" -eq 1 ]]; then
    SINGLE_TUNE_REASON="mixed: auto threads, explicit --chunk-size | ${AUTO_SINGLE_REASON}"
    THREE_TUNE_REASON="mixed: auto threads, explicit --chunk-size | ${AUTO_THREE_REASON}"
  else
    SINGLE_TUNE_REASON="auto-tuned | ${AUTO_SINGLE_REASON}"
    THREE_TUNE_REASON="auto-tuned | ${AUTO_THREE_REASON}"
  fi
else
  SINGLE_TUNE_REASON="MT not requested; using serial/default settings"
  THREE_TUNE_REASON="MT not requested; using serial/default settings"
fi

SINGLE_PARALLEL_BLOCK="$(make_parallel_block "$MT_ENABLE_JSON" "$SINGLE_MT_THREADS" "$MT_EVENTS" "$SINGLE_MT_CHUNK_SIZE" "$MT_AVERAGE_EVENTS")"
THREE_PARALLEL_BLOCK="$(make_parallel_block "$MT_ENABLE_JSON" "$THREE_MT_THREADS" "$MT_EVENTS" "$THREE_MT_CHUNK_SIZE" "$MT_AVERAGE_EVENTS")"

cat > "$SINGLE_CONFIG" <<EOF
{
  "scan_name": "compare_single_${WIRE_KEY}_${VOLTAGE_TAG}_r${DISTANCE_CM}_${ORIENTATION_NAME}_${OUTPUT_LABEL_SAFE}",
  "description": "Single-wire comparison scan for ${WIRE_KEY}, ${GAS_NAME}, ${ORIENTATION_NAME}, r=${DISTANCE_CM} cm.",
  "output": {
    "output_root": "${REPO_ROOT}/OUT/debug_compare/${OUTPUT_LABEL_SAFE}/single_wire_${WIRE_KEY}_${VOLTAGE_TAG}_r${DISTANCE_CM}_${ORIENTATION_NAME}",
    "write_json": true,
    "write_summary_csv": true,
    "write_waveform_csv": true,
    "append_manifest": true
  },
  "simulation": {
    "electron_transport_mode": "macroscopic",
    "disable_ion_drift": true,
    "disable_electron_signal": false,
    "disable_ion_signal": false,
    "debug": true
  },
  "geometry": {
    "geometry_name": "${SINGLE_GEOMETRY}",
    "outer_radius_cm": 5.0,
    "half_length_cm": 5.0,
    "sensor_radius_cm": 5.0
  },
  "gas": {
    "gas_name": "${GAS_NAME}",
    "gas_file": "${GAS_FILE}"
  },
${VOLTAGE_BLOCK}
  "distances_cm": {
    "mode": "explicit_list",
    "values": [${DISTANCE_CM}]
  },
  "orientations": ${ORIENTATIONS_JSON},
${SINGLE_PARALLEL_BLOCK}
  "scope": {
    "termination_ohm": 50.0,
    "bandwidth_Hz": 500000000.0,
    "noise_rms_V": 0.001,
    "add_noise": true
  },
  "visibility": {
    "minimum_visible_peak_V": 0.005,
    "minimum_visible_snr": 5.0
  },
  "waveform": {
    "t_start_ns": 0.0,
    "t_end_ns": 200.0,
    "t_step_ns": 0.5
  },
  "metadata": {
    "study_type": "compare_single_vs_three_wire",
    "gas_family": "${GAS_NAME}",
    "wire_family": "${WIRE_FAMILY}",
    "geometry_family": "${SINGLE_GEOMETRY}",
    "output_label": "${OUTPUT_LABEL_SAFE}",
    "generated_by": "submit_debug_compare.sh",
    "mt_tuning_reason": "${SINGLE_TUNE_REASON}"
  }
}
EOF

cat > "$THREE_CONFIG" <<EOF
{
  "scan_name": "compare_three_${WIRE_KEY}_${VOLTAGE_TAG}_r${DISTANCE_CM}_${ORIENTATION_NAME}_${OUTPUT_LABEL_SAFE}",
  "description": "Three-wire comparison scan for ${WIRE_KEY}, ${GAS_NAME}, ${ORIENTATION_NAME}, r=${DISTANCE_CM} cm, field=${FIELD_VOLTAGE} V.",
  "output": {
    "output_root": "${REPO_ROOT}/OUT/debug_compare/${OUTPUT_LABEL_SAFE}/three_wire_${WIRE_KEY}_${VOLTAGE_TAG}_field${FIELD_VOLTAGE}_r${DISTANCE_CM}_${ORIENTATION_NAME}",
    "write_json": true,
    "write_summary_csv": true,
    "write_waveform_csv": true,
    "append_manifest": true
  },
  "simulation": {
    "electron_transport_mode": "macroscopic",
    "disable_ion_drift": true,
    "disable_electron_signal": false,
    "disable_ion_signal": false,
    "debug": true
  },
  "geometry": {
    "geometry_name": "${THREE_GEOMETRY}",
    "outer_radius_cm": 5.0,
    "half_length_cm": 5.0,
    "sensor_radius_cm": 5.0
  },
  "gas": {
    "gas_name": "${GAS_NAME}",
    "gas_file": "${GAS_FILE}"
  },
${VOLTAGE_BLOCK}
  "field_voltages_V": {
    "values": [${FIELD_VOLTAGE}]
  },
  "distances_cm": {
    "mode": "explicit_list",
    "values": [${DISTANCE_CM}]
  },
  "orientations": ${ORIENTATIONS_JSON},
${THREE_PARALLEL_BLOCK}
  "scope": {
    "termination_ohm": 50.0,
    "bandwidth_Hz": 500000000.0,
    "noise_rms_V": 0.001,
    "add_noise": true
  },
  "visibility": {
    "minimum_visible_peak_V": 0.005,
    "minimum_visible_snr": 5.0
  },
  "waveform": {
    "t_start_ns": 0.0,
    "t_end_ns": 200.0,
    "t_step_ns": 0.5
  },
  "metadata": {
    "study_type": "compare_single_vs_three_wire",
    "gas_family": "${GAS_NAME}",
    "wire_family": "${WIRE_FAMILY}",
    "geometry_family": "${THREE_GEOMETRY}",
    "output_label": "${OUTPUT_LABEL_SAFE}",
    "generated_by": "submit_debug_compare.sh",
    "mt_tuning_reason": "${THREE_TUNE_REASON}"
  }
}
EOF

echo "[debug-compare] wrote config: $SINGLE_CONFIG"
echo "[debug-compare] wrote config: $THREE_CONFIG"
echo

echo "[debug-compare] request summary:"
echo "  exe                   : $EXE_ABS"
echo "  gas_name              : $GAS_NAME"
echo "  gas_file              : $GAS_FILE"
echo "  wire_key              : $WIRE_KEY"
echo "  wire_family           : $WIRE_FAMILY"
echo "  single_geometry       : $SINGLE_GEOMETRY"
echo "  three_geometry        : $THREE_GEOMETRY"
echo "  orientation           : $ORIENTATION_NAME"
echo "  distance_cm           : $DISTANCE_CM"
echo "  field_voltage_V       : $FIELD_VOLTAGE"
echo "  output_label          : $OUTPUT_LABEL_SAFE"
echo "  job_flavour           : $JOB_FLAVOUR"
echo "  request_memory        : $REQUEST_MEMORY"
echo "  mt_requested          : $MT_REQUESTED"
echo "  mt_enable_flag        : $MT_ENABLE"
echo "  events                : $MT_EVENTS"
echo "  average_events        : $MT_AVERAGE_EVENTS"
echo "  threads_explicit      : $THREADS_EXPLICIT"
echo "  chunk_explicit        : $CHUNK_EXPLICIT"
if [[ -n "$SENSE_VOLTAGES" ]]; then
  echo "  sense_voltages_csv    : $SENSE_VOLTAGES"
else
  echo "  volt_start            : $VOLT_START"
  echo "  volt_stop             : $VOLT_STOP"
  echo "  volt_step             : $VOLT_STEP"
fi
echo

emit_mt_summary "single-wire" "$SINGLE_GEOMETRY" "$MT_ENABLE_JSON" "$SINGLE_MT_THREADS" "$MT_EVENTS" "$SINGLE_MT_CHUNK_SIZE" "$MT_AVERAGE_EVENTS" "$SINGLE_TUNE_REASON"
echo
emit_mt_summary "three-wire" "$THREE_GEOMETRY" "$MT_ENABLE_JSON" "$THREE_MT_THREADS" "$MT_EVENTS" "$THREE_MT_CHUNK_SIZE" "$MT_AVERAGE_EVENTS" "$THREE_TUNE_REASON"
echo

SUBMIT_COMMON=(
  --exe "$EXE_ABS"
  --job-flavour "$JOB_FLAVOUR"
  --request-memory "$REQUEST_MEMORY"
)

if [[ -n "$LIMIT" ]]; then
  SUBMIT_COMMON+=(--limit "$LIMIT")
fi

if [[ "$FORCE_DEBUG" -eq 1 ]]; then
  SUBMIT_COMMON+=(--debug)
fi

echo "[debug-compare] submit command (single-wire):"
printf '  %q' bash "$SUBMITTER" \
  --config "$SINGLE_CONFIG" \
  --batch-name "compare_single_${WIRE_KEY}_${VOLTAGE_TAG}_${OUTPUT_LABEL_SAFE}" \
  --logdir "$LOGDIR_BASE/single_wire_${OUTPUT_LABEL_SAFE}" \
  "${SUBMIT_COMMON[@]}"
echo
echo

bash "$SUBMITTER" \
  --config "$SINGLE_CONFIG" \
  --batch-name "compare_single_${WIRE_KEY}_${VOLTAGE_TAG}_${OUTPUT_LABEL_SAFE}" \
  --logdir "$LOGDIR_BASE/single_wire_${OUTPUT_LABEL_SAFE}" \
  "${SUBMIT_COMMON[@]}"

echo
echo "[debug-compare] submit command (three-wire):"
printf '  %q' bash "$SUBMITTER" \
  --config "$THREE_CONFIG" \
  --batch-name "compare_three_${WIRE_KEY}_${VOLTAGE_TAG}_field${FIELD_VOLTAGE}_${OUTPUT_LABEL_SAFE}" \
  --logdir "$LOGDIR_BASE/three_wire_${OUTPUT_LABEL_SAFE}" \
  "${SUBMIT_COMMON[@]}"
echo
echo

bash "$SUBMITTER" \
  --config "$THREE_CONFIG" \
  --batch-name "compare_three_${WIRE_KEY}_${VOLTAGE_TAG}_field${FIELD_VOLTAGE}_${OUTPUT_LABEL_SAFE}" \
  --logdir "$LOGDIR_BASE/three_wire_${OUTPUT_LABEL_SAFE}" \
  "${SUBMIT_COMMON[@]}"

echo
echo "[debug-compare] configs:"
echo "  $CONFIG_DIR"
echo "[debug-compare] logs:"
echo "  $LOGDIR_BASE"
echo "[debug-compare] outputs:"
echo "  $REPO_ROOT/OUT/debug_compare/${OUTPUT_LABEL_SAFE}"