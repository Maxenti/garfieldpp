#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 1 ]]; then
  echo "Usage: $0 configs/scans/<scan>.env" >&2
  exit 2
fi

CONFIG_INPUT="$1"

cd "$(dirname "$0")/../.."
REPO="$PWD"

if [[ "$CONFIG_INPUT" = /* ]]; then
  CONFIG_PATH="$CONFIG_INPUT"
else
  CONFIG_PATH="$REPO/$CONFIG_INPUT"
fi

if [[ ! -s "$CONFIG_PATH" ]]; then
  echo "[error] missing config: $CONFIG_PATH" >&2
  exit 3
fi

# shellcheck disable=SC1090
source "$CONFIG_PATH"

: "${SCAN_LABEL:?missing SCAN_LABEL}"
: "${OUTPUT_BASE:?missing OUTPUT_BASE}"
: "${SPLIT_DIR:?missing SPLIT_DIR}"
: "${EVENTS_PER_JOB:?missing EVENTS_PER_JOB}"
: "${SENSE_VOLTAGES:?missing SENSE_VOLTAGES}"
: "${SCAN_POINTS:?missing SCAN_POINTS}"

STAMP="$(date +%Y%m%d_%H%M%S)"
SCAN_TAG="${SCAN_LABEL}_${EVENTS_PER_JOB}evtperjob_${STAMP}"
SCAN_ROOT="$OUTPUT_BASE/$SCAN_TAG"
LOGROOT="$REPO/condor_logs/$SCAN_TAG"
GROUP_LIST_DIR="$LOGROOT/catalog_groups"
JOB_ARGS="$LOGROOT/grouped_scope_jobs.args"
SUBMIT_FILE="$LOGROOT/grouped_scope_waveform_scan.sub"

mkdir -p "$SCAN_ROOT" "$LOGROOT" "$GROUP_LIST_DIR"

echo "[submit] REPO=$REPO"
echo "[submit] CONFIG_PATH=$CONFIG_PATH"
echo "[submit] SCAN_TAG=$SCAN_TAG"
echo "[submit] SCAN_ROOT=$SCAN_ROOT"
echo "[submit] LOGROOT=$LOGROOT"
echo "[submit] GROUP_LIST_DIR=$GROUP_LIST_DIR"
echo "[submit] JOB_ARGS=$JOB_ARGS"

N_EVENTS="$(find "$SPLIT_DIR" -type f -name "primary_seeds_event_*.jsonl" | wc -l)"
echo "[submit] event catalogs=$N_EVENTS"

python3 - <<PY
from pathlib import Path

split_dir = Path("${SPLIT_DIR}")
scan_root = Path("${SCAN_ROOT}")
job_args = Path("${JOB_ARGS}")
group_list_dir = Path("${GROUP_LIST_DIR}")
events_per_job = int("${EVENTS_PER_JOB}")

voltages = [v.strip() for v in """${SENSE_VOLTAGES}""".split() if v.strip()]

points = []
for raw in """${SCAN_POINTS}""".strip().splitlines():
    raw = raw.strip()
    if not raw or raw.startswith("#"):
        continue
    parts = raw.split("|")
    if len(parts) != 3:
        raise SystemExit(f"Bad SCAN_POINTS line: {raw!r}")
    label, value, geometry = [p.strip() for p in parts]
    points.append((label, value, geometry))

catalogs = sorted(
    split_dir.glob("primary_seeds_event_*.jsonl"),
    key=lambda p: int(p.stem.split("_")[-1])
)

if not catalogs:
    raise SystemExit(f"No event catalogs found in {split_dir}")

groups = [
    catalogs[i:i + events_per_job]
    for i in range(0, len(catalogs), events_per_job)
]

rows = []
job_index = 0
group_list_dir.mkdir(parents=True, exist_ok=True)

for voltage in voltages:
    for point_label, point_value, geometry in points:
        for group_idx, group in enumerate(groups):
            list_file = group_list_dir / (
                f"group_{job_index:06d}__sense_{voltage}V__{point_label}__g{group_idx:04d}.txt"
            )
            with list_file.open("w", encoding="utf-8") as f:
                for catalog in group:
                    f.write(str(catalog) + "\\n")

            out_base = (
                scan_root
                / "replay_by_voltage_point_event"
                / f"sense_{voltage}V"
                / point_label
                / geometry
            )

            rows.append((
                job_index,
                voltage,
                point_label,
                point_value,
                geometry,
                group_idx,
                str(list_file),
                str(out_base),
            ))
            job_index += 1

job_args.parent.mkdir(parents=True, exist_ok=True)
with job_args.open("w", encoding="utf-8") as f:
    for row in rows:
        f.write(" ".join(str(x) for x in row) + "\\n")

print("[submit] wrote", job_args)
print("[submit] n_events", len(catalogs))
print("[submit] events_per_job", events_per_job)
print("[submit] n_event_groups", len(groups))
print("[submit] n_points", len(points))
print("[submit] n_voltages", len(voltages))
print("[submit] n_condor_jobs", len(rows))
print("[submit] expected_event_outputs", len(catalogs) * len(points) * len(voltages))
PY

cat > "$SUBMIT_FILE" <<EOF2
universe = vanilla
executable = $REPO/scripts/condor/run_grouped_scope_waveform_replay.sh

arguments = $REPO $CONFIG_PATH \$(job_index) \$(sense_voltage) \$(point_label) \$(point_value) \$(geometry) \$(group_index) \$(catalog_list_file) \$(out_base)

output = $LOGROOT/out.\$(ClusterId).\$(ProcId).out
error  = $LOGROOT/err.\$(ClusterId).\$(ProcId).err
log    = $LOGROOT/grouped_scope_scan.\$(ClusterId).log

request_cpus = ${REQUEST_CPUS:-1}
request_memory = ${REQUEST_MEMORY:-8 GB}
+JobFlavour = "${JOB_FLAVOUR:-tomorrow}"

should_transfer_files = NO

environment = "OMP_NUM_THREADS=1 MKL_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1 BLAS_NUM_THREADS=1 MALLOC_ARENA_MAX=2"

queue job_index, sense_voltage, point_label, point_value, geometry, group_index, catalog_list_file, out_base from $JOB_ARGS
EOF2

cat > "$SCAN_ROOT/CAMPAIGN_NOTE.txt" <<EOF2
Grouped Garfield scope replay scan
==================================

Created:
  $(date -Is)

Config:
  $CONFIG_PATH

Repo:
  $REPO

Output root:
  $SCAN_ROOT

Log root:
  $LOGROOT

Job args:
  $JOB_ARGS

Catalog group list directory:
  $GROUP_LIST_DIR

Split event catalogs:
  $SPLIT_DIR

Events per Condor job:
  $EVENTS_PER_JOB

Sense voltages:
  $SENSE_VOLTAGES

Scan points:
$SCAN_POINTS
EOF2

echo
echo "[submit] submit file:"
echo "$SUBMIT_FILE"

echo
echo "[submit] campaign root:"
echo "$SCAN_ROOT"

echo
echo "[submit] submitting..."
condor_submit "$SUBMIT_FILE"

echo
echo "[submit] To monitor, run:"
echo "export SCAN_ROOT=\"$SCAN_ROOT\""
echo "export LOGROOT=\"$LOGROOT\""
echo "export JOB_ARGS=\"$JOB_ARGS\""
echo "condor_q <CLUSTER>"
echo "find \"\$SCAN_ROOT/replay_by_voltage_point_event\" -name '*_summary.csv' | wc -l"
echo "wc -l \"\$JOB_ARGS\""
