#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'USAGE'
Submit garfield_cosmic_scope_scan seed-catalog replay shards to Condor.

Required:
  --repo PATH
  --exe PATH
  --catalog PATH
  --output-root DIR
  --run-tag-base TAG

Required physics/config args:
  These are passed after -- and forwarded directly to garfield_cosmic_scope_scan.

Sharding:
  --seeds-per-job N        default: 25
  --max-seeds N            default: all seeds in catalog
  --start-seed N           default: 0

Condor:
  --logdir DIR             default: <repo>/condor_logs/<run-tag-base>
  --job-flavour FLAVOUR    default: tomorrow
  --request-memory MEM     default: 8 GB
  --request-cpus N         default: 1

Example:
  bash scripts/condor/submit_cosmic_scope_seed_replay_jobs.sh \
    --repo "$REPO" \
    --exe "$REPO/build/garfield_cosmic_scope_scan" \
    --catalog "$OUT/catalog/primary_seeds.jsonl" \
    --output-root "$OUT" \
    --run-tag-base replay_five_wire_d0p20 \
    --seeds-per-job 25 \
    --job-flavour tomorrow \
    --request-memory "8 GB" \
    --request-cpus 1 \
    -- \
    --geometry-name five_wire_basic_25um_carbon_sense \
    --gas-name arco2_85_15 \
    --sense-voltage-V 1000 \
    --field-voltage-V 0 \
    --x0-cm 0.0 \
    --y0-cm 0.20 \
    --z0-cm 0.0 \
    --dx 1.0 \
    --dy 0.0 \
    --dz 0.0 \
    --track-length-cm 1.0 \
    --disable-auto-track-length \
    --electron-transport-mode microscopic \
    --enable-multithreading true \
    --n-threads 1 \
    --mt-chunk-size 8 \
    --average-events true \
    --seed 123456789
USAGE
}

REPO=""
EXE=""
CATALOG=""
OUTPUT_ROOT=""
RUN_TAG_BASE="cosmic_scope_seed_replay"

SEEDS_PER_JOB="25"
MAX_SEEDS=""
START_SEED="0"

LOGDIR=""
JOB_FLAVOUR="tomorrow"
REQUEST_MEMORY="8 GB"
REQUEST_CPUS="1"

EXTRA_ARGS=()

while [[ $# -gt 0 ]]; do
  case "$1" in
    --repo) REPO="$2"; shift 2 ;;
    --exe) EXE="$2"; shift 2 ;;
    --catalog) CATALOG="$2"; shift 2 ;;
    --output-root) OUTPUT_ROOT="$2"; shift 2 ;;
    --run-tag-base) RUN_TAG_BASE="$2"; shift 2 ;;

    --seeds-per-job) SEEDS_PER_JOB="$2"; shift 2 ;;
    --max-seeds) MAX_SEEDS="$2"; shift 2 ;;
    --start-seed) START_SEED="$2"; shift 2 ;;

    --logdir) LOGDIR="$2"; shift 2 ;;
    --job-flavour) JOB_FLAVOUR="$2"; shift 2 ;;
    --request-memory) REQUEST_MEMORY="$2"; shift 2 ;;
    --request-cpus) REQUEST_CPUS="$2"; shift 2 ;;

    --)
      shift
      EXTRA_ARGS=("$@")
      break
      ;;
    --help|-h)
      usage
      exit 0
      ;;
    *)
      echo "Unknown argument before --: $1" >&2
      usage
      exit 2
      ;;
  esac
done

if [[ -z "$REPO" || -z "$EXE" || -z "$CATALOG" || -z "$OUTPUT_ROOT" || -z "$RUN_TAG_BASE" ]]; then
  echo "Missing required arguments." >&2
  usage
  exit 2
fi

if [[ "${#EXTRA_ARGS[@]}" -eq 0 ]]; then
  echo "Missing forwarded garfield_cosmic_scope_scan args after --" >&2
  usage
  exit 2
fi

if [[ ! -d "$REPO" ]]; then
  echo "Repo not found: $REPO" >&2
  exit 3
fi

if [[ ! -x "$EXE" ]]; then
  echo "Executable not found or not executable: $EXE" >&2
  exit 4
fi

if [[ ! -f "$CATALOG" ]]; then
  echo "Catalog not found: $CATALOG" >&2
  exit 5
fi

if ! [[ "$SEEDS_PER_JOB" =~ ^[0-9]+$ ]] || [[ "$SEEDS_PER_JOB" -lt 1 ]]; then
  echo "--seeds-per-job must be integer >= 1" >&2
  exit 6
fi

if ! [[ "$START_SEED" =~ ^[0-9]+$ ]]; then
  echo "--start-seed must be integer >= 0" >&2
  exit 7
fi

TOTAL_SEEDS=$(
  python3 - "$CATALOG" <<'PY'
import sys
from pathlib import Path
p = Path(sys.argv[1])
n = 0
with p.open("r", encoding="utf-8") as f:
    for line in f:
        if '"record_type":"seed"' in line or '"record_type": "seed"' in line:
            n += 1
print(n)
PY
)

if [[ "$TOTAL_SEEDS" -lt 1 ]]; then
  echo "Catalog has zero seed rows: $CATALOG" >&2
  exit 8
fi

if [[ -z "$MAX_SEEDS" ]]; then
  MAX_SEEDS=$((TOTAL_SEEDS - START_SEED))
fi

if ! [[ "$MAX_SEEDS" =~ ^[0-9]+$ ]] || [[ "$MAX_SEEDS" -lt 1 ]]; then
  echo "--max-seeds must be integer >= 1" >&2
  exit 9
fi

if [[ "$START_SEED" -ge "$TOTAL_SEEDS" ]]; then
  echo "start seed $START_SEED is >= total seeds $TOTAL_SEEDS" >&2
  exit 10
fi

AVAILABLE=$((TOTAL_SEEDS - START_SEED))
if [[ "$MAX_SEEDS" -gt "$AVAILABLE" ]]; then
  MAX_SEEDS="$AVAILABLE"
fi

if [[ -z "$LOGDIR" ]]; then
  LOGDIR="$REPO/condor_logs/${RUN_TAG_BASE}"
fi

mkdir -p "$LOGDIR/out" "$LOGDIR/err" "$LOGDIR/log" "$OUTPUT_ROOT"

ARGS_FILE="$LOGDIR/replay_args.txt"
SUBMIT_FILE="$LOGDIR/replay.sub"
EXTRA_ARGS_FILE="$LOGDIR/extra_args.txt"

printf '%s\n' "${EXTRA_ARGS[@]}" > "$EXTRA_ARGS_FILE"

python3 - "$START_SEED" "$MAX_SEEDS" "$SEEDS_PER_JOB" > "$ARGS_FILE" <<'PY'
import sys
start = int(sys.argv[1])
max_seeds = int(sys.argv[2])
per = int(sys.argv[3])

idx = 0
offset = 0
while offset < max_seeds:
    count = min(per, max_seeds - offset)
    seed_start = start + offset
    print(f"{idx} {seed_start} {count}")
    idx += 1
    offset += count
PY

RUNNER="$REPO/scripts/condor/run_cosmic_scope_seed_replay_job.sh"
if [[ ! -x "$RUNNER" ]]; then
  chmod +x "$RUNNER"
fi

cat > "$SUBMIT_FILE" <<EOF_SUB
universe = vanilla
executable = ${RUNNER}

arguments = ${REPO} ${EXE} ${CATALOG} ${OUTPUT_ROOT} ${RUN_TAG_BASE} \$(SHARD_INDEX) \$(SEED_START) \$(SEED_COUNT) \$INT(ARGUMENTS)

output = ${LOGDIR}/out/\$(ClusterId).\$(ProcId).out
error  = ${LOGDIR}/err/\$(ClusterId).\$(ProcId).err
log = ${LOGDIR}/replay.$(ClusterId).log

request_memory = ${REQUEST_MEMORY}
request_cpus = ${REQUEST_CPUS}
+JobFlavour = "${JOB_FLAVOUR}"

should_transfer_files = NO

environment = "OMP_NUM_THREADS=${REQUEST_CPUS} MKL_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1 BLAS_NUM_THREADS=1 MALLOC_ARENA_MAX=2 GCSS_WRITE_EVENT_STATS_CSV=1"

queue SHARD_INDEX, SEED_START, SEED_COUNT from ${ARGS_FILE}
EOF_SUB

# HTCondor does not naturally splice an arbitrary argument file into arguments
# above, so rewrite the submit file with shell-escaped extra args.
EXTRA_ESCAPED=$(
  python3 - "$EXTRA_ARGS_FILE" <<'PY'
import shlex
import sys
from pathlib import Path
args = Path(sys.argv[1]).read_text().splitlines()
print(" ".join(shlex.quote(a) for a in args))
PY
)

python3 - "$SUBMIT_FILE" "$EXTRA_ESCAPED" <<'PY'
import sys
from pathlib import Path
p = Path(sys.argv[1])
extra = sys.argv[2]
text = p.read_text()
text = text.replace("$INT(ARGUMENTS)", extra)
p.write_text(text)
PY

echo "[submit-replay] repo:          $REPO"
echo "[submit-replay] exe:           $EXE"
echo "[submit-replay] catalog:       $CATALOG"
echo "[submit-replay] total seeds:   $TOTAL_SEEDS"
echo "[submit-replay] start seed:    $START_SEED"
echo "[submit-replay] max seeds:     $MAX_SEEDS"
echo "[submit-replay] seeds/job:     $SEEDS_PER_JOB"
echo "[submit-replay] jobs:          $(wc -l < "$ARGS_FILE")"
echo "[submit-replay] output root:   $OUTPUT_ROOT"
echo "[submit-replay] logdir:        $LOGDIR"
echo "[submit-replay] submit file:   $SUBMIT_FILE"
echo "[submit-replay] first args:"
head -10 "$ARGS_FILE" | sed 's/^/  /'

condor_submit "$SUBMIT_FILE"
