#!/usr/bin/env bash
# FILE: scripts/run_sweep.sh
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BIN="${ROOT_DIR}/bin/garfield_muon_sweep"
OUTDIR="${ROOT_DIR}/sweep_outputs"

# Defaults tuned to the hand-calculation baseline.
EFFECTIVE_OUTER_RADIUS_MM="${EFFECTIVE_OUTER_RADIUS_MM:-5.0}"
MUON_CLOSEST_APPROACH_MM="${MUON_CLOSEST_APPROACH_MM:-1.0}"
MUON_PATH_LENGTH_CM="${MUON_PATH_LENGTH_CM:-1.0}"
OUTER_REFERENCE_VOLTAGE_V="${OUTER_REFERENCE_VOLTAGE_V:-0.0}"
TERMINATION_OHM="${TERMINATION_OHM:-50.0}"
MUON_BETA="${MUON_BETA:-0.998}"

VOLTAGE_MIN_V="${VOLTAGE_MIN_V:-0}"
VOLTAGE_MAX_V="${VOLTAGE_MAX_V:-3000}"
VOLTAGE_STEP_V="${VOLTAGE_STEP_V:-50}"

T_MIN_NS="${T_MIN_NS:--0.05}"
T_MAX_NS="${T_MAX_NS:-0.05}"
T_STEP_NS="${T_STEP_NS:-0.0005}"

if [[ ! -x "${BIN}" ]]; then
  echo "Binary not found, building first..."
  bash "${ROOT_DIR}/scripts/build.sh"
fi

"${BIN}" \
  --output-root="${OUTDIR}" \
  --effective-outer-radius-mm="${EFFECTIVE_OUTER_RADIUS_MM}" \
  --muon-closest-approach-mm="${MUON_CLOSEST_APPROACH_MM}" \
  --muon-path-length-cm="${MUON_PATH_LENGTH_CM}" \
  --outer-reference-voltage-V="${OUTER_REFERENCE_VOLTAGE_V}" \
  --termination-ohm="${TERMINATION_OHM}" \
  --muon-beta="${MUON_BETA}" \
  --voltage-min-V="${VOLTAGE_MIN_V}" \
  --voltage-max-V="${VOLTAGE_MAX_V}" \
  --voltage-step-V="${VOLTAGE_STEP_V}" \
  --t-min-ns="${T_MIN_NS}" \
  --t-max-ns="${T_MAX_NS}" \
  --t-step-ns="${T_STEP_NS}"

echo "Sweep complete under ${OUTDIR}"