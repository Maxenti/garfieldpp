#!/bin/bash
set -eo pipefail

if [ $# -lt 1 ]; then
  echo "Usage: $0 <voltage_V> [n_repeats] [base_seed]"
  exit 2
fi

VOLTAGE_V="$1"
N_REPEATS="${2:-20}"
BASE_SEED="${3:-100000}"

set +u
source /cvmfs/sft.cern.ch/lcg/views/LCG_104c/x86_64-el9-gcc13-opt/setup.sh
export GARFIELD_HOME=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp
source "$GARFIELD_HOME/install/share/Garfield/setupGarfield.sh"
set -u

REPO_DIR="/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro"
cd "$REPO_DIR"

LOG_DIR="$REPO_DIR/condor_logs/air_repeat_scan"
OUT_DIR="$REPO_DIR/out/air_repeat_scan"
mkdir -p "$LOG_DIR" "$OUT_DIR"

LOG_FILE="$LOG_DIR/air_voltage_${VOLTAGE_V}V.txt"

{
  echo "============================================================"
  echo "AIR REPEAT BLOCK"
  echo "host=$(hostname)"
  echo "voltage_V=$VOLTAGE_V"
  echo "n_repeats=$N_REPEATS"
  echo "base_seed=$BASE_SEED"
  echo "repo_dir=$REPO_DIR"
  echo "timestamp_start=$(date -u +"%Y-%m-%dT%H:%M:%SZ")"
  echo "============================================================"
} > "$LOG_FILE"

for ((i=0; i<N_REPEATS; ++i)); do
  SEED=$((BASE_SEED + VOLTAGE_V * 1000 + i))
  RUN_TAG="air_V${VOLTAGE_V}_rep$(printf "%03d" "$i")"
  RUN_OUT_DIR="$OUT_DIR/voltage_${VOLTAGE_V}V/rep_$(printf "%03d" "$i")"

  mkdir -p "$RUN_OUT_DIR"

  {
    echo
    echo "------------------------------------------------------------"
    echo "BEGIN_REPEAT rep=$i seed=$SEED voltage_V=$VOLTAGE_V"
    echo "timestamp=$(date -u +"%Y-%m-%dT%H:%M:%SZ")"
    echo "command=./build/garfield_cosmic_scope_scan --geometry-name single_wire_centered --gas-name air --voltage-V $VOLTAGE_V --disable-ion-drift --electron-transport-mode microscopic --output-root $RUN_OUT_DIR --run-tag $RUN_TAG --seed $SEED"
    echo "------------------------------------------------------------"
  } >> "$LOG_FILE"

  ./build/garfield_cosmic_scope_scan \
    --geometry-name single_wire_centered \
    --gas-name air \
    --voltage-V "$VOLTAGE_V" \
    --disable-ion-drift \
    --electron-transport-mode microscopic \
    --output-root "$RUN_OUT_DIR" \
    --run-tag "$RUN_TAG" \
    --seed "$SEED" \
    >> "$LOG_FILE" 2>&1

  {
    echo "END_REPEAT rep=$i seed=$SEED voltage_V=$VOLTAGE_V"
    echo "timestamp=$(date -u +"%Y-%m-%dT%H:%M:%SZ")"
  } >> "$LOG_FILE"
done

{
  echo
  echo "============================================================"
  echo "AIR REPEAT BLOCK COMPLETE"
  echo "voltage_V=$VOLTAGE_V"
  echo "timestamp_end=$(date -u +"%Y-%m-%dT%H:%M:%SZ")"
  echo "log_file=$LOG_FILE"
  echo "============================================================"
} >> "$LOG_FILE"