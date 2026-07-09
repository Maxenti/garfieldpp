#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Generate visibility scan configs automatically and submit them through
scripts/condor/submit_visibility_grid.sh.

Supports:
- legacy single-wire mode via --wires
- explicit geometry mode via --geometries
- optional field-voltage scan axis via --field-voltages
- first-class parallel block for MT / multi-event simulation
- first-class readout block for multisense geometries

Orientation defaults:
- macro: transverse only
- micro: parallel only

Flags:
- --add-parallel       add parallel_to_wire orientation
- --include-transverse add transverse_crossing orientation
- --output-root DIR    root directory for generated scan outputs
                       Default: /eos/user/c/cglenn/garfield_OUT

Readout options:
- --readout-mode MODE              primary|all
                                   default: primary
- --primary-readout-wire-label NAME
                                   optional explicit primary readout override

Parallel options:
- --mt                 enable multithreading in generated configs
- --threads N          set parallel.n_threads
                       If omitted with --mt, auto-tuned per geometry/events.
- --events N           set parallel.n_events
- --chunk-size N       set parallel.chunk_size
                       If omitted with --mt, auto-tuned per geometry/events.
- --no-average-events  set parallel.average_events=false

Auto-tuning heuristic used when --mt is enabled and threads/chunk are not
explicitly supplied:

  single-wire:
    events <= 1  -> threads=8,  chunk=2
    events >= 2  -> threads=16, chunk=4

  three/five/seven-wire:
    events <= 2  -> threads=8,  chunk=4
    events >= 4  -> threads=16, chunk=2

Examples:
  bash scripts/condor/submit_visibility_family.sh \
    --exe ./build/garfield_cosmic_scope_scan \
    --mode macro \
    --geometries idea_cells_3x3_25um_carbon_sense \
    --gases arco2_85_15 \
    --field-voltages 0 \
    --readout-mode all \
    --primary-readout-wire-label sense_r1_c1 \
    --events 8 \
    --batch-prefix idea3x3_all

  bash scripts/condor/submit_visibility_family.sh \
    --exe ./build/garfield_cosmic_scope_scan \
    --mode micro \
    --wires 25um_carbon,20um_tungsten_0p3um_gold \
    --threads 8

  bash scripts/condor/submit_visibility_family.sh \
    --exe ./build/garfield_cosmic_scope_scan \
    --mode macro \
    --geometries five_wire_basic_25um_carbon_sense \
    --gases arco2_85_15 \
    --batch-prefix test_run \
    --output-root /eos/user/c/cglenn/garfield_OUT
EOF
}

EXE=""
MODE="macro"
GASES="air,arco2_70_30,arco2_75_25"
WIRES="25um_carbon,20um_tungsten_0p3um_gold,7p7um_carbon_0p3um_nickel"
GEOMETRIES=""
FIELD_VOLTAGES=""
VOLT_START=""
VOLT_STOP=""
VOLT_STEP=""
DISTANCES=""
ADD_PARALLEL=""
INCLUDE_TRANSVERSE=""
BATCH_PREFIX="visibility"
JOB_FLAVOUR="nextweek"
REQUEST_MEMORY="8 GB"
LOGDIR=""
OUTPUT_ROOT_BASE="/eos/user/c/cglenn/garfield_OUT"

READOUT_MODE="primary"
PRIMARY_READOUT_WIRE_LABEL=""

MT_ENABLE=""
MT_THREADS="1"
MT_EVENTS="1"
MT_CHUNK_SIZE="8"
MT_AVERAGE_EVENTS="true"

THREADS_EXPLICIT=0
CHUNK_EXPLICIT=0

is_truthy_mt_request() {
  if [[ -n "$MT_ENABLE" ]]; then
    return 0
  fi
  if [[ "$THREADS_EXPLICIT" -eq 1 && "$MT_THREADS" != "1" ]]; then
    return 0
  fi
  if [[ "$MT_EVENTS" != "1" ]]; then
    return 0
  fi
  return 1
}

auto_tune_mt_for_geometry() {
  local geometry_name="$1"
  local events="$2"

  local tuned_threads=""
  local tuned_chunk=""
  local tuned_reason=""

  if [[ "$geometry_name" == single_wire* ]]; then
    if (( events <= 1 )); then
      tuned_threads="8"
      tuned_chunk="2"
      tuned_reason="single-wire heuristic: events<=1 -> threads=8, chunk=2"
    else
      tuned_threads="16"
      tuned_chunk="4"
      tuned_reason="single-wire heuristic: events>=2 -> threads=16, chunk=4"
    fi
  elif [[ "$geometry_name" == three_wire* || "$geometry_name" == five_wire* || "$geometry_name" == seven_wire* ]]; then
    if (( events <= 2 )); then
      tuned_threads="8"
      tuned_chunk="4"
      tuned_reason="multiwire heuristic: events<=2 -> threads=8, chunk=4"
    else
      tuned_threads="16"
      tuned_chunk="2"
      tuned_reason="multiwire heuristic: events>=4 -> threads=16, chunk=2"
    fi
  else
    if (( events <= 1 )); then
      tuned_threads="8"
      tuned_chunk="2"
      tuned_reason="fallback heuristic: events<=1 -> threads=8, chunk=2"
    else
      tuned_threads="16"
      tuned_chunk="4"
      tuned_reason="fallback heuristic: events>=2 -> threads=16, chunk=4"
    fi
  fi

  printf '%s|%s|%s\n' "$tuned_threads" "$tuned_chunk" "$tuned_reason"
}

make_parallel_block() {
  local enable_json="$1"
  local threads="$2"
  local events="$3"
  local chunk="$4"
  local avg="$5"

  cat <<EOF
,
  "parallel": {
    "enable_multithreading": ${enable_json},
    "n_threads": ${threads},
    "n_events": ${events},
    "chunk_size": ${chunk},
    "average_events": ${avg}
  }
EOF
}

make_readout_block() {
  local readout_mode="$1"
  local primary_label="$2"

  if [[ -n "$primary_label" ]]; then
    cat <<EOF
,
  "readout": {
    "mode": "${readout_mode}",
    "primary_readout_wire_label": "${primary_label}"
  }
EOF
  else
    cat <<EOF
,
  "readout": {
    "mode": "${readout_mode}"
  }
EOF
  fi
}

emit_mt_summary() {
  local family_key="$1"
  local geometry_name="$2"
  local enable_json="$3"
  local threads="$4"
  local events="$5"
  local chunk="$6"
  local avg="$7"
  local reason="$8"

  echo "[family-submit] MT summary:"
  echo "  family_key            : ${family_key}"
  echo "  geometry_name         : ${geometry_name}"
  echo "  enable_multithreading : ${enable_json}"
  echo "  n_threads             : ${threads}"
  echo "  n_events              : ${events}"
  echo "  chunk_size            : ${chunk}"
  echo "  average_events        : ${avg}"
  echo "  threads_explicit      : ${THREADS_EXPLICIT}"
  echo "  chunk_explicit        : ${CHUNK_EXPLICIT}"
  echo "  reason                : ${reason}"
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --exe) EXE="$2"; shift 2 ;;
    --mode) MODE="$2"; shift 2 ;;
    --gases) GASES="$2"; shift 2 ;;
    --wires) WIRES="$2"; shift 2 ;;
    --geometries) GEOMETRIES="$2"; shift 2 ;;
    --field-voltages) FIELD_VOLTAGES="$2"; shift 2 ;;
    --volt-start) VOLT_START="$2"; shift 2 ;;
    --volt-stop) VOLT_STOP="$2"; shift 2 ;;
    --volt-step) VOLT_STEP="$2"; shift 2 ;;
    --distances) DISTANCES="$2"; shift 2 ;;
    --add-parallel) ADD_PARALLEL="1"; shift ;;
    --include-transverse) INCLUDE_TRANSVERSE="1"; shift ;;
    --batch-prefix) BATCH_PREFIX="$2"; shift 2 ;;
    --job-flavour) JOB_FLAVOUR="$2"; shift 2 ;;
    --request-memory) REQUEST_MEMORY="$2"; shift 2 ;;
    --logdir) LOGDIR="$2"; shift 2 ;;
    --output-root) OUTPUT_ROOT_BASE="$2"; shift 2 ;;

    --readout-mode) READOUT_MODE="$2"; shift 2 ;;
    --primary-readout-wire-label) PRIMARY_READOUT_WIRE_LABEL="$2"; shift 2 ;;

    --mt) MT_ENABLE="1"; shift ;;
    --threads) MT_THREADS="$2"; THREADS_EXPLICIT=1; shift 2 ;;
    --events) MT_EVENTS="$2"; shift 2 ;;
    --chunk-size) MT_CHUNK_SIZE="$2"; CHUNK_EXPLICIT=1; shift 2 ;;
    --no-average-events) MT_AVERAGE_EVENTS="false"; shift ;;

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

if [[ "$MODE" != "macro" && "$MODE" != "micro" ]]; then
  echo "--mode must be macro or micro" >&2
  exit 1
fi

if [[ "$READOUT_MODE" != "primary" && "$READOUT_MODE" != "all" ]]; then
  echo "--readout-mode must be primary or all" >&2
  exit 1
fi

if [[ -z "$OUTPUT_ROOT_BASE" ]]; then
  echo "--output-root must be a non-empty directory path" >&2
  exit 1
fi

if ! [[ "$MT_THREADS" =~ ^[0-9]+$ ]] || [[ "$MT_THREADS" -lt 1 ]]; then
  echo "--threads must be an integer >= 1" >&2
  exit 1
fi
if ! [[ "$MT_EVENTS" =~ ^[0-9]+$ ]] || [[ "$MT_EVENTS" -lt 1 ]]; then
  echo "--events must be an integer >= 1" >&2
  exit 1
fi
if ! [[ "$MT_CHUNK_SIZE" =~ ^[0-9]+$ ]] || [[ "$MT_CHUNK_SIZE" -lt 1 ]]; then
  echo "--chunk-size must be an integer >= 1" >&2
  exit 1
fi

MT_REQUESTED=0
if is_truthy_mt_request; then
  MT_REQUESTED=1
fi

if [[ "$MT_REQUESTED" -eq 1 ]]; then
  MT_ENABLE_JSON="true"
else
  MT_ENABLE_JSON="false"
fi

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
SUBMITTER="$REPO_ROOT/scripts/condor/submit_visibility_grid.sh"
if [[ ! -x "$SUBMITTER" ]]; then
  chmod +x "$SUBMITTER"
fi

timestamp="$(date +%Y%m%d_%H%M%S)"
if [[ -z "$LOGDIR" ]]; then
  LOGDIR="$REPO_ROOT/condor_logs/${BATCH_PREFIX}_${MODE}_${timestamp}"
fi
mkdir -p "$LOGDIR/generated_configs"

geometry_name_for_wire() {
  case "$1" in
    25um_carbon) echo "single_wire_centered_25um_carbon_fiber" ;;
    20um_tungsten_0p3um_gold) echo "single_wire_centered_20um_tungsten_0p3um_gold" ;;
    7p7um_carbon_0p3um_nickel) echo "single_wire_centered_7p7um_carbon_0p3um_nickel" ;;
    *) echo "Unknown wire key: $1" >&2; exit 1 ;;
  esac
}

gas_file_for_gas() {
  case "$1" in
    air) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/air.gas" ;;
    arco2_70_30) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_70_30.gas" ;;
    arco2_75_25) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_75_25.gas" ;;
    arco2_80_20) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_80_20.gas" ;;
    arco2_85_15) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_85_15.gas" ;;
    arco2_90_10) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_90_10.gas" ;;
    arco2_92_8) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_92_8.gas" ;;
    arco2_93_7) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_93_7.gas" ;;
    arco2_95_5) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_95_5.gas" ;;
    arco2_97_3) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_97_3.gas" ;;
    arco2_98_2) echo "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_98_2.gas" ;;
    *) echo "Unknown gas key: $1" >&2; exit 1 ;;
  esac
}

default_voltage_range() {
  local gas="$1"
  if [[ -n "$VOLT_START" && -n "$VOLT_STOP" && -n "$VOLT_STEP" ]]; then
    echo "$VOLT_START $VOLT_STOP $VOLT_STEP"
    return
  fi
  if [[ "$MODE" == "macro" ]]; then
    echo "0 2000 100"
    return
  fi
  if [[ "$gas" == "air" ]]; then
    echo "0 600 100"
  else
    echo "1200 2200 200"
  fi
}

default_distances() {
  if [[ -n "$DISTANCES" ]]; then
    echo "$DISTANCES"
    return
  fi
  if [[ "$MODE" == "macro" ]]; then
    echo "0.02,0.05,0.1,0.2,0.5,1.0,1.5,2.0"
  else
    echo "0.02,0.05,0.1,0.2"
  fi
}

include_parallel_for_mode() {
  if [[ -n "$ADD_PARALLEL" ]]; then
    echo "1"
    return
  fi
  if [[ "$MODE" == "micro" ]]; then
    echo "1"
  else
    echo "0"
  fi
}

include_transverse_for_mode() {
  if [[ -n "$INCLUDE_TRANSVERSE" ]]; then
    echo "1"
    return
  fi
  if [[ "$MODE" == "macro" ]]; then
    echo "1"
  else
    echo "0"
  fi
}

json_array_from_csv_numbers() {
  python3 - "$1" <<'PY'
import sys
vals = [v.strip() for v in sys.argv[1].split(",") if v.strip()]
print("[{}]".format(", ".join(vals)))
PY
}

build_orientations_json() {
  local add_parallel="$1"
  local add_transverse="$2"

  if [[ "$add_parallel" != "1" && "$add_transverse" != "1" ]]; then
    echo "No orientations selected. Use --add-parallel and/or --include-transverse." >&2
    exit 1
  fi

  if [[ "$add_parallel" == "1" && "$add_transverse" == "1" ]]; then
    cat <<'EOF'
[
  {
    "name": "parallel_to_wire",
    "dx": 0.0,
    "dy": 0.0,
    "dz": 1.0,
    "track_length_cm": 0.02,
    "disable_auto_track_length": true,
    "x0_reference_cm": 0.0,
    "y0_reference_cm": 0.0,
    "z0_reference_cm": 0.0,
    "distance_axis": "x",
    "distance_sign": -1
  },
  {
    "name": "transverse_crossing",
    "dx": 1.0,
    "dy": 0.0,
    "dz": 0.0,
    "track_length_cm": 10.0,
    "disable_auto_track_length": false,
    "x0_reference_cm": 0.0,
    "y0_reference_cm": 0.0,
    "z0_reference_cm": 0.0,
    "distance_axis": "y",
    "distance_sign": 1
  }
]
EOF
  elif [[ "$add_parallel" == "1" ]]; then
    cat <<'EOF'
[
  {
    "name": "parallel_to_wire",
    "dx": 0.0,
    "dy": 0.0,
    "dz": 1.0,
    "track_length_cm": 0.02,
    "disable_auto_track_length": true,
    "x0_reference_cm": 0.0,
    "y0_reference_cm": 0.0,
    "z0_reference_cm": 0.0,
    "distance_axis": "x",
    "distance_sign": -1
  }
]
EOF
  else
    cat <<'EOF'
[
  {
    "name": "transverse_crossing",
    "dx": 1.0,
    "dy": 0.0,
    "dz": 0.0,
    "track_length_cm": 10.0,
    "disable_auto_track_length": false,
    "x0_reference_cm": 0.0,
    "y0_reference_cm": 0.0,
    "z0_reference_cm": 0.0,
    "distance_axis": "y",
    "distance_sign": 1
  }
]
EOF
  fi
}

mkdir -p "$OUTPUT_ROOT_BASE"

if [[ -n "$GEOMETRIES" ]]; then
  IFS=',' read -r -a FAMILY_LIST <<< "$GEOMETRIES"
  FAMILY_MODE="geometry"
else
  IFS=',' read -r -a FAMILY_LIST <<< "$WIRES"
  FAMILY_MODE="wire"
fi
IFS=',' read -r -a GAS_LIST <<< "$GASES"

for gas in "${GAS_LIST[@]}"; do
  gas="$(echo "$gas" | xargs)"
  gas_file="$(gas_file_for_gas "$gas")"
  read -r start stop step <<< "$(default_voltage_range "$gas")"
  distances_csv="$(default_distances)"
  distances_json="$(json_array_from_csv_numbers "$distances_csv")"
  add_parallel="$(include_parallel_for_mode)"
  add_transverse="$(include_transverse_for_mode)"
  orientations_json="$(build_orientations_json "$add_parallel" "$add_transverse")"

  if [[ -n "$FIELD_VOLTAGES" ]]; then
    field_json="$(json_array_from_csv_numbers "$FIELD_VOLTAGES")"
    field_block=$(cat <<EOF
,
  "field_voltages_V": {
    "values": ${field_json}
  }
EOF
)
  else
    field_block=""
  fi

  readout_block="$(make_readout_block "$READOUT_MODE" "$PRIMARY_READOUT_WIRE_LABEL")"

  for family in "${FAMILY_LIST[@]}"; do
    family="$(echo "$family" | xargs)"
    if [[ "$FAMILY_MODE" == "geometry" ]]; then
      geometry_name="$family"
      family_key="$family"
    else
      geometry_name="$(geometry_name_for_wire "$family")"
      family_key="$family"
    fi

    GEOM_MT_THREADS="$MT_THREADS"
    GEOM_MT_CHUNK_SIZE="$MT_CHUNK_SIZE"
    GEOM_TUNE_REASON="manual/default values preserved"

    if [[ "$MT_REQUESTED" -eq 1 ]]; then
      IFS='|' read -r AUTO_THREADS AUTO_CHUNK AUTO_REASON \
        <<< "$(auto_tune_mt_for_geometry "$geometry_name" "$MT_EVENTS")"

      if [[ "$THREADS_EXPLICIT" -eq 0 ]]; then
        GEOM_MT_THREADS="$AUTO_THREADS"
      fi
      if [[ "$CHUNK_EXPLICIT" -eq 0 ]]; then
        GEOM_MT_CHUNK_SIZE="$AUTO_CHUNK"
      fi

      if [[ "$THREADS_EXPLICIT" -eq 1 && "$CHUNK_EXPLICIT" -eq 1 ]]; then
        GEOM_TUNE_REASON="user override: explicit --threads and --chunk-size"
      elif [[ "$THREADS_EXPLICIT" -eq 1 && "$CHUNK_EXPLICIT" -eq 0 ]]; then
        GEOM_TUNE_REASON="mixed: explicit --threads, auto chunk | ${AUTO_REASON}"
      elif [[ "$THREADS_EXPLICIT" -eq 0 && "$CHUNK_EXPLICIT" -eq 1 ]]; then
        GEOM_TUNE_REASON="mixed: auto threads, explicit --chunk-size | ${AUTO_REASON}"
      else
        GEOM_TUNE_REASON="auto-tuned | ${AUTO_REASON}"
      fi
    else
      GEOM_TUNE_REASON="MT not requested; using serial/default settings"
    fi

    parallel_block="$(make_parallel_block "$MT_ENABLE_JSON" "$GEOM_MT_THREADS" "$MT_EVENTS" "$GEOM_MT_CHUNK_SIZE" "$MT_AVERAGE_EVENTS")"

    emit_mt_summary "$family_key" "$geometry_name" "$MT_ENABLE_JSON" "$GEOM_MT_THREADS" "$MT_EVENTS" "$GEOM_MT_CHUNK_SIZE" "$MT_AVERAGE_EVENTS" "$GEOM_TUNE_REASON"

    scan_name="visibility_scan_${gas}_${family_key}_${MODE}"
    config_path="$LOGDIR/generated_configs/${scan_name}.json"

    if [[ "$MODE" == "micro" ]]; then
      output_root="${OUTPUT_ROOT_BASE}/visibility_micro/${BATCH_PREFIX}/${family_key}/${gas}"
    else
      output_root="${OUTPUT_ROOT_BASE}/MT_visibility/${BATCH_PREFIX}/${family_key}/${gas}"
    fi

    mkdir -p "$output_root"

    cat > "$config_path" <<EOF
{
  "scan_name": "${scan_name}",
  "description": "${MODE^} visibility scan for ${gas} with ${family_key}.",
  "output": {
    "output_root": "${output_root}",
    "write_json": true,
    "write_summary_csv": true,
    "write_waveform_csv": true,
    "append_manifest": true
  },
  "simulation": {
    "electron_transport_mode": "$( [[ "$MODE" == "macro" ]] && echo macroscopic || echo microscopic )",
    "disable_ion_drift": true,
    "disable_electron_signal": false,
    "disable_ion_signal": false,
    "debug": false
  },
  "geometry": {
    "geometry_name": "${geometry_name}",
    "outer_radius_cm": 5.0,
    "half_length_cm": 5.0,
    "sensor_radius_cm": 5.0
  },
  "gas": {
    "gas_name": "${gas}",
    "gas_file": "${gas_file}"
  },
  "voltages_V": {
    "start": ${start},
    "stop": ${stop},
    "step": ${step}
  }${field_block}${readout_block},
  "distances_cm": {
    "mode": "explicit_list",
    "values": ${distances_json}
  },
  "orientations": ${orientations_json}${parallel_block},
  "scope": {
    "termination_ohm": 50.0,
    "bandwidth_Hz": 500000000.0,
    "noise_rms_V": 0.001,
    "add_noise": true
  },
  "visibility": {
    "minimum_visible_peak_V": 0.005,
    "minimum_visible_snr": 5.0
  },
  "waveform": {
    "t_start_ns": 0.0,
    "t_end_ns": 200.0,
    "t_step_ns": 0.5
  },
  "metadata": {
    "study_type": "deterministic_map",
    "gas_family": "${gas}",
    "wire_family": "${family_key}",
    "geometry_family": "${geometry_name}",
    "generated_by": "submit_visibility_family.sh",
    "mt_tuning_reason": "${GEOM_TUNE_REASON}",
    "requested_readout_mode": "${READOUT_MODE}",
    "requested_primary_readout_wire_label": "${PRIMARY_READOUT_WIRE_LABEL}"
  }
}
EOF

    batch_name="${BATCH_PREFIX}_${gas}_${family_key}_${MODE}"
    echo "[family-submit] config=$config_path"
    echo "[family-submit] output_root=$output_root"
    bash "$SUBMITTER" \
      --config "$config_path" \
      --exe "$EXE" \
      --batch-name "$batch_name" \
      --job-flavour "$JOB_FLAVOUR" \
      --request-memory "$REQUEST_MEMORY" \
      --logdir "$LOGDIR/${batch_name}"
  done
done

echo
echo "Generated configs are in:"
echo "  $LOGDIR/generated_configs"
echo "Submission logs are in:"
echo "  $LOGDIR"
echo "Scan output root base is:"
echo "  $OUTPUT_ROOT_BASE"