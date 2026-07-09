#!/usr/bin/env python3
# FILE: scripts/merge_eos_manifest_fragments.py

from __future__ import annotations

import argparse
import csv
import json
from pathlib import Path
from typing import Any


def _get(d: dict[str, Any], *keys: str, default: Any = "") -> Any:
    cur: Any = d
    for key in keys:
        if not isinstance(cur, dict) or key not in cur:
            return default
        cur = cur[key]
    return cur


def _bool01(value: Any) -> int:
    return 1 if bool(value) else 0


def _find_sense_wire(geometry: dict[str, Any]) -> dict[str, Any]:
    wires = geometry.get("wires", [])
    if not isinstance(wires, list):
        return {}
    for wire in wires:
        if isinstance(wire, dict) and wire.get("role") == "sense":
            return wire
    return {}


def build_row_from_json(json_path: Path) -> dict[str, Any]:
    with json_path.open("r", encoding="utf-8") as f:
        data = json.load(f)

    cfg = _get(data, "config", default={})
    geometry = _get(cfg, "geometry", default={})
    gas = _get(cfg, "gas", default={})
    scope = _get(cfg, "scope", default={})

    sense_wire = _find_sense_wire(geometry)

    status = _get(data, "status", default={})
    ionization = _get(data, "ionization", default={})
    avalanche = _get(data, "avalanche", default={})
    visibility = _get(data, "visibility", default={})
    derived = _get(data, "derived", default={})
    raw_metrics = _get(data, "raw_voltage_metrics", default={})
    shaped_metrics = _get(data, "shaped_voltage_metrics", default={})
    noisy_metrics = _get(data, "noisy_shaped_voltage_metrics", default={})

    stem = json_path.stem
    summary_csv_path = json_path.with_name(f"{stem}_summary.csv")
    waveform_csv_path = json_path.with_name(f"{stem}_waveform.csv")

    return {
        "geometry_name": _get(geometry, "name"),
        "gas_name": _get(gas, "name"),
        "high_voltage_V": _get(cfg, "high_voltage_V"),
        "sense_wire_name": _get(sense_wire, "name"),
        "sense_wire_preset_name": _get(sense_wire, "preset_name"),
        "wire_surface_field_kV_per_cm": _get(derived, "wire_surface_field_kV_per_cm"),
        "n_clusters": _get(ionization, "n_clusters"),
        "n_primary_electrons": _get(ionization, "n_primary_electrons"),
        "n_avalanche_electrons": _get(avalanche, "n_avalanche_electrons"),
        "n_avalanche_ions": _get(avalanche, "n_avalanche_ions"),
        "effective_gain": _get(avalanche, "effective_gain"),
        "created_charge_C": _get(ionization, "estimated_created_charge_C"),
        "collected_charge_C": _get(avalanche, "total_collected_charge_C"),
        "raw_peak_V": _get(raw_metrics, "absolute_peak_value"),
        "shaped_peak_V": _get(shaped_metrics, "absolute_peak_value"),
        "noisy_shaped_peak_V": _get(noisy_metrics, "absolute_peak_value"),
        "shaped_fwhm_ns": _get(shaped_metrics, "fwhm_ns"),
        "noisy_shaped_fwhm_ns": _get(noisy_metrics, "fwhm_ns"),
        "scope_noise_rms_V": _get(scope, "noise_rms_V"),
        "scope_snr": _get(visibility, "snr"),
        "visible": _bool01(_get(visibility, "visible", default=False)),
        "success": _bool01(_get(status, "success", default=False)),
        "waveform_csv_path": str(waveform_csv_path),
        "json_path": str(json_path),
        "summary_csv_path": str(summary_csv_path),
    }


def main() -> None:
    parser = argparse.ArgumentParser(
        description=(
            "Build a plotting-compatible manifest.csv from Garfield scan JSON outputs. "
            "If manifest_fragments/ exists, it is ignored; JSON files are treated as source of truth."
        )
    )
    parser.add_argument(
        "--input-root",
        type=Path,
        required=True,
        help="Root directory containing per-run JSON files.",
    )
    parser.add_argument(
        "--output",
        type=Path,
        required=True,
        help="Output manifest CSV path.",
    )
    args = parser.parse_args()

    json_paths = sorted(
        p for p in args.input_root.rglob("voltage_*.json")
        if "manifest_fragments" not in p.parts
    )
    if not json_paths:
        raise SystemExit(f"No run JSON files found under: {args.input_root}")

    rows = [build_row_from_json(path) for path in json_paths]
    rows.sort(
        key=lambda r: (
            str(r["geometry_name"]),
            str(r["gas_name"]),
            float(r["high_voltage_V"]) if str(r["high_voltage_V"]) != "" else -1.0,
        )
    )

    fieldnames = [
        "geometry_name",
        "gas_name",
        "high_voltage_V",
        "sense_wire_name",
        "sense_wire_preset_name",
        "wire_surface_field_kV_per_cm",
        "n_clusters",
        "n_primary_electrons",
        "n_avalanche_electrons",
        "n_avalanche_ions",
        "effective_gain",
        "created_charge_C",
        "collected_charge_C",
        "raw_peak_V",
        "shaped_peak_V",
        "noisy_shaped_peak_V",
        "shaped_fwhm_ns",
        "noisy_shaped_fwhm_ns",
        "scope_noise_rms_V",
        "scope_snr",
        "visible",
        "success",
        "waveform_csv_path",
        "json_path",
        "summary_csv_path",
    ]

    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=fieldnames)
        writer.writeheader()
        writer.writerows(rows)

    print(f"Wrote {len(rows)} rows to {args.output}")


if __name__ == "__main__":
    main()