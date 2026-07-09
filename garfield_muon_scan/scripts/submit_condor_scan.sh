#!/usr/bin/env bash
# FILE: scripts/submit_condor_scan.sh
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CONDOR_DIR="${ROOT_DIR}/condor"
ARGS_FILE="${CONDOR_DIR}/scan_args.txt"
SUBMIT_FILE="${CONDOR_DIR}/garfield_scan.sub"
BUILD_SCRIPT="${ROOT_DIR}/scripts/build.sh"
ARGS_GEN="${ROOT_DIR}/scripts/make_condor_args.py"

mkdir -p "${CONDOR_DIR}/logs" "${CONDOR_DIR}/out" "${CONDOR_DIR}/err"

# Build first so the AFS binary exists and is fresh.
bash "${BUILD_SCRIPT}"

# Generate default args unless user already made one.
python3 "${ARGS_GEN}" --out "${ARGS_FILE}"

echo "[submit] Using args file: ${ARGS_FILE}"
echo "[submit] Submit file: ${SUBMIT_FILE}"

condor_submit "${SUBMIT_FILE}"