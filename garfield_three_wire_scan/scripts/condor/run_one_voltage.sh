# FILE: scripts/condor/run_one_voltage.sh
#!/usr/bin/env bash
set -euo pipefail

# Usage:
#   run_one_voltage.sh <exe> <V> <outdir> <tag> <nevents> <argsfile>

if [[ $# -lt 6 ]]; then
  echo "Usage: $0 <exe> <V> <outdir> <tag> <nevents> <argsfile>"
  exit 2
fi

EXE="$1"
V="$2"
OUTDIR="$3"
TAG="$4"
NEVT="$5"
ARGSFILE="$6"

mkdir -p "${OUTDIR}"

HOST="$(hostname -f 2>/dev/null || hostname)"
DATE="$(date +%Y%m%d_%H%M%S)"
VLAB="$(printf '%04d' "${V}")"

OUTROOT="${OUTDIR}/${TAG}_V${VLAB}_N${NEVT}_${DATE}.root"
OUTLOG="${OUTDIR}/${TAG}_V${VLAB}_N${NEVT}_${DATE}.log"

EXTRA_ARGS="$(cat "${ARGSFILE}")"

echo "[run_one_voltage] host=${HOST}"
echo "[run_one_voltage] exe=${EXE}"
echo "[run_one_voltage] V=${V}"
echo "[run_one_voltage] nevents=${NEVT}"
echo "[run_one_voltage] outroot=${OUTROOT}"
echo "[run_one_voltage] argsfile=${ARGSFILE}"
echo "[run_one_voltage] extra_args=${EXTRA_ARGS}"

"${EXE}" --out "${OUTROOT}" --vmin "${V}" --vmax "${V}" --vstep 1 --nevents "${NEVT}" \
  ${EXTRA_ARGS} 2>&1 | tee "${OUTLOG}"

echo "[run_one_voltage] done"

# After running the executable:
if [[ ! -f "${OUTROOT}" ]]; then
  echo "[run_one_voltage] ERROR: expected output ROOT not found: ${OUTROOT}"
  echo "[run_one_voltage] ls -lah:"
  ls -lah
  exit 42
fi