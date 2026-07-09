#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Run one deterministic visibility scan point inside an lxplus/Condor job.

Usage:
  run_visibility_point_job.sh \
    --exe /abs/path/to/garfield_cosmic_scope_scan \
    --gas-name NAME \
    --gas-file /abs/path/to/file.gas \
    --geometry-name NAME \
    [--voltage-V VALUE | --sense-voltage-V VALUE] \
    [--field-voltage-V VALUE] \
    [--readout-mode primary|all] \
    [--primary-readout-wire-label NAME] \
    --x0-cm VALUE \
    --y0-cm VALUE \
    --z0-cm VALUE \
    --dx VALUE \
    --dy VALUE \
    --dz VALUE \
    --track-length-cm VALUE \
    --outer-radius-cm VALUE \
    --half-length-cm VALUE \
    --sensor-radius-cm VALUE \
    --electron-transport-mode MODE \
    --termination-ohm VALUE \
    --bandwidth-Hz VALUE \
    --noise-rms-V VALUE \
    --minimum-visible-peak-V VALUE \
    --minimum-visible-snr VALUE \
    --t-start-ns VALUE \
    --t-end-ns VALUE \
    --t-step-ns VALUE \
    --output-root /abs/path \
    --run-tag TAG \
    [--enable-multithreading true|false] \
    [--n-threads N] \
    [--n-events N] \
    [--mt-chunk-size N] \
    [--average-events true|false] \
    [--disable-auto-track-length] \
    [--disable-ion-drift] \
    [--disable-electron-signal] \
    [--disable-ion-signal] \
    [--add-noise] \
    [--debug] \
    [--no-json] \
    [--no-summary-csv] \
    [--no-waveform-csv] \
    [--no-manifest]

Notes:
- New interface supports explicit sense and field voltages.
- Old interface using only --voltage-V is still accepted for backward compatibility.
- If both --voltage-V and --sense-voltage-V are supplied, --sense-voltage-V wins.
- MT / multi-event options are forwarded directly to the executable.
- Readout options are forwarded directly to the executable.

This wrapper:
- sources the lxplus LCG and Garfield environments
- echoes useful job diagnostics
- forwards all scan-point options to garfield_cosmic_scope_scan
- prints machine-readable timing lines for benchmarking
EOF
}

EXE=""
GAS_NAME=""
GAS_FILE=""
GEOMETRY_NAME=""

VOLTAGE_V=""
SENSE_VOLTAGE_V=""
FIELD_VOLTAGE_V=""

READOUT_MODE="primary"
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
ELECTRON_TRANSPORT_MODE=""
TERMINATION_OHM=""
BANDWIDTH_HZ=""
NOISE_RMS_V=""
MIN_VISIBLE_PEAK_V=""
MIN_VISIBLE_SNR=""
T_START_NS=""
T_END_NS=""
T_STEP_NS=""
OUTPUT_ROOT=""
RUN_TAG=""

PARALLEL_ENABLE_MULTITHREADING=""
PARALLEL_N_THREADS=""
PARALLEL_N_EVENTS=""
PARALLEL_CHUNK_SIZE=""
PARALLEL_AVERAGE_EVENTS=""

DISABLE_AUTO_TRACK_LENGTH=0
DISABLE_ION_DRIFT=0
DISABLE_ELECTRON_SIGNAL=0
DISABLE_ION_SIGNAL=0
ADD_NOISE=0
DEBUG_FLAG=0
NO_JSON=0
NO_SUMMARY_CSV=0
NO_WAVEFORM_CSV=0
NO_MANIFEST=0

while [[ $# -gt 0 ]]; do
  case "$1" in
    --exe) EXE="$2"; shift 2 ;;
    --gas-name) GAS_NAME="$2"; shift 2 ;;
    --gas-file) GAS_FILE="$2"; shift 2 ;;
    --geometry-name) GEOMETRY_NAME="$2"; shift 2 ;;

    --voltage-V) VOLTAGE_V="$2"; shift 2 ;;
    --sense-voltage-V) SENSE_VOLTAGE_V="$2"; shift 2 ;;
    --field-voltage-V) FIELD_VOLTAGE_V="$2"; shift 2 ;;

    --readout-mode) READOUT_MODE="$2"; shift 2 ;;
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
    --electron-transport-mode) ELECTRON_TRANSPORT_MODE="$2"; shift 2 ;;
    --termination-ohm) TERMINATION_OHM="$2"; shift 2 ;;
    --bandwidth-Hz) BANDWIDTH_HZ="$2"; shift 2 ;;
    --noise-rms-V) NOISE_RMS_V="$2"; shift 2 ;;
    --minimum-visible-peak-V) MIN_VISIBLE_PEAK_V="$2"; shift 2 ;;
    --minimum-visible-snr) MIN_VISIBLE_SNR="$2"; shift 2 ;;
    --t-start-ns) T_START_NS="$2"; shift 2 ;;
    --t-end-ns) T_END_NS="$2"; shift 2 ;;
    --t-step-ns) T_STEP_NS="$2"; shift 2 ;;
    --output-root) OUTPUT_ROOT="$2"; shift 2 ;;
    --run-tag) RUN_TAG="$2"; shift 2 ;;

    --enable-multithreading) PARALLEL_ENABLE_MULTITHREADING="$2"; shift 2 ;;
    --n-threads) PARALLEL_N_THREADS="$2"; shift 2 ;;
    --n-events) PARALLEL_N_EVENTS="$2"; shift 2 ;;
    --mt-chunk-size) PARALLEL_CHUNK_SIZE="$2"; shift 2 ;;
    --average-events) PARALLEL_AVERAGE_EVENTS="$2"; shift 2 ;;

    --disable-auto-track-length) DISABLE_AUTO_TRACK_LENGTH=1; shift ;;
    --disable-ion-drift) DISABLE_ION_DRIFT=1; shift ;;
    --disable-electron-signal) DISABLE_ELECTRON_SIGNAL=1; shift ;;
    --disable-ion-signal) DISABLE_ION_SIGNAL=1; shift ;;
    --add-noise) ADD_NOISE=1; shift ;;
    --debug) DEBUG_FLAG=1; shift ;;
    --no-json) NO_JSON=1; shift ;;
    --no-summary-csv) NO_SUMMARY_CSV=1; shift ;;
    --no-waveform-csv) NO_WAVEFORM_CSV=1; shift ;;
    --no-manifest) NO_MANIFEST=1; shift ;;

    --help|-h) usage; exit 0 ;;
    *)
      echo "Unknown argument: $1" >&2
      usage
      exit 1
      ;;
  esac
done

if [[ -z "$SENSE_VOLTAGE_V" && -n "$VOLTAGE_V" ]]; then
  SENSE_VOLTAGE_V="$VOLTAGE_V"
fi

required_vars=(
  EXE GAS_NAME GAS_FILE GEOMETRY_NAME SENSE_VOLTAGE_V X0_CM Y0_CM Z0_CM DX DY DZ
  TRACK_LENGTH_CM OUTER_RADIUS_CM HALF_LENGTH_CM SENSOR_RADIUS_CM
  ELECTRON_TRANSPORT_MODE TERMINATION_OHM BANDWIDTH_HZ NOISE_RMS_V
  MIN_VISIBLE_PEAK_V MIN_VISIBLE_SNR T_START_NS T_END_NS T_STEP_NS
  OUTPUT_ROOT RUN_TAG
)

for var_name in "${required_vars[@]}"; do
  if [[ -z "${!var_name}" ]]; then
    echo "Missing required argument: ${var_name}" >&2
    usage
    exit 1
  fi
done

if [[ "$READOUT_MODE" != "primary" && "$READOUT_MODE" != "all" ]]; then
  echo "--readout-mode must be primary or all" >&2
  exit 1
fi

if [[ ! -x "$EXE" ]]; then
  echo "Executable not found or not executable: $EXE" >&2
  exit 1
fi

if [[ ! -f "$GAS_FILE" ]]; then
  echo "Gas file not found: $GAS_FILE" >&2
  exit 1
fi

mkdir -p "$OUTPUT_ROOT"

set +u
source /cvmfs/sft.cern.ch/lcg/views/LCG_104c/x86_64-el9-gcc13-opt/setup.sh
export GARFIELD_HOME=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp
source "$GARFIELD_HOME/install/share/Garfield/setupGarfield.sh"
set -u

JOB_HOST="$(hostname)"
JOB_PWD="$(pwd)"
JOB_START_UTC="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
JOB_START_EPOCH="$(date +%s)"
JOB_START_HR="$(python3 - <<'PY'
import time
print(f"{time.perf_counter():.9f}")
PY
)"

echo "[job] host=$JOB_HOST"
echo "[job] pwd=$JOB_PWD"
echo "[job] start_utc=$JOB_START_UTC"
echo "[job] start_epoch_s=$JOB_START_EPOCH"
echo "[job] exe=$EXE"
echo "[job] gas_name=$GAS_NAME"
echo "[job] gas_file=$GAS_FILE"
echo "[job] geometry_name=$GEOMETRY_NAME"
echo "[job] sense_voltage_V=$SENSE_VOLTAGE_V"
echo "[job] readout_mode=$READOUT_MODE"
if [[ -n "$PRIMARY_READOUT_WIRE_LABEL" ]]; then
  echo "[job] primary_readout_wire_label=$PRIMARY_READOUT_WIRE_LABEL"
fi

echo "[job] OMP_NUM_THREADS=${OMP_NUM_THREADS:-unset}"
echo "[job] OMP_THREAD_LIMIT=${OMP_THREAD_LIMIT:-unset}"
echo "[job] GOMP_CPU_AFFINITY=${GOMP_CPU_AFFINITY:-unset}"
echo "[job] MKL_NUM_THREADS=${MKL_NUM_THREADS:-unset}"
echo "[job] OPENBLAS_NUM_THREADS=${OPENBLAS_NUM_THREADS:-unset}"

if [[ -n "$FIELD_VOLTAGE_V" ]]; then
  echo "[job] field_voltage_V=$FIELD_VOLTAGE_V"
fi
echo "[job] x0_cm=$X0_CM y0_cm=$Y0_CM z0_cm=$Z0_CM"
echo "[job] dx=$DX dy=$DY dz=$DZ"
echo "[job] track_length_cm=$TRACK_LENGTH_CM"
if [[ -n "$PARALLEL_ENABLE_MULTITHREADING" ]]; then
  echo "[job] enable_multithreading=$PARALLEL_ENABLE_MULTITHREADING"
fi
if [[ -n "$PARALLEL_N_THREADS" ]]; then
  echo "[job] n_threads=$PARALLEL_N_THREADS"
fi
if [[ -n "$PARALLEL_N_EVENTS" ]]; then
  echo "[job] n_events=$PARALLEL_N_EVENTS"
fi
if [[ -n "$PARALLEL_CHUNK_SIZE" ]]; then
  echo "[job] mt_chunk_size=$PARALLEL_CHUNK_SIZE"
fi
if [[ -n "$PARALLEL_AVERAGE_EVENTS" ]]; then
  echo "[job] average_events=$PARALLEL_AVERAGE_EVENTS"
fi
echo "[job] output_root=$OUTPUT_ROOT"
echo "[job] run_tag=$RUN_TAG"

cmd=(
  "$EXE"
  --geometry-name "$GEOMETRY_NAME"
  --gas-name "$GAS_NAME"
  --gas-file "$GAS_FILE"
  --sense-voltage-V "$SENSE_VOLTAGE_V"
  --readout-mode "$READOUT_MODE"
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
  --electron-transport-mode "$ELECTRON_TRANSPORT_MODE"
  --termination-ohm "$TERMINATION_OHM"
  --bandwidth-Hz "$BANDWIDTH_HZ"
  --noise-rms-V "$NOISE_RMS_V"
  --minimum-visible-peak-V "$MIN_VISIBLE_PEAK_V"
  --minimum-visible-snr "$MIN_VISIBLE_SNR"
  --t-start-ns "$T_START_NS"
  --t-end-ns "$T_END_NS"
  --t-step-ns "$T_STEP_NS"
  --output-root "$OUTPUT_ROOT"
  --run-tag "$RUN_TAG"
)

if [[ -n "$PRIMARY_READOUT_WIRE_LABEL" ]]; then
  cmd+=(--primary-readout-wire-label "$PRIMARY_READOUT_WIRE_LABEL")
fi
if [[ -n "$FIELD_VOLTAGE_V" ]]; then
  cmd+=(--field-voltage-V "$FIELD_VOLTAGE_V")
fi

if [[ -n "$PARALLEL_ENABLE_MULTITHREADING" ]]; then
  cmd+=(--enable-multithreading "$PARALLEL_ENABLE_MULTITHREADING")
fi
if [[ -n "$PARALLEL_N_THREADS" ]]; then
  cmd+=(--n-threads "$PARALLEL_N_THREADS")
fi
if [[ -n "$PARALLEL_N_EVENTS" ]]; then
  cmd+=(--n-events "$PARALLEL_N_EVENTS")
fi
if [[ -n "$PARALLEL_CHUNK_SIZE" ]]; then
  cmd+=(--mt-chunk-size "$PARALLEL_CHUNK_SIZE")
fi
if [[ -n "$PARALLEL_AVERAGE_EVENTS" ]]; then
  cmd+=(--average-events "$PARALLEL_AVERAGE_EVENTS")
fi

if [[ "$DISABLE_AUTO_TRACK_LENGTH" -eq 1 ]]; then
  cmd+=(--disable-auto-track-length)
fi
if [[ "$DISABLE_ION_DRIFT" -eq 1 ]]; then
  cmd+=(--disable-ion-drift)
fi
if [[ "$DISABLE_ELECTRON_SIGNAL" -eq 1 ]]; then
  cmd+=(--disable-electron-signal)
fi
if [[ "$DISABLE_ION_SIGNAL" -eq 1 ]]; then
  cmd+=(--disable-ion-signal)
fi
if [[ "$ADD_NOISE" -eq 1 ]]; then
  cmd+=(--add-noise)
fi
if [[ "$DEBUG_FLAG" -eq 1 ]]; then
  cmd+=(--debug)
fi
if [[ "$NO_JSON" -eq 1 ]]; then
  cmd+=(--no-json)
fi
if [[ "$NO_SUMMARY_CSV" -eq 1 ]]; then
  cmd+=(--no-summary-csv)
fi
if [[ "$NO_WAVEFORM_CSV" -eq 1 ]]; then
  cmd+=(--no-waveform-csv)
fi
if [[ "$NO_MANIFEST" -eq 1 ]]; then
  cmd+=(--no-manifest)
fi

printf '[job] command='

if [[ -n "$PARALLEL_N_THREADS" ]]; then
  export OMP_NUM_THREADS="$PARALLEL_N_THREADS"
  unset OMP_THREAD_LIMIT
  unset GOMP_CPU_AFFINITY
fi

printf ' %q' "${cmd[@]}"
printf '\n'

set +e
"${cmd[@]}"
JOB_EXIT_CODE=$?
set -e

JOB_END_UTC="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
JOB_END_EPOCH="$(date +%s)"
JOB_END_HR="$(python3 - <<'PY'
import time
print(f"{time.perf_counter():.9f}")
PY
)"

JOB_ELAPSED_WALL_S="$(python3 - "$JOB_START_HR" "$JOB_END_HR" <<'PY'
import sys
start = float(sys.argv[1])
end = float(sys.argv[2])
print(f"{end - start:.6f}")
PY
)"

echo "[job] end_utc=$JOB_END_UTC"
echo "[job] end_epoch_s=$JOB_END_EPOCH"
echo "[job] elapsed_wall_s=$JOB_ELAPSED_WALL_S"
echo "[job] exit_code=$JOB_EXIT_CODE"

echo "[job_timing] run_tag=${RUN_TAG} geometry=${GEOMETRY_NAME} gas=${GAS_NAME} sense_voltage_V=${SENSE_VOLTAGE_V} field_voltage_V=${FIELD_VOLTAGE_V:-NA} readout_mode=${READOUT_MODE} primary_readout_wire_label=${PRIMARY_READOUT_WIRE_LABEL:-NA} mt_enable=${PARALLEL_ENABLE_MULTITHREADING:-false} n_threads=${PARALLEL_N_THREADS:-1} n_events=${PARALLEL_N_EVENTS:-1} chunk_size=${PARALLEL_CHUNK_SIZE:-NA} average_events=${PARALLEL_AVERAGE_EVENTS:-NA} start_utc=${JOB_START_UTC} end_utc=${JOB_END_UTC} start_epoch_s=${JOB_START_EPOCH} end_epoch_s=${JOB_END_EPOCH} elapsed_wall_s=${JOB_ELAPSED_WALL_S} exit_code=${JOB_EXIT_CODE}"

exit "$JOB_EXIT_CODE"