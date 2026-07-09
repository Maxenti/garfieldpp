#!/usr/bin/env bash
# FILE: scripts/condor/submit_sweep.sh
set -euo pipefail

# Minimal submit helper:
#  - creates scripts/condor/condor_logs
#  - writes a joblist file with 6 columns matching the submit file queue statement
#  - submits with joblist=<path>

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "${repo_root}"

usage() {
  cat <<EOF
Usage:
  bash scripts/condor/submit_sweep.sh \\
    --exe /abs/path/to/build/three_wire_scan \\
    --mode 2 \\
    --tag singlee_diag_dbg \\
    --argsfile scripts/condor/args/singlee_diag_onevoltage_args.txt \\
    --eos-base /eos/user/c/cglenn/FCCWork/garfieldpp/garfield_three_wire_scan/condor_outputs \\
    --voltages 1400,1450,1500

Notes:
  - Stages to: <eos-base>/<tag>_<timestamp>/
  - Writes condor logs to: scripts/condor/condor_logs/
EOF
}

exe=""
mode=""
tag=""
argsfile=""
eos_base=""
voltages_csv=""

while [[ $# -gt 0 ]]; do
  case "$1" in
    --exe) exe="$2"; shift 2;;
    --mode) mode="$2"; shift 2;;
    --tag) tag="$2"; shift 2;;
    --argsfile) argsfile="$2"; shift 2;;
    --eos-base) eos_base="$2"; shift 2;;
    --voltages) voltages_csv="$2"; shift 2;;
    -h|--help) usage; exit 0;;
    *) echo "Unknown arg: $1"; usage; exit 2;;
  esac
done

if [[ -z "${exe}" || -z "${mode}" || -z "${tag}" || -z "${argsfile}" || -z "${eos_base}" || -z "${voltages_csv}" ]]; then
  usage
  exit 2
fi

if [[ "${exe}" != /* ]]; then
  echo "ERROR: --exe must be an absolute path"
  exit 3
fi
if [[ ! -x "${exe}" ]]; then
  echo "ERROR: exe not executable: ${exe}"
  exit 4
fi
if [[ ! -f "${argsfile}" ]]; then
  echo "ERROR: argsfile not found: ${argsfile}"
  exit 5
fi
if [[ "${eos_base}" != /eos/* ]]; then
  echo "ERROR: --eos-base must be /eos/... (not root://...)"
  exit 6
fi

mkdir -p scripts/condor/condor_logs scripts/condor/joblists

ts="$(date -u +%Y%m%d_%H%M%S)"
run_tag="${tag}_${ts}"
eos_outdir="${eos_base}/${run_tag}"

joblist="scripts/condor/joblists/joblist_${run_tag}.txt"
: > "${joblist}"

IFS=',' read -r -a volts <<< "${voltages_csv}"
for v in "${volts[@]}"; do
  v_trim="$(echo "$v" | xargs)"
  [[ -n "${v_trim}" ]] || continue
  printf "%s %s %s %s %s %s\n" \
    "${exe}" "${v_trim}" "${run_tag}" "${mode}" "${argsfile}" "${eos_outdir}" >> "${joblist}"
done

echo "Prepared joblist: ${joblist}"
echo "EOS outdir (per job subdirs underneath): ${eos_outdir}"
echo "Submitting..."

condor_submit scripts/condor/threewire_voltage_per_job_stageout.sub -append "joblist=${joblist}"

echo "Submitted."
echo "To monitor:"
echo "  condor_q -nobatch -submitter \"${USER}\""
echo "To list EOS after jobs finish:"
echo "  xrdfs eosuser.cern.ch ls -R \"${eos_outdir}\""