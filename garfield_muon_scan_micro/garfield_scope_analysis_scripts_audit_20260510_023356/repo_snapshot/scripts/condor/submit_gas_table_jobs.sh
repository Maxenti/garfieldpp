#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Submit standalone gas-table builder jobs to HTCondor.

Usage:
  submit_gas_table_jobs.sh --exe /abs/path/to/build_gas_table --outdir /abs/path/to/output [options]

Required:
  --exe PATH                 Absolute path to built gas-table executable
  --outdir DIR               Absolute output directory for generated .gas files

Optional:
  --gases LIST               Comma-separated gases to submit
                             default: air,arco2_70_30,arco2_75_25,arco2_80_20,arco2_85_15,arco2_90_10,arco2_92_8,arco2_93_7,arco2_95_5,arco2_97_3,arco2_98_2
  --request-memory-air MEM   Memory request for air job (default: 4 GB)
  --request-memory-mixture MEM
                             Memory request for Ar/CO2 jobs (default: 32 GB)
  --debug                    Pass --debug to executable
  --overwrite                Pass --overwrite to executable
  --batch-name NAME          Condor batch name (default: gas_table_build)
  --logdir DIR               Directory for condor submit/log files
                             default: ./condor_logs/gas_table_build_<timestamp>
EOF
}

EXE=""
OUTDIR="/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache"
GASES="air,arco2_70_30,arco2_75_25,arco2_80_20,arco2_85_15,arco2_90_10,arco2_92_8,arco2_93_7,arco2_95_5,arco2_97_3,arco2_98_2"
REQ_MEM_AIR="4 GB"
REQ_MEM_MIXTURE="32 GB"
DEBUG=0
OVERWRITE=0
BATCH_NAME="gas_table_build"
LOGDIR=""

while [[ $# -gt 0 ]]; do
  case "$1" in
    --exe)
      EXE="$2"
      shift 2
      ;;
    --outdir)
      OUTDIR="$2"
      shift 2
      ;;
    --gases)
      GASES="$2"
      shift 2
      ;;
    --request-memory-air)
      REQ_MEM_AIR="$2"
      shift 2
      ;;
    --request-memory-mixture)
      REQ_MEM_MIXTURE="$2"
      shift 2
      ;;
    --debug)
      DEBUG=1
      shift
      ;;
    --overwrite)
      OVERWRITE=1
      shift
      ;;
    --batch-name)
      BATCH_NAME="$2"
      shift 2
      ;;
    --logdir)
      LOGDIR="$2"
      shift 2
      ;;
    --help|-h)
      usage
      exit 0
      ;;
    *)
      echo "Unknown argument: $1" >&2
      usage
      exit 1
      ;;
  esac
done

if [[ -z "$EXE" || -z "$OUTDIR" ]]; then
  echo "Missing required arguments." >&2
  usage
  exit 1
fi

if [[ ! -x "$EXE" ]]; then
  echo "Executable not found or not executable: $EXE" >&2
  exit 1
fi

timestamp="$(date +%Y%m%d_%H%M%S)"
if [[ -z "$LOGDIR" ]]; then
  LOGDIR="$(pwd)/condor_logs/${BATCH_NAME}_${timestamp}"
fi

mkdir -p "$LOGDIR"
mkdir -p "$OUTDIR"

JOB_SCRIPT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/build_gas_table_job.sh"
if [[ ! -x "$JOB_SCRIPT" ]]; then
  chmod +x "$JOB_SCRIPT"
fi

IFS=',' read -r -a gas_array <<< "$GASES"

for gas in "${gas_array[@]}"; do
  gas="$(echo "$gas" | xargs)"
  if [[ -z "$gas" ]]; then
    continue
  fi

  case "$gas" in
    air)
      request_memory="$REQ_MEM_AIR"
      ;;
    arco2_70_30|arco2_75_25|arco2_80_20|arco2_85_15|arco2_85_15_prod|arco2_90_10|arco2_92_8|arco2_93_7|arco2_95_5|arco2_97_3|arco2_98_2)
      request_memory="$REQ_MEM_MIXTURE"
      ;;
    *)
      echo "Unsupported gas in --gases list: $gas" >&2
      exit 1
      ;;
  esac

  submit_file="${LOGDIR}/submit_${gas}.sub"
  stdout_file="${LOGDIR}/${gas}.out"
  stderr_file="${LOGDIR}/${gas}.err"
  condor_log="${LOGDIR}/${gas}.log"

  extra_flags=""
  if [[ "$DEBUG" -eq 1 ]]; then
    extra_flags+=" --debug"
  fi
  if [[ "$OVERWRITE" -eq 1 ]]; then
    extra_flags+=" --overwrite"
  fi

  cat > "$submit_file" <<EOF
universe = vanilla
executable = ${JOB_SCRIPT}
arguments = --exe ${EXE} --gas ${gas} --outdir ${OUTDIR}${extra_flags}
output = ${stdout_file}
error = ${stderr_file}
log = ${condor_log}
request_memory = ${request_memory}
should_transfer_files = NO
getenv = True
+JobBatchName = "${BATCH_NAME}"
+JobFlavour = "nextweek"
queue
EOF

  echo "[submit] gas=${gas} memory=${request_memory} flavour=nextweek"
  condor_submit "$submit_file"
done

echo "[submit] done"
echo "[submit] outdir=${OUTDIR}"
echo "[submit] logdir=${LOGDIR}"