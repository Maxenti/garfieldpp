#!/bin/bash
set -eo pipefail

if [ $# -lt 1 ]; then
  echo "Usage: $0 <gas_name> [voltage_V] [geometry_name]"
  exit 2
fi

GAS_NAME="$1"
VOLTAGE_V="${2:-1800}"
GEOMETRY_NAME="${3:-single_wire_centered}"

set +u
source /cvmfs/sft.cern.ch/lcg/views/LCG_104c/x86_64-el9-gcc13-opt/setup.sh
export GARFIELD_HOME=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp
source "$GARFIELD_HOME/install/share/Garfield/setupGarfield.sh"
set -u

export GCSS_GAS_CACHE_DIR=/eos/user/c/cglenn/FCCWork/garfieldpp/gas_cache

echo "Running on $(hostname)"
echo "GARFIELD_HOME=$GARFIELD_HOME"
echo "GCSS_GAS_CACHE_DIR=$GCSS_GAS_CACHE_DIR"
echo "GAS_NAME=$GAS_NAME"
echo "VOLTAGE_V=$VOLTAGE_V"
echo "GEOMETRY_NAME=$GEOMETRY_NAME"

mkdir -p "$GCSS_GAS_CACHE_DIR"

cd "$GARFIELD_HOME/garfield_muon_scan"
mkdir -p out/condor_cache_build condor_logs

./build/garfield_cosmic_scope_scan \
  --geometry-name "$GEOMETRY_NAME" \
  --gas-name "$GAS_NAME" \
  --voltage-V "$VOLTAGE_V" \
  --electron-transport-mode mc \
  --output-root "out/condor_cache_build/${GAS_NAME}" \
  --run-tag "cache_${GAS_NAME}_${VOLTAGE_V}V" \
  --no-json \
  --no-summary-csv \
  --no-waveform-csv \
  --no-manifest