#!/usr/bin/env bash
# FILE: scripts/condor/run_one_voltage_stageout.sh
set -euo pipefail

# Usage:
#   run_one_voltage_stageout.sh <EXE> <VOLTAGE> <RUN_TAG> <MODE> <ARGSFILE> <EOS_OUTDIR>
#
# EXE: absolute path recommended
# ARGSFILE: plain text with CLI flags (can contain comments with '#')
# EOS_OUTDIR: /eos/... (local EOS path) OR root://eosuser.cern.ch//eos/...

exe="${1:?missing exe}"
voltage="${2:?missing voltage}"
run_tag="${3:?missing run_tag}"
mode="${4:?missing mode}"          # kept for compatibility; not used here
argsfile="${5:?missing argsfile}"
eos_outdir="${6:?missing eos_outdir}"

DEBUG_STAGEOUT="${DEBUG_STAGEOUT:-0}"
ts_utc() { date -u +"%Y-%m-%dT%H:%M:%SZ"; }

# ----------------------------
# Determine job id robustly
# ----------------------------
cluster="${ClusterId:-${CLUSTER:-}}"
proc="${ProcId:-${PROCESS:-}}"
if [[ -z "${cluster}" || -z "${proc}" ]]; then
  if [[ -n "${_CONDOR_JOB_AD:-}" && -f "${_CONDOR_JOB_AD}" ]]; then
    cluster="$(awk '$1=="ClusterId"{print $3}' "${_CONDOR_JOB_AD}" 2>/dev/null | tr -d '"' | head -n1 || true)"
    proc="$(awk '$1=="ProcId"{print $3}' "${_CONDOR_JOB_AD}" 2>/dev/null | tr -d '"' | head -n1 || true)"
  fi
fi
cluster="${cluster:-unknown}"
proc="${proc:-unknown}"
jobid="${cluster}.${proc}"

log_local="job_${jobid}.log"
exec > >(tee -a "${log_local}") 2>&1

echo "=== [$(ts_utc)] BEGIN run_one_voltage_stageout ==="
echo "jobid=${jobid}"
echo "pwd=$(pwd)"
echo "hostname=$(hostname -f || hostname)"
echo "whoami=$(whoami)"
echo "DEBUG_STAGEOUT=${DEBUG_STAGEOUT}"
echo "exe=${exe}"
echo "voltage=${voltage}"
echo "run_tag=${run_tag}"
echo "mode=${mode}"
echo "argsfile=${argsfile}"
echo "eos_outdir=${eos_outdir}"
echo "CONDOR_SCRATCH_DIR=${_CONDOR_SCRATCH_DIR:-}"
echo "X509_USER_PROXY=${X509_USER_PROXY:-}"
echo "_CONDOR_JOB_AD=${_CONDOR_JOB_AD:-}"

echo "--- tool presence ---"
echo "which xrdfs: $(command -v xrdfs || true)"
echo "which xrdcp: $(command -v xrdcp || true)"
echo "which voms-proxy-info: $(command -v voms-proxy-info || true)"
echo "----------------------"

if ! command -v xrdfs >/dev/null 2>&1; then
  echo "FATAL: xrdfs not found in PATH"
  exit 20
fi
if ! command -v xrdcp >/dev/null 2>&1; then
  echo "FATAL: xrdcp not found in PATH"
  exit 21
fi

# ----------------------------
# Proxy handling (robust EOS auth)
# ----------------------------
# We transfer scripts/condor/x509up as "x509up" into the sandbox via transfer_input_files.
if [[ -f "x509up" ]]; then
  chmod 600 "x509up" || true
  export X509_USER_PROXY="$(pwd)/x509up"
  echo "Using transferred proxy: X509_USER_PROXY=${X509_USER_PROXY}"
else
  echo "WARN: no transferred proxy file 'x509up' in sandbox"
fi

if command -v voms-proxy-info >/dev/null 2>&1; then
  echo "--- voms-proxy-info ---"
  voms-proxy-info -all || true
  echo "-----------------------"
fi

# ----------------------------
# Normalize EOS outdir -> local and url
# ----------------------------
eos_local="${eos_outdir}"
if [[ "${eos_local}" == root://* ]]; then
  eos_local="${eos_local#root://eosuser.cern.ch//}"
fi
if [[ "${eos_local}" != /eos/* ]]; then
  echo "FATAL: eos_outdir must be /eos/... or root://eosuser.cern.ch//eos/...; got: ${eos_outdir}"
  exit 22
fi

job_subdir="${eos_local}/job_${jobid}_V_${voltage}"
job_url="root://eosuser.cern.ch//${job_subdir#/}"

echo "--- EOS target ---"
echo "job_subdir=${job_subdir}"
echo "job_url=${job_url}"
echo "------------------"

echo "--- EOS mkdir (xrdfs) ---"
xrdfs eosuser.cern.ch mkdir -p "${job_subdir}" || true
xrdfs eosuser.cern.ch ls "${job_subdir}" >/dev/null || {
  echo "FATAL: cannot access EOS directory via xrdfs: ${job_subdir}"
  exit 30
}

manifest_local="manifest_${jobid}.txt"
{
  echo "jobid=${jobid}"
  echo "timestamp_utc=$(ts_utc)"
  echo "hostname=$(hostname -f || hostname)"
  echo "pwd=$(pwd)"
  echo "exe=${exe}"
  echo "voltage=${voltage}"
  echo "run_tag=${run_tag}"
  echo "mode=${mode}"
  echo "argsfile=${argsfile}"
  echo "eos_local=${eos_local}"
  echo "job_subdir=${job_subdir}"
  echo "X509_USER_PROXY=${X509_USER_PROXY:-}"
} > "${manifest_local}"

# Resolve paths
if [[ "${exe}" != /* ]]; then exe="$(pwd)/${exe}"; fi
if [[ "${argsfile}" != /* ]]; then argsfile="$(pwd)/${argsfile}"; fi

if [[ ! -x "${exe}" ]]; then
  echo "FATAL: exe is not executable: ${exe}"
  exit 40
fi
if [[ ! -f "${argsfile}" ]]; then
  echo "FATAL: argsfile does not exist: ${argsfile}"
  exit 41
fi

# ----------------------------
# Parse argsfile into args[] (tokenized)
# ----------------------------
args=()
while IFS= read -r line; do
  line="${line%%#*}"
  line="$(echo "${line}" | xargs || true)"
  [[ -n "${line}" ]] || continue
  read -r -a toks <<< "${line}"
  args+=("${toks[@]}")
done < "${argsfile}"

echo "--- parsed args ---"
printf '  %q\n' "${args[@]}" || true
echo "-------------------"

# ----------------------------
# Run the scan locally in scratch, then stage to EOS
# ----------------------------
workdir="work_${jobid}"
mkdir -p "${workdir}"
cd "${workdir}"

out_root="threewire_${run_tag}_V_${voltage}.root"

cmd=("${exe}" "--vmin" "${voltage}" "--vmax" "${voltage}" "--vstep" "1" "--out" "${out_root}" "${args[@]}")

echo "--- running scan ---"
printf 'command:'; printf ' %q' "${cmd[@]}"; echo
echo "--------------------"

set +e
"${cmd[@]}"
rc=$?
set -e
echo "scan_exit_code=${rc}"

echo "--- local outputs ---"
ls -lah . || true
find . -maxdepth 4 -type f -print || true
echo "---------------------"

stage_one() {
  local src="$1"
  local dest_url="$2"
  echo "[stage] ${src} -> ${dest_url}"
  xrdcp -f -N "${src}" "${dest_url}"
}

echo "--- stageout (xrdcp) ---"
cd ..  # scratch root

# Always stage manifest + wrapper log
stage_one "${manifest_local}" "${job_url}/$(basename "${manifest_local}")" || exit 50
stage_one "${log_local}" "${job_url}/$(basename "${log_local}")" || exit 51

# Stage ROOT output if present
if [[ -f "${workdir}/${out_root}" ]]; then
  stage_one "${workdir}/${out_root}" "${job_url}/${out_root}" || exit 52
else
  echo "WARN: expected ROOT output not found: ${workdir}/${out_root}"
fi

# Stage diag_scan artifacts (pdf/png) if present
if [[ -d "${workdir}/diag_scan" ]]; then
  echo "--- staging diag_scan/ ---"
  xrdfs eosuser.cern.ch mkdir -p "${job_subdir}/diag_scan" || true
  # Stage common image/pdf outputs (skip anything huge/unexpected)
  shopt -s nullglob
  for f in "${workdir}/diag_scan/"*.pdf "${workdir}/diag_scan/"*.png; do
    base="$(basename "${f}")"
    stage_one "${f}" "${job_url}/diag_scan/${base}" || exit 60
  done
  shopt -u nullglob
else
  echo "INFO: no diag_scan directory found; nothing to stage for diagnostics"
fi

# Extra verification in debug mode
if [[ "${DEBUG_STAGEOUT}" == "1" ]]; then
  echo "--- verify EOS listing ---"
  xrdfs eosuser.cern.ch ls -l "${job_subdir}" || true
  if [[ -d "${workdir}/diag_scan" ]]; then
    xrdfs eosuser.cern.ch ls -l "${job_subdir}/diag_scan" || true
  fi
fi

if [[ "${rc}" -ne 0 ]]; then
  echo "=== [$(ts_utc)] END (scan failed) ==="
  exit "${rc}"
fi

echo "=== [$(ts_utc)] END (success) ==="
exit 0