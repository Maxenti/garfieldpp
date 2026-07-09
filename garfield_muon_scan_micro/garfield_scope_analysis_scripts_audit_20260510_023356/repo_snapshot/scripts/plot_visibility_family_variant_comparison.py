#!/usr/bin/env python3
"""
Plot per-family comparison curves for the two sense-wire variants.

Purpose
-------
For each shared geometry family bucket (for example: three_wire_basic,
five_wire_basic, seven_wire_basic, nine_wire_basic), compare the explicit
sense-wire variants within that family:

- *_25um_carbon_sense
- *_7p7um_carbon_0p3um_nickel_sense

for fixed slices of:
- gas_name
- orientation_name
- distance_cm
- field_voltage_V

This script expects the collector to provide:
- geometry_group = shared family bucket (e.g. five_wire_basic)
- geometry_name  = explicit variant name
  (e.g. five_wire_basic_25um_carbon_sense)

Metrics
-------
- visible_fraction
- median_peak_voltage
- median_snr
- median_gain

Usage
-----
python scripts/plot_visibility_family_variant_comparison.py \
  --input-csv OUT/collected_multiwire_basic_refine/merged_points.csv \
  --output-dir OUT/visibility_plots_multiwire_basic_refine/family_variant_comparison \
  --families three_wire_basic five_wire_basic seven_wire_basic nine_wire_basic \
  --gases arco2_85_15 \
  --orientations transverse_crossing \
  --distances 0.1 0.5 1.0 \
  --field-voltages 0 -100 -200 -300 -400 -500 -600 -700 -800 -900 -1000 \
  --metrics visible_fraction median_peak_voltage median_snr median_gain \
  --show-peak-threshold-line \
  --peak-threshold-mv 30 \
  --title-prefix "Multiwire family variant comparison"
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
    "visible_fraction": {
        "title": "Visible fraction",
        "ylabel": "Visible fraction",
        "filename": "visible_fraction",
        "log_y": False,
    },
    "median_peak_voltage": {
        "title": "Median peak voltage",
        "ylabel": "Median peak voltage [V]",
        "filename": "median_peak_voltage",
        "log_y": True,
    },
    "median_snr": {
        "title": "Median SNR",
        "ylabel": "Median SNR",
        "filename": "median_snr",
        "log_y": True,
    },
    "median_gain": {
        "title": "Median gain",
        "ylabel": "Median gain",
        "filename": "median_gain",
        "log_y": True,
    },
}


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
        out = float(text)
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


def _wrap_plot_title(*parts: str, width: int = 78) -> str:
    words: list[str] = []
    for part in parts:
        text = (part or "").strip()
        if text:
            words.extend(text.split())
    if not words:
        return ""
    lines: list[str] = []
    current = words[0]
    for word in words[1:]:
        candidate = f"{current} {word}"
        if len(candidate) <= width:
            current = candidate
        else:
            lines.append(current)
            current = word
    lines.append(current)
    return "\n".join(lines)


def _median(values: Sequence[float]) -> float | None:
    return float(statistics.median(values)) if values else None


def _read_points(path: Path) -> List[Point]:
    points: List[Point] = []
    with path.open("r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f)
        required = {
            "gas_name",
            "orientation_name",
            "distance_cm",
            "field_voltage_V",
            "voltage_V",
            "summary_effective_gain",
            "summary_noisy_shaped_voltage_peak_V",
            "summary_visibility_snr",
            "summary_visibility_visible",
        }
        missing = required.difference(reader.fieldnames or [])
        if missing:
            raise ValueError(f"Missing required columns in {path}: {sorted(missing)}")

        fields = set(reader.fieldnames or [])
        has_wire_family = "wire_family" in fields
        has_geometry_group = "geometry_group" in fields
        has_geometry_name = "geometry_name" in fields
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

            field_voltage_v = _to_float(row.get("field_voltage_V"))
            distance_cm = _to_float(row.get("distance_cm"))

            if not gas_name or not orientation_name:
                continue
            if sense_voltage_v is None or field_voltage_v is None or distance_cm is None:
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
    geometry_group: str | None = None,
    gas_name: str | None = None,
    orientation_name: str | None = None,
    distance_cm: float | None = None,
    field_voltage_v: float | None = None,
) -> List[Point]:
    out: List[Point] = []
    for p in points:
        if geometry_group is not None and p.geometry_group != geometry_group:
            continue
        if gas_name is not None and p.gas_name != gas_name:
            continue
        if orientation_name is not None and p.orientation_name != orientation_name:
            continue
        if distance_cm is not None and not math.isclose(p.distance_cm, distance_cm, rel_tol=0.0, abs_tol=1e-12):
            continue
        if field_voltage_v is not None:
            if p.field_voltage_v is None or not math.isclose(p.field_voltage_v, field_voltage_v, rel_tol=0.0, abs_tol=1e-12):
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


def _variant_label(geometry_name: str) -> str:
    text = (geometry_name or "").strip()
    if text.endswith("_25um_carbon_sense"):
        return "25 um carbon"
    if text.endswith("_7p7um_carbon_0p3um_nickel_sense"):
        return "7.7 um carbon + 0.3 um nickel"
    if text.endswith("_20um_tungsten_0p3um_gold_sense"):
        return "20 um tungsten + 0.3 um gold"
    return text


def _configure_y_axis(ax: plt.Axes, log_y: bool) -> None:
    if log_y:
        ax.set_yscale("log")
    else:
        ax.yaxis.set_major_locator(mticker.MaxNLocator(nbins=7))


def _filter_positive_pairs(xs: Sequence[float], ys: Sequence[float]) -> tuple[List[float], List[float]]:
    out_xs: List[float] = []
    out_ys: List[float] = []
    for x, y in zip(xs, ys):
        if y is None:
            continue
        if y > 0.0 and math.isfinite(y):
            out_xs.append(x)
            out_ys.append(y)
    return out_xs, out_ys


def _figure_path(
    output_dir: Path,
    stem: str,
    family: str,
    gas_name: str,
    orientation_name: str,
    distance_cm: float,
    field_voltage_v: float,
) -> Path:
    output_dir.mkdir(parents=True, exist_ok=True)
    return output_dir / (
        f"{stem}"
        f"__family_{_sanitize_token(family)}"
        f"__gas_{_sanitize_token(gas_name)}"
        f"__{_sanitize_token(orientation_name)}"
        f"__dist_{_sanitize_token(_format_float_token(distance_cm))}"
        f"__field_{_sanitize_token(_format_float_token(field_voltage_v))}.png"
    )


def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Plot per-family comparison curves for sense-wire variants.")
    parser.add_argument("--input-csv", required=True, type=Path)
    parser.add_argument("--output-dir", required=True, type=Path)
    parser.add_argument("--families", nargs="*", default=None, help="Geometry family buckets, e.g. five_wire_basic.")
    parser.add_argument("--gases", nargs="*", default=None)
    parser.add_argument("--orientations", nargs="*", default=None)
    parser.add_argument("--distances", nargs="*", type=float, default=None)
    parser.add_argument("--field-voltages", nargs="*", type=float, default=None)
    parser.add_argument("--metrics", nargs="*", default=list(METRIC_SPECS.keys()))
    parser.add_argument("--title-prefix", default="")
    parser.add_argument(
        "--show-peak-threshold-line",
        action="store_true",
        help="Draw a horizontal threshold line on median peak-voltage plots.",
    )
    parser.add_argument(
        "--peak-threshold-mv",
        type=float,
        default=30.0,
        help="Threshold line value in mV for median peak-voltage plots (default: 30).",
    )
    return parser


def main(argv: Sequence[str] | None = None) -> int:
    args = build_arg_parser().parse_args(argv)
    if not args.input_csv.exists():
        raise FileNotFoundError(args.input_csv)

    for metric in args.metrics:
        if metric not in METRIC_SPECS:
            raise ValueError(f"Unsupported metric '{metric}'")

    points = _read_points(args.input_csv.resolve())
    peak_threshold_v = args.peak_threshold_mv * 1.0e-3

    families = [g for g in (args.families or _unique_strings(p.geometry_group for p in points))]
    gases = [g for g in (args.gases or _unique_strings(p.gas_name for p in points))]
    orientations = [o for o in (args.orientations or _unique_strings(p.orientation_name for p in points))]
    all_distances = _unique_sorted(p.distance_cm for p in points)
    all_fields = _unique_sorted(p.field_voltage_v for p in points if p.field_voltage_v is not None)

    distances = all_distances if args.distances is None else [
        d for d in all_distances if any(math.isclose(d, req, rel_tol=0.0, abs_tol=1e-12) for req in args.distances)
    ]
    field_voltages = all_fields if args.field_voltages is None else [
        fv for fv in all_fields if any(math.isclose(fv, req, rel_tol=0.0, abs_tol=1e-12) for req in args.field_voltages)
    ]

    written: List[Path] = []

    for family in families:
        family_points = _filter_points(points, geometry_group=family)
        if not family_points:
            continue

        variant_names = _unique_strings(p.geometry_name or p.geometry_label for p in family_points)
        if len(variant_names) < 2:
            print(f"[family-variant-comparison] warning: family={family} has fewer than 2 variants; found {variant_names}")

        for gas_name in gases:
            gas_points = _filter_points(family_points, gas_name=gas_name)
            if not gas_points:
                continue

            for orientation in orientations:
                orient_points = _filter_points(gas_points, orientation_name=orientation)
                if not orient_points:
                    continue

                for distance_cm in distances:
                    dist_points = _filter_points(orient_points, distance_cm=distance_cm)
                    if not dist_points:
                        continue

                    for field_voltage_v in field_voltages:
                        slice_points = _filter_points(dist_points, field_voltage_v=field_voltage_v)
                        if not slice_points:
                            continue

                        sense_values = _unique_sorted(p.sense_voltage_v for p in slice_points)

                        for metric in args.metrics:
                            spec = METRIC_SPECS[metric]
                            log_y = bool(spec["log_y"])

                            fig, ax = plt.subplots(figsize=(7.0, 5.2), constrained_layout=True)
                            wrote_any = False

                            for variant_name in variant_names:
                                variant_points = [
                                    p for p in slice_points
                                    if (p.geometry_name or p.geometry_label) == variant_name
                                ]
                                xs: List[float] = []
                                ys: List[float] = []

                                for sense_v in sense_values:
                                    subset = [
                                        p for p in variant_points
                                        if math.isclose(p.sense_voltage_v, sense_v, rel_tol=0.0, abs_tol=1e-12)
                                    ]
                                    y = _metric_value(subset, metric)
                                    if y is None:
                                        continue
                                    xs.append(sense_v)
                                    ys.append(y)

                                if log_y:
                                    xs, ys = _filter_positive_pairs(xs, ys)

                                if xs:
                                    ax.plot(
                                        xs,
                                        ys,
                                        marker="o",
                                        linewidth=1.8,
                                        markersize=4,
                                        label=_variant_label(variant_name),
                                    )
                                    wrote_any = True

                            if metric == "median_peak_voltage" and args.show_peak_threshold_line and peak_threshold_v > 0.0:
                                ax.axhline(
                                    peak_threshold_v,
                                    linestyle="--",
                                    linewidth=1.5,
                                    alpha=0.8,
                                    label=f"{args.peak_threshold_mv:.0f} mV threshold",
                                )

                            ax.set_xlabel("Sense voltage [V]")
                            ax.set_ylabel(spec["ylabel"])
                            ax.grid(True, alpha=0.3, which="both" if log_y else "major")
                            ax.xaxis.set_major_locator(mticker.MaxNLocator(nbins=7))
                            _configure_y_axis(ax, log_y)

                            if wrote_any or (metric == "median_peak_voltage" and args.show_peak_threshold_line):
                                ax.legend(loc="best", fontsize=8)
                            else:
                                ax.text(
                                    0.5,
                                    0.5,
                                    "No positive data" if log_y else "No data",
                                    transform=ax.transAxes,
                                    ha="center",
                                    va="center",
                                )

                            title = spec["title"]
                            if args.title_prefix:
                                title = f"{args.title_prefix} — {title}"
                            if log_y:
                                title = f"{title} (log y)"

                            ax.set_title(
                                _wrap_plot_title(
                                    title,
                                    f"family={family}",
                                    f"gas={gas_name}",
                                    f"orientation={orientation}",
                                    f"distance={distance_cm:g} cm",
                                    f"field={field_voltage_v:g} V",
                                )
                            )

                            out_path = _figure_path(
                                args.output_dir.resolve(),
                                spec["filename"],
                                family,
                                gas_name,
                                orientation,
                                distance_cm,
                                field_voltage_v,
                            )
                            fig.savefig(out_path, dpi=180)
                            plt.close(fig)
                            written.append(out_path)
                            print(f"[family-variant-comparison] wrote {out_path}")

    print(f"[family-variant-comparison] total_written={len(written)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())