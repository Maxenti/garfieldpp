# FILE: scripts/condor/run_one_voltage_return.sh
#!/usr/bin/env bash
set -euo pipefail

# Create result.log and stageout_manifest.txt IMMEDIATELY so HTCondor transfer_output_files never fails.
# Use shell builtins only (cannot fail due to missing external commands).
: > result.log
: > stageout_manifest.txt

# From here on, log everything important to result.log.
echo "[return] started $(date -Is)" >> result.log

if [[ $# -lt 5 ]]; then
  echo "Usage: $0 <exe_abs> <V> <tag> <nevt> <argsfile>" >> result.log
  exit 2
fi

EXE_ABS="$1"
V="$2"
TAG="$3"
NEVT="$4"
ARGSFILE="$5"

HOST="$(hostname -f 2>/dev/null || hostname)"
CLUSTER="${_CONDOR_CLUSTERID:-${CONDOR_CLUSTERID:-unknown}}"
PROC="${_CONDOR_PROCID:-${CONDOR_PROCID:-unknown}}"
VLAB="$(printf '%04d' "${V}")"

echo "[return] host=${HOST}" >> result.log
echo "[return] pwd=$(pwd)" >> result.log
echo "[return] cluster=${CLUSTER} proc=${PROC}" >> result.log
echo "[return] exe_abs=${EXE_ABS}" >> result.log
echo "[return] V=${V} tag=${TAG} nevt=${NEVT}" >> result.log
echo "[return] argsfile_abs=${ARGSFILE}" >> result.log

# Prefer local transferred exe if present
EXE_LOCAL="./$(basename "${EXE_ABS}")"
if [[ -x "${EXE_LOCAL}" ]]; then
  EXE_RUN="${EXE_LOCAL}"
else
  EXE_RUN="${EXE_ABS}"
fi
echo "[return] exe_run=${EXE_RUN}" >> result.log

# Prefer local transferred argsfile if present
ARGS_LOCAL="./$(basename "${ARGSFILE}")"
if [[ -f "${ARGS_LOCAL}" ]]; then
  ARGS_USE="${ARGS_LOCAL}"
else
  ARGS_USE="${ARGSFILE}"
fi
echo "[return] argsfile_use=${ARGS_USE}" >> result.log

# Sanitize args safely (do not let failures abort before we have logs)
set +e
EXTRA_ARGS="$(sed -e 's/\\[[:space:]]*$//' "${ARGS_USE}" | tr '\n\t' '  ' | tr -s ' ')"
SED_RC=$?
set -e
if [[ "${SED_RC}" -ne 0 ]]; then
  echo "[return] WARNING: args sanitize failed rc=${SED_RC}; using empty EXTRA_ARGS" >> result.log
  EXTRA_ARGS=""
fi
echo "[return] extra_args=${EXTRA_ARGS}" >> result.log

# Manifest
{
  echo "time=$(date -Is)"
  echo "host=${HOST}"
  echo "pwd=$(pwd)"
  echo "cluster=${CLUSTER}"
  echo "proc=${PROC}"
  echo "V=${V}"
  echo "VLAB=${VLAB}"
  echo "tag=${TAG}"
  echo "nevt=${NEVT}"
  echo "exe_run=${EXE_RUN}"
  echo "argsfile_use=${ARGS_USE}"
  echo "extra_args=${EXTRA_ARGS}"
} > stageout_manifest.txt

# Run program (optional root output)
OUTROOT_LOCAL="result.root"
set +e
"${EXE_RUN}" --out "${OUTROOT_LOCAL}" --vmin "${V}" --vmax "${V}" --vstep 1 --nevents "${NEVT}" ${EXTRA_ARGS} >> result.log 2>&1
RC=$?
set -e

echo "[return] program rc=${RC}" >> result.log
echo "[return] ls -lah:" >> result.log
ls -lah >> result.log 2>&1

# Always exit 0 so we get logs back; Condor hold behavior will be only transfer-related now.
exit 0