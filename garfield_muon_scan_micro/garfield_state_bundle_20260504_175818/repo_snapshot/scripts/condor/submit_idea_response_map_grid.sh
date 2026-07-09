#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Submit one idea_response_map config through HTCondor, expanding the config
into one Condor job per (sense voltage, field voltage, B field) combination.

Required:
  --config PATH
  --exe PATH
  --batch-name NAME

Optional:
  --job-flavour FLAVOUR   default: tomorrow
  --request-memory MEM    default: 4 GB
  --request-cpus N        default: 1
  --logdir DIR            default: ./condor_logs/<batch-name>
EOF
}

CONFIG=""
EXE=""
BATCH_NAME=""
JOB_FLAVOUR="tomorrow"
REQUEST_MEMORY="4 GB"
REQUEST_CPUS="1"
LOGDIR=""

while [[ $# -gt 0 ]]; do
  case "$1" in
    --config) CONFIG="$2"; shift 2 ;;
    --exe) EXE="$2"; shift 2 ;;
    --batch-name) BATCH_NAME="$2"; shift 2 ;;
    --job-flavour) JOB_FLAVOUR="$2"; shift 2 ;;
    --request-memory) REQUEST_MEMORY="$2"; shift 2 ;;
    --request-cpus) REQUEST_CPUS="$2"; shift 2 ;;
    --logdir) LOGDIR="$2"; shift 2 ;;
    --help|-h) usage; exit 0 ;;
    *) echo "Unknown argument: $1" >&2; usage; exit 1 ;;
  esac
done

if [[ -z "$CONFIG" || -z "$EXE" || -z "$BATCH_NAME" ]]; then
  echo "Missing required arguments." >&2
  usage
  exit 1
fi

if [[ ! -f "$CONFIG" ]]; then
  echo "Config not found: $CONFIG" >&2
  exit 1
fi

if [[ ! -x "$EXE" ]]; then
  echo "Executable not found or not executable: $EXE" >&2
  exit 1
fi

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
if [[ -z "$LOGDIR" ]]; then
  LOGDIR="$REPO_ROOT/condor_logs/${BATCH_NAME}"
fi
mkdir -p "$LOGDIR/out" "$LOGDIR/err" "$LOGDIR/log"

JOB_SCRIPT="$LOGDIR/run_job.sh"
ARGS_FILE="$LOGDIR/args.txt"
SUBMIT_FILE="$LOGDIR/submit.sub"

cat > "$JOB_SCRIPT" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail

CONFIG="$1"
EXE="$2"
SENSE_VOLTAGE="$3"
FIELD_VOLTAGE="$4"
BFIELD="$5"

set +u
source /cvmfs/sft.cern.ch/lcg/views/LCG_104c/x86_64-el9-gcc13-opt/setup.sh
export GARFIELD_HOME=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp
source "$GARFIELD_HOME/install/share/Garfield/setupGarfield.sh"
set -u

python3 - "$CONFIG" "$EXE" "$SENSE_VOLTAGE" "$FIELD_VOLTAGE" "$BFIELD" <<'PY'
import json
import subprocess
import sys
from pathlib import Path

config_path = Path(sys.argv[1]).resolve()
exe = str(Path(sys.argv[2]).resolve())
sense_voltage = str(sys.argv[3])
field_voltage = str(sys.argv[4])
bfield = str(sys.argv[5])

with config_path.open("r", encoding="utf-8") as f:
    cfg = json.load(f)

geom = cfg["geometry"]["geometry_name"]
gas = cfg["gas"]["gas_name"]
gas_file = cfg["gas"].get("gas_file", "")

track_angle_list = cfg["scan_axes"]["track_angle_deg_list_csv"]

out_root = cfg["output"]["output_root"]
batch_prefix = cfg["output"]["batch_prefix"]

rm = cfg["response_map"]
seed = cfg["seed"]
rt = cfg["runtime"]

run_tag = (
    f"{batch_prefix}__{geom}__{gas}"
    f"__Vs{sense_voltage}__Vf{field_voltage}__B{bfield}"
    f"__angles_{track_angle_list}"
)

cmd = [
    exe,
    "--geometry-name", geom,
    "--gas-name", gas,
    "--output-root", out_root,
    "--run-tag", run_tag,
    "--sense-voltage-V", sense_voltage,
    "--field-voltage-V", field_voltage,
    "--bfield-list-T", bfield,
    "--track-angle-deg-list", track_angle_list,
    "--r-min-cm", str(rm["r_min_cm"]),
    "--r-max-cm", str(rm["r_max_cm"]),
    "--r-bins", str(rm["r_bins"]),
    "--phi-min-deg", str(rm["phi_min_deg"]),
    "--phi-max-deg", str(rm["phi_max_deg"]),
    "--phi-bins", str(rm["phi_bins"]),
    "--trials-per-bin", str(rm["trials_per_bin"]),
    "--sampling-line-length-cm", str(rm["sampling_line_length_cm"]),
    "--seed-z-cm", str(seed["seed_z_cm"]),
    "--seed-energy-eV", str(seed["seed_energy_eV"]),
    "--seed-dx", str(seed["seed_dx"]),
    "--seed-dy", str(seed["seed_dy"]),
    "--seed-dz", str(seed["seed_dz"]),
    "--rng-seed", str(seed["rng_seed"]),
    "--dead-region-success-threshold", str(rt["dead_region_success_threshold"]),
    "--field-grid-min-V-per-cm", str(rt["field_grid_min_V_per_cm"]),
    "--field-grid-max-V-per-cm", str(rt["field_grid_max_V_per_cm"]),
    "--field-grid-bins", str(rt["field_grid_bins"]),
    "--bfield-grid-bins", str(rt["bfield_grid_bbins"] if "bfield_grid_bbins" in rt else rt["bfield_grid_bins"]),
    "--angle-grid-bins", str(rt["angle_grid_bins"]),
    "--max-electron-energy-eV", str(rt["max_electron_energy_eV"]),
]

if gas_file:
    cmd += ["--gas-file", gas_file]
if rt.get("linear_field_grid", False):
    cmd += ["--linear-field-grid"]
if rt.get("write_trial_jsonl", False):
    cmd += ["--write-trial-jsonl"]
if rt.get("debug", False):
    cmd += ["--debug"]

print("[job] running:", " ".join(cmd), flush=True)
subprocess.run(cmd, check=True)
PY
EOF

chmod +x "$JOB_SCRIPT"

python3 - "$CONFIG" > "$ARGS_FILE" <<'PY'
import json
import sys
from pathlib import Path

config_path = Path(sys.argv[1]).resolve()
with config_path.open("r", encoding="utf-8") as f:
    cfg = json.load(f)

sense_voltages = [x.strip() for x in cfg["scan_axes"]["sense_voltages_V_csv"].split(",") if x.strip()]
field_voltages = [x.strip() for x in cfg["scan_axes"]["field_voltages_V_csv"].split(",") if x.strip()]
bfields = [x.strip() for x in cfg["scan_axes"]["bfields_T_csv"].split(",") if x.strip()]

for vs in sense_voltages:
    for vf in field_voltages:
        for b in bfields:
            print(f"{vs} {vf} {b}")
PY

cat > "$SUBMIT_FILE" <<EOF
executable = ${JOB_SCRIPT}
arguments = ${CONFIG} ${EXE} \$(SENSE_VOLTAGE) \$(FIELD_VOLTAGE) \$(BFIELD)

output = ${LOGDIR}/out/\$(ClusterId).\$(ProcId).out
error  = ${LOGDIR}/err/\$(ClusterId).\$(ProcId).err
log    = ${LOGDIR}/log/\$(ClusterId).\$(ProcId).log

request_memory = ${REQUEST_MEMORY}
request_cpus = ${REQUEST_CPUS}
+JobFlavour = "${JOB_FLAVOUR}"

should_transfer_files = YES
when_to_transfer_output = ON_EXIT

queue SENSE_VOLTAGE, FIELD_VOLTAGE, BFIELD from ${ARGS_FILE}
EOF

echo "[submit-grid] config:      ${CONFIG}"
echo "[submit-grid] args file:   ${ARGS_FILE}"
echo "[submit-grid] submit file: ${SUBMIT_FILE}"
echo "[submit-grid] logdir:      ${LOGDIR}"
echo "[submit-grid] job count:   $(wc -l < "${ARGS_FILE}")"

condor_submit "$SUBMIT_FILE"