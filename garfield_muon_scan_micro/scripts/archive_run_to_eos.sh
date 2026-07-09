#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Usage:
  bash scripts/archive_run_to_eos.sh <run_name>

Example:
  bash scripts/archive_run_to_eos.sh 2026_04_07_multiwire_refine

What it does:
  - Archives condor_logs/ into:
      /eos/user/c/cglenn/garfield_backups/archives/<run_name>/condor_logs_<run_name>.tar.gz
  - Archives OUT/MT_visibility/ into:
      /eos/user/c/cglenn/garfield_backups/archives/<run_name>/MT_visibility_<run_name>.tar.gz
EOF
}

if [[ $# -ne 1 ]]; then
  usage
  exit 1
fi

RUN_NAME="$1"

ROOT_DIR="$(pwd)"
CONDOR_DIR="${ROOT_DIR}/condor_logs"
MTVIS_DIR="${ROOT_DIR}/OUT/MT_visibility"
EOS_BASE="/eos/user/c/cglenn/garfield_backups/archives/${RUN_NAME}"
TMP_DIR="${ROOT_DIR}/OUT/.archive_tmp_${RUN_NAME}"

CONDOR_TAR="${TMP_DIR}/condor_logs_${RUN_NAME}.tar.gz"
MTVIS_TAR="${TMP_DIR}/MT_visibility_${RUN_NAME}.tar.gz"

echo "[archive] root dir: ${ROOT_DIR}"
echo "[archive] run name: ${RUN_NAME}"
echo "[archive] eos target: ${EOS_BASE}"

if [[ ! -d "${CONDOR_DIR}" ]]; then
  echo "[archive] error: missing directory ${CONDOR_DIR}" >&2
  exit 2
fi

if [[ ! -d "${MTVIS_DIR}" ]]; then
  echo "[archive] error: missing directory ${MTVIS_DIR}" >&2
  exit 3
fi

mkdir -p "${TMP_DIR}"
mkdir -p "${EOS_BASE}"

echo "[archive] creating condor_logs tarball..."
tar -czf "${CONDOR_TAR}" -C "${ROOT_DIR}" condor_logs

echo "[archive] creating MT_visibility tarball..."
tar -czf "${MTVIS_TAR}" -C "${ROOT_DIR}" OUT/MT_visibility

echo "[archive] copying tarballs to EOS..."
cp -v "${CONDOR_TAR}" "${EOS_BASE}/"
cp -v "${MTVIS_TAR}" "${EOS_BASE}/"

echo "[archive] verifying files on EOS..."
ls -lh "${EOS_BASE}"

echo "[archive] done."
echo "[archive] condor logs archive: ${EOS_BASE}/$(basename "${CONDOR_TAR}")"
echo "[archive] MT visibility archive: ${EOS_BASE}/$(basename "${MTVIS_TAR}")"