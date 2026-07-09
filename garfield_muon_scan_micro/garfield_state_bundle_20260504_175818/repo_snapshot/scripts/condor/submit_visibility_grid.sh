#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Submit deterministic visibility-grid scan points to HTCondor.

Usage:
  submit_visibility_grid.sh \
    --config /abs/path/to/visibility_scan_config.json \
    --exe /abs/path/to/garfield_cosmic_scope_scan \
    [--batch-name NAME] \
    [--logdir DIR] \
    [--job-flavour FLAVOUR] \
    [--request-memory MEM] \
    [--limit N] \
    [--debug]

Notes:
  - MT settings are read from the config's "parallel" block.
  - readout settings are read from the config's "readout" block.
  - request_cpus is set automatically from the maximum required thread count
    across all expanded points in the config:
      * MT enabled  -> request_cpus = parallel.n_threads
      * MT disabled -> request_cpus = 1
EOF
}

CONFIG=""
EXE=""
BATCH_NAME="visibility_grid"
LOGDIR=""
JOB_FLAVOUR="nextweek"
REQUEST_MEMORY="8 GB"
LIMIT=""
FORCE_DEBUG=0

while [[ $# -gt 0 ]]; do
  case "$1" in
    --config) CONFIG="$2"; shift 2 ;;
    --exe) EXE="$2"; shift 2 ;;
    --batch-name) BATCH_NAME="$2"; shift 2 ;;
    --logdir) LOGDIR="$2"; shift 2 ;;
    --job-flavour) JOB_FLAVOUR="$2"; shift 2 ;;
    --request-memory) REQUEST_MEMORY="$2"; shift 2 ;;
    --limit) LIMIT="$2"; shift 2 ;;
    --debug) FORCE_DEBUG=1; shift ;;
    --help|-h) usage; exit 0 ;;
    *)
      echo "Unknown argument: $1" >&2
      usage
      exit 1
      ;;
  esac
done

if [[ -z "$CONFIG" || -z "$EXE" ]]; then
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

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
RUN_WRAPPER="${REPO_ROOT}/scripts/condor/run_visibility_point_job.sh"
chmod +x "$RUN_WRAPPER"

timestamp="$(date +%Y%m%d_%H%M%S)"
if [[ -z "$LOGDIR" ]]; then
  LOGDIR="${REPO_ROOT}/condor_logs/${BATCH_NAME}_${timestamp}"
fi
mkdir -p "$LOGDIR"

ARGS_FILE="${LOGDIR}/arguments.txt"
SUBMIT_FILE="${LOGDIR}/submit_visibility_grid.sub"
POINTS_JSON="${LOGDIR}/expanded_points.json"
: > "$ARGS_FILE"

python3 - "$CONFIG" "$EXE" "$ARGS_FILE" "$POINTS_JSON" "$LIMIT" "$FORCE_DEBUG" <<'PY'
import json
import math
import pathlib
import shlex
import sys

config_path = pathlib.Path(sys.argv[1])
exe = sys.argv[2]
args_path = pathlib.Path(sys.argv[3])
points_json_path = pathlib.Path(sys.argv[4])
limit = sys.argv[5]
force_debug = sys.argv[6] == "1"

cfg = json.loads(config_path.read_text())

def ensure_list(x):
    if x is None:
        return []
    if isinstance(x, list):
        return x
    return [x]

def expand_voltage_block(block):
    if not block:
        raise RuntimeError("Missing voltages_V block")
    if "values" in block:
        return list(block["values"])
    start = float(block["start"])
    stop = float(block["stop"])
    step = float(block["step"])
    if step == 0:
        raise RuntimeError("voltages_V.step must be non-zero")
    vals = []
    x = start
    eps = abs(step) * 1.0e-9 + 1.0e-12
    if step > 0:
        while x <= stop + eps:
            vals.append(round(x, 12))
            x += step
    else:
        while x >= stop - eps:
            vals.append(round(x, 12))
            x += step
    return vals

def expand_field_voltage_block(block):
    if not block:
        return [None]
    if "values" in block:
        return list(block["values"])
    start = float(block["start"])
    stop = float(block["stop"])
    step = float(block["step"])
    if step == 0:
        raise RuntimeError("field_voltages_V.step must be non-zero")
    vals = []
    x = start
    eps = abs(step) * 1.0e-9 + 1.0e-12
    if step > 0:
        while x <= stop + eps:
            vals.append(round(x, 12))
            x += step
    else:
        while x >= stop - eps:
            vals.append(round(x, 12))
            x += step
    return vals

def format_tag_value(v):
    if v is None:
        return "na"
    if abs(v - round(v)) < 1e-9:
        s = str(int(round(v)))
    else:
        s = f"{v:.6f}".rstrip("0").rstrip(".")
    return s.replace("-", "m").replace(".", "p")

def bool_json(x, default=False):
    if x is None:
        return default
    return bool(x)

output = cfg.get("output", {})
simulation = cfg.get("simulation", {})
geometry = cfg.get("geometry", {})
gas = cfg.get("gas", {})
scope = cfg.get("scope", {})
visibility = cfg.get("visibility", {})
waveform = cfg.get("waveform", {})
parallel = cfg.get("parallel", {})
readout = cfg.get("readout", {})
metadata = cfg.get("metadata", {})
distances_block = cfg.get("distances_cm", {})
orientations = ensure_list(cfg.get("orientations", []))

if not orientations:
    raise RuntimeError("Config must contain at least one orientation")

if distances_block.get("mode") != "explicit_list":
    raise RuntimeError("Only distances_cm.mode=explicit_list is supported by this submitter")

distances = ensure_list(distances_block.get("values", []))
if not distances:
    raise RuntimeError("No distances defined in distances_cm.values")

sense_voltages = expand_voltage_block(cfg.get("voltages_V"))
field_voltages = expand_field_voltage_block(cfg.get("field_voltages_V"))

geometry_name = geometry["geometry_name"]
outer_radius_cm = geometry["outer_radius_cm"]
half_length_cm = geometry["half_length_cm"]
sensor_radius_cm = geometry["sensor_radius_cm"]

gas_name = gas["gas_name"]
gas_file = gas["gas_file"]

electron_transport_mode = simulation["electron_transport_mode"]
disable_ion_drift = bool_json(simulation.get("disable_ion_drift"), False)
disable_electron_signal = bool_json(simulation.get("disable_electron_signal"), False)
disable_ion_signal = bool_json(simulation.get("disable_ion_signal"), False)
debug_flag = bool_json(simulation.get("debug"), False) or force_debug

termination_ohm = scope["termination_ohm"]
bandwidth_hz = scope["bandwidth_Hz"]
noise_rms_v = scope["noise_rms_V"]
add_noise = bool_json(scope.get("add_noise"), False)

minimum_visible_peak_v = visibility["minimum_visible_peak_V"]
minimum_visible_snr = visibility["minimum_visible_snr"]

t_start_ns = waveform["t_start_ns"]
t_end_ns = waveform["t_end_ns"]
t_step_ns = waveform["t_step_ns"]

output_root = output["output_root"]
write_json = bool_json(output.get("write_json"), True)
write_summary_csv = bool_json(output.get("write_summary_csv"), True)
write_waveform_csv = bool_json(output.get("write_waveform_csv"), True)
append_manifest = bool_json(output.get("append_manifest"), True)

enable_mt = bool_json(parallel.get("enable_multithreading"), False)
n_threads = int(parallel.get("n_threads", 1))
n_events = int(parallel.get("n_events", 1))
chunk_size = int(parallel.get("chunk_size", 8))
average_events = bool_json(parallel.get("average_events"), True)

readout_mode = readout.get("mode", "primary")
primary_readout_wire_label = readout.get("primary_readout_wire_label", "")

points = []

for sense_v in sense_voltages:
    for field_v in field_voltages:
        for dist in distances:
            for orient in orientations:
                orient_name = orient["name"]
                dx = orient["dx"]
                dy = orient["dy"]
                dz = orient["dz"]
                track_length_cm = orient["track_length_cm"]

                x0 = orient.get("x0_reference_cm", 0.0)
                y0 = orient.get("y0_reference_cm", 0.0)
                z0 = orient.get("z0_reference_cm", 0.0)

                distance_axis = orient.get("distance_axis", "y")
                distance_sign = orient.get("distance_sign", 1)

                if distance_axis == "x":
                    x0 = x0 + float(distance_sign) * float(dist)
                elif distance_axis == "y":
                    y0 = y0 + float(distance_sign) * float(dist)
                elif distance_axis == "z":
                    z0 = z0 + float(distance_sign) * float(dist)
                else:
                    raise RuntimeError(f"Unsupported distance_axis: {distance_axis}")

                disable_auto_track_length = bool_json(
                    orient.get("disable_auto_track_length"), False)

                run_tag = (
                    f"{cfg['scan_name']}__{orient_name}"
                    f"__Vs{format_tag_value(float(sense_v))}"
                    f"__Vf{format_tag_value(float(field_v)) if field_v is not None else 'na'}"
                    f"__r{format_tag_value(float(dist))}"
                )

                cmd = [
                    "--exe", exe,
                    "--gas-name", str(gas_name),
                    "--gas-file", str(gas_file),
                    "--geometry-name", str(geometry_name),
                    "--sense-voltage-V", str(sense_v),
                    "--x0-cm", str(x0),
                    "--y0-cm", str(y0),
                    "--z0-cm", str(z0),
                    "--dx", str(dx),
                    "--dy", str(dy),
                    "--dz", str(dz),
                    "--track-length-cm", str(track_length_cm),
                    "--outer-radius-cm", str(outer_radius_cm),
                    "--half-length-cm", str(half_length_cm),
                    "--sensor-radius-cm", str(sensor_radius_cm),
                    "--electron-transport-mode", str(electron_transport_mode),
                    "--termination-ohm", str(termination_ohm),
                    "--bandwidth-Hz", str(bandwidth_hz),
                    "--noise-rms-V", str(noise_rms_v),
                    "--minimum-visible-peak-V", str(minimum_visible_peak_v),
                    "--minimum-visible-snr", str(minimum_visible_snr),
                    "--t-start-ns", str(t_start_ns),
                    "--t-end-ns", str(t_end_ns),
                    "--t-step-ns", str(t_step_ns),
                    "--output-root", str(output_root),
                    "--run-tag", str(run_tag),
                    "--readout-mode", str(readout_mode),
                ]

                if primary_readout_wire_label:
                    cmd += ["--primary-readout-wire-label", str(primary_readout_wire_label)]

                if field_v is not None:
                    cmd += ["--field-voltage-V", str(field_v)]

                cmd += ["--enable-multithreading", "true" if enable_mt else "false"]
                cmd += ["--n-threads", str(n_threads)]
                cmd += ["--n-events", str(n_events)]
                cmd += ["--mt-chunk-size", str(chunk_size)]
                cmd += ["--average-events", "true" if average_events else "false"]

                if disable_auto_track_length:
                    cmd += ["--disable-auto-track-length"]
                if disable_ion_drift:
                    cmd += ["--disable-ion-drift"]
                if disable_electron_signal:
                    cmd += ["--disable-electron-signal"]
                if disable_ion_signal:
                    cmd += ["--disable-ion-signal"]
                if add_noise:
                    cmd += ["--add-noise"]
                if debug_flag:
                    cmd += ["--debug"]
                if not write_json:
                    cmd += ["--no-json"]
                if not write_summary_csv:
                    cmd += ["--no-summary-csv"]
                if not write_waveform_csv:
                    cmd += ["--no-waveform-csv"]
                if not append_manifest:
                    cmd += ["--no-manifest"]

                points.append(cmd)

if limit:
    n = int(limit)
    points = points[:n]

args_lines = [" ".join(shlex.quote(tok) for tok in p) for p in points]
args_path.write_text("\n".join(args_lines) + ("\n" if args_lines else ""))
points_json_path.write_text(json.dumps(points, indent=2))

print(len(points))
print(max((n_threads if enable_mt else 1) for _ in points), file=sys.stderr)
PY

POINT_COUNT="$(python3 - "$POINTS_JSON" <<'PY'
import json, sys
pts = json.load(open(sys.argv[1]))
print(len(pts))
PY
)"

REQUEST_CPUS="$(python3 - "$CONFIG" <<'PY'
import json, sys
cfg = json.load(open(sys.argv[1]))
parallel = cfg.get("parallel", {})
enable = bool(parallel.get("enable_multithreading", False))
threads = int(parallel.get("n_threads", 1))
print(threads if enable else 1)
PY
)"

cat > "$SUBMIT_FILE" <<EOF
universe = vanilla
executable = ${RUN_WRAPPER}
arguments = \$(ARGS)
output = ${LOGDIR}/\$(ClusterId).\$(ProcId).out
error = ${LOGDIR}/\$(ClusterId).\$(ProcId).err
log = ${LOGDIR}/visibility_grid.log
request_memory = ${REQUEST_MEMORY}
request_cpus = ${REQUEST_CPUS}
+JobBatchName = "${BATCH_NAME}"
+JobFlavour = "${JOB_FLAVOUR}"
should_transfer_files = NO
getenv = True
queue ARGS from ${ARGS_FILE}
EOF

echo "[visibility-grid-submit] config      : $CONFIG"
echo "[visibility-grid-submit] args_file   : $ARGS_FILE"
echo "[visibility-grid-submit] points_json : $POINTS_JSON"
echo "[visibility-grid-submit] submit_file : $SUBMIT_FILE"
echo "[visibility-grid-submit] logdir      : $LOGDIR"
echo "[visibility-grid-submit] n_points    : $POINT_COUNT"
echo "[visibility-grid-submit] request_cpus: $REQUEST_CPUS"

condor_submit "$SUBMIT_FILE"