// FILE: scripts/run_scan.sh
#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd "${script_dir}/.." && pwd)"

build_dir="${BUILD_DIR:-${repo_root}/build}"
binary_path_default="${build_dir}/garfield_cosmic_scope_scan"
binary_path="${BINARY_PATH:-${binary_path_default}}"
output_root="${OUTPUT_ROOT:-${repo_root}/results}"
build_first=1
plot_after=0
run_tag="${RUN_TAG:-batch_scan}"
jobs="${BUILD_JOBS:-}"
build_type="${BUILD_TYPE:-Release}"

declare -a wire_args=()
declare -a gas_args=()
declare -a extra_args=()

voltage_start="0"
voltage_stop="3000"
voltage_step="50"

print_usage() {
  cat <<'EOF'
Usage:
  scripts/run_scan.sh [options] [-- extra arguments for garfield_cosmic_scope_scan]

Purpose:
  Convenience wrapper to optionally build the repo and then run a batch scan of
  wire preset × gas preset × voltage with deterministic output paths.

Options:
  --build-dir <path>          Build directory. Default: ./build
  --binary <path>             Explicit executable path
  --output-root <path>        Output root directory
  --run-tag <tag>             Run tag passed through to the executable
  --wire <name>               Select wire preset. May be repeated
  --gas <name>                Select gas preset. May be repeated
  --voltage-start <V>         Scan start voltage
  --voltage-stop <V>          Scan stop voltage
  --voltage-step <V>          Scan step voltage
  --build-type <type>         Build type for scripts/build.sh
  --jobs <N>                  Parallel build jobs for scripts/build.sh
  --no-build                  Do not invoke scripts/build.sh first
  --plot                      Run scripts/plot_results.py after the scan
  --help                      Print this help

Everything after a literal '--' is forwarded verbatim to the executable.

Examples:
  scripts/run_scan.sh
  scripts/run_scan.sh --wire 25um_carbon --gas air --gas arco2_75_25
  scripts/run_scan.sh --voltage-start 500 --voltage-stop 2200 --voltage-step 25 --plot
  scripts/run_scan.sh --no-build -- --impact-parameter-cm 0.2 --noise-rms-V 0.001
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --build-dir)
      shift
      [[ $# -gt 0 ]] || { echo "Missing value after --build-dir" >&2; exit 2; }
      build_dir="$1"
      binary_path_default="${build_dir}/garfield_cosmic_scope_scan"
      if [[ -z "${BINARY_PATH:-}" ]]; then
        binary_path="${binary_path_default}"
      fi
      ;;
    --binary)
      shift
      [[ $# -gt 0 ]] || { echo "Missing value after --binary" >&2; exit 2; }
      binary_path="$1"
      ;;
    --output-root)
      shift
      [[ $# -gt 0 ]] || { echo "Missing value after --output-root" >&2; exit 2; }
      output_root="$1"
      ;;
    --run-tag)
      shift
      [[ $# -gt 0 ]] || { echo "Missing value after --run-tag" >&2; exit 2; }
      run_tag="$1"
      ;;
    --wire)
      shift
      [[ $# -gt 0 ]] || { echo "Missing value after --wire" >&2; exit 2; }
      wire_args+=(--wire "$1")
      ;;
    --gas)
      shift
      [[ $# -gt 0 ]] || { echo "Missing value after --gas" >&2; exit 2; }
      gas_args+=(--gas "$1")
      ;;
    --voltage-start)
      shift
      [[ $# -gt 0 ]] || { echo "Missing value after --voltage-start" >&2; exit 2; }
      voltage_start="$1"
      ;;
    --voltage-stop)
      shift
      [[ $# -gt 0 ]] || { echo "Missing value after --voltage-stop" >&2; exit 2; }
      voltage_stop="$1"
      ;;
    --voltage-step)
      shift
      [[ $# -gt 0 ]] || { echo "Missing value after --voltage-step" >&2; exit 2; }
      voltage_step="$1"
      ;;
    --build-type)
      shift
      [[ $# -gt 0 ]] || { echo "Missing value after --build-type" >&2; exit 2; }
      build_type="$1"
      ;;
    --jobs)
      shift
      [[ $# -gt 0 ]] || { echo "Missing value after --jobs" >&2; exit 2; }
      jobs="$1"
      ;;
    --no-build)
      build_first=0
      ;;
    --plot)
      plot_after=1
      ;;
    --help)
      print_usage
      exit 0
      ;;
    --)
      shift
      while [[ $# -gt 0 ]]; do
        extra_args+=("$1")
        shift
      done
      break
      ;;
    *)
      echo "Unknown argument: $1" >&2
      print_usage >&2
      exit 2
      ;;
  esac
  shift
done

if [[ "${build_first}" -eq 1 ]]; then
  build_cmd=("${repo_root}/scripts/build.sh" --build-dir "${build_dir}" --build-type "${build_type}")
  if [[ -n "${jobs}" ]]; then
    build_cmd+=(--jobs "${jobs}")
  fi
  echo "[run] Building executable first..."
  "${build_cmd[@]}"
fi

if [[ ! -x "${binary_path}" ]]; then
  echo "[run] Executable not found or not executable: ${binary_path}" >&2
  echo "[run] Build first with scripts/build.sh or pass --binary <path>." >&2
  exit 1
fi

mkdir -p "${output_root}"

run_cmd=(
  "${binary_path}"
  --output-root "${output_root}"
  --run-tag "${run_tag}"
  --voltage-start "${voltage_start}"
  --voltage-stop "${voltage_stop}"
  --voltage-step "${voltage_step}"
)

if [[ ${#wire_args[@]} -gt 0 ]]; then
  run_cmd+=("${wire_args[@]}")
fi
if [[ ${#gas_args[@]} -gt 0 ]]; then
  run_cmd+=("${gas_args[@]}")
fi
if [[ ${#extra_args[@]} -gt 0 ]]; then
  run_cmd+=("${extra_args[@]}")
fi

echo "[run] Repository root : ${repo_root}"
echo "[run] Build directory : ${build_dir}"
echo "[run] Executable      : ${binary_path}"
echo "[run] Output root     : ${output_root}"
echo "[run] Run tag         : ${run_tag}"
echo "[run] Voltage scan    : ${voltage_start} -> ${voltage_stop} step ${voltage_step}"

if [[ ${#wire_args[@]} -gt 0 ]]; then
  echo "[run] Wire selection  : ${wire_args[*]#--wire }"
else
  echo "[run] Wire selection  : all defaults from executable"
fi
if [[ ${#gas_args[@]} -gt 0 ]]; then
  echo "[run] Gas selection   : ${gas_args[*]#--gas }"
else
  echo "[run] Gas selection   : all defaults from executable"
fi
if [[ ${#extra_args[@]} -gt 0 ]]; then
  echo "[run] Extra args      : ${extra_args[*]}"
fi

echo "[run] Launching scan..."
"${run_cmd[@]}"

manifest_path="${output_root}/manifest.csv"
if [[ -f "${manifest_path}" ]]; then
  echo "[run] Manifest written: ${manifest_path}"
else
  echo "[run] No manifest found at ${manifest_path} (possibly disabled with --no-manifest)."
fi

if [[ "${plot_after}" -eq 1 ]]; then
  plot_script="${repo_root}/scripts/plot_results.py"
  if [[ ! -f "${plot_script}" ]]; then
    echo "[run] Plotting requested, but script not found: ${plot_script}" >&2
    exit 1
  fi
  echo "[run] Running plotting utility..."
  python3 "${plot_script}" --input-root "${output_root}"
fi

echo "[run] Done."