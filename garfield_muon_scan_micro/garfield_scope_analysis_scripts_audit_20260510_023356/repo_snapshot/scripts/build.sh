# FILE: scripts/build.sh
#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd "${script_dir}/.." && pwd)"

build_dir="${BUILD_DIR:-${repo_root}/build}"
build_type="${BUILD_TYPE:-Release}"
generator="${CMAKE_GENERATOR:-}"
cmake_bin="${CMAKE_BIN:-cmake}"
jobs="${BUILD_JOBS:-}"

print_usage() {
  cat <<'EOF'
Usage:
  scripts/build.sh [options]

Options:
  --build-dir <path>      Build directory. Default: ./build
  --build-type <type>     CMake build type. Default: Release
  --generator <name>      CMake generator to use
  --jobs <N>              Parallel build jobs
  --clean                 Remove build directory before configuring
  --verbose               Enable verbose cmake build output
  --help                  Print this help

Environment overrides:
  BUILD_DIR
  BUILD_TYPE
  BUILD_JOBS
  CMAKE_GENERATOR
  CMAKE_BIN
  GARFIELD_HOME
  ROOTSYS

Examples:
  scripts/build.sh
  scripts/build.sh --build-type Debug --jobs 8
  GARFIELD_HOME=/path/to/garfield/install scripts/build.sh
EOF
}

clean_build=0
verbose_build=0

while [[ $# -gt 0 ]]; do
  case "$1" in
    --build-dir)
      shift
      [[ $# -gt 0 ]] || { echo "Missing value after --build-dir" >&2; exit 2; }
      build_dir="$1"
      ;;
    --build-type)
      shift
      [[ $# -gt 0 ]] || { echo "Missing value after --build-type" >&2; exit 2; }
      build_type="$1"
      ;;
    --generator)
      shift
      [[ $# -gt 0 ]] || { echo "Missing value after --generator" >&2; exit 2; }
      generator="$1"
      ;;
    --jobs)
      shift
      [[ $# -gt 0 ]] || { echo "Missing value after --jobs" >&2; exit 2; }
      jobs="$1"
      ;;
    --clean)
      clean_build=1
      ;;
    --verbose)
      verbose_build=1
      ;;
    --help)
      print_usage
      exit 0
      ;;
    *)
      echo "Unknown argument: $1" >&2
      print_usage >&2
      exit 2
      ;;
  esac
  shift
done

if ! command -v "${cmake_bin}" >/dev/null 2>&1; then
  echo "Could not find cmake executable: ${cmake_bin}" >&2
  exit 1
fi

if [[ "${clean_build}" -eq 1 && -d "${build_dir}" ]]; then
  echo "[build] Removing existing build directory: ${build_dir}"
  rm -rf "${build_dir}"
fi

mkdir -p "${build_dir}"

echo "[build] Repository root : ${repo_root}"
echo "[build] Build directory : ${build_dir}"
echo "[build] Build type      : ${build_type}"
if [[ -n "${generator}" ]]; then
  echo "[build] Generator       : ${generator}"
fi
if [[ -n "${GARFIELD_HOME:-}" ]]; then
  echo "[build] GARFIELD_HOME   : ${GARFIELD_HOME}"
fi
if [[ -n "${ROOTSYS:-}" ]]; then
  echo "[build] ROOTSYS         : ${ROOTSYS}"
fi

configure_cmd=(
  "${cmake_bin}"
  -S "${repo_root}"
  -B "${build_dir}"
  -DCMAKE_BUILD_TYPE="${build_type}"
)

if [[ -n "${generator}" ]]; then
  configure_cmd+=(-G "${generator}")
fi

echo "[build] Configuring..."
"${configure_cmd[@]}"

build_cmd=(
  "${cmake_bin}"
  --build "${build_dir}"
  --config "${build_type}"
)

if [[ -n "${jobs}" ]]; then
  build_cmd+=(--parallel "${jobs}")
fi

if [[ "${verbose_build}" -eq 1 ]]; then
  build_cmd+=(--verbose)
fi

echo "[build] Building..."
"${build_cmd[@]}"

binary_path="${build_dir}/garfield_cosmic_scope_scan"
if [[ -x "${binary_path}" ]]; then
  echo "[build] Built executable: ${binary_path}"
else
  echo "[build] Build completed. Executable may be configuration-specific under: ${build_dir}"
fi