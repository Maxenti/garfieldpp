#!/usr/bin/env python3
"""
Plot reduced best-over-field summaries vs sense voltage.

For fixed slices of:
- geometry
- gas
- orientation
- distance

this script compresses the field-voltage axis by taking either:
- max over field voltage
- min over field voltage
- first visible field voltage (most weakly negative visible field)

Metrics:
- visible_fraction
- median_peak_voltage
- median_snr
- median_gain

Modes:
- best_max
- best_min
- first_visible_field

Usage
-----
python scripts/plot_visibility_best_field_vs_sense.py \
  --input-csv OUT/visibility_collected/all_macro/merged_points.csv \
  --output-dir OUT/visibility_plots/all_macro/best_field_vs_sense
"""

from __future__ import annotations

import argparse
import csv
import math
import re
import statistics
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable, List, Sequence

import matplotlib.pyplot as plt
import matplotlib.ticker as mticker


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


METRIC_SPECS = {
    "visible_fraction": ("Visible fraction", "Visible fraction", "visible_fraction"),
    "median_peak_voltage": ("Median peak voltage", "Median peak voltage [V]", "median_peak_voltage"),
    "median_snr": ("Median SNR", "Median SNR", "median_snr"),
    "median_gain": ("Median gain", "Median gain", "median_gain"),
}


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


def _sanitize_token(text: str) -> str:
    token = re.sub(r"[^A-Za-z0-9._-]+", "_", text.strip())
    token = re.sub(r"_+", "_", token)
    return token.strip("_") or "unknown"


def _format_float_token(value: float) -> str:
    if math.isclose(value, round(value), rel_tol=0.0, abs_tol=1e-12):
        return str(int(round(value)))
    return f"{value:.6f}".rstrip("0").rstrip(".").replace("-", "m").replace(".", "p")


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

            if not gas_name or not orientation_name or sense_voltage_v is None or field_voltage_v is None or distance_cm is None:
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


def _unique_sorted(values: Iterable[float]) -> List[float]:
    return sorted(set(values))


def _unique_strings(values: Iterable[str]) -> List[str]:
    return sorted(set(values))


def _filter_points(
    points: Sequence[Point],
    *,
    wire_family: str | None = None,
    geometry_label: str | None = None,
    gas_name: str | None = None,
    orientation_name: str | None = None,
    distance_cm: float | None = None,
) -> List[Point]:
    out: List[Point] = []
    for p in points:
        if wire_family is not None and p.wire_family != wire_family:
            continue
        if geometry_label is not None and p.geometry_label != geometry_label:
            continue
        if gas_name is not None and p.gas_name != gas_name:
            continue
        if orientation_name is not None and p.orientation_name != orientation_name:
            continue
        if distance_cm is not None and not math.isclose(p.distance_cm, distance_cm, rel_tol=0.0, abs_tol=1e-12):
            continue
        out.append(p)
    return out


def _metric_value(points: Sequence[Point], metric_name: str) -> float | None:
    if metric_name == "visible_fraction":
        vals = [p.visible for p in points if p.visible is not None]
        return (sum(vals) / float(len(vals))) if vals else None
    if metric_name == "median_peak_voltage":
        vals = [p.peak_voltage_v for p in points if p.peak_voltage_v is not None]
        return _median(vals)
    if metric_name == "median_snr":
        vals = [p.snr for p in points if p.snr is not None]
        return _median(vals)
    if metric_name == "median_gain":
        vals = [p.gain for p in points if p.gain is not None]
        return _median(vals)
    raise KeyError(metric_name)


def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Plot best-over-field summaries vs sense voltage.")
    parser.add_argument("--input-csv", required=True, type=Path)
    parser.add_argument("--output-dir", required=True, type=Path)
    parser.add_argument("--wire-families", nargs="*", default=None)
    parser.add_argument("--geometry-names", nargs="*", default=None)
    parser.add_argument("--gases", nargs="*", default=None)
    parser.add_argument("--orientations", nargs="*", default=None)
    parser.add_argument("--distances", nargs="*", type=float, default=None)
    parser.add_argument("--metrics", nargs="*", default=list(METRIC_SPECS.keys()))
    parser.add_argument("--mode", choices=["best_max", "best_min", "first_visible_field"], default="best_max")
    parser.add_argument("--title-prefix", default="")
    return parser


def main(argv: Sequence[str] | None = None) -> int:
    args = build_arg_parser().parse_args(argv)
    if not args.input_csv.exists():
        raise FileNotFoundError(args.input_csv)

    for m in args.metrics:
        if m not in METRIC_SPECS:
            raise ValueError(f"Unsupported metric '{m}'")

    points = _read_points(args.input_csv.resolve())

    wire_families = [w for w in (args.wire_families or _unique_strings(p.wire_family for p in points))]
    geometry_labels_all = _unique_strings(p.geometry_label for p in points)
    if args.geometry_names:
        geometry_labels = [g for g in geometry_labels_all if g in set(args.geometry_names)]
    else:
        geometry_labels = geometry_labels_all
    gases = [g for g in (args.gases or _unique_strings(p.gas_name for p in points))]
    orientations = [o for o in (args.orientations or _unique_strings(p.orientation_name for p in points))]
    all_distances = _unique_sorted(p.distance_cm for p in points)
    distances = all_distances if args.distances is None else [
        d for d in all_distances if any(math.isclose(d, req, rel_tol=0.0, abs_tol=1e-12) for req in args.distances)
    ]

    args.output_dir.resolve().mkdir(parents=True, exist_ok=True)
    written = 0

    for wire_family in wire_families:
        for geometry_label in geometry_labels:
            for gas_name in gases:
                for orientation in orientations:
                    for distance_cm in distances:
                        slice_points = _filter_points(
                            points,
                            wire_family=wire_family,
                            geometry_label=geometry_label,
                            gas_name=gas_name,
                            orientation_name=orientation,
                            distance_cm=distance_cm,
                        )
                        if not slice_points:
                            continue

                        sense_values = _unique_sorted(p.sense_voltage_v for p in slice_points)

                        for metric in args.metrics:
                            title, ylabel, stem = METRIC_SPECS[metric]
                            xs: List[float] = []
                            ys: List[float] = []

                            for sense_v in sense_values:
                                subset = [
                                    p for p in slice_points
                                    if math.isclose(p.sense_voltage_v, sense_v, rel_tol=0.0, abs_tol=1e-12)
                                ]
                                if args.mode == "first_visible_field":
                                    visible_subset = [
                                        p for p in subset if p.visible is not None and p.visible > 0.5 and p.field_voltage_v is not None
                                    ]
                                    if not visible_subset:
                                        continue
                                    y = max(p.field_voltage_v for p in visible_subset)  # closest to zero visible field
                                else:
                                    values = []
                                    for p in subset:
                                        yv = _metric_value([p], metric)
                                        if yv is not None:
                                            values.append(yv)
                                    if not values:
                                        continue
                                    y = max(values) if args.mode == "best_max" else min(values)

                                xs.append(sense_v)
                                ys.append(y)

                            if not xs:
                                continue

                            fig, ax = plt.subplots(figsize=(7.0, 5.2), constrained_layout=True)
                            ax.plot(xs, ys, marker="o", linewidth=1.8, markersize=4)
                            ax.set_xlabel("Sense voltage [V]")
                            ax.set_ylabel("Field voltage at first visibility [V]" if args.mode == "first_visible_field" else ylabel)
                            ax.grid(True, alpha=0.3)
                            ax.xaxis.set_major_locator(mticker.MaxNLocator(nbins=7))
                            ax.yaxis.set_major_locator(mticker.MaxNLocator(nbins=7))

                            full_title = title if not args.title_prefix else f"{args.title_prefix} — {title}"
                            ax.set_title(
                                f"{full_title}\n"
                                f"mode={args.mode} geom={geometry_label} wire={wire_family} "
                                f"gas={gas_name} orientation={orientation} distance={distance_cm:g} cm"
                            )

                            out_path = args.output_dir.resolve() / (
                                f"{stem}__{args.mode}"
                                f"__geom_{_sanitize_token(geometry_label)}"
                                f"__wire_{_sanitize_token(wire_family)}"
                                f"__gas_{_sanitize_token(gas_name)}"
                                f"__{_sanitize_token(orientation)}"
                                f"__dist_{_sanitize_token(_format_float_token(distance_cm))}.png"
                            )
                            fig.savefig(out_path, dpi=180)
                            plt.close(fig)
                            written += 1
                            print(f"[best-field-vs-sense] wrote {out_path}")

    print(f"[best-field-vs-sense] total_written={written}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())