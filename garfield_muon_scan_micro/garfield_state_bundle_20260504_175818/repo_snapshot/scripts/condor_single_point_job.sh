#!/usr/bin/env bash
# FILE: scripts/condor_single_point_job.sh
set -euo pipefail

# Args from submit file:
#   1 repo_root
#   2 binary_relpath
#   3 geometry_name
#   4 gas_name
#   5 voltage_V
#   6 eos_output_root
#
# Example:
#   /afs/.../garfield_muon_scan build/garfield_cosmic_scope_scan single_wire_centered air 1500 /eos/user/c/cglenn/.../garfield_scan

REPO_ROOT="${1:?need repo_root}"
BINARY_RELPATH="${2:?need binary_relpath}"
GEOMETRY_NAME="${3:?need geometry_name}"
GAS_NAME="${4:?need gas_name}"
VOLTAGE_V="${5:?need voltage_V}"
EOS_OUTPUT_ROOT="${6:?need eos_output_root}"

JOBTAG="${GEOMETRY_NAME}__${GAS_NAME}__${VOLTAGE_V}V"

echo "[job] REPO_ROOT=${REPO_ROOT}"
echo "[job] BINARY_RELPATH=${BINARY_RELPATH}"
echo "[job] GEOMETRY_NAME=${GEOMETRY_NAME}"
echo "[job] GAS_NAME=${GAS_NAME}"
echo "[job] VOLTAGE_V=${VOLTAGE_V}"
echo "[job] EOS_OUTPUT_ROOT=${EOS_OUTPUT_ROOT}"
echo "[job] JOBTAG=${JOBTAG}"

SCRATCH="${_CONDOR_SCRATCH_DIR:-$PWD}"
WORKDIR="${SCRATCH}/run_${JOBTAG}"
mkdir -p "${WORKDIR}"

LOCAL_OUTPUT_ROOT="${WORKDIR}/outputs"

BINARY="${REPO_ROOT}/${BINARY_RELPATH}"
if [[ ! -x "${BINARY}" ]]; then
  echo "[job][FATAL] Binary not found or not executable: ${BINARY}"
  exit 20
fi

if [[ -n "${GARFIELD_HOME:-}" ]]; then
  if [[ -f "${GARFIELD_HOME}/build/libGarfield.so" && \
        -f "${GARFIELD_HOME}/build/libGarfield_rdict.pcm" ]]; then
    export LD_LIBRARY_PATH="${GARFIELD_HOME}/build:${LD_LIBRARY_PATH:-}"
    echo "[env] Using Garfield build/"
  elif [[ -f "${GARFIELD_HOME}/install/lib64/libGarfield.so" && \
          -f "${GARFIELD_HOME}/install/lib64/libGarfield_rdict.pcm" ]]; then
    export LD_LIBRARY_PATH="${GARFIELD_HOME}/install/lib64:${LD_LIBRARY_PATH:-}"
    echo "[env] Using Garfield install/lib64"
  else
    echo "[env][FATAL] Could not find a consistent Garfield library + PCM location."
    find "${GARFIELD_HOME}" -maxdepth 3 \( -name 'libGarfield.so' -o -name 'libGarfield_rdict.pcm' -o -name 'libGarfield.rootmap' \) 2>/dev/null || true
    exit 21
  fi
fi

echo "[env] GARFIELD_HOME=${GARFIELD_HOME:-<unset>}"
echo "[env] LD_LIBRARY_PATH=${LD_LIBRARY_PATH:-<unset>}"
echo "[env] ROOTSYS=${ROOTSYS:-<unset>}"

# Optional run knobs via environment.
# These are still allowed because the executable accepts them as overrides
# on top of the chosen geometry preset.
OUTER_RADIUS_CM="${OUTER_RADIUS_CM:-5.0}"
HALF_LENGTH_CM="${HALF_LENGTH_CM:-5.0}"
SENSOR_RADIUS_CM="${SENSOR_RADIUS_CM:-5.0}"

IMPACT_PARAMETER_CM="${IMPACT_PARAMETER_CM:-0.10}"
X0_CM="${X0_CM:-0.10}"
Y0_CM="${Y0_CM:-0.0}"
Z0_CM="${Z0_CM:-0.0}"
DX="${DX:-0.0}"
DY="${DY:-1.0}"
DZ="${DZ:-0.0}"
KINETIC_ENERGY_EV="${KINETIC_ENERGY_EV:-4e9}"

T_START_NS="${T_START_NS:-0.0}"
T_END_NS="${T_END_NS:-1000.0}"
T_STEP_NS="${T_STEP_NS:-0.25}"

SCOPE_BANDWIDTH_HZ="${SCOPE_BANDWIDTH_HZ:-5e8}"
SCOPE_TERMINATION_OHM="${SCOPE_TERMINATION_OHM:-50.0}"
SCOPE_NOISE_RMS_V="${SCOPE_NOISE_RMS_V:-1e-3}"
SCOPE_MIN_PEAK_VISIBLE_V="${SCOPE_MIN_PEAK_VISIBLE_V:-5e-3}"
SCOPE_MIN_SNR="${SCOPE_MIN_SNR:-5.0}"

echo "[job] Running single-point executable..."
set -x
"${BINARY}" \
  --output-root="${LOCAL_OUTPUT_ROOT}" \
  --geometry-name="${GEOMETRY_NAME}" \
  --gas-name="${GAS_NAME}" \
  --voltage-V="${VOLTAGE_V}" \
  --outer-radius-cm="${OUTER_RADIUS_CM}" \
  --half-length-cm="${HALF_LENGTH_CM}" \
  --sensor-radius-cm="${SENSOR_RADIUS_CM}" \
  --impact-parameter-cm="${IMPACT_PARAMETER_CM}" \
  --x0-cm="${X0_CM}" \
  --y0-cm="${Y0_CM}" \
  --z0-cm="${Z0_CM}" \
  --dx="${DX}" \
  --dy="${DY}" \
  --dz="${DZ}" \
  --kinetic-energy-eV="${KINETIC_ENERGY_EV}" \
  --t-start-ns="${T_START_NS}" \
  --t-end-ns="${T_END_NS}" \
  --t-step-ns="${T_STEP_NS}" \
  --bandwidth-Hz="${SCOPE_BANDWIDTH_HZ}" \
  --termination-ohm="${SCOPE_TERMINATION_OHM}" \
  --noise-rms-V="${SCOPE_NOISE_RMS_V}" \
  --minimum-visible-peak-V="${SCOPE_MIN_PEAK_VISIBLE_V}" \
  --minimum-visible-snr="${SCOPE_MIN_SNR}"
set +x

STEM="$(printf 'voltage_%04dV' "${VOLTAGE_V}")"
LOCAL_JSON="${LOCAL_OUTPUT_ROOT}/${GEOMETRY_NAME}/${GAS_NAME}/${STEM}.json"
LOCAL_CSV="${LOCAL_OUTPUT_ROOT}/${GEOMETRY_NAME}/${GAS_NAME}/${STEM}_summary.csv"
LOCAL_WF="${LOCAL_OUTPUT_ROOT}/${GEOMETRY_NAME}/${GAS_NAME}/${STEM}_waveform.csv"

[[ -s "${LOCAL_JSON}" ]] || { echo "[job][FATAL] Missing JSON output: ${LOCAL_JSON}"; exit 30; }
[[ -s "${LOCAL_CSV}"  ]] || { echo "[job][FATAL] Missing CSV output: ${LOCAL_CSV}"; exit 31; }
[[ -s "${LOCAL_WF}"   ]] || { echo "[job][FATAL] Missing waveform output: ${LOCAL_WF}"; exit 32; }

to_xrd() {
  local p="$1"
  if [[ "$p" == root://* ]]; then
    echo "$p"
  elif [[ "$p" == /eos/* ]]; then
    echo "root://eosuser.cern.ch//${p#/}"
  else
    echo "$p"
  fi
}

eos_path_from_xrd() {
  echo "$1" | sed -E 's#^root://eosuser\.cern\.ch##'
}

EOS_JSON_POSIX="${EOS_OUTPUT_ROOT%/}/${GEOMETRY_NAME}/${GAS_NAME}/${STEM}.json"
EOS_CSV_POSIX="${EOS_OUTPUT_ROOT%/}/${GEOMETRY_NAME}/${GAS_NAME}/${STEM}_summary.csv"
EOS_WF_POSIX="${EOS_OUTPUT_ROOT%/}/${GEOMETRY_NAME}/${GAS_NAME}/${STEM}_waveform.csv"
EOS_MANIFEST_DIR_POSIX="${EOS_OUTPUT_ROOT%/}/manifest_fragments/${GEOMETRY_NAME}/${GAS_NAME}"
LOCAL_MANIFEST_FRAGMENT="${WORKDIR}/${STEM}.manifest.csv"

EOS_JSON_XRD="$(to_xrd "${EOS_JSON_POSIX}")"
EOS_CSV_XRD="$(to_xrd "${EOS_CSV_POSIX}")"
EOS_WF_XRD="$(to_xrd "${EOS_WF_POSIX}")"

EOS_JSON_PATH_ON_EOS="$(eos_path_from_xrd "${EOS_JSON_XRD}")"
EOS_CSV_PATH_ON_EOS="$(eos_path_from_xrd "${EOS_CSV_XRD}")"
EOS_WF_PATH_ON_EOS="$(eos_path_from_xrd "${EOS_WF_XRD}")"

xrdfs eosuser.cern.ch mkdir -p "$(dirname "${EOS_JSON_PATH_ON_EOS}")" >/dev/null 2>&1 || true
xrdfs eosuser.cern.ch mkdir -p "$(dirname "${EOS_CSV_PATH_ON_EOS}")" >/dev/null 2>&1 || true
xrdfs eosuser.cern.ch mkdir -p "$(dirname "${EOS_WF_PATH_ON_EOS}")" >/dev/null 2>&1 || true
xrdfs eosuser.cern.ch mkdir -p "${EOS_MANIFEST_DIR_POSIX}" >/dev/null 2>&1 || true

echo "[stage] xrdcp JSON -> ${EOS_JSON_XRD}"
xrdcp -f "${LOCAL_JSON}" "${EOS_JSON_XRD}"

echo "[stage] xrdcp CSV -> ${EOS_CSV_XRD}"
xrdcp -f "${LOCAL_CSV}" "${EOS_CSV_XRD}"

echo "[stage] xrdcp waveform -> ${EOS_WF_XRD}"
xrdcp -f "${LOCAL_WF}" "${EOS_WF_XRD}"

{
  echo "tag,geometry_name,gas_name,voltage_V,json_path,csv_path,waveform_csv_path"
  echo "${JOBTAG},${GEOMETRY_NAME},${GAS_NAME},${VOLTAGE_V},${EOS_JSON_POSIX},${EOS_CSV_POSIX},${EOS_WF_POSIX}"
} > "${LOCAL_MANIFEST_FRAGMENT}"

EOS_MANIFEST_XRD="$(to_xrd "${EOS_MANIFEST_DIR_POSIX}/${STEM}.manifest.csv")"
echo "[stage] xrdcp manifest fragment -> ${EOS_MANIFEST_XRD}"
xrdcp -f "${LOCAL_MANIFEST_FRAGMENT}" "${EOS_MANIFEST_XRD}"

echo "[ok] Staged outputs for ${JOBTAG}"