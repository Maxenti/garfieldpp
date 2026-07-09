#!/usr/bin/env bash
set -euo pipefail

REPO="$1"
JOB_INDEX="$2"
DIAMETER_UM="$3"
BFIELD_T="$4"
GEOMETRY="$5"
REPLICA_INDEX="$6"
RNG_SEED="$7"
OUTROOT="$8"

cd "$REPO"

set +u
source /cvmfs/sft.cern.ch/lcg/views/LCG_104c/x86_64-el9-gcc13-opt/setup.sh
set -u

export OMP_NUM_THREADS=1
export MKL_NUM_THREADS=1
export OPENBLAS_NUM_THREADS=1
export BLAS_NUM_THREADS=1
export MALLOC_ARENA_MAX=2

EXE="$REPO/build/idea_response_map"
GAS_FILE="$REPO/gas_cache/arco2_85_15.gas"

printf -v REPLICA_TAG "replica_%02d" "$REPLICA_INDEX"
REPLICA_OUTROOT="$OUTROOT/$REPLICA_TAG"

mkdir -p "$REPLICA_OUTROOT"

echo "[job] host=$(hostname)"
echo "[job] date=$(date -Is)"
echo "[job] repo=$REPO"
echo "[job] job_index=$JOB_INDEX"
echo "[job] diameter_um=$DIAMETER_UM"
echo "[job] bfield_T=$BFIELD_T"
echo "[job] geometry=$GEOMETRY"
echo "[job] replica_index=$REPLICA_INDEX"
echo "[job] rng_seed=$RNG_SEED"
echo "[job] outroot=$OUTROOT"
echo "[job] replica_outroot=$REPLICA_OUTROOT"
echo "[job] exe=$EXE"
echo "[job] gas_file=$GAS_FILE"

if [[ ! -x "$EXE" ]]; then
  echo "[error] missing executable: $EXE" >&2
  exit 10
fi

if [[ ! -s "$GAS_FILE" ]]; then
  echo "[error] missing gas file: $GAS_FILE" >&2
  exit 11
fi

/usr/bin/time -v "$EXE" \
  --geometry-name "$GEOMETRY" \
  --gas-name arco2_85_15 \
  --gas-file "$GAS_FILE" \
  --sense-voltage-V 1000 \
  --field-voltage-V 0 \
  --bfield-list-T "$BFIELD_T" \
  --r-bins 10 \
  --phi-bins 16 \
  --track-angle-deg-list 0 \
  --trials-per-bin 5 \
  --rng-seed "$RNG_SEED" \
  --output-root "$REPLICA_OUTROOT" \
  --debug

echo "[job] done"
