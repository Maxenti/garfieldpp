#!/usr/bin/env python3
"""
Generate ranked CSV and markdown tables from collected visibility scan outputs.

This script ranks slice points and aggregated slices by useful metrics such as:
- visible_fraction
- median_peak_voltage
- median_snr
- median_gain

Outputs:
- ranked_points.csv
- ranked_points.md
- ranked_sense_slices.csv
- ranked_sense_slices.md

Usage
-----
python scripts/plot_visibility_ranked_tables.py \
  --input-csv OUT/visibility_collected/all_macro/merged_points.csv \
  --output-dir OUT/visibility_tables/all_macro
"""

from __future__ import annotations

import argparse
import csv
import math
import statistics
from dataclasses import dataclass, asdict
from pathlib import Path
from typing import Dict, Iterable, List, Sequence


@dataclass(frozen=True)
class Point:
    wire_family: str
    geometry_group: str
    geometry_name: str
    geometry_label: str
    gas_name: str
    orientation_name: str
    sense_voltage_v: float
    field_voltage_v: float | None
    distance_cm: float
    visible: float | None
    peak_voltage_v: float | None
    snr: float | None
    gain: float | None


def _to_float(value: str | None) -> float | None:
    if value is None:
        return None
    value = value.strip()
    if not value:
        return None
    lowered = value.lower()
    if lowered in {"none", "nan", "null"}:
        return None
    if lowered == "true":
        return 1.0
    if lowered == "false":
        return 0.0
    try:
        out = float(value)
    except ValueError:
        return None
    return out if math.isfinite(out) else None


def _median(values: Sequence[float]) -> float | None:
    return float(statistics.median(values)) if values else None


def _read_points(path: Path) -> List[Point]:
    points: List[Point] = []
    with path.open("r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f)
        fields = set(reader.fieldnames or [])
        has_wire_family = "wire_family" in fields
        has_geometry_group = "geometry_group" in fields
        has_geometry_name = "geometry_name" in fields
        has_field_voltage = "field_voltage_V" in fields
        has_sense_voltage = "sense_voltage_V" in fields

        for row in reader:
            wire_family = ((row.get("wire_family") or "").strip() if has_wire_family else "") or "unknown_wire"
            geometry_group = (row.get("geometry_group") or "").strip() if has_geometry_group else ""
            geometry_name = (row.get("geometry_name") or "").strip() if has_geometry_name else ""
            geometry_label = geometry_name or geometry_group or wire_family
            gas_name = (row.get("gas_name") or "").strip()
            orientation_name = (row.get("orientation_name") or "").strip()
            sense_voltage_v = _to_float(row.get("sense_voltage_V") if has_sense_voltage else row.get("voltage_V"))
            if sense_voltage_v is None:
                sense_voltage_v = _to_float(row.get("voltage_V"))
            field_voltage_v = _to_float(row.get("field_voltage_V")) if has_field_voltage else None
            distance_cm = _to_float(row.get("distance_cm"))

            if not gas_name or not orientation_name or sense_voltage_v is None or distance_cm is None:
                continue

            points.append(
                Point(
                    wire_family=wire_family,
                    geometry_group=geometry_group or geometry_label,
                    geometry_name=geometry_name,
                    geometry_label=geometry_label,
                    gas_name=gas_name,
                    orientation_name=orientation_name,
                    sense_voltage_v=sense_voltage_v,
                    field_voltage_v=field_voltage_v,
                    distance_cm=distance_cm,
                    visible=_to_float(row.get("summary_visibility_visible")),
                    peak_voltage_v=_to_float(row.get("summary_noisy_shaped_voltage_peak_V")),
                    snr=_to_float(row.get("summary_visibility_snr")),
                    gain=_to_float(row.get("summary_effective_gain")),
                )
            )
    if not points:
        raise RuntimeError(f"No usable rows found in {path}")
    return points


def _write_csv(path: Path, rows: List[Dict[str, object]]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    if not rows:
        with path.open("w", encoding="utf-8", newline="") as f:
            f.write("")
        return
    with path.open("w", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        writer.writeheader()
        writer.writerows(rows)


def _write_markdown(path: Path, rows: List[Dict[str, object]]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    if not rows:
        path.write_text("", encoding="utf-8")
        return
    headers = list(rows[0].keys())
    lines = [
        "| " + " | ".join(headers) + " |",
        "| " + " | ".join(["---"] * len(headers)) + " |",
    ]
    for row in rows:
        vals = [str(row[h]) for h in headers]
        lines.append("| " + " | ".join(vals) + " |")
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Generate ranked visibility tables from merged CSV.")
    parser.add_argument("--input-csv", required=True, type=Path)
    parser.add_argument("--output-dir", required=True, type=Path)
    parser.add_argument("--top-n", type=int, default=200)
    return parser


def main(argv: Sequence[str] | None = None) -> int:
    args = build_arg_parser().parse_args(argv)
    if not args.input_csv.exists():
        raise FileNotFoundError(args.input_csv)

    points = _read_points(args.input_csv.resolve())
    output_dir = args.output_dir.resolve()
    output_dir.mkdir(parents=True, exist_ok=True)

    ranked_points = sorted(
        [
            {
                "wire_family": p.wire_family,
                "geometry_group": p.geometry_group,
                "geometry_label": p.geometry_label,
                "gas_name": p.gas_name,
                "orientation_name": p.orientation_name,
                "sense_voltage_V": p.sense_voltage_v,
                "field_voltage_V": p.field_voltage_v,
                "distance_cm": p.distance_cm,
                "visible": p.visible,
                "peak_voltage_V": p.peak_voltage_v,
                "snr": p.snr,
                "gain": p.gain,
            }
            for p in points
        ],
        key=lambda r: (
            -float(r["visible"] if r["visible"] is not None else -1.0),
            -float(r["snr"] if r["snr"] is not None else -1.0),
            -float(r["peak_voltage_V"] if r["peak_voltage_V"] is not None else -1.0),
            -float(r["gain"] if r["gain"] is not None else -1.0),
        ),
    )[: args.top_n]

    grouped: Dict[tuple, List[Point]] = {}
    for p in points:
        key = (
            p.wire_family,
            p.geometry_group,
            p.geometry_label,
            p.gas_name,
            p.orientation_name,
            p.sense_voltage_v,
        )
        grouped.setdefault(key, []).append(p)

    ranked_sense_slices: List[Dict[str, object]] = []
    for key, group in grouped.items():
        visible_vals = [p.visible for p in group if p.visible is not None]
        peak_vals = [p.peak_voltage_v for p in group if p.peak_voltage_v is not None]
        snr_vals = [p.snr for p in group if p.snr is not None]
        gain_vals = [p.gain for p in group if p.gain is not None]
        field_vals = [p.field_voltage_v for p in group if p.field_voltage_v is not None]
        distance_vals = [p.distance_cm for p in group]

        ranked_sense_slices.append(
            {
                "wire_family": key[0],
                "geometry_group": key[1],
                "geometry_label": key[2],
                "gas_name": key[3],
                "orientation_name": key[4],
                "sense_voltage_V": key[5],
                "visible_fraction": (sum(visible_vals) / float(len(visible_vals))) if visible_vals else None,
                "median_peak_voltage_V": _median(peak_vals),
                "median_snr": _median(snr_vals),
                "median_gain": _median(gain_vals),
                "field_voltage_min_V": min(field_vals) if field_vals else None,
                "field_voltage_max_V": max(field_vals) if field_vals else None,
                "distance_min_cm": min(distance_vals) if distance_vals else None,
                "distance_max_cm": max(distance_vals) if distance_vals else None,
                "n_rows": len(group),
            }
        )

    ranked_sense_slices = sorted(
        ranked_sense_slices,
        key=lambda r: (
            -float(r["visible_fraction"] if r["visible_fraction"] is not None else -1.0),
            -float(r["median_snr"] if r["median_snr"] is not None else -1.0),
            -float(r["median_peak_voltage_V"] if r["median_peak_voltage_V"] is not None else -1.0),
            -float(r["median_gain"] if r["median_gain"] is not None else -1.0),
        ),
    )[: args.top_n]

    points_csv = output_dir / "ranked_points.csv"
    points_md = output_dir / "ranked_points.md"
    slices_csv = output_dir / "ranked_sense_slices.csv"
    slices_md = output_dir / "ranked_sense_slices.md"

    _write_csv(points_csv, ranked_points)
    _write_markdown(points_md, ranked_points)
    _write_csv(slices_csv, ranked_sense_slices)
    _write_markdown(slices_md, ranked_sense_slices)

    print(f"[ranked-tables] wrote {points_csv}")
    print(f"[ranked-tables] wrote {points_md}")
    print(f"[ranked-tables] wrote {slices_csv}")
    print(f"[ranked-tables] wrote {slices_md}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())