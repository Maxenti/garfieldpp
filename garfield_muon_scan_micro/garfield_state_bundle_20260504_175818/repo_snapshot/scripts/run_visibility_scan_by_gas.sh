#!/bin/bash
set -eo pipefail

if [ $# -lt 1 ]; then
  echo "Usage: $0 <gas_name>"
  exit 2
fi

GAS_NAME="$1"

set +u
source /cvmfs/sft.cern.ch/lcg/views/LCG_104c/x86_64-el9-gcc13-opt/setup.sh
export GARFIELD_HOME=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp
source "$GARFIELD_HOME/install/share/Garfield/setupGarfield.sh"
set -u

cd /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro

mkdir -p condor_logs

echo "Running on $(hostname)"
echo "GAS_NAME=$GAS_NAME"
echo "PWD=$(pwd)"

./build/garfield_cosmic_scope_scan \
  --geometry-name single_wire_centered \
  --geometry-name three_wire_basic \
  --geometry-name three_wire_tight \
  --gas-name "$GAS_NAME" \
  --voltage-start 1200 \
  --voltage-stop 2400 \
  --voltage-step 100 \
  --disable-ion-drift \
  --electron-transport-mode microscopic \
  --output-root "out/visibility_scan_micro_noion_${GAS_NAME}" \
  --run-tag "visibility_micro_noion_${GAS_NAME}"