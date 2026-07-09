#!/usr/bin/env bash
set -euo pipefail

REPO="$1"
CONFIG_PATH="$2"
JOB_INDEX="$3"
SENSE_VOLTAGE_V="$4"
POINT_LABEL="$5"
POINT_VALUE="$6"
GEOMETRY="$7"
GROUP_INDEX="$8"
CATALOG_LIST_FILE="$9"
OUT_BASE="${10}"

cd "$REPO"

# shellcheck disable=SC1090
source "$CONFIG_PATH"

: "${REPLAY_TIMEOUT_S:=1800}"

set +u
source /cvmfs/sft.cern.ch/lcg/views/LCG_104c/x86_64-el9-gcc13-opt/setup.sh
set -u

export OMP_NUM_THREADS=1
export MKL_NUM_THREADS=1
export OPENBLAS_NUM_THREADS=1
export BLAS_NUM_THREADS=1
export MALLOC_ARENA_MAX=2

EXE="$REPO/build/garfield_cosmic_scope_scan"

if [[ "${GAS_FILE}" = /* ]]; then
  GAS_FILE_ABS="$GAS_FILE"
else
  GAS_FILE_ABS="$REPO/$GAS_FILE"
fi

echo "[job] host=$(hostname)"
echo "[job] date=$(date -Is)"
echo "[job] repo=$REPO"
echo "[job] config_path=$CONFIG_PATH"
echo "[job] job_index=$JOB_INDEX"
echo "[job] sense_voltage_V=$SENSE_VOLTAGE_V"
echo "[job] point_label=$POINT_LABEL"
echo "[job] point_value=$POINT_VALUE"
echo "[job] geometry=$GEOMETRY"
echo "[job] group_index=$GROUP_INDEX"
echo "[job] catalog_list_file=$CATALOG_LIST_FILE"
echo "[job] out_base=$OUT_BASE"
echo "[job] exe=$EXE"
echo "[job] gas_file=$GAS_FILE_ABS"

if [[ ! -x "$EXE" ]]; then
  echo "[error] missing executable: $EXE" >&2
  exit 10
fi

if [[ ! -s "$GAS_FILE_ABS" ]]; then
  echo "[error] missing gas file: $GAS_FILE_ABS" >&2
  exit 12
fi

if [[ ! -s "$CATALOG_LIST_FILE" ]]; then
  echo "[error] missing catalog list file: $CATALOG_LIST_FILE" >&2
  exit 13
fi

mapfile -t CATALOGS < "$CATALOG_LIST_FILE"

echo "[job] n_catalogs=${#CATALOGS[@]}"

RC_ALL=0

for CATALOG_EVENT in "${CATALOGS[@]}"; do
  [[ -z "$CATALOG_EVENT" ]] && continue

  if [[ ! -s "$CATALOG_EVENT" ]]; then
    echo "[error] missing event catalog: $CATALOG_EVENT" >&2
    RC_ALL=11
    continue
  fi

  EVENT_NAME="$(basename "$CATALOG_EVENT" .jsonl)"
  N_SEEDS="$(grep -c '"record_type":"seed"\|"record_type": "seed"' "$CATALOG_EVENT")"
  OUT="$OUT_BASE/$EVENT_NAME"

  mkdir -p "$OUT"

  echo
  echo "============================================================"
  echo "[event] event_name=$EVENT_NAME"
  echo "[event] catalog_event=$CATALOG_EVENT"
  echo "[event] n_seeds=$N_SEEDS"
  echo "[event] out=$OUT"
  echo "============================================================"

  set +e
  /usr/bin/time -v "$EXE" \
    --geometry-name "$GEOMETRY" \
    --gas-name "$GAS_NAME" \
    --gas-file "$GAS_FILE_ABS" \
    --sense-voltage-V "$SENSE_VOLTAGE_V" \
    --field-voltage-V "$FIELD_VOLTAGE_V" \
    --x0-cm "$TRACK_X0_CM" \
    --y0-cm "$TRACK_Y0_CM" \
    --z0-cm "$TRACK_Z0_CM" \
    --dx "$TRACK_DX" \
    --dy "$TRACK_DY" \
    --dz "$TRACK_DZ" \
    --track-length-cm "$TRACK_LENGTH_CM" \
    --disable-auto-track-length \
    --electron-transport-mode "$TRANSPORT_MODE" \
    --enable-multithreading false \
    --n-threads 1 \
    --mt-chunk-size 1 \
    --average-events false \
    --seed 123456789 \
    --t-start-ns "$T_START_NS" \
    --t-end-ns "$T_END_NS" \
    --t-step-ns "$T_STEP_NS" \
    --termination-ohm "$TERMINATION_OHM" \
    --bandwidth-Hz "$BANDWIDTH_HZ" \
    --noise-rms-V "$NOISE_RMS_V" \
    --minimum-visible-peak-V "$MIN_VISIBLE_PEAK_V" \
    --minimum-visible-snr "$MIN_VISIBLE_SNR" \
    --no-waveform-csv \
    --output-root "$OUT" \
    --run-tag "${POINT_LABEL}_${EVENT_NAME}_${SENSE_VOLTAGE_V}V" \
    --seed-catalog-input "$CATALOG_EVENT" \
    --seed-start-idx 0 \
    --seed-count "$N_SEEDS" \
    --debug \
    > "$OUT/test.out" \
    2> "$OUT/test.err"
  RC=$?
  set -e

  echo "[event] replay rc=$RC"

  grep -E "OK visible|Primary transport finished|Seed-catalog replay mode|Exit status" \
    "$OUT/test.out" "$OUT/test.err" || true

  if [[ "$RC" -ne 0 ]]; then
    RC_ALL="$RC"
  fi
done

echo
echo "[job] final rc=$RC_ALL"
exit "$RC_ALL"
