#!/usr/bin/env python3
"""
Plot deterministic visibility scan curves from collected visibility scan outputs.

This script reads the normalized merged CSV produced by
scripts/collect_visibility_results.py or
scripts/collect_visibility_results_csv.py and generates 1D curve plots such as:

- visible vs distance, grouped by sense voltage
- peak voltage vs distance, grouped by sense voltage
- SNR vs distance, grouped by sense voltage
- gain vs distance, grouped by sense voltage
- threshold distance vs sense voltage, grouped by gas

This updated version treats the curves as *slice plots* in the new multi-geometry,
multi-field-voltage data model. Each figure is produced for a fixed:

- wire_family
- geometry_group / geometry_name
- orientation_name
- field_voltage_V slice

with one panel per gas.

Threshold distance definition
-----------------------------
For each gas and sense voltage within the chosen slice, threshold distance is taken
to be the largest distance_cm for which summary_visibility_visible >= 0.5.

Usage
-----
python scripts/plot_visibility_curves.py \
  --input-csv OUT/visibility_collected/all_macro/merged_points.csv \
  --output-dir OUT/visibility_plots/all_macro/curves

Optional:
  --wire-families 25um_carbon 20um_tungsten_0p3um_gold
  --geometry-groups three_wire_basic five_wire_basic
  --geometry-names three_wire_basic_25um_carbon_sense
  --field-voltages 0 -500 -1000
  --orientations parallel_to_wire transverse_crossing
  --voltages 0 500 1000 1500 2000
  --gases air arco2_70_30 arco2_75_25
  --title-prefix "Visibility scan"
"""

from __future__ import annotations

import argparse
import csv
import math
import re
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, Iterable, List, Sequence, Tuple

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
    n_primary: float | None
    n_avalanche: float | None


def _to_float(value: str | None) -> float | None:
    if value is None:
        return None
    text = value.strip()
    if not text:
        return None
    lowered = text.lower()
    if lowered in {"none", "nan", "null"}:
        return None
    if lowered == "true":
        return 1.0
    if lowered == "false":
        return 0.0
    try:
        number = float(text)
    except ValueError:
        return None
    if not math.isfinite(number):
        return None
    return number


def _sanitize_token(text: str) -> str:
    token = text.strip()
    if not token:
        return "unknown"
    token = re.sub(r"[^A-Za-z0-9._-]+", "_", token)
    token = re.sub(r"_+", "_", token)
    return token.strip("_") or "unknown"


def _format_float_token(value: float) -> str:
    if math.isclose(value, round(value), rel_tol=0.0, abs_tol=1.0e-12):
        return str(int(round(value)))
    text = f"{value:.6f}".rstrip("0").rstrip(".")
    return text.replace("-", "m").replace(".", "p")


def _field_voltage_token(field_voltage_v: float | None) -> str:
    if field_voltage_v is None:
        return "none"
    return _format_float_token(field_voltage_v)


def _field_voltage_label(field_voltage_v: float | None) -> str:
    if field_voltage_v is None:
        return "field=unspecified"
    return f"field={field_voltage_v:g} V"


def _float_match(a: float | None, b: float | None, tol: float = 1e-12) -> bool:
    if a is None and b is None:
        return True
    if a is None or b is None:
        return False
    return math.isclose(a, b, rel_tol=0.0, abs_tol=tol)


def _read_points(path: Path) -> List[Point]:
    points: List[Point] = []
    with path.open("r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f)
        required = {
            "gas_name",
            "orientation_name",
            "voltage_V",
            "distance_cm",
            "summary_visibility_visible",
            "summary_noisy_shaped_voltage_peak_V",
            "summary_visibility_snr",
            "summary_effective_gain",
            "summary_n_primary_electrons",
            "summary_n_avalanche_electrons",
        }
        missing = required.difference(reader.fieldnames or [])
        if missing:
            raise ValueError(f"Missing required columns in {path}: {sorted(missing)}")

        fieldnames = set(reader.fieldnames or [])
        has_wire_family = "wire_family" in fieldnames
        has_geometry_group = "geometry_group" in fieldnames
        has_geometry_name = "geometry_name" in fieldnames
        has_field_voltage = "field_voltage_V" in fieldnames
        has_sense_voltage = "sense_voltage_V" in fieldnames

        for row in reader:
            wire_family = (
                (row.get("wire_family") or "").strip() if has_wire_family else ""
            ) or "unknown_wire"

            geometry_group = (
                (row.get("geometry_group") or "").strip() if has_geometry_group else ""
            )
            geometry_name = (
                (row.get("geometry_name") or "").strip() if has_geometry_name else ""
            )
            geometry_label = geometry_name or geometry_group or wire_family

            gas_name = (row.get("gas_name") or "").strip()
            orientation_name = (row.get("orientation_name") or "").strip()

            sense_voltage_v = _to_float(
                row.get("sense_voltage_V") if has_sense_voltage else row.get("voltage_V")
            )
            if sense_voltage_v is None:
                sense_voltage_v = _to_float(row.get("voltage_V"))

            field_voltage_v = _to_float(row.get("field_voltage_V")) if has_field_voltage else None
            distance_cm = _to_float(row.get("distance_cm"))

            if not gas_name or not orientation_name:
                continue
            if sense_voltage_v is None or distance_cm is None:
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
                    peak_voltage_v=_to_float(
                        row.get("summary_noisy_shaped_voltage_peak_V")
                    ),
                    snr=_to_float(row.get("summary_visibility_snr")),
                    gain=_to_float(row.get("summary_effective_gain")),
                    n_primary=_to_float(row.get("summary_n_primary_electrons")),
                    n_avalanche=_to_float(row.get("summary_n_avalanche_electrons")),
                )
            )

    if not points:
        raise RuntimeError(f"No usable rows found in {path}")
    return points


def _unique_sorted(values: Iterable[float]) -> List[float]:
    return sorted(set(values))


def _unique_strings(values: Iterable[str]) -> List[str]:
    return sorted(set(values))


def _unique_optional_floats(values: Iterable[float | None]) -> List[float | None]:
    seen_real: List[float] = []
    seen_none = False
    for value in values:
        if value is None:
            seen_none = True
            continue
        if not any(math.isclose(value, x, rel_tol=0.0, abs_tol=1e-12) for x in seen_real):
            seen_real.append(value)
    out: List[float | None] = sorted(seen_real)
    if seen_none:
        out = [None] + out
    return out


def _metric_value(point: Point, metric: str) -> float | None:
    if metric == "visible":
        return point.visible
    if metric == "peak_voltage":
        return point.peak_voltage_v
    if metric == "snr":
        return point.snr
    if metric == "gain":
        return point.gain
    if metric == "n_primary":
        return point.n_primary
    if metric == "n_avalanche":
        return point.n_avalanche
    raise KeyError(f"Unsupported metric: {metric}")


def _filter_points(
    points: Sequence[Point],
    *,
    wire_family: str | None = None,
    geometry_group: str | None = None,
    geometry_name: str | None = None,
    gas_name: str | None = None,
    orientation_name: str | None = None,
    sense_voltage_v: float | None = None,
    field_voltage_v: float | None | object = ...,
) -> List[Point]:
    result: List[Point] = []
    for point in points:
        if wire_family is not None and point.wire_family != wire_family:
            continue
        if geometry_group is not None and point.geometry_group != geometry_group:
            continue
        if geometry_name is not None and point.geometry_name != geometry_name:
            continue
        if gas_name is not None and point.gas_name != gas_name:
            continue
        if orientation_name is not None and point.orientation_name != orientation_name:
            continue
        if sense_voltage_v is not None and not math.isclose(
            point.sense_voltage_v, sense_voltage_v, rel_tol=0.0, abs_tol=1e-12
        ):
            continue
        if field_voltage_v is not ... and not _float_match(point.field_voltage_v, field_voltage_v):  # type: ignore[arg-type]
            continue
        result.append(point)
    return result


def _group_by_distance(points: Sequence[Point], metric: str) -> Tuple[List[float], List[float]]:
    sorted_points = sorted(points, key=lambda p: p.distance_cm)
    xs: List[float] = []
    ys: List[float] = []
    seen_distances: set[float] = set()

    for point in sorted_points:
        value = _metric_value(point, metric)
        if value is None:
            continue

        if point.distance_cm in seen_distances:
            if xs and math.isclose(xs[-1], point.distance_cm, rel_tol=0.0, abs_tol=1e-12):
                ys[-1] = value
            continue

        xs.append(point.distance_cm)
        ys.append(value)
        seen_distances.add(point.distance_cm)

    return xs, ys


def _compute_threshold_distance(points: Sequence[Point]) -> Dict[Tuple[str, float], float | None]:
    result: Dict[Tuple[str, float], float | None] = {}
    keys = sorted({(point.gas_name, point.sense_voltage_v) for point in points})
    for gas_name, sense_voltage_v in keys:
        subset = _filter_points(
            points,
            gas_name=gas_name,
            sense_voltage_v=sense_voltage_v,
        )
        visible_distances = [
            point.distance_cm
            for point in subset
            if point.visible is not None and point.visible >= 0.5
        ]
        result[(gas_name, sense_voltage_v)] = (
            max(visible_distances) if visible_distances else None
        )
    return result


def _figure_path(
    output_dir: Path,
    stem: str,
    wire_family: str,
    geometry_label: str,
    orientation_name: str,
    field_voltage_v: float | None,
) -> Path:
    output_dir.mkdir(parents=True, exist_ok=True)
    return output_dir / (
        f"{stem}"
        f"__geom_{_sanitize_token(geometry_label)}"
        f"__wire_{_sanitize_token(wire_family)}"
        f"__{_sanitize_token(orientation_name)}"
        f"__field_{_sanitize_token(_field_voltage_token(field_voltage_v))}.png"
    )


def _plot_metric_vs_distance(
    points: Sequence[Point],
    wire_family: str,
    geometry_label: str,
    gases: Sequence[str],
    orientation_name: str,
    field_voltage_v: float | None,
    sense_voltages: Sequence[float],
    metric: str,
    title_prefix: str,
    output_dir: Path,
) -> Path:
    metric_titles = {
        "visible": ("Visibility vs distance", "Visible (0/1)"),
        "peak_voltage": ("Peak noisy shaped voltage vs distance", "Peak voltage [V]"),
        "snr": ("SNR vs distance", "SNR"),
        "gain": ("Gain vs distance", "Effective gain"),
    }
    if metric not in metric_titles:
        raise ValueError(f"Unsupported curve metric: {metric}")

    title, ylabel = metric_titles[metric]
    fig, axes = plt.subplots(
        1,
        len(gases),
        figsize=(max(5.0, 5.0 * len(gases)), 4.8),
        squeeze=False,
        constrained_layout=True,
    )

    for ax, gas_name in zip(axes[0], gases):
        wrote_any = False
        for sense_voltage_v in sense_voltages:
            subset = _filter_points(
                points,
                gas_name=gas_name,
                orientation_name=orientation_name,
                sense_voltage_v=sense_voltage_v,
            )
            xs, ys = _group_by_distance(subset, metric)
            if not xs:
                continue
            label = f"{sense_voltage_v:g} V"
            ax.plot(xs, ys, marker="o", linewidth=1.5, markersize=3.5, label=label)
            wrote_any = True

        ax.set_title(gas_name)
        ax.set_xlabel("Distance to wire [cm]")
        ax.set_ylabel(ylabel)
        ax.xaxis.set_major_locator(mticker.MaxNLocator(nbins=6))
        ax.yaxis.set_major_locator(mticker.MaxNLocator(nbins=6))
        ax.grid(True, alpha=0.3)
        if wrote_any:
            ax.legend(fontsize=8, loc="best")
        else:
            ax.text(
                0.5,
                0.5,
                "No data",
                transform=ax.transAxes,
                ha="center",
                va="center",
            )

    full_title = title
    if title_prefix:
        full_title = f"{title_prefix} — {full_title}"
    fig.suptitle(
        f"{full_title} — geom={geometry_label} — wire={wire_family} — "
        f"orientation={orientation_name} — {_field_voltage_label(field_voltage_v)}"
    )

    stem = {
        "visible": "visible_vs_distance",
        "peak_voltage": "peak_voltage_vs_distance",
        "snr": "snr_vs_distance",
        "gain": "gain_vs_distance",
    }[metric]
    out_path = _figure_path(
        output_dir=output_dir,
        stem=stem,
        wire_family=wire_family,
        geometry_label=geometry_label,
        orientation_name=orientation_name,
        field_voltage_v=field_voltage_v,
    )
    fig.savefig(out_path, dpi=180)
    plt.close(fig)
    return out_path


def _plot_threshold_distance_vs_voltage(
    points: Sequence[Point],
    wire_family: str,
    geometry_label: str,
    gases: Sequence[str],
    orientation_name: str,
    field_voltage_v: float | None,
    title_prefix: str,
    output_dir: Path,
) -> Path:
    thresholds = _compute_threshold_distance(points)
    sense_voltages = _unique_sorted(point.sense_voltage_v for point in points)

    fig, ax = plt.subplots(figsize=(6.2, 4.8), constrained_layout=True)

    wrote_any = False
    for gas_name in gases:
        xs: List[float] = []
        ys: List[float] = []
        for sense_voltage_v in sense_voltages:
            threshold = thresholds.get((gas_name, sense_voltage_v))
            if threshold is None:
                continue
            xs.append(sense_voltage_v)
            ys.append(threshold)
        if xs:
            ax.plot(xs, ys, marker="o", linewidth=1.7, markersize=4, label=gas_name)
            wrote_any = True

    ax.set_xlabel("Sense voltage [V]")
    ax.set_ylabel("Max visible distance [cm]")
    ax.grid(True, alpha=0.3)
    if wrote_any:
        ax.legend(loc="best")
    else:
        ax.text(
            0.5,
            0.5,
            "No data",
            transform=ax.transAxes,
            ha="center",
            va="center",
        )
    ax.xaxis.set_major_locator(mticker.MaxNLocator(nbins=7))
    ax.yaxis.set_major_locator(mticker.MaxNLocator(nbins=7))

    title = "Threshold distance vs sense voltage"
    if title_prefix:
        title = f"{title_prefix} — {title}"
    ax.set_title(
        f"{title} — geom={geometry_label} — wire={wire_family} — "
        f"orientation={orientation_name} — {_field_voltage_label(field_voltage_v)}"
    )

    out_path = _figure_path(
        output_dir=output_dir,
        stem="threshold_distance_vs_voltage",
        wire_family=wire_family,
        geometry_label=geometry_label,
        orientation_name=orientation_name,
        field_voltage_v=field_voltage_v,
    )
    fig.savefig(out_path, dpi=180)
    plt.close(fig)
    return out_path


def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Plot visibility curves from merged visibility scan CSV."
    )
    parser.add_argument(
        "--input-csv",
        required=True,
        type=Path,
        help="Merged CSV from collect_visibility_results.py or collect_visibility_results_csv.py",
    )
    parser.add_argument(
        "--output-dir",
        required=True,
        type=Path,
        help="Directory where PNG plots will be written.",
    )
    parser.add_argument(
        "--wire-families",
        nargs="*",
        default=None,
        help="Optional subset of wire families to plot.",
    )
    parser.add_argument(
        "--geometry-groups",
        nargs="*",
        default=None,
        help="Optional subset of geometry_group values to plot.",
    )
    parser.add_argument(
        "--geometry-names",
        nargs="*",
        default=None,
        help="Optional subset of geometry_name values to plot.",
    )
    parser.add_argument(
        "--field-voltages",
        nargs="*",
        type=float,
        default=None,
        help="Optional subset of field_voltage_V slices to plot.",
    )
    parser.add_argument(
        "--orientations",
        nargs="*",
        default=None,
        help="Optional subset of orientations to plot.",
    )
    parser.add_argument(
        "--voltages",
        nargs="*",
        type=float,
        default=None,
        help="Optional subset of sense voltages to show on distance-curve plots.",
    )
    parser.add_argument(
        "--gases",
        nargs="*",
        default=None,
        help="Optional subset of gases to plot.",
    )
    parser.add_argument(
        "--title-prefix",
        default="",
        help="Optional title prefix for all figures.",
    )
    return parser


def main(argv: Sequence[str] | None = None) -> int:
    parser = build_arg_parser()
    args = parser.parse_args(argv)

    input_csv = args.input_csv.resolve()
    output_dir = args.output_dir.resolve()

    if not input_csv.exists():
        raise FileNotFoundError(f"Input CSV not found: {input_csv}")

    points = _read_points(input_csv)

    all_wire_families = _unique_strings(point.wire_family for point in points)
    if args.wire_families:
        wire_families = [
            wire for wire in args.wire_families if wire in all_wire_families
        ]
        missing = sorted(set(args.wire_families).difference(all_wire_families))
        if missing:
            print(f"[plot-curves] warning: requested wire families not found: {missing}")
        if not wire_families:
            raise RuntimeError("No requested wire families were found in the data.")
    else:
        wire_families = all_wire_families

    all_geometry_groups = _unique_strings(point.geometry_group for point in points)
    if args.geometry_groups:
        geometry_groups = [
            name for name in args.geometry_groups if name in all_geometry_groups
        ]
        missing = sorted(set(args.geometry_groups).difference(all_geometry_groups))
        if missing:
            print(f"[plot-curves] warning: requested geometry groups not found: {missing}")
        if not geometry_groups:
            raise RuntimeError("No requested geometry groups were found in the data.")
    else:
        geometry_groups = all_geometry_groups

    requested_geometry_names = set(args.geometry_names or [])

    all_gases = _unique_strings(point.gas_name for point in points)
    if args.gases:
        gases_requested = [gas for gas in args.gases if gas in all_gases]
        missing = sorted(set(args.gases).difference(all_gases))
        if missing:
            print(f"[plot-curves] warning: requested gases not found: {missing}")
        if not gases_requested:
            raise RuntimeError("No requested gases were found in the data.")
    else:
        gases_requested = all_gases

    all_orientations = _unique_strings(point.orientation_name for point in points)
    if args.orientations:
        orientations = [name for name in args.orientations if name in all_orientations]
        missing = sorted(set(args.orientations).difference(all_orientations))
        if missing:
            print(f"[plot-curves] warning: requested orientations not found: {missing}")
        if not orientations:
            raise RuntimeError("No requested orientations were found in the data.")
    else:
        orientations = all_orientations

    all_field_slices = _unique_optional_floats(point.field_voltage_v for point in points)
    requested_field_slices: List[float | None] | None = None
    if args.field_voltages is not None:
        matched: List[float | None] = []
        for requested in args.field_voltages:
            found = False
            for existing in all_field_slices:
                if existing is not None and _float_match(existing, requested):
                    matched.append(existing)
                    found = True
                    break
            if not found:
                print(
                    f"[plot-curves] warning: requested field voltage not found in data: {requested}"
                )
        if not matched:
            raise RuntimeError("No requested field-voltage slices were found in the data.")
        requested_field_slices = _unique_optional_floats(matched)

    written_paths: List[Path] = []

    for wire_family in wire_families:
        wire_points = _filter_points(points, wire_family=wire_family)
        if not wire_points:
            continue

        for geometry_group in geometry_groups:
            geometry_group_points = _filter_points(
                wire_points,
                geometry_group=geometry_group,
            )
            if not geometry_group_points:
                continue

            geometry_labels_here = _unique_strings(
                point.geometry_label for point in geometry_group_points
            )

            if requested_geometry_names:
                geometry_labels = [
                    label
                    for label in geometry_labels_here
                    if any(
                        (p.geometry_label == label and p.geometry_name in requested_geometry_names)
                        for p in geometry_group_points
                    )
                ]
            else:
                geometry_labels = geometry_labels_here

            if not geometry_labels:
                continue

            for geometry_label in geometry_labels:
                geometry_points = [
                    p for p in geometry_group_points if p.geometry_label == geometry_label
                ]
                if not geometry_points:
                    continue

                field_slices_here = _unique_optional_floats(
                    point.field_voltage_v for point in geometry_points
                )
                if requested_field_slices is not None:
                    field_slices = [
                        fv for fv in field_slices_here
                        if any(_float_match(fv, req) for req in requested_field_slices)
                    ]
                else:
                    field_slices = field_slices_here

                for orientation_name in orientations:
                    orientation_points = _filter_points(
                        geometry_points,
                        orientation_name=orientation_name,
                    )
                    if not orientation_points:
                        continue

                    for field_voltage_v in field_slices:
                        slice_points = _filter_points(
                            orientation_points,
                            field_voltage_v=field_voltage_v,
                        )
                        if not slice_points:
                            continue

                        gases_for_slice = _unique_strings(
                            point.gas_name for point in slice_points
                        )
                        gases = [g for g in gases_requested if g in gases_for_slice]
                        if not gases:
                            continue

                        all_sense_voltages = _unique_sorted(
                            point.sense_voltage_v for point in slice_points
                        )
                        if args.voltages:
                            selected_voltages: List[float] = []
                            for requested in args.voltages:
                                matched = [
                                    value
                                    for value in all_sense_voltages
                                    if math.isclose(
                                        value,
                                        requested,
                                        rel_tol=0.0,
                                        abs_tol=1e-12,
                                    )
                                ]
                                if matched:
                                    selected_voltages.append(matched[0])
                                else:
                                    print(
                                        f"[plot-curves] warning: requested sense voltage not found for "
                                        f"wire={wire_family}, geom={geometry_label}, "
                                        f"field={field_voltage_v}: {requested}"
                                    )
                            if not selected_voltages:
                                print(
                                    f"[plot-curves] warning: no requested sense voltages found for "
                                    f"wire={wire_family}, geom={geometry_label}, "
                                    f"field={field_voltage_v}; skipping"
                                )
                                continue
                            sense_voltages = sorted(set(selected_voltages))
                        else:
                            if len(all_sense_voltages) <= 8:
                                sense_voltages = all_sense_voltages
                            else:
                                stride = max(1, len(all_sense_voltages) // 6)
                                auto = all_sense_voltages[::stride]
                                if all_sense_voltages[-1] not in auto:
                                    auto.append(all_sense_voltages[-1])
                                sense_voltages = sorted(set(auto))

                        for metric in ("visible", "peak_voltage", "snr", "gain"):
                            out_path = _plot_metric_vs_distance(
                                points=slice_points,
                                wire_family=wire_family,
                                geometry_label=geometry_label,
                                gases=gases,
                                orientation_name=orientation_name,
                                field_voltage_v=field_voltage_v,
                                sense_voltages=sense_voltages,
                                metric=metric,
                                title_prefix=args.title_prefix,
                                output_dir=output_dir,
                            )
                            written_paths.append(out_path)
                            print(f"[plot-curves] wrote {out_path}")

                        threshold_path = _plot_threshold_distance_vs_voltage(
                            points=slice_points,
                            wire_family=wire_family,
                            geometry_label=geometry_label,
                            gases=gases,
                            orientation_name=orientation_name,
                            field_voltage_v=field_voltage_v,
                            title_prefix=args.title_prefix,
                            output_dir=output_dir,
                        )
                        written_paths.append(threshold_path)
                        print(f"[plot-curves] wrote {threshold_path}")

    print(f"[plot-curves] total_written={len(written_paths)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())