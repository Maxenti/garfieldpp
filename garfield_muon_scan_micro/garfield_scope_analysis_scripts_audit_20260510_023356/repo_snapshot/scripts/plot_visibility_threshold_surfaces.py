#!/usr/bin/env python3
"""
Plot threshold surfaces derived from collected visibility scan outputs.

Surfaces:
1. minimum sense voltage needed for visibility at each (field voltage, distance)
2. maximum visible distance at each (sense voltage, field voltage)
3. minimum visible field voltage at each (sense voltage, distance)

These are produced for fixed:
- wire_family
- geometry
- gas
- orientation

Usage
-----
python scripts/plot_visibility_threshold_surfaces.py \
  --input-csv OUT/visibility_collected/all_macro/merged_points.csv \
  --output-dir OUT/visibility_plots/all_macro/threshold_surfaces
"""

from __future__ import annotations

import argparse
import csv
import math
import re
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable, List, Sequence

import matplotlib.pyplot as plt
import matplotlib.ticker as mticker


@dataclass(frozen=True)
class Point:
    wire_family: str
    geometry_label: str
    gas_name: str
    orientation_name: str
    sense_voltage_v: float
    field_voltage_v: float
    distance_cm: float
    visible: float | None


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
            visible = _to_float(row.get("summary_visibility_visible"))

            if not gas_name or not orientation_name or sense_voltage_v is None or field_voltage_v is None or distance_cm is None:
                continue

            points.append(
                Point(
                    wire_family=wire_family,
                    geometry_label=geometry_label,
                    gas_name=gas_name,
                    orientation_name=orientation_name,
                    sense_voltage_v=sense_voltage_v,
                    field_voltage_v=field_voltage_v,
                    distance_cm=distance_cm,
                    visible=visible,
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
        out.append(p)
    return out


def _imshow_grid(
    output_dir: Path,
    *,
    stem: str,
    title: str,
    colorbar_label: str,
    x_values: List[float],
    y_values: List[float],
    grid: List[List[float]],
    wire_family: str,
    geometry_label: str,
    gas_name: str,
    orientation: str,
    x_label: str,
    y_label: str,
) -> Path:
    output_dir.mkdir(parents=True, exist_ok=True)
    fig, ax = plt.subplots(figsize=(7.2, 5.4), constrained_layout=True)
    im = ax.imshow(
        grid,
        aspect="auto",
        origin="lower",
        interpolation="nearest",
        extent=[min(x_values), max(x_values), min(y_values), max(y_values)],
    )
    ax.set_xlabel(x_label)
    ax.set_ylabel(y_label)
    ax.set_title(title)
    ax.xaxis.set_major_locator(mticker.MaxNLocator(nbins=7))
    ax.yaxis.set_major_locator(mticker.MaxNLocator(nbins=7))
    cbar = fig.colorbar(im, ax=ax, shrink=0.95)
    cbar.set_label(colorbar_label)

    out_path = output_dir / (
        f"{stem}"
        f"__geom_{_sanitize_token(geometry_label)}"
        f"__wire_{_sanitize_token(wire_family)}"
        f"__gas_{_sanitize_token(gas_name)}"
        f"__{_sanitize_token(orientation)}.png"
    )
    fig.savefig(out_path, dpi=180)
    plt.close(fig)
    return out_path


def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Plot threshold surfaces from merged visibility CSV.")
    parser.add_argument("--input-csv", required=True, type=Path)
    parser.add_argument("--output-dir", required=True, type=Path)
    parser.add_argument("--wire-families", nargs="*", default=None)
    parser.add_argument("--geometry-names", nargs="*", default=None)
    parser.add_argument("--gases", nargs="*", default=None)
    parser.add_argument("--orientations", nargs="*", default=None)
    parser.add_argument("--title-prefix", default="")
    return parser


def main(argv: Sequence[str] | None = None) -> int:
    args = build_arg_parser().parse_args(argv)
    if not args.input_csv.exists():
        raise FileNotFoundError(args.input_csv)

    points = _read_points(args.input_csv.resolve())

    wire_families = args.wire_families or _unique_strings(p.wire_family for p in points)
    geometry_labels_all = _unique_strings(p.geometry_label for p in points)
    geometry_labels = args.geometry_names or geometry_labels_all
    gases = args.gases or _unique_strings(p.gas_name for p in points)
    orientations = args.orientations or _unique_strings(p.orientation_name for p in points)

    written = 0

    for wire_family in wire_families:
        for geometry_label in geometry_labels:
            for gas_name in gases:
                for orientation in orientations:
                    slice_points = _filter_points(
                        points,
                        wire_family=wire_family,
                        geometry_label=geometry_label,
                        gas_name=gas_name,
                        orientation_name=orientation,
                    )
                    if not slice_points:
                        continue

                    field_values = _unique_sorted(p.field_voltage_v for p in slice_points)
                    sense_values = _unique_sorted(p.sense_voltage_v for p in slice_points)
                    distance_values = _unique_sorted(p.distance_cm for p in slice_points)

                    # 1) min sense voltage for visibility at (field, distance)
                    grid1: List[List[float]] = []
                    for distance_cm in distance_values:
                        row: List[float] = []
                        for field_v in field_values:
                            visible_sense = sorted({
                                p.sense_voltage_v
                                for p in slice_points
                                if math.isclose(p.distance_cm, distance_cm, rel_tol=0.0, abs_tol=1e-12)
                                and math.isclose(p.field_voltage_v, field_v, rel_tol=0.0, abs_tol=1e-12)
                                and p.visible is not None and p.visible > 0.5
                            })
                            row.append(visible_sense[0] if visible_sense else float("nan"))
                        grid1.append(row)
                    out1 = _imshow_grid(
                        args.output_dir.resolve(),
                        stem="min_sense_for_visibility",
                        title=(
                            f"{args.title_prefix + ' — ' if args.title_prefix else ''}"
                            f"Minimum sense voltage for visibility\n"
                            f"geom={geometry_label} wire={wire_family} gas={gas_name} orientation={orientation}"
                        ),
                        colorbar_label="Minimum visible sense voltage [V]",
                        x_values=field_values,
                        y_values=distance_values,
                        grid=grid1,
                        wire_family=wire_family,
                        geometry_label=geometry_label,
                        gas_name=gas_name,
                        orientation=orientation,
                        x_label="Field voltage [V]",
                        y_label="Distance [cm]",
                    )
                    written += 1
                    print(f"[threshold-surfaces] wrote {out1}")

                    # 2) max visible distance at (sense, field)
                    grid2: List[List[float]] = []
                    for sense_v in sense_values:
                        row = []
                        for field_v in field_values:
                            visible_dist = sorted({
                                p.distance_cm
                                for p in slice_points
                                if math.isclose(p.sense_voltage_v, sense_v, rel_tol=0.0, abs_tol=1e-12)
                                and math.isclose(p.field_voltage_v, field_v, rel_tol=0.0, abs_tol=1e-12)
                                and p.visible is not None and p.visible > 0.5
                            })
                            row.append(max(visible_dist) if visible_dist else float("nan"))
                        grid2.append(row)
                    out2 = _imshow_grid(
                        args.output_dir.resolve(),
                        stem="max_visible_distance",
                        title=(
                            f"{args.title_prefix + ' — ' if args.title_prefix else ''}"
                            f"Maximum visible distance\n"
                            f"geom={geometry_label} wire={wire_family} gas={gas_name} orientation={orientation}"
                        ),
                        colorbar_label="Maximum visible distance [cm]",
                        x_values=field_values,
                        y_values=sense_values,
                        grid=grid2,
                        wire_family=wire_family,
                        geometry_label=geometry_label,
                        gas_name=gas_name,
                        orientation=orientation,
                        x_label="Field voltage [V]",
                        y_label="Sense voltage [V]",
                    )
                    written += 1
                    print(f"[threshold-surfaces] wrote {out2}")

                    # 3) minimum visible field voltage at (sense, distance)
                    grid3: List[List[float]] = []
                    for distance_cm in distance_values:
                        row = []
                        for sense_v in sense_values:
                            visible_fields = sorted({
                                p.field_voltage_v
                                for p in slice_points
                                if math.isclose(p.distance_cm, distance_cm, rel_tol=0.0, abs_tol=1e-12)
                                and math.isclose(p.sense_voltage_v, sense_v, rel_tol=0.0, abs_tol=1e-12)
                                and p.visible is not None and p.visible > 0.5
                            })
                            row.append(min(visible_fields) if visible_fields else float("nan"))
                        grid3.append(row)
                    out3 = _imshow_grid(
                        args.output_dir.resolve(),
                        stem="min_visible_field_voltage",
                        title=(
                            f"{args.title_prefix + ' — ' if args.title_prefix else ''}"
                            f"Minimum visible field voltage\n"
                            f"geom={geometry_label} wire={wire_family} gas={gas_name} orientation={orientation}"
                        ),
                        colorbar_label="Minimum visible field voltage [V]",
                        x_values=sense_values,
                        y_values=distance_values,
                        grid=grid3,
                        wire_family=wire_family,
                        geometry_label=geometry_label,
                        gas_name=gas_name,
                        orientation=orientation,
                        x_label="Sense voltage [V]",
                        y_label="Distance [cm]",
                    )
                    written += 1
                    print(f"[threshold-surfaces] wrote {out3}")

    print(f"[threshold-surfaces] total_written={written}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())