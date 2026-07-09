#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Usage:
  build_gas_table_job.sh --exe /abs/path/to/build_gas_table --gas GAS --outdir DIR [--debug] [--overwrite]

Required:
  --exe PATH         Absolute path to gas-table executable
  --gas NAME         Canonical gas name:
                     air
                     arco2_70_30
                     arco2_75_25
                     arco2_80_20
                     arco2_85_15
                     arco2_90_10
                     arco2_92_8
                     arco2_93_7
                     arco2_95_5
                     arco2_97_3
                     arco2_98_2
  --outdir DIR       Output directory for .gas files

Optional:
  --debug            Enable MediumMagboltz debugging
  --overwrite        Overwrite existing files
EOF
}

EXE=""
GAS=""
OUTDIR=""
DEBUG_FLAG=""
OVERWRITE_FLAG=""

while [[ $# -gt 0 ]]; do
  case "$1" in
    --exe)
      EXE="$2"
      shift 2
      ;;
    --gas)
      GAS="$2"
      shift 2
      ;;
    --outdir)
      OUTDIR="$2"
      shift 2
      ;;
    --debug)
      DEBUG_FLAG="--debug"
      shift
      ;;
    --overwrite)
      OVERWRITE_FLAG="--overwrite"
      shift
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

if [[ -z "$EXE" || -z "$GAS" || -z "$OUTDIR" ]]; then
  echo "Missing required arguments." >&2
  usage
  exit 1
fi

if [[ ! -x "$EXE" ]]; then
  echo "Executable not found or not executable: $EXE" >&2
  exit 1
fi

set +u
source /cvmfs/sft.cern.ch/lcg/views/LCG_104c/x86_64-el9-gcc13-opt/setup.sh
export GARFIELD_HOME=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp
source "$GARFIELD_HOME/install/share/Garfield/setupGarfield.sh"
set -u

mkdir -p "$OUTDIR"

echo "[job] host=$(hostname)"
echo "[job] pwd=$(pwd)"
echo "[job] exe=$EXE"
echo "[job] gas=$GAS"
echo "[job] outdir=$OUTDIR"

"$EXE" \
  --gas "$GAS" \
  --out-dir "$OUTDIR" \
  $DEBUG_FLAG \
  $OVERWRITE_FLAG