#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import glob
import json
from collections import defaultdict
from pathlib import Path
from typing import Any


def parse_float(value: str | None) -> float | None:
    if value is None or value == "":
        return None
    try:
        return float(value)
    except ValueError:
        return None


def parse_int(value: str | None) -> int | None:
    if value is None or value == "":
        return None
    try:
        return int(value)
    except ValueError:
        return None


def parse_boolish(value: str | None) -> int | None:
    if value is None or value == "":
        return None
    s = str(value).strip().lower()
    if s in {"1", "true", "yes", "y"}:
        return 1
    if s in {"0", "false", "no", "n"}:
        return 0
    try:
        return 1 if int(float(s)) != 0 else 0
    except Exception:
        return None


def discover_manifest_paths(patterns: list[str]) -> list[Path]:
    paths: list[Path] = []
    for pattern in patterns:
        for p in glob.glob(pattern, recursive=True):
            path = Path(p)
            if path.is_file():
                paths.append(path.resolve())
    return sorted(set(paths))


def _token_to_float(token: str) -> float | None:
    t = token.strip()
    if not t:
        return None
    if t.startswith("m"):
        t = "-" + t[1:]
    t = t.replace("p", ".")
    try:
        return float(t)
    except Exception:
        return None


def _float_key(value: Any) -> float | None:
    if value is None:
        return None
    try:
        return round(float(value), 12)
    except Exception:
        return None


def _sort_float_key(value: Any) -> tuple[int, float]:
    fv = _float_key(value)
    if fv is None:
        return (0, 0.0)
    return (1, fv)


def _derive_orientation_from_run_dir(run_dir_name: str) -> str:
    name = (run_dir_name or "").strip()
    if not name:
        return ""
    if "__transverse_crossing__" in name:
        return "transverse_crossing"
    if "__parallel_to_wire__" in name:
        return "parallel_to_wire"
    if "transverse_crossing" in name:
        return "transverse_crossing"
    if "parallel_to_wire" in name:
        return "parallel_to_wire"
    return ""


def _derive_base_geometry_family(name: str) -> str:
    text = (name or "").strip()
    if not text:
        return ""

    suffixes = [
        "_25um_carbon_sense",
        "_20um_tungsten_0p3um_gold_sense",
        "_7p7um_carbon_0p3um_nickel_sense",
    ]
    for suffix in suffixes:
        if text.endswith(suffix):
            return text[: -len(suffix)]

    return text


def _looks_like_orientation(name: str) -> bool:
    text = (name or "").strip()
    return text in {"transverse_crossing", "parallel_to_wire"}


def derive_context_from_path(path: Path) -> dict[str, Any]:
    parts = path.parts
    run_dir_name = path.parent.name
    out: dict[str, Any] = {
        "transport_mode_family": "",
        "batch_prefix_from_path": "",
        "path_family": "",
        "wire_family_from_path": "",
        "gas_family": "",
        "gas_name_from_path": "",
        "orientation_name": "",
        "run_dir_name": run_dir_name,
    }

    idx = None
    if "visibility_micro" in parts:
        idx = parts.index("visibility_micro")
        out["transport_mode_family"] = "micro"
    elif "MT_visibility" in parts:
        idx = parts.index("MT_visibility")
        out["transport_mode_family"] = "macro"
    elif "visibility" in parts:
        idx = parts.index("visibility")
        out["transport_mode_family"] = "macro"

    if idx is None:
        out["orientation_name"] = _derive_orientation_from_run_dir(run_dir_name)
        return out

    tail = list(parts[idx + 1 :])

    # Supported layouts:
    # old:
    #   [family, gas_family, gas_name, orientation, run_tag, manifest.csv]
    #
    # batch-prefix aware:
    #   [batch_prefix, family, gas_family, gas_name, orientation, run_tag, manifest.csv]
    #
    # If tail[4] is an orientation, treat tail[0] as batch prefix.
    offset = 0
    if len(tail) >= 5 and _looks_like_orientation(tail[4]):
        out["batch_prefix_from_path"] = tail[0]
        offset = 1

    if len(tail) > offset + 0:
        out["path_family"] = tail[offset + 0]
        out["wire_family_from_path"] = tail[offset + 0]
    if len(tail) > offset + 1:
        out["gas_family"] = tail[offset + 1]
    if len(tail) > offset + 2:
        out["gas_name_from_path"] = tail[offset + 2]
    if len(tail) > offset + 3:
        out["orientation_name"] = tail[offset + 3]

    if not out["orientation_name"]:
        out["orientation_name"] = _derive_orientation_from_run_dir(run_dir_name)

    return out


def derive_fields_from_run_dir(run_dir_name: str) -> dict[str, Any]:
    out: dict[str, Any] = {
        "distance_cm": None,
        "sense_voltage_from_run_dir_V": None,
        "field_voltage_from_run_dir_V": None,
        "voltage_from_run_dir_V": None,
    }

    if not run_dir_name:
        return out

    parts = [p for p in run_dir_name.split("__") if p]

    for part in parts:
        if part.startswith("Vs"):
            value = _token_to_float(part[2:])
            out["sense_voltage_from_run_dir_V"] = value
            out["voltage_from_run_dir_V"] = value
        elif part.startswith("Vf"):
            out["field_voltage_from_run_dir_V"] = _token_to_float(part[2:])
        elif part.startswith("V") and len(part) > 1 and out["sense_voltage_from_run_dir_V"] is None:
            value = _token_to_float(part[1:])
            out["sense_voltage_from_run_dir_V"] = value
            out["voltage_from_run_dir_V"] = value
        elif part.startswith("r") and len(part) > 1:
            out["distance_cm"] = _token_to_float(part[1:])

    return out


def normalize_row(row: dict[str, str], manifest_path: Path) -> dict[str, Any]:
    ctx = derive_context_from_path(manifest_path)
    run_ctx = derive_fields_from_run_dir(str(ctx.get("run_dir_name", "")))

    normalized: dict[str, Any] = dict(row)
    normalized["manifest_path"] = str(manifest_path)
    normalized.update(ctx)
    normalized.update(run_ctx)

    gas_name = (row.get("gas_name") or "").strip()
    if not gas_name:
        gas_name = str(ctx.get("gas_name_from_path", "")).strip()
    normalized["gas_name"] = gas_name

    path_family = str(ctx.get("path_family", "")).strip()

    wire_family = (row.get("wire_family") or "").strip()
    if not wire_family:
        wire_family = str(ctx.get("wire_family_from_path", "")).strip()
    normalized["wire_family"] = wire_family

    geometry_name = (row.get("geometry_name") or "").strip()
    normalized["geometry_name"] = geometry_name

    base_from_path = _derive_base_geometry_family(path_family)
    base_from_wire = _derive_base_geometry_family(wire_family)
    base_from_name = _derive_base_geometry_family(geometry_name)

    geometry_group = base_from_path or base_from_wire or base_from_name
    normalized["geometry_group"] = geometry_group
    normalized["geometry_family"] = geometry_group

    high_voltage_v = parse_float(row.get("high_voltage_V"))
    sense_voltage_v = (
        parse_float(row.get("sense_voltage_V"))
        if row.get("sense_voltage_V") not in (None, "")
        else None
    )
    if sense_voltage_v is None:
        sense_voltage_v = high_voltage_v
    if sense_voltage_v is None:
        sense_voltage_v = run_ctx.get("sense_voltage_from_run_dir_V")
    if sense_voltage_v is None:
        sense_voltage_v = parse_float(row.get("voltage_V"))

    field_voltage_v = (
        parse_float(row.get("field_voltage_V"))
        if row.get("field_voltage_V") not in (None, "")
        else None
    )
    if field_voltage_v is None:
        field_voltage_v = run_ctx.get("field_voltage_from_run_dir_V")

    normalized["sense_voltage_V"] = sense_voltage_v
    normalized["field_voltage_V"] = field_voltage_v
    normalized["high_voltage_V"] = high_voltage_v if high_voltage_v is not None else sense_voltage_v
    normalized["voltage_V"] = sense_voltage_v

    row_distance = parse_float(row.get("distance_cm"))
    if row_distance is not None:
        normalized["distance_cm"] = row_distance

    normalized["sense_wire_name"] = (row.get("sense_wire_name") or "").strip()
    normalized["sense_wire_preset_name"] = (row.get("sense_wire_preset_name") or "").strip()
    normalized["field_wire_preset_name"] = (row.get("field_wire_preset_name") or "").strip()
    normalized["electron_transport_mode"] = (row.get("electron_transport_mode") or "").strip()

    normalized["n_wires_total"] = parse_int(row.get("n_wires_total"))
    normalized["n_sense_wires"] = parse_int(row.get("n_sense_wires"))
    normalized["n_field_wires"] = parse_int(row.get("n_field_wires"))

    normalized["parallel_enable_multithreading"] = parse_boolish(row.get("parallel_enable_multithreading"))
    normalized["parallel_n_threads"] = parse_int(row.get("parallel_n_threads"))
    normalized["parallel_n_events"] = parse_int(row.get("parallel_n_events"))
    normalized["parallel_chunk_size"] = parse_int(row.get("parallel_chunk_size"))
    normalized["parallel_average_events"] = parse_boolish(row.get("parallel_average_events"))

    normalized["wire_surface_field_kV_per_cm"] = parse_float(
        row.get("wire_surface_field_kV_per_cm")
    )
    normalized["surface_field_kV_per_cm"] = normalized["wire_surface_field_kV_per_cm"]

    normalized["n_clusters"] = parse_int(row.get("n_clusters"))
    normalized["n_primary_electrons"] = parse_int(row.get("n_primary_electrons"))
    normalized["n_avalanche_electrons"] = parse_int(row.get("n_avalanche_electrons"))
    normalized["n_avalanche_ions"] = parse_int(row.get("n_avalanche_ions"))

    normalized["effective_gain"] = parse_float(row.get("effective_gain"))
    normalized["gain"] = normalized["effective_gain"]

    normalized["created_charge_C"] = parse_float(row.get("created_charge_C"))
    normalized["collected_charge_C"] = parse_float(row.get("collected_charge_C"))
    normalized["created_charge_fC"] = (
        None
        if normalized["created_charge_C"] is None
        else normalized["created_charge_C"] * 1.0e15
    )
    normalized["collected_charge_fC"] = (
        None
        if normalized["collected_charge_C"] is None
        else normalized["collected_charge_C"] * 1.0e15
    )

    normalized["raw_peak_V"] = parse_float(row.get("raw_peak_V"))
    normalized["shaped_peak_V"] = parse_float(row.get("shaped_peak_V"))
    normalized["noisy_shaped_peak_V"] = parse_float(row.get("noisy_shaped_peak_V"))

    normalized["raw_peak_mV"] = (
        None if normalized["raw_peak_V"] is None else normalized["raw_peak_V"] * 1.0e3
    )
    normalized["shaped_peak_mV"] = (
        None
        if normalized["shaped_peak_V"] is None
        else normalized["shaped_peak_V"] * 1.0e3
    )
    normalized["noisy_shaped_peak_mV"] = (
        None
        if normalized["noisy_shaped_peak_V"] is None
        else normalized["noisy_shaped_peak_V"] * 1.0e3
    )

    normalized["shaped_fwhm_ns"] = parse_float(row.get("shaped_fwhm_ns"))
    normalized["noisy_shaped_fwhm_ns"] = parse_float(row.get("noisy_shaped_fwhm_ns"))
    normalized["scope_noise_rms_V"] = parse_float(row.get("scope_noise_rms_V"))
    normalized["scope_noise_rms_mV"] = (
        None
        if normalized["scope_noise_rms_V"] is None
        else normalized["scope_noise_rms_V"] * 1.0e3
    )
    normalized["scope_snr"] = parse_float(row.get("scope_snr"))
    normalized["visible"] = parse_boolish(row.get("visible"))
    normalized["success"] = parse_boolish(row.get("success"))

    # New final-schema event aggregate fields.
    normalized["event_aggregates_available"] = parse_boolish(row.get("event_aggregates_available"))
    normalized["event_n_total"] = parse_int(row.get("event_n_total"))
    normalized["event_n_visible"] = parse_int(row.get("event_n_visible"))
    normalized["event_visible_fraction"] = parse_float(row.get("event_visible_fraction"))

    normalized["event_peak_mean_V"] = parse_float(row.get("event_peak_mean_V"))
    normalized["event_peak_median_V"] = parse_float(row.get("event_peak_median_V"))
    normalized["event_peak_stddev_V"] = parse_float(row.get("event_peak_stddev_V"))
    normalized["event_peak_min_V"] = parse_float(row.get("event_peak_min_V"))
    normalized["event_peak_p10_V"] = parse_float(row.get("event_peak_p10_V"))
    normalized["event_peak_p25_V"] = parse_float(row.get("event_peak_p25_V"))
    normalized["event_peak_p75_V"] = parse_float(row.get("event_peak_p75_V"))
    normalized["event_peak_p90_V"] = parse_float(row.get("event_peak_p90_V"))
    normalized["event_peak_max_V"] = parse_float(row.get("event_peak_max_V"))

    normalized["event_peak_mean_mV"] = (
        None if normalized["event_peak_mean_V"] is None else normalized["event_peak_mean_V"] * 1.0e3
    )
    normalized["event_peak_median_mV"] = (
        None if normalized["event_peak_median_V"] is None else normalized["event_peak_median_V"] * 1.0e3
    )
    normalized["event_peak_p75_mV"] = (
        None if normalized["event_peak_p75_V"] is None else normalized["event_peak_p75_V"] * 1.0e3
    )
    normalized["event_peak_p90_mV"] = (
        None if normalized["event_peak_p90_V"] is None else normalized["event_peak_p90_V"] * 1.0e3
    )
    normalized["event_peak_max_mV"] = (
        None if normalized["event_peak_max_V"] is None else normalized["event_peak_max_V"] * 1.0e3
    )

    normalized["event_snr_mean"] = parse_float(row.get("event_snr_mean"))
    normalized["event_snr_median"] = parse_float(row.get("event_snr_median"))
    normalized["event_snr_stddev"] = parse_float(row.get("event_snr_stddev"))
    normalized["event_snr_min"] = parse_float(row.get("event_snr_min"))
    normalized["event_snr_p10"] = parse_float(row.get("event_snr_p10"))
    normalized["event_snr_p25"] = parse_float(row.get("event_snr_p25"))
    normalized["event_snr_p75"] = parse_float(row.get("event_snr_p75"))
    normalized["event_snr_p90"] = parse_float(row.get("event_snr_p90"))
    normalized["event_snr_max"] = parse_float(row.get("event_snr_max"))

    normalized["event_gain_mean"] = parse_float(row.get("event_gain_mean"))
    normalized["event_gain_median"] = parse_float(row.get("event_gain_median"))
    normalized["event_gain_stddev"] = parse_float(row.get("event_gain_stddev"))
    normalized["event_gain_min"] = parse_float(row.get("event_gain_min"))
    normalized["event_gain_p10"] = parse_float(row.get("event_gain_p10"))
    normalized["event_gain_p25"] = parse_float(row.get("event_gain_p25"))
    normalized["event_gain_p75"] = parse_float(row.get("event_gain_p75"))
    normalized["event_gain_p90"] = parse_float(row.get("event_gain_p90"))
    normalized["event_gain_max"] = parse_float(row.get("event_gain_max"))

    normalized["event_collected_charge_mean_C"] = parse_float(row.get("event_collected_charge_mean_C"))
    normalized["event_collected_charge_median_C"] = parse_float(row.get("event_collected_charge_median_C"))
    normalized["event_collected_charge_stddev_C"] = parse_float(row.get("event_collected_charge_stddev_C"))
    normalized["event_collected_charge_min_C"] = parse_float(row.get("event_collected_charge_min_C"))
    normalized["event_collected_charge_p10_C"] = parse_float(row.get("event_collected_charge_p10_C"))
    normalized["event_collected_charge_p25_C"] = parse_float(row.get("event_collected_charge_p25_C"))
    normalized["event_collected_charge_p75_C"] = parse_float(row.get("event_collected_charge_p75_C"))
    normalized["event_collected_charge_p90_C"] = parse_float(row.get("event_collected_charge_p90_C"))
    normalized["event_collected_charge_max_C"] = parse_float(row.get("event_collected_charge_max_C"))

    normalized["event_collected_charge_mean_fC"] = (
        None
        if normalized["event_collected_charge_mean_C"] is None
        else normalized["event_collected_charge_mean_C"] * 1.0e15
    )
    normalized["event_collected_charge_median_fC"] = (
        None
        if normalized["event_collected_charge_median_C"] is None
        else normalized["event_collected_charge_median_C"] * 1.0e15
    )
    normalized["event_collected_charge_p75_fC"] = (
        None
        if normalized["event_collected_charge_p75_C"] is None
        else normalized["event_collected_charge_p75_C"] * 1.0e15
    )
    normalized["event_collected_charge_p90_fC"] = (
        None
        if normalized["event_collected_charge_p90_C"] is None
        else normalized["event_collected_charge_p90_C"] * 1.0e15
    )

    # New observable-mode semantics.
    normalized["waveform_metrics_from_saved_waveform"] = parse_boolish(
        row.get("waveform_metrics_from_saved_waveform")
    )
    normalized["event_distribution_metrics_available"] = parse_boolish(
        row.get("event_distribution_metrics_available")
    )
    normalized["legacy_fields_replaced_by_event_aggregates"] = parse_boolish(
        row.get("legacy_fields_replaced_by_event_aggregates")
    )
    normalized["summary_observable_mode"] = (row.get("summary_observable_mode") or "").strip()

    normalized["json_path"] = (row.get("json_path") or "").strip()
    normalized["waveform_csv_path"] = (row.get("waveform_csv_path") or "").strip()
    normalized["event_stats_csv_path"] = (row.get("event_stats_csv_path") or "").strip()

    # Legacy compatibility aliases.
    normalized["summary_effective_gain"] = normalized["effective_gain"]
    normalized["summary_n_primary_electrons"] = normalized["n_primary_electrons"]
    normalized["summary_n_avalanche_electrons"] = normalized["n_avalanche_electrons"]
    normalized["summary_raw_voltage_peak_V"] = normalized["raw_peak_V"]
    normalized["summary_shaped_voltage_peak_V"] = normalized["shaped_peak_V"]
    normalized["summary_noisy_shaped_voltage_peak_V"] = normalized["noisy_shaped_peak_V"]
    normalized["summary_visibility_snr"] = normalized["scope_snr"]
    normalized["summary_visibility_visible"] = normalized["visible"]

    # New convenience aliases for plotting / analysis.
    normalized["summary_waveform_noisy_shaped_peak_V"] = normalized["noisy_shaped_peak_V"]
    normalized["summary_waveform_noisy_shaped_peak_mV"] = normalized["noisy_shaped_peak_mV"]
    normalized["summary_waveform_visibility_snr"] = normalized["scope_snr"]
    normalized["summary_waveform_visible"] = normalized["visible"]

    normalized["summary_event_visible_fraction"] = normalized["event_visible_fraction"]
    normalized["summary_event_peak_mean_V"] = normalized["event_peak_mean_V"]
    normalized["summary_event_peak_mean_mV"] = normalized["event_peak_mean_mV"]
    normalized["summary_event_peak_median_V"] = normalized["event_peak_median_V"]
    normalized["summary_event_peak_median_mV"] = normalized["event_peak_median_mV"]
    normalized["summary_event_peak_p75_V"] = normalized["event_peak_p75_V"]
    normalized["summary_event_peak_p75_mV"] = normalized["event_peak_p75_mV"]
    normalized["summary_event_peak_p90_V"] = normalized["event_peak_p90_V"]
    normalized["summary_event_peak_p90_mV"] = normalized["event_peak_p90_mV"]
    normalized["summary_event_snr_mean"] = normalized["event_snr_mean"]
    normalized["summary_event_snr_median"] = normalized["event_snr_median"]
    normalized["summary_event_gain_mean"] = normalized["event_gain_mean"]
    normalized["summary_event_gain_median"] = normalized["event_gain_median"]
    normalized["summary_event_collected_charge_mean_C"] = normalized["event_collected_charge_mean_C"]
    normalized["summary_event_collected_charge_median_C"] = normalized["event_collected_charge_median_C"]

    return normalized


def read_manifest_csv(path: Path) -> list[dict[str, Any]]:
    with path.open("r", encoding="utf-8", newline="") as f:
        rows = list(csv.DictReader(f))
    return [normalize_row(row, path) for row in rows]


def deduplicate_rows(rows: list[dict[str, Any]]) -> tuple[list[dict[str, Any]], int]:
    grouped: dict[tuple[Any, ...], list[dict[str, Any]]] = defaultdict(list)

    for row in rows:
        key = (
            str(row.get("transport_mode_family", "")),
            str(row.get("geometry_group", "")),
            str(row.get("wire_family", "")),
            str(row.get("gas_name", "")),
            str(row.get("orientation_name", "")),
            _float_key(row.get("sense_voltage_V")),
            _float_key(row.get("field_voltage_V")),
            _float_key(row.get("distance_cm")),
        )
        grouped[key].append(row)

    output: list[dict[str, Any]] = []
    duplicates_removed = 0

    for _, items in grouped.items():
        if len(items) == 1:
            output.append(items[0])
            continue

        duplicates_removed += len(items) - 1

        successful = [r for r in items if r.get("success") == 1]
        chosen_pool = successful if successful else items
        chosen_pool.sort(
            key=lambda r: (
                str(r.get("timestamp_utc", "")),
                str(r.get("manifest_path", "")),
            )
        )
        output.append(chosen_pool[-1])

    output.sort(
        key=lambda r: (
            str(r.get("transport_mode_family", "")),
            str(r.get("geometry_group", "")),
            str(r.get("wire_family", "")),
            str(r.get("gas_name", "")),
            str(r.get("orientation_name", "")),
            _sort_float_key(r.get("sense_voltage_V")),
            _sort_float_key(r.get("field_voltage_V")),
            _sort_float_key(r.get("distance_cm")),
        )
    )
    return output, duplicates_removed


def write_csv(path: Path, rows: list[dict[str, Any]]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    if not rows:
        path.write_text("", encoding="utf-8")
        return

    fieldnames = sorted({k for row in rows for k in row.keys()})
    with path.open("w", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=fieldnames, extrasaction="ignore")
        writer.writeheader()
        writer.writerows(rows)


def write_json(path: Path, payload: Any) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(payload, indent=2), encoding="utf-8")


def write_jsonl(path: Path, rows: list[dict[str, Any]]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8") as f:
        for row in rows:
            f.write(json.dumps(row) + "\n")


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Collect visibility manifest.csv outputs into one merged_points.csv."
    )
    parser.add_argument(
        "--manifest-glob",
        action="append",
        required=True,
        help="Glob pattern(s) for manifest.csv files. May be passed multiple times.",
    )
    parser.add_argument(
        "--output-dir",
        required=True,
        help="Directory for merged CSV/report outputs.",
    )
    args = parser.parse_args()

    output_dir = Path(args.output_dir).resolve()
    manifest_paths = discover_manifest_paths(args.manifest_glob)

    all_rows: list[dict[str, Any]] = []
    for manifest_path in manifest_paths:
        all_rows.extend(read_manifest_csv(manifest_path))

    deduped_rows, duplicates_removed = deduplicate_rows(all_rows)
    failed_rows = [r for r in deduped_rows if r.get("success") != 1]

    report = {
        "collector": "collect_visibility_results_csv.py",
        "n_manifest_files": len(manifest_paths),
        "n_rows_read": len(all_rows),
        "n_rows_after_dedup": len(deduped_rows),
        "duplicates_removed": duplicates_removed,
        "n_failed_rows": len(failed_rows),
        "manifest_files": [str(p) for p in manifest_paths],
    }

    write_csv(output_dir / "merged_points.csv", deduped_rows)
    write_json(output_dir / "collection_report.json", report)
    write_jsonl(output_dir / "missing_or_failed_points.jsonl", failed_rows)

    print(f"Wrote {output_dir / 'merged_points.csv'}")
    print(f"Wrote {output_dir / 'collection_report.json'}")
    print(f"Wrote {output_dir / 'missing_or_failed_points.jsonl'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())