#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/../.."

export REPO="$PWD"

export RESP_BFIELD_TAG="idea_response_map_bfield_diameter_D10D20D30_B0B2_V1000_angle0_25trials_$(date +%Y%m%d_%H%M%S)"
export RESP_BFIELD_ROOT="/eos/user/c/cglenn/garfield_OUT/idea_response_maps/$RESP_BFIELD_TAG"
export LOGROOT="$REPO/condor_logs/$RESP_BFIELD_TAG"
export JOB_ARGS="$LOGROOT/response_map_bfield_jobs.args"

mkdir -p "$RESP_BFIELD_ROOT" "$LOGROOT"

cat > "$JOB_ARGS" <<ARGS
0 10 0 idea_cells_1x1_diam_10um_sense_sense
1 10 2 idea_cells_1x1_diam_10um_sense_sense
2 20 0 idea_cells_1x1_diam_20um_sense_sense
3 20 2 idea_cells_1x1_diam_20um_sense_sense
4 30 0 idea_cells_1x1_diam_30um_sense_sense
5 30 2 idea_cells_1x1_diam_30um_sense_sense
ARGS

cat > "$LOGROOT/idea_response_bfield_diameter.sub" <<SUB
universe = vanilla
executable = $REPO/scripts/condor/run_one_idea_response_bfield_diameter.sh

arguments = $REPO \$(job_index) \$(diameter_um) \$(bfield_T) \$(geometry) $RESP_BFIELD_ROOT

output = $LOGROOT/out.\$(ClusterId).\$(ProcId).out
error  = $LOGROOT/err.\$(ClusterId).\$(ProcId).err
log    = $LOGROOT/idea_response_bfield_diameter.\$(ClusterId).log

request_cpus = 1
request_memory = 8 GB
+JobFlavour = "tomorrow"

should_transfer_files = NO

environment = "OMP_NUM_THREADS=1 MKL_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1 BLAS_NUM_THREADS=1 MALLOC_ARENA_MAX=2"

queue job_index, diameter_um, bfield_T, geometry from $JOB_ARGS
SUB

cat > "$RESP_BFIELD_ROOT/CAMPAIGN_NOTE.txt" <<NOTE
IDEA response-map B-field / diameter comparison
================================================

Created:
  $(date -Is)

Repo:
  $REPO

Output root:
  $RESP_BFIELD_ROOT

Log root:
  $LOGROOT

Purpose:
  Test whether B-field introduces diameter-dependent transport asymmetry,
  drift-time shifts, RMS changes, dead regions, or endpoint shifts.

Geometry:
  idea_cells_1x1_diam_<D>um_sense_sense

Diameters:
  10, 20, 30 um

B fields:
  0, 2 T

Gas:
  Ar/CO2 85/15

Voltages:
  sense = 1000 V
  field = 0 V

Track angle:
  0 deg

Grid:
  r-bins = 10
  phi-bins = 16
  trials-per-bin = 25

Expected output:
  6 response_map.csv files
  each with 161 lines = 1 header + 160 bin rows

Expected total trials:
  3 diameters × 2 B fields × 10 r bins × 16 phi bins × 25 trials/bin = 24000 trials
NOTE

echo "RESP_BFIELD_TAG=$RESP_BFIELD_TAG"
echo "RESP_BFIELD_ROOT=$RESP_BFIELD_ROOT"
echo "LOGROOT=$LOGROOT"
echo "JOB_ARGS=$JOB_ARGS"
echo
echo "Submitting:"
condor_submit "$LOGROOT/idea_response_bfield_diameter.sub"

echo
echo "After submission, save the cluster ID and monitor with:"
echo "export RESP_BFIELD_ROOT=\"$RESP_BFIELD_ROOT\""
echo "export LOGROOT=\"$LOGROOT\""
echo "export JOB_ARGS=\"$JOB_ARGS\""
echo "export CLUSTER=<CLUSTER>"
echo "condor_q \"\$CLUSTER\""
echo "find \"\$RESP_BFIELD_ROOT\" -name response_map.csv | wc -l"
