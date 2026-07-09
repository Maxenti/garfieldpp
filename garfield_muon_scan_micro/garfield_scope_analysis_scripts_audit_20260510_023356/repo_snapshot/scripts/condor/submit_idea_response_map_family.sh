#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Generate idea-response-map configs automatically and submit them through
scripts/condor/submit_idea_response_map_grid.sh.

Supports:
- explicit geometry mode via --geometries
- explicit gas mode via --gases
- optional explicit gas-file mapping via --gas-files
- explicit sense-voltage scan axis
- explicit field-voltage scan axis
- explicit B-field scan axis
- explicit track-angle-list family axis
- optional statistical trial sharding for Condor parallelism

Each generated config corresponds to one response-map family. The downstream
grid submitter expands the family over voltages, B fields, and, when enabled,
trial shards.

Required:
- --exe PATH
- --geometries CSV
- --gases CSV

Optional:
- --gas-files CSV                  must match --gases length if provided
- --sense-voltages CSV             explicit list, e.g. 900,1000,1100
- --volt-start V
- --volt-stop V
- --volt-step V
- --field-voltages CSV             default: 0
- --bfields CSV                    default: 0
- --track-angle-deg-lists CSVCSV   semicolon-separated family axis
                                   example: "0;0,15,30;0,15,30,45"
                                   default: 0

Response-map binning:
- --r-min-cm X                     default: 0.01
- --r-max-cm X                     default: 0.70
- --r-bins N                       default: 20
- --phi-min-deg X                  default: -180
- --phi-max-deg X                  default: 180
- --phi-bins N                     default: 36
- --trials-per-bin N               default: 100
                                   non-sharded mode: trials/bin in one job
                                   sharded mode: used as trials/shard if
                                   --trials-per-shard is not provided
- --sampling-line-length-cm X      default: 0.0

Trial sharding:
- --trial-shards N                 default: 1
                                   number of statistically independent shard jobs
                                   per voltage/B/angle family point
- --trials-per-shard N             default: same as --trials-per-bin
                                   trials/bin run by each shard job
- --shard-seed-stride N            default: 1000003
                                   shard_seed = rng_seed + N * shard_index

Effective trials per final aggregated bin:
  trial_shards * trials_per_shard

For sharded campaigns, do not plot the concatenated collected CSV directly.
First aggregate duplicate physical bins with:
  scripts/collect/aggregate_idea_response_map_shards.py

Seed / transport:
- --seed-z-cm X                    default: 0.0
- --seed-energy-eV X               default: 0.1
- --seed-dx X                      default: -1.0
- --seed-dy X                      default: 0.0
- --seed-dz X                      default: 0.0
- --rng-seed N                     default: 123456789
- --dead-region-success-threshold X default: 0.50

Runtime gas-table controls:
- --field-grid-min-V-per-cm X      default: 0.1
- --field-grid-max-V-per-cm X      default: 5.0e5
- --field-grid-bins N              default: 120
- --bfield-grid-bins N             default: 3
- --angle-grid-bins N              default: 3
- --max-electron-energy-eV X       default: 200.0
- --linear-field-grid              use linear instead of log field grid

Output / Condor:
- --output-root DIR                root directory for generated outputs
                                   default: $REPO_ROOT/OUT/idea_response_map
- --batch-prefix LABEL             default: idea_response_map
- --job-flavour FLAVOUR            default: tomorrow
- --request-memory MEM             default: 4 GB
- --request-cpus N                 default: 1
- --logdir DIR                     optional explicit logdir
- --write-trial-jsonl
- --debug
- --help
EOF
}

EXE=""
GEOMETRIES=""
GASES=""
GAS_FILES=""

SENSE_VOLTAGES=""
VOLT_START=""
VOLT_STOP=""
VOLT_STEP=""

FIELD_VOLTAGES="0"
BFIELDS="0"
TRACK_ANGLE_DEG_LISTS="0"

R_MIN_CM="0.01"
R_MAX_CM="0.70"
R_BINS="20"

PHI_MIN_DEG="-180"
PHI_MAX_DEG="180"
PHI_BINS="36"

TRIALS_PER_BIN="100"
TRIAL_SHARDS="1"
TRIALS_PER_SHARD=""
SHARD_SEED_STRIDE="1000003"

SAMPLING_LINE_LENGTH_CM="0.0"

SEED_Z_CM="0.0"
SEED_ENERGY_EV="0.1"
SEED_DX="-1.0"
SEED_DY="0.0"
SEED_DZ="0.0"

RNG_SEED="123456789"
DEAD_REGION_SUCCESS_THRESHOLD="0.50"

FIELD_GRID_MIN_V_PER_CM="0.1"
FIELD_GRID_MAX_V_PER_CM="5.0e5"
FIELD_GRID_BINS="120"
BFIELD_GRID_BINS="3"
ANGLE_GRID_BINS="3"
MAX_ELECTRON_ENERGY_EV="200.0"
LINEAR_FIELD_GRID="0"

WRITE_TRIAL_JSONL="0"
DEBUG_FLAG="0"

BATCH_PREFIX="idea_response_map"
JOB_FLAVOUR="tomorrow"
REQUEST_MEMORY="4 GB"
REQUEST_CPUS="1"
LOGDIR=""
OUTPUT_ROOT_BASE=""

while [[ $# -gt 0 ]]; do
  case "$1" in
    --exe) EXE="$2"; shift 2 ;;
    --geometries) GEOMETRIES="$2"; shift 2 ;;
    --gases) GASES="$2"; shift 2 ;;
    --gas-files) GAS_FILES="$2"; shift 2 ;;

    --sense-voltages) SENSE_VOLTAGES="$2"; shift 2 ;;
    --volt-start) VOLT_START="$2"; shift 2 ;;
    --volt-stop) VOLT_STOP="$2"; shift 2 ;;
    --volt-step) VOLT_STEP="$2"; shift 2 ;;

    --field-voltages) FIELD_VOLTAGES="$2"; shift 2 ;;
    --bfields) BFIELDS="$2"; shift 2 ;;
    --track-angle-deg-lists) TRACK_ANGLE_DEG_LISTS="$2"; shift 2 ;;

    --r-min-cm) R_MIN_CM="$2"; shift 2 ;;
    --r-max-cm) R_MAX_CM="$2"; shift 2 ;;
    --r-bins) R_BINS="$2"; shift 2 ;;

    --phi-min-deg) PHI_MIN_DEG="$2"; shift 2 ;;
    --phi-max-deg) PHI_MAX_DEG="$2"; shift 2 ;;
    --phi-bins) PHI_BINS="$2"; shift 2 ;;

    --trials-per-bin) TRIALS_PER_BIN="$2"; shift 2 ;;
    --trial-shards) TRIAL_SHARDS="$2"; shift 2 ;;
    --trials-per-shard) TRIALS_PER_SHARD="$2"; shift 2 ;;
    --shard-seed-stride) SHARD_SEED_STRIDE="$2"; shift 2 ;;

    --sampling-line-length-cm) SAMPLING_LINE_LENGTH_CM="$2"; shift 2 ;;

    --seed-z-cm) SEED_Z_CM="$2"; shift 2 ;;
    --seed-energy-eV) SEED_ENERGY_EV="$2"; shift 2 ;;
    --seed-dx) SEED_DX="$2"; shift 2 ;;
    --seed-dy) SEED_DY="$2"; shift 2 ;;
    --seed-dz) SEED_DZ="$2"; shift 2 ;;

    --rng-seed) RNG_SEED="$2"; shift 2 ;;
    --dead-region-success-threshold) DEAD_REGION_SUCCESS_THRESHOLD="$2"; shift 2 ;;

    --field-grid-min-V-per-cm) FIELD_GRID_MIN_V_PER_CM="$2"; shift 2 ;;
    --field-grid-max-V-per-cm) FIELD_GRID_MAX_V_PER_CM="$2"; shift 2 ;;
    --field-grid-bins) FIELD_GRID_BINS="$2"; shift 2 ;;
    --bfield-grid-bins) BFIELD_GRID_BINS="$2"; shift 2 ;;
    --angle-grid-bins) ANGLE_GRID_BINS="$2"; shift 2 ;;
    --max-electron-energy-eV) MAX_ELECTRON_ENERGY_EV="$2"; shift 2 ;;
    --linear-field-grid) LINEAR_FIELD_GRID="1"; shift ;;

    --write-trial-jsonl) WRITE_TRIAL_JSONL="1"; shift ;;
    --debug) DEBUG_FLAG="1"; shift ;;

    --batch-prefix) BATCH_PREFIX="$2"; shift 2 ;;
    --job-flavour) JOB_FLAVOUR="$2"; shift 2 ;;
    --request-memory) REQUEST_MEMORY="$2"; shift 2 ;;
    --request-cpus) REQUEST_CPUS="$2"; shift 2 ;;
    --logdir) LOGDIR="$2"; shift 2 ;;
    --output-root) OUTPUT_ROOT_BASE="$2"; shift 2 ;;

    --help|-h) usage; exit 0 ;;
    *)
      echo "Unknown argument: $1" >&2
      usage
      exit 1
      ;;
  esac
done

if [[ -z "$EXE" ]]; then
  echo "Missing required --exe" >&2
  usage
  exit 1
fi

if [[ ! -x "$EXE" ]]; then
  echo "Executable not found or not executable: $EXE" >&2
  exit 1
fi

if [[ -z "$GEOMETRIES" ]]; then
  echo "Missing required --geometries" >&2
  usage
  exit 1
fi

if [[ -z "$GASES" ]]; then
  echo "Missing required --gases" >&2
  usage
  exit 1
fi

if [[ -z "$OUTPUT_ROOT_BASE" ]]; then
  REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
  OUTPUT_ROOT_BASE="${REPO_ROOT}/OUT/idea_response_map"
else
  REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
fi

if ! [[ "$R_BINS" =~ ^[0-9]+$ ]] || [[ "$R_BINS" -lt 1 ]]; then
  echo "--r-bins must be an integer >= 1" >&2
  exit 1
fi
if ! [[ "$PHI_BINS" =~ ^[0-9]+$ ]] || [[ "$PHI_BINS" -lt 1 ]]; then
  echo "--phi-bins must be an integer >= 1" >&2
  exit 1
fi
if ! [[ "$TRIALS_PER_BIN" =~ ^[0-9]+$ ]] || [[ "$TRIALS_PER_BIN" -lt 1 ]]; then
  echo "--trials-per-bin must be an integer >= 1" >&2
  exit 1
fi
if ! [[ "$TRIAL_SHARDS" =~ ^[0-9]+$ ]] || [[ "$TRIAL_SHARDS" -lt 1 ]]; then
  echo "--trial-shards must be an integer >= 1" >&2
  exit 1
fi

if [[ -z "$TRIALS_PER_SHARD" ]]; then
  TRIALS_PER_SHARD="$TRIALS_PER_BIN"
fi

if ! [[ "$TRIALS_PER_SHARD" =~ ^[0-9]+$ ]] || [[ "$TRIALS_PER_SHARD" -lt 1 ]]; then
  echo "--trials-per-shard must be an integer >= 1" >&2
  exit 1
fi
if ! [[ "$SHARD_SEED_STRIDE" =~ ^[0-9]+$ ]] || [[ "$SHARD_SEED_STRIDE" -lt 1 ]]; then
  echo "--shard-seed-stride must be an integer >= 1" >&2
  exit 1
fi
if ! [[ "$RNG_SEED" =~ ^[0-9]+$ ]]; then
  echo "--rng-seed must be a non-negative integer" >&2
  exit 1
fi

EFFECTIVE_TRIALS_PER_BIN=$((TRIAL_SHARDS * TRIALS_PER_SHARD))

SUBMITTER="$REPO_ROOT/scripts/condor/submit_idea_response_map_grid.sh"
if [[ ! -x "$SUBMITTER" ]]; then
  chmod +x "$SUBMITTER"
fi

timestamp="$(date +%Y%m%d_%H%M%S)"
if [[ -z "$LOGDIR" ]]; then
  LOGDIR="$REPO_ROOT/condor_logs/${BATCH_PREFIX}_${timestamp}"
fi
mkdir -p "$LOGDIR/generated_configs"

trim_csv() {
  python3 - "$1" <<'PY'
import sys
vals = [v.strip() for v in sys.argv[1].split(",") if v.strip()]
print(",".join(vals))
PY
}

sanitize_tag() {
  local s="$1"
  s="${s//./p}"
  s="${s// /_}"
  s="${s//-/_minus_}"
  s="${s//+/_plus_}"
  s="${s//\//_}"
  echo "$s"
}

expand_voltage_csv() {
  if [[ -n "$SENSE_VOLTAGES" ]]; then
    trim_csv "$SENSE_VOLTAGES"
    return
  fi

  if [[ -z "$VOLT_START" || -z "$VOLT_STOP" || -z "$VOLT_STEP" ]]; then
    echo "Need either --sense-voltages or --volt-start/--volt-stop/--volt-step" >&2
    exit 1
  fi

  python3 - "$VOLT_START" "$VOLT_STOP" "$VOLT_STEP" <<'PY'
import sys
v0 = int(float(sys.argv[1]))
v1 = int(float(sys.argv[2]))
dv = int(float(sys.argv[3]))
if dv <= 0:
    raise SystemExit("volt-step must be > 0")
vals = list(range(v0, v1 + 1, dv))
print(",".join(str(v) for v in vals))
PY
}

validate_gas_file_mapping() {
  python3 - "$GASES" "$GAS_FILES" <<'PY'
import sys
gases = [x.strip() for x in sys.argv[1].split(",") if x.strip()]
gas_files = [x.strip() for x in sys.argv[2].split(",") if x.strip()]
if gas_files and len(gases) != len(gas_files):
    raise SystemExit("--gas-files must match --gases length when provided")
PY
}

gas_file_for_index() {
  local idx="$1"
  python3 - "$GAS_FILES" "$idx" <<'PY'
import sys
gas_files = [x.strip() for x in sys.argv[1].split(",") if x.strip()]
idx = int(sys.argv[2])
if not gas_files:
    print("")
else:
    print(gas_files[idx])
PY
}

SENSE_VOLTAGES_EXPANDED="$(expand_voltage_csv)"
FIELD_VOLTAGES_CLEAN="$(trim_csv "$FIELD_VOLTAGES")"
BFIELDS_CLEAN="$(trim_csv "$BFIELDS")"

if [[ -z "$FIELD_VOLTAGES_CLEAN" ]]; then
  FIELD_VOLTAGES_CLEAN="0"
fi
if [[ -z "$BFIELDS_CLEAN" ]]; then
  BFIELDS_CLEAN="0"
fi
if [[ -z "$TRACK_ANGLE_DEG_LISTS" ]]; then
  TRACK_ANGLE_DEG_LISTS="0"
fi

validate_gas_file_mapping

IFS=',' read -r -a GEOMETRY_LIST <<< "$(trim_csv "$GEOMETRIES")"
IFS=',' read -r -a GAS_LIST <<< "$(trim_csv "$GASES")"
IFS=';' read -r -a TRACK_ANGLE_FAMILY_LIST <<< "$TRACK_ANGLE_DEG_LISTS"

for i in "${!TRACK_ANGLE_FAMILY_LIST[@]}"; do
  TRACK_ANGLE_FAMILY_LIST[$i]="$(echo "${TRACK_ANGLE_FAMILY_LIST[$i]}" | xargs)"
done

if [[ "${#TRACK_ANGLE_FAMILY_LIST[@]}" -eq 0 ]]; then
  TRACK_ANGLE_FAMILY_LIST=("0")
fi

mkdir -p "$OUTPUT_ROOT_BASE"

for geometry_name in "${GEOMETRY_LIST[@]}"; do
  geometry_name="$(echo "$geometry_name" | xargs)"
  for gas_idx in "${!GAS_LIST[@]}"; do
    gas_name="$(echo "${GAS_LIST[$gas_idx]}" | xargs)"
    gas_file="$(gas_file_for_index "$gas_idx")"

    for track_angle_list in "${TRACK_ANGLE_FAMILY_LIST[@]}"; do
      track_angle_tag="$(sanitize_tag "angles_${track_angle_list}")"

      scan_name="idea_response_map_${gas_name}_${geometry_name}_${track_angle_tag}"
      config_path="$LOGDIR/generated_configs/${scan_name}.json"

      output_root="${OUTPUT_ROOT_BASE}/${BATCH_PREFIX}/${geometry_name}/${gas_name}/${track_angle_tag}"
      mkdir -p "$output_root"

      cat > "$config_path" <<EOF
{
  "scan_name": "${scan_name}",
  "description": "IDEA response-map family for ${geometry_name} with ${gas_name} and angle family ${track_angle_list}.",
  "executable": {
    "path": "${EXE}"
  },
  "output": {
    "output_root": "${output_root}",
    "batch_prefix": "${BATCH_PREFIX}"
  },
  "geometry": {
    "geometry_name": "${geometry_name}"
  },
  "gas": {
    "gas_name": "${gas_name}",
    "gas_file": "${gas_file}"
  },
  "scan_axes": {
    "sense_voltages_V_csv": "${SENSE_VOLTAGES_EXPANDED}",
    "field_voltages_V_csv": "${FIELD_VOLTAGES_CLEAN}",
    "bfields_T_csv": "${BFIELDS_CLEAN}",
    "track_angle_deg_list_csv": "${track_angle_list}"
  },
  "response_map": {
    "r_min_cm": ${R_MIN_CM},
    "r_max_cm": ${R_MAX_CM},
    "r_bins": ${R_BINS},
    "phi_min_deg": ${PHI_MIN_DEG},
    "phi_max_deg": ${PHI_MAX_DEG},
    "phi_bins": ${PHI_BINS},
    "trials_per_bin": ${TRIALS_PER_SHARD},
    "trial_shards": ${TRIAL_SHARDS},
    "trials_per_shard": ${TRIALS_PER_SHARD},
    "effective_trials_per_bin": ${EFFECTIVE_TRIALS_PER_BIN},
    "sampling_line_length_cm": ${SAMPLING_LINE_LENGTH_CM}
  },
  "seed": {
    "seed_z_cm": ${SEED_Z_CM},
    "seed_energy_eV": ${SEED_ENERGY_EV},
    "seed_dx": ${SEED_DX},
    "seed_dy": ${SEED_DY},
    "seed_dz": ${SEED_DZ},
    "rng_seed": ${RNG_SEED},
    "base_rng_seed": ${RNG_SEED},
    "shard_seed_stride": ${SHARD_SEED_STRIDE}
  },
  "runtime": {
    "dead_region_success_threshold": ${DEAD_REGION_SUCCESS_THRESHOLD},
    "field_grid_min_V_per_cm": ${FIELD_GRID_MIN_V_PER_CM},
    "field_grid_max_V_per_cm": ${FIELD_GRID_MAX_V_PER_CM},
    "field_grid_bins": ${FIELD_GRID_BINS},
    "bfield_grid_bins": ${BFIELD_GRID_BINS},
    "angle_grid_bins": ${ANGLE_GRID_BINS},
    "max_electron_energy_eV": ${MAX_ELECTRON_ENERGY_EV},
    "linear_field_grid": $( [[ "$LINEAR_FIELD_GRID" == "1" ]] && echo true || echo false ),
    "write_trial_jsonl": $( [[ "$WRITE_TRIAL_JSONL" == "1" ]] && echo true || echo false ),
    "debug": $( [[ "$DEBUG_FLAG" == "1" ]] && echo true || echo false )
  },
  "metadata": {
    "study_type": "idea_response_map",
    "generated_by": "submit_idea_response_map_family.sh",
    "geometry_family": "${geometry_name}",
    "gas_family": "${gas_name}",
    "track_angle_family": "${track_angle_list}",
    "trial_sharding_enabled": $( [[ "$TRIAL_SHARDS" -gt 1 ]] && echo true || echo false ),
    "trial_shards": ${TRIAL_SHARDS},
    "trials_per_shard": ${TRIALS_PER_SHARD},
    "effective_trials_per_bin": ${EFFECTIVE_TRIALS_PER_BIN}
  }
}
EOF

      batch_name="${BATCH_PREFIX}_${gas_name}_${geometry_name}_${track_angle_tag}"
      echo "[family-submit] config=$config_path"
      echo "[family-submit] output_root=$output_root"
      echo "[family-submit] trial_shards=$TRIAL_SHARDS trials_per_shard=$TRIALS_PER_SHARD effective_trials_per_bin=$EFFECTIVE_TRIALS_PER_BIN"

      bash "$SUBMITTER" \
        --config "$config_path" \
        --exe "$EXE" \
        --batch-name "$batch_name" \
        --job-flavour "$JOB_FLAVOUR" \
        --request-memory "$REQUEST_MEMORY" \
        --request-cpus "$REQUEST_CPUS" \
        --logdir "$LOGDIR/${batch_name}"
    done
  done
done

echo
echo "Generated configs are in:"
echo "  $LOGDIR/generated_configs"
echo "Submission logs are in:"
echo "  $LOGDIR"
echo "Response-map output root base is:"
echo "  $OUTPUT_ROOT_BASE"