#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/../.."

export REPO="$PWD"

export RESP_BFIELD_REPLICA_TAG="idea_response_map_bfield_diameter_D10D20D30_B0B2_V1000_angle0_5rep_x5trials_$(date +%Y%m%d_%H%M%S)"
export RESP_BFIELD_REPLICA_ROOT="/eos/user/c/cglenn/garfield_OUT/idea_response_maps/$RESP_BFIELD_REPLICA_TAG"
export LOGROOT="$REPO/condor_logs/$RESP_BFIELD_REPLICA_TAG"
export JOB_ARGS="$LOGROOT/response_map_bfield_replica_jobs.args"

mkdir -p "$RESP_BFIELD_REPLICA_ROOT" "$LOGROOT"

python3 - <<PY
from pathlib import Path

job_args = Path("${JOB_ARGS}")
job_args.parent.mkdir(parents=True, exist_ok=True)

diameters = [
    (10, "idea_cells_1x1_diam_10um_sense_sense"),
    (20, "idea_cells_1x1_diam_20um_sense_sense"),
    (30, "idea_cells_1x1_diam_30um_sense_sense"),
]
bfields = [0, 2]
n_replicas = 5

rows = []
job_index = 0

for diameter_um, geometry in diameters:
    for bfield_T in bfields:
        # Deterministic seed block:
        #   1,000,000 + D*10,000 + B*1,000 + replica
        # This keeps all seeds stable and easy to audit.
        for replica_index in range(n_replicas):
            rng_seed = int(1_000_000 + diameter_um * 10_000 + bfield_T * 1_000 + replica_index)
            rows.append((
                job_index,
                diameter_um,
                bfield_T,
                geometry,
                replica_index,
                rng_seed,
            ))
            job_index += 1

with job_args.open("w", encoding="utf-8") as f:
    for row in rows:
        f.write(" ".join(str(x) for x in row) + "\\n")

print("wrote", job_args)
print("n_jobs", len(rows))
PY

cat > "$LOGROOT/idea_response_bfield_diameter_replicas.sub" <<SUB
universe = vanilla
executable = $REPO/scripts/condor/run_one_idea_response_bfield_diameter_replica.sh

arguments = $REPO \$(job_index) \$(diameter_um) \$(bfield_T) \$(geometry) \$(replica_index) \$(rng_seed) $RESP_BFIELD_REPLICA_ROOT

output = $LOGROOT/out.\$(ClusterId).\$(ProcId).out
error  = $LOGROOT/err.\$(ClusterId).\$(ProcId).err
log    = $LOGROOT/idea_response_bfield_diameter_replicas.\$(ClusterId).log

request_cpus = 1
request_memory = 8 GB
+JobFlavour = "tomorrow"

should_transfer_files = NO

environment = "OMP_NUM_THREADS=1 MKL_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1 BLAS_NUM_THREADS=1 MALLOC_ARENA_MAX=2"

queue job_index, diameter_um, bfield_T, geometry, replica_index, rng_seed from $JOB_ARGS
SUB

cat > "$RESP_BFIELD_REPLICA_ROOT/CAMPAIGN_NOTE.txt" <<NOTE
IDEA response-map B-field / diameter replica-parallel validation
================================================================

Created:
  $(date -Is)

Repo:
  $REPO

Output root:
  $RESP_BFIELD_REPLICA_ROOT

Log root:
  $LOGROOT

Purpose:
  Validate the replica-parallel response-map workflow by reproducing the
  previous D10/D20/D30, B0/B2, effective 25 trials/bin campaign using
  five independent 5-trial/bin replicas.

Geometry:
  idea_cells_1x1_diam_<D>um_sense_sense

Diameters:
  10, 20, 30 um

B fields:
  0, 2 T

Replicas:
  5

Trials per replica:
  5 trials/bin

Effective trials per combined bin:
  25 trials/bin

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

Expected raw output:
  30 response_map.csv files
  each with 161 lines = 1 header + 160 bin rows

Expected raw rows:
  30 × 160 = 4800

Expected combined rows:
  3 diameters × 2 B fields × 10 r bins × 16 phi bins = 960

Expected total trials:
  4800 raw rows × 5 trials/bin = 24000 trials
NOTE

echo "RESP_BFIELD_REPLICA_TAG=$RESP_BFIELD_REPLICA_TAG"
echo "RESP_BFIELD_REPLICA_ROOT=$RESP_BFIELD_REPLICA_ROOT"
echo "LOGROOT=$LOGROOT"
echo "JOB_ARGS=$JOB_ARGS"
echo
echo "Submitting:"
condor_submit "$LOGROOT/idea_response_bfield_diameter_replicas.sub"

echo
echo "After submission, save the cluster ID and monitor with:"
echo "export RESP_BFIELD_REPLICA_ROOT=\"$RESP_BFIELD_REPLICA_ROOT\""
echo "export LOGROOT=\"$LOGROOT\""
echo "export JOB_ARGS=\"$JOB_ARGS\""
echo "export CLUSTER=<CLUSTER>"
echo "condor_q \"\$CLUSTER\""
echo "find \"\$RESP_BFIELD_REPLICA_ROOT\" -name response_map.csv | wc -l"
