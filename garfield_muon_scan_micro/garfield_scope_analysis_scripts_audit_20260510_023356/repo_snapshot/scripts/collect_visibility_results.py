#!/usr/bin/env python3
"""
Collect deterministic visibility scan outputs into normalized analysis tables.

This script:
- reads one or more scan manifest JSONL files produced by scan_visibility_grid.py
- inspects each point record
- locates the expected per-run JSON output from garfield_cosmic_scope_scan
- extracts a normalized subset of metrics
- writes merged CSV and JSONL tables
- writes a missing/failed report for downstream debugging

Design goals
------------
- standard-library only
- robust to partially completed scans
- explicit missing/failed accounting
- stable output columns for downstream plotting

Primary outputs
---------------
1. merged_points.csv
   Flat analysis table for successful points with useful numeric metrics.

2. merged_points.jsonl
   Same content as JSONL for flexible downstream processing.

3. collection_report.json
   Summary counts and missing/failure breakdown.

4. missing_or_failed_points.jsonl
   One record per point that was dry-run, failed, or missing output JSON.

Expected inputs
---------------
Manifest JSONL files written by scripts/scan_visibility_grid.py.

Typical usage
-------------
python scripts/collect_visibility_results.py \
  --manifest OUT/visibility/air/_scan_manifests/visibility_scan_air.jsonl \
  --manifest OUT/visibility/arco2_70_30/_scan_manifests/visibility_scan_arco2_70_30.jsonl \
  --manifest OUT/visibility/arco2_75_25/_scan_manifests/visibility_scan_arco2_75_25.jsonl \
  --output-dir OUT/visibility/collected

Or collect all manifests under one root:

python scripts/collect_visibility_results.py \
  --manifest-glob 'OUT/visibility/**/_scan_manifests/*.jsonl' \
  --output-dir OUT/visibility/collected
"""

from __future__ import annotations

import argparse
import csv
import glob
import json
import math
from pathlib import Path
from typing import Any, Dict, Iterable, List, Sequence


SUCCESS_COLUMNS: List[str] = [
    "scan_name",
    "scan_mode",
    "point_index",
    "n_points_total",
    "status",
    "manifest_return_code",
    "elapsed_s",
    "gas_name",
    "gas_file",
    "geometry_name",
    "orientation_name",
    "voltage_V",
    "distance_cm",
    "sampled_distance_cm",
    "x0_cm",
    "y0_cm",
    "z0_cm",
    "dx",
    "dy",
    "dz",
    "track_length_cm",
    "disable_auto_track_length",
    "event_index",
    "event_seed",
    "run_tag",
    "output_root",
    "json_path",
    "summary_csv_path",
    "waveform_csv_path",
    "summary_status_success",
    "summary_status_message",
    "summary_visibility_visible",
    "summary_visibility_snr",
    "summary_visibility_peak_metric_name",
    "summary_gas_current_peak_A",
    "summary_total_current_peak_A",
    "summary_raw_voltage_peak_V",
    "summary_shaped_voltage_peak_V",
    "summary_noisy_shaped_voltage_peak_V",
    "summary_effective_gain",
    "summary_n_clusters",
    "summary_n_primary_electrons",
    "summary_n_avalanche_electrons",
    "summary_n_avalanche_ions",
    "summary_total_collected_charge_C",
    "summary_track_length_cm",
    "summary_deposited_energy_eV",
    "summary_estimated_created_pairs",
    "summary_wire_surface_field_kV_per_cm",
    "summary_sense_wire_voltage_V",
    "summary_runtime_has_json",
]

PROBLEM_COLUMNS: List[str] = [
    "scan_name",
    "scan_mode",
    "point_index",
    "n_points_total",
    "status",
    "manifest_return_code",
    "elapsed_s",
    "gas_name",
    "geometry_name",
    "orientation_name",
    "voltage_V",
    "distance_cm",
    "sampled_distance_cm",
    "event_index",
    "event_seed",
    "run_tag",
    "output_root",
    "json_path",
    "problem_type",
    "problem_message",
]


def _load_json(path: Path) -> Dict[str, Any]:
    with path.open("r", encoding="utf-8") as f:
        payload = json.load(f)
    if not isinstance(payload, dict):
        raise ValueError(f"Top-level JSON in {path} must be an object.")
    return payload


def _iter_jsonl(path: Path) -> Iterable[Dict[str, Any]]:
    with path.open("r", encoding="utf-8") as f:
        for line_number, line in enumerate(f, start=1):
            line = line.strip()
            if not line:
                continue
            try:
                payload = json.loads(line)
            except json.JSONDecodeError as exc:
                raise ValueError(
                    f"Failed to parse JSONL line {line_number} in {path}: {exc}"
                ) from exc
            if not isinstance(payload, dict):
                raise ValueError(
                    f"JSONL line {line_number} in {path} must be an object."
                )
            yield payload


def _sanitize_float(value: Any) -> float | None:
    if value is None:
        return None
    if isinstance(value, bool):
        return None
    if isinstance(value, (int, float)):
        v = float(value)
        if math.isfinite(v):
            return v
        return None
    return None


def _sanitize_bool(value: Any) -> bool | None:
    if isinstance(value, bool):
        return value
    return None


def _sanitize_str(value: Any) -> str | None:
    if value is None:
        return None
    if isinstance(value, str):
        return value
    return str(value)


def _expected_output_paths_from_manifest(record: Dict[str, Any]) -> Dict[str, str]:
    output_root = Path(_sanitize_str(record.get("output_root")) or "")
    geometry_name = _sanitize_str(record.get("geometry_name")) or ""
    gas_name = _sanitize_str(record.get("gas_name")) or ""
    voltage_v = _sanitize_float(record.get("voltage_V"))

    expected = record.get("expected_outputs", {})
    paths = {
        "json": "",
        "summary_csv": "",
        "waveform_csv": "",
    }
    if isinstance(expected, dict):
        paths["json"] = _sanitize_str(expected.get("json")) or ""
        paths["summary_csv"] = _sanitize_str(expected.get("summary_csv")) or ""
        paths["waveform_csv"] = _sanitize_str(expected.get("waveform_csv")) or ""

    def _exists(p: str) -> bool:
        return bool(p) and Path(p).exists()

    if _exists(paths["json"]) or _exists(paths["summary_csv"]) or _exists(paths["waveform_csv"]):
        return paths

    if output_root and geometry_name and gas_name and voltage_v is not None:
        voltage_tag = f"voltage_{int(round(voltage_v)):04d}V"
        base = output_root / geometry_name / gas_name / voltage_tag

        alt_json = base.with_suffix(".json")
        alt_summary = base.with_suffix(".csv")
        alt_waveform = output_root / geometry_name / gas_name / f"{voltage_tag}_waveform.csv"

        if alt_json.exists():
            paths["json"] = str(alt_json)
        if alt_summary.exists():
            paths["summary_csv"] = str(alt_summary)
        if alt_waveform.exists():
            paths["waveform_csv"] = str(alt_waveform)

    return paths


def _get_nested(mapping: Dict[str, Any], path: Sequence[str], default: Any = None) -> Any:
    current: Any = mapping
    for key in path:
        if not isinstance(current, dict):
            return default
        if key not in current:
            return default
        current = current[key]
    return current


def _extract_metric_peak(metric_payload: Any) -> float | None:
    if not isinstance(metric_payload, dict):
        return None
    for key in (
        "absolute_peak_value",
        "peak_value",
        "max_value",
        "maximum",
        "peak",
    ):
        if key in metric_payload:
            return _sanitize_float(metric_payload.get(key))
    return None


def _extract_visibility_peak_metric_name(summary: Dict[str, Any]) -> str | None:
    visibility = summary.get("visibility")
    if not isinstance(visibility, dict):
        return None
    for key in (
        "classification_metric",
        "metric_name",
        "visibility_metric_name",
        "peak_metric_name",
    ):
        value = visibility.get(key)
        if value is not None:
            return _sanitize_str(value)
    return None


def _manifest_distance_cm(manifest_record: Dict[str, Any]) -> float | None:
    distance = manifest_record.get("distance_cm")
    if distance is not None:
        return _sanitize_float(distance)
    return _sanitize_float(manifest_record.get("sampled_distance_cm"))


def _flatten_success_record(
    manifest_record: Dict[str, Any],
    summary: Dict[str, Any],
    expected_paths: Dict[str, str],
) -> Dict[str, Any]:
    row: Dict[str, Any] = {
        "scan_name": _sanitize_str(manifest_record.get("scan_name")),
        "scan_mode": _sanitize_str(manifest_record.get("scan_mode")) or "grid",
        "point_index": manifest_record.get("point_index"),
        "n_points_total": manifest_record.get("n_points_total"),
        "status": _sanitize_str(manifest_record.get("status")),
        "manifest_return_code": manifest_record.get("return_code"),
        "elapsed_s": _sanitize_float(manifest_record.get("elapsed_s")),
        "gas_name": _sanitize_str(manifest_record.get("gas_name")),
        "gas_file": _sanitize_str(manifest_record.get("gas_file")),
        "geometry_name": _sanitize_str(manifest_record.get("geometry_name")),
        "orientation_name": _sanitize_str(manifest_record.get("orientation_name")),
        "voltage_V": _sanitize_float(manifest_record.get("voltage_V")),
        "distance_cm": _manifest_distance_cm(manifest_record),
        "sampled_distance_cm": _sanitize_float(manifest_record.get("sampled_distance_cm")),
        "x0_cm": _sanitize_float(manifest_record.get("x0_cm")),
        "y0_cm": _sanitize_float(manifest_record.get("y0_cm")),
        "z0_cm": _sanitize_float(manifest_record.get("z0_cm")),
        "dx": _sanitize_float(manifest_record.get("dx")),
        "dy": _sanitize_float(manifest_record.get("dy")),
        "dz": _sanitize_float(manifest_record.get("dz")),
        "track_length_cm": _sanitize_float(manifest_record.get("track_length_cm")),
        "disable_auto_track_length": _sanitize_bool(
            manifest_record.get("disable_auto_track_length")
        ),
        "event_index": manifest_record.get("event_index"),
        "event_seed": manifest_record.get("event_seed"),
        "run_tag": _sanitize_str(manifest_record.get("run_tag")),
        "output_root": _sanitize_str(manifest_record.get("output_root")),
        "json_path": expected_paths["json"],
        "summary_csv_path": expected_paths["summary_csv"],
        "waveform_csv_path": expected_paths["waveform_csv"],
        "summary_status_success": _sanitize_bool(
            _get_nested(summary, ["status", "success"])
        ),
        "summary_status_message": _sanitize_str(
            _get_nested(summary, ["status", "message"])
        ),
        "summary_visibility_visible": _sanitize_bool(
            _get_nested(summary, ["visibility", "visible"])
        ),
        "summary_visibility_snr": _sanitize_float(
            _get_nested(summary, ["visibility", "snr"])
        ),
        "summary_visibility_peak_metric_name": _extract_visibility_peak_metric_name(summary),
        "summary_gas_current_peak_A": _extract_metric_peak(summary.get("gas_current_metrics")),
        "summary_total_current_peak_A": _extract_metric_peak(summary.get("total_current_metrics")),
        "summary_raw_voltage_peak_V": _extract_metric_peak(summary.get("raw_voltage_metrics")),
        "summary_shaped_voltage_peak_V": _extract_metric_peak(summary.get("shaped_voltage_metrics")),
        "summary_noisy_shaped_voltage_peak_V": _extract_metric_peak(
            summary.get("noisy_shaped_voltage_metrics")
        ),
        "summary_effective_gain": _sanitize_float(
            _get_nested(summary, ["avalanche", "effective_gain"])
        ),
        "summary_n_clusters": _get_nested(summary, ["ionization", "n_clusters"]),
        "summary_n_primary_electrons": _get_nested(
            summary, ["ionization", "n_primary_electrons"]
        ),
        "summary_n_avalanche_electrons": _get_nested(
            summary, ["avalanche", "n_avalanche_electrons"]
        ),
        "summary_n_avalanche_ions": _get_nested(
            summary, ["avalanche", "n_avalanche_ions"]
        ),
        "summary_total_collected_charge_C": _sanitize_float(
            _get_nested(summary, ["avalanche", "total_collected_charge_C"])
        ),
        "summary_track_length_cm": _sanitize_float(
            _get_nested(summary, ["ionization", "track_length_cm"])
        ),
        "summary_deposited_energy_eV": _sanitize_float(
            _get_nested(summary, ["ionization", "deposited_energy_eV"])
        ),
        "summary_estimated_created_pairs": _sanitize_float(
            _get_nested(summary, ["ionization", "estimated_created_pairs"])
        ),
        "summary_wire_surface_field_kV_per_cm": _sanitize_float(
            _get_nested(summary, ["derived", "wire_surface_field_kV_per_cm"])
        ),
        "summary_sense_wire_voltage_V": _sanitize_float(
            _get_nested(summary, ["derived", "sense_wire_voltage_V"])
        ),
        "summary_runtime_has_json": True,
    }

    return row


def _flatten_problem_record(
    manifest_record: Dict[str, Any],
    expected_paths: Dict[str, str],
    problem_type: str,
    problem_message: str,
) -> Dict[str, Any]:
    return {
        "scan_name": _sanitize_str(manifest_record.get("scan_name")),
        "scan_mode": _sanitize_str(manifest_record.get("scan_mode")) or "grid",
        "point_index": manifest_record.get("point_index"),
        "n_points_total": manifest_record.get("n_points_total"),
        "status": _sanitize_str(manifest_record.get("status")),
        "manifest_return_code": manifest_record.get("return_code"),
        "elapsed_s": _sanitize_float(manifest_record.get("elapsed_s")),
        "gas_name": _sanitize_str(manifest_record.get("gas_name")),
        "geometry_name": _sanitize_str(manifest_record.get("geometry_name")),
        "orientation_name": _sanitize_str(manifest_record.get("orientation_name")),
        "voltage_V": _sanitize_float(manifest_record.get("voltage_V")),
        "distance_cm": _manifest_distance_cm(manifest_record),
        "sampled_distance_cm": _sanitize_float(manifest_record.get("sampled_distance_cm")),
        "event_index": manifest_record.get("event_index"),
        "event_seed": manifest_record.get("event_seed"),
        "run_tag": _sanitize_str(manifest_record.get("run_tag")),
        "output_root": _sanitize_str(manifest_record.get("output_root")),
        "json_path": expected_paths["json"],
        "problem_type": problem_type,
        "problem_message": problem_message,
    }


def _write_csv(path: Path, rows: Sequence[Dict[str, Any]], fieldnames: Sequence[str]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(fieldnames), extrasaction="ignore")
        writer.writeheader()
        for row in rows:
            writer.writerow(row)


def _write_jsonl(path: Path, rows: Sequence[Dict[str, Any]]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8") as f:
        for row in rows:
            f.write(json.dumps(row, sort_keys=True) + "\n")


def _discover_manifest_paths(manifest_paths: List[Path], manifest_globs: List[str]) -> List[Path]:
    discovered: List[Path] = []
    for path in manifest_paths:
        if not path.exists():
            raise FileNotFoundError(f"Manifest not found: {path}")
        discovered.append(path.resolve())

    for pattern in manifest_globs:
        matches = sorted(Path(match).resolve() for match in glob.glob(pattern, recursive=True))
        discovered.extend(matches)

    unique: List[Path] = []
    seen = set()
    for path in discovered:
        if path in seen:
            continue
        seen.add(path)
        unique.append(path)

    if not unique:
        raise RuntimeError("No manifest files were provided or discovered.")

    return unique


def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Collect deterministic visibility scan outputs into merged tables."
    )
    parser.add_argument(
        "--manifest",
        action="append",
        type=Path,
        default=[],
        help="Path to one manifest JSONL file. May be repeated.",
    )
    parser.add_argument(
        "--manifest-glob",
        action="append",
        default=[],
        help="Glob pattern for manifest JSONL files. May be repeated.",
    )
    parser.add_argument(
        "--output-dir",
        required=True,
        type=Path,
        help="Directory where collected outputs will be written.",
    )
    parser.add_argument(
        "--strict",
        action="store_true",
        help="Fail if any manifest record references a missing or unreadable summary JSON.",
    )
    return parser


def main(argv: Sequence[str] | None = None) -> int:
    parser = build_arg_parser()
    args = parser.parse_args(argv)

    manifest_paths = _discover_manifest_paths(args.manifest, args.manifest_glob)
    output_dir = args.output_dir.resolve()
    output_dir.mkdir(parents=True, exist_ok=True)

    success_rows: List[Dict[str, Any]] = []
    problem_rows: List[Dict[str, Any]] = []

    total_manifest_records = 0
    dry_run_records = 0
    failed_manifest_records = 0
    missing_json_records = 0
    invalid_json_records = 0
    successful_json_records = 0

    for manifest_path in manifest_paths:
        for manifest_record in _iter_jsonl(manifest_path):
            total_manifest_records += 1
            expected_paths = _expected_output_paths_from_manifest(manifest_record)
            status = _sanitize_str(manifest_record.get("status")) or ""

            if status == "dry_run":
                dry_run_records += 1
                problem_rows.append(
                    _flatten_problem_record(
                        manifest_record,
                        expected_paths,
                        problem_type="dry_run",
                        problem_message="Point was not executed; manifest status is dry_run.",
                    )
                )
                continue

            return_code = manifest_record.get("return_code")
            if return_code not in (0, None):
                failed_manifest_records += 1
                problem_rows.append(
                    _flatten_problem_record(
                        manifest_record,
                        expected_paths,
                        problem_type="manifest_failed",
                        problem_message=f"Manifest return_code={return_code}.",
                    )
                )
                if args.strict:
                    parser.error(
                        f"Strict mode: manifest failure encountered for run_tag="
                        f"{manifest_record.get('run_tag')}"
                    )
                continue

            json_path_str = expected_paths["json"]
            json_path = Path(json_path_str) if json_path_str else None
            if json_path is None or not json_path.exists():
                missing_json_records += 1
                problem_rows.append(
                    _flatten_problem_record(
                        manifest_record,
                        expected_paths,
                        problem_type="missing_json",
                        problem_message="Expected summary JSON file was not found.",
                    )
                )
                if args.strict:
                    parser.error(
                        f"Strict mode: missing JSON output for run_tag="
                        f"{manifest_record.get('run_tag')}"
                    )
                continue

            try:
                summary = _load_json(json_path)
            except Exception as exc:  # noqa: BLE001
                invalid_json_records += 1
                problem_rows.append(
                    _flatten_problem_record(
                        manifest_record,
                        expected_paths,
                        problem_type="invalid_json",
                        problem_message=f"Failed to parse summary JSON: {exc}",
                    )
                )
                if args.strict:
                    raise
                continue

            success_rows.append(
                _flatten_success_record(manifest_record, summary, expected_paths)
            )
            successful_json_records += 1

    merged_csv_path = output_dir / "merged_points.csv"
    merged_jsonl_path = output_dir / "merged_points.jsonl"
    problems_jsonl_path = output_dir / "missing_or_failed_points.jsonl"
    report_json_path = output_dir / "collection_report.json"

    _write_csv(merged_csv_path, success_rows, SUCCESS_COLUMNS)
    _write_jsonl(merged_jsonl_path, success_rows)
    _write_jsonl(problems_jsonl_path, problem_rows)

    report = {
        "manifests": [str(path) for path in manifest_paths],
        "n_manifest_files": len(manifest_paths),
        "n_manifest_records": total_manifest_records,
        "n_successful_json_records": successful_json_records,
        "n_problem_records": len(problem_rows),
        "n_dry_run_records": dry_run_records,
        "n_failed_manifest_records": failed_manifest_records,
        "n_missing_json_records": missing_json_records,
        "n_invalid_json_records": invalid_json_records,
        "outputs": {
            "merged_csv": str(merged_csv_path),
            "merged_jsonl": str(merged_jsonl_path),
            "problems_jsonl": str(problems_jsonl_path),
            "report_json": str(report_json_path),
        },
    }

    report_json_path.write_text(json.dumps(report, indent=2, sort_keys=True), encoding="utf-8")

    print(f"[collect] manifests={len(manifest_paths)}")
    print(f"[collect] manifest_records={total_manifest_records}")
    print(f"[collect] successful_json_records={successful_json_records}")
    print(f"[collect] problem_records={len(problem_rows)}")
    print(f"[collect] merged_csv={merged_csv_path}")
    print(f"[collect] merged_jsonl={merged_jsonl_path}")
    print(f"[collect] problems_jsonl={problems_jsonl_path}")
    print(f"[collect] report_json={report_json_path}")

    if args.strict and problem_rows:
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())