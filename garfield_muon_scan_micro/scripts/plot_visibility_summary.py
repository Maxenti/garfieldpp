#!/usr/bin/env python3
"""
Plot summary-level visibility metrics from collected deterministic and/or ensemble scans.

Purpose
-------
This script produces compact summary plots that sit "above" the detailed maps and
curves. It is intended to answer questions like:

- For each gas, what fraction of events/points are visible vs sense voltage?
- For each gas, what is the median / percentile peak voltage vs sense voltage?
- How do gases compare at a glance for one wire family, one geometry slice,
  one field-voltage slice, and one orientation?

Supported inputs
----------------
This script reads the normalized merged CSV produced by:
- scripts/collect_visibility_results.py
- scripts/collect_visibility_results_csv.py

It works for:
- deterministic scans (one point per chosen distance/voltage/orientation)
- ensemble scans, if they have been collected into the same normalized schema

Interpretation notes
--------------------
For deterministic scans, "visible fraction" means:
    fraction of scanned points visible at a given slice and sense voltage

For ensemble scans, "visible fraction" means:
    fraction of sampled events visible at a given slice and sense voltage

So the same plotting machinery works for both, but the physical interpretation
depends on how the inputs were generated.

Primary outputs
---------------
For each fixed slice:
- wire_family
- geometry_group / geometry_name
- orientation_name
- field_voltage_V

this script writes:

Linear plots under:
    <output-dir>/

Log-y plots under:
    <output-dir>/LOG/

Files:
1. visible_fraction_vs_voltage__geom_<geom>__wire_<wire>__<orientation>__field_<field>.png
2. median_peak_voltage_vs_voltage__geom_<geom>__wire_<wire>__<orientation>__field_<field>.png
3. median_snr_vs_voltage__geom_<geom>__wire_<wire>__<orientation>__field_<field>.png
4. median_gain_vs_voltage__geom_<geom>__wire_<wire>__<orientation>__field_<field>.png
5. p10_p50_p90_peak_voltage_vs_voltage__geom_<geom>__wire_<wire>__<orientation>__field_<field>.png

Usage
-----
python scripts/plot_visibility_summary.py \
  --input-csv OUT/visibility_collected/all_macro/merged_points.csv \
  --output-dir OUT/visibility_plots/all_macro/summary

Optional:
  --wire-families 25um_carbon 20um_tungsten_0p3um_gold
  --geometry-groups three_wire_basic five_wire_basic
  --geometry-names three_wire_basic_25um_carbon_sense
  --field-voltages 0 -500 -1000
  --orientations parallel_to_wire transverse_crossing
  --gases air arco2_70_30 arco2_75_25
  --title-prefix "Visibility summary"
  --show-visible-threshold-line
  --visible-threshold-mv 20
"""

from __future__ import annotations

import argparse
import csv
import math
import re
import statistics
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
    distance_cm: float | None
    visible: float | None
    peak_voltage_v: float | None
    snr: float | None
    gain: float | None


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


def _wrap_plot_title(*parts: str, width: int = 65) -> str:
    words: list[str] = []
    for part in parts:
        text = (part or "").strip()
        if not text:
            continue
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
            "summary_visibility_visible",
            "summary_noisy_shaped_voltage_peak_V",
            "summary_visibility_snr",
            "summary_effective_gain",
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

            field_voltage_v = (
                _to_float(row.get("field_voltage_V")) if has_field_voltage else None
            )

            if not gas_name or not orientation_name or sense_voltage_v is None:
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
                    distance_cm=_to_float(row.get("distance_cm")),
                    visible=_to_float(row.get("summary_visibility_visible")),
                    peak_voltage_v=_to_float(
                        row.get("summary_noisy_shaped_voltage_peak_V")
                    ),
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


def _filter_points(
    points: Sequence[Point],
    *,
    wire_family: str | None = None,
    geometry_group: str | None = None,
    geometry_name: str | None = None,
    geometry_label: str | None = None,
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
        if geometry_label is not None and point.geometry_label != geometry_label:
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


def _median(values: Sequence[float]) -> float | None:
    if not values:
        return None
    return float(statistics.median(values))


def _quantile(values: Sequence[float], q: float) -> float | None:
    if not values:
        return None
    if q <= 0.0:
        return min(values)
    if q >= 1.0:
        return max(values)
    xs = sorted(values)
    pos = (len(xs) - 1) * q
    lo = int(math.floor(pos))
    hi = int(math.ceil(pos))
    if lo == hi:
        return xs[lo]
    frac = pos - lo
    return xs[lo] * (1.0 - frac) + xs[hi] * frac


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


def _log_output_dir(output_dir: Path) -> Path:
    return output_dir / "LOG"


def _aggregate_by_voltage(
    points: Sequence[Point],
    wire_family: str,
    geometry_label: str,
    gases: Sequence[str],
    orientation_name: str,
    field_voltage_v: float | None,
    metric_name: str,
) -> Dict[str, Tuple[List[float], List[float]]]:
    result: Dict[str, Tuple[List[float], List[float]]] = {}

    all_voltages = _unique_sorted(
        point.sense_voltage_v
        for point in points
        if point.wire_family == wire_family
        and point.geometry_label == geometry_label
        and point.orientation_name == orientation_name
        and _float_match(point.field_voltage_v, field_voltage_v)
    )

    for gas_name in gases:
        xs: List[float] = []
        ys: List[float] = []
        for sense_voltage_v in all_voltages:
            subset = _filter_points(
                points,
                wire_family=wire_family,
                geometry_label=geometry_label,
                gas_name=gas_name,
                orientation_name=orientation_name,
                sense_voltage_v=sense_voltage_v,
                field_voltage_v=field_voltage_v,
            )
            if not subset:
                continue

            if metric_name == "visible_fraction":
                vals = [point.visible for point in subset if point.visible is not None]
                if not vals:
                    continue
                metric_value = sum(vals) / float(len(vals))
            elif metric_name == "median_peak_voltage":
                vals = [
                    point.peak_voltage_v
                    for point in subset
                    if point.peak_voltage_v is not None
                ]
                metric_value = _median(vals)
            elif metric_name == "median_snr":
                vals = [point.snr for point in subset if point.snr is not None]
                metric_value = _median(vals)
            elif metric_name == "median_gain":
                vals = [point.gain for point in subset if point.gain is not None]
                metric_value = _median(vals)
            else:
                raise KeyError(f"Unsupported aggregate metric: {metric_name}")

            if metric_value is None:
                continue
            xs.append(sense_voltage_v)
            ys.append(metric_value)

        result[gas_name] = (xs, ys)

    return result


def _aggregate_peak_voltage_band(
    points: Sequence[Point],
    wire_family: str,
    geometry_label: str,
    gases: Sequence[str],
    orientation_name: str,
    field_voltage_v: float | None,
) -> Dict[str, Tuple[List[float], List[float], List[float], List[float]]]:
    result: Dict[str, Tuple[List[float], List[float], List[float], List[float]]] = {}

    all_voltages = _unique_sorted(
        point.sense_voltage_v
        for point in points
        if point.wire_family == wire_family
        and point.geometry_label == geometry_label
        and point.orientation_name == orientation_name
        and _float_match(point.field_voltage_v, field_voltage_v)
    )

    for gas_name in gases:
        xs: List[float] = []
        p10s: List[float] = []
        p50s: List[float] = []
        p90s: List[float] = []
        for sense_voltage_v in all_voltages:
            subset = _filter_points(
                points,
                wire_family=wire_family,
                geometry_label=geometry_label,
                gas_name=gas_name,
                orientation_name=orientation_name,
                sense_voltage_v=sense_voltage_v,
                field_voltage_v=field_voltage_v,
            )
            vals = [
                point.peak_voltage_v
                for point in subset
                if point.peak_voltage_v is not None
            ]
            if not vals:
                continue
            p10 = _quantile(vals, 0.10)
            p50 = _quantile(vals, 0.50)
            p90 = _quantile(vals, 0.90)
            if p10 is None or p50 is None or p90 is None:
                continue
            xs.append(sense_voltage_v)
            p10s.append(p10)
            p50s.append(p50)
            p90s.append(p90)

        result[gas_name] = (xs, p10s, p50s, p90s)

    return result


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


def _filter_positive_band(
    xs: Sequence[float],
    p10s: Sequence[float],
    p50s: Sequence[float],
    p90s: Sequence[float],
) -> tuple[List[float], List[float], List[float], List[float]]:
    out_xs: List[float] = []
    out_p10s: List[float] = []
    out_p50s: List[float] = []
    out_p90s: List[float] = []

    for x, p10, p50, p90 in zip(xs, p10s, p50s, p90s):
        if (
            p10 is not None and p50 is not None and p90 is not None
            and math.isfinite(p10) and math.isfinite(p50) and math.isfinite(p90)
            and p10 > 0.0 and p50 > 0.0 and p90 > 0.0
        ):
            out_xs.append(x)
            out_p10s.append(p10)
            out_p50s.append(p50)
            out_p90s.append(p90)

    return out_xs, out_p10s, out_p50s, out_p90s


def _configure_y_axis(ax: plt.Axes, log_y: bool) -> None:
    if log_y:
        ax.set_yscale("log")
    else:
        ax.yaxis.set_major_locator(mticker.MaxNLocator(nbins=7))


def _maybe_draw_visible_threshold_line(
    ax: plt.Axes,
    *,
    show_visible_threshold_line: bool,
    visible_threshold_v: float,
    log_y: bool,
) -> None:
    if not show_visible_threshold_line:
        return
    if visible_threshold_v <= 0.0:
        return
    if log_y and visible_threshold_v <= 0.0:
        return
    ax.axhline(
        visible_threshold_v,
        linestyle="--",
        linewidth=1.5,
        alpha=0.8,
        label=f"visible threshold ({visible_threshold_v * 1000.0:.0f} mV)",
    )


def _plot_summary_metric(
    points: Sequence[Point],
    wire_family: str,
    geometry_label: str,
    gases: Sequence[str],
    orientation_name: str,
    field_voltage_v: float | None,
    metric_name: str,
    title_prefix: str,
    output_dir: Path,
    *,
    log_y: bool = False,
    show_visible_threshold_line: bool = False,
    visible_threshold_v: float = 0.020,
) -> Path:
    meta = {
        "visible_fraction": (
            "Visible fraction vs sense voltage",
            "Visible fraction",
            "visible_fraction_vs_voltage",
        ),
        "median_peak_voltage": (
            "Median peak voltage vs sense voltage",
            "Median peak voltage [V]",
            "median_peak_voltage_vs_voltage",
        ),
        "median_snr": (
            "Median SNR vs sense voltage",
            "Median SNR",
            "median_snr_vs_voltage",
        ),
        "median_gain": (
            "Median gain vs sense voltage",
            "Median gain",
            "median_gain_vs_voltage",
        ),
    }
    if metric_name not in meta:
        raise ValueError(f"Unsupported summary metric: {metric_name}")

    title, ylabel, stem = meta[metric_name]
    series = _aggregate_by_voltage(
        points=points,
        wire_family=wire_family,
        geometry_label=geometry_label,
        gases=gases,
        orientation_name=orientation_name,
        field_voltage_v=field_voltage_v,
        metric_name=metric_name,
    )

    fig, ax = plt.subplots(figsize=(6.8, 5.2), constrained_layout=True)
    wrote_any = False
    for gas_name in gases:
        xs, ys = series.get(gas_name, ([], []))
        if log_y:
            xs, ys = _filter_positive_pairs(xs, ys)
        if not xs:
            continue
        ax.plot(xs, ys, marker="o", linewidth=1.8, markersize=4, label=gas_name)
        wrote_any = True

    if metric_name == "median_peak_voltage":
        _maybe_draw_visible_threshold_line(
            ax,
            show_visible_threshold_line=show_visible_threshold_line,
            visible_threshold_v=visible_threshold_v,
            log_y=log_y,
        )

    ax.set_xlabel("Sense voltage [V]")
    ax.set_ylabel(ylabel)
    ax.grid(True, alpha=0.3, which="both")
    if wrote_any or (metric_name == "median_peak_voltage" and show_visible_threshold_line):
        ax.legend(loc="best")
    else:
        ax.text(
            0.5,
            0.5,
            "No positive data" if log_y else "No data",
            transform=ax.transAxes,
            ha="center",
            va="center",
        )
    ax.xaxis.set_major_locator(mticker.MaxNLocator(nbins=7))
    _configure_y_axis(ax, log_y)

    full_title = title
    if title_prefix:
        full_title = f"{title_prefix} — {full_title}"
    if log_y:
        full_title = f"{full_title} (log y)"
    ax.set_title(
        _wrap_plot_title(
            full_title,
            f"geom={geometry_label}",
            f"wire={wire_family}",
            f"orientation={orientation_name}",
            _field_voltage_label(field_voltage_v),
            width=65,
        )
    )

    out_dir = _log_output_dir(output_dir) if log_y else output_dir
    out_path = _figure_path(
        output_dir=out_dir,
        stem=stem,
        wire_family=wire_family,
        geometry_label=geometry_label,
        orientation_name=orientation_name,
        field_voltage_v=field_voltage_v,
    )
    fig.savefig(out_path, dpi=180)
    plt.close(fig)
    return out_path


def _plot_peak_voltage_band(
    points: Sequence[Point],
    wire_family: str,
    geometry_label: str,
    gases: Sequence[str],
    orientation_name: str,
    field_voltage_v: float | None,
    title_prefix: str,
    output_dir: Path,
    *,
    log_y: bool = False,
    show_visible_threshold_line: bool = False,
    visible_threshold_v: float = 0.020,
) -> Path:
    series = _aggregate_peak_voltage_band(
        points=points,
        wire_family=wire_family,
        geometry_label=geometry_label,
        gases=gases,
        orientation_name=orientation_name,
        field_voltage_v=field_voltage_v,
    )

    fig, ax = plt.subplots(figsize=(6.8, 5.2), constrained_layout=True)
    wrote_any = False
    for gas_name in gases:
        xs, p10s, p50s, p90s = series.get(gas_name, ([], [], [], []))
        if log_y:
            xs, p10s, p50s, p90s = _filter_positive_band(xs, p10s, p50s, p90s)
        if not xs:
            continue
        ax.plot(xs, p50s, marker="o", linewidth=1.8, markersize=4, label=f"{gas_name} median")
        ax.fill_between(xs, p10s, p90s, alpha=0.2)
        wrote_any = True

    _maybe_draw_visible_threshold_line(
        ax,
        show_visible_threshold_line=show_visible_threshold_line,
        visible_threshold_v=visible_threshold_v,
        log_y=log_y,
    )

    ax.set_xlabel("Sense voltage [V]")
    ax.set_ylabel("Peak voltage [V]")
    ax.grid(True, alpha=0.3, which="both")
    if wrote_any or show_visible_threshold_line:
        ax.legend(loc="best")
    else:
        ax.text(
            0.5,
            0.5,
            "No positive data" if log_y else "No data",
            transform=ax.transAxes,
            ha="center",
            va="center",
        )
    ax.xaxis.set_major_locator(mticker.MaxNLocator(nbins=7))
    _configure_y_axis(ax, log_y)

    title = "Peak voltage percentile band vs sense voltage"
    if title_prefix:
        title = f"{title_prefix} — {title}"
    if log_y:
        title = f"{title} (log y)"
    ax.set_title(
        _wrap_plot_title(
            title,
            f"geom={geometry_label}",
            f"wire={wire_family}",
            f"orientation={orientation_name}",
            _field_voltage_label(field_voltage_v),
            width=65,
        )
    )

    out_dir = _log_output_dir(output_dir) if log_y else output_dir
    out_path = _figure_path(
        output_dir=out_dir,
        stem="p10_p50_p90_peak_voltage_vs_voltage",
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
        description="Plot summary visibility metrics from merged visibility scan CSV."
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
    parser.add_argument(
        "--show-visible-threshold-line",
        action="store_true",
        help="Draw a horizontal visible-threshold line on peak-voltage plots.",
    )
    parser.add_argument(
        "--visible-threshold-mv",
        type=float,
        default=20.0,
        help="Visible-threshold line value in mV for peak-voltage plots (default: 20).",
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
    visible_threshold_v = args.visible_threshold_mv * 1.0e-3

    all_wire_families = _unique_strings(point.wire_family for point in points)
    if args.wire_families:
        wire_families = [wire for wire in args.wire_families if wire in all_wire_families]
        missing = sorted(set(args.wire_families).difference(all_wire_families))
        if missing:
            print(f"[plot-summary] warning: requested wire families not found: {missing}")
        if not wire_families:
            raise RuntimeError("No requested wire families were found in the data.")
    else:
        wire_families = all_wire_families

    all_geometry_groups = _unique_strings(point.geometry_group for point in points)
    if args.geometry_groups:
        geometry_groups = [name for name in args.geometry_groups if name in all_geometry_groups]
        missing = sorted(set(args.geometry_groups).difference(all_geometry_groups))
        if missing:
            print(f"[plot-summary] warning: requested geometry groups not found: {missing}")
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
            print(f"[plot-summary] warning: requested gases not found: {missing}")
        if not gases_requested:
            raise RuntimeError("No requested gases were found in the data.")
    else:
        gases_requested = all_gases

    all_orientations = _unique_strings(point.orientation_name for point in points)
    if args.orientations:
        orientations = [name for name in args.orientations if name in all_orientations]
        missing = sorted(set(args.orientations).difference(all_orientations))
        if missing:
            print(f"[plot-summary] warning: requested orientations not found: {missing}")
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
                    f"[plot-summary] warning: requested field voltage not found in data: {requested}"
                )
        if not matched:
            raise RuntimeError("No requested field-voltage slices were found in the data.")
        requested_field_slices = _unique_optional_floats(matched)

    written_paths: List[Path] = []

    for wire_family in wire_families:
        wire_points = _filter_points(points, wire_family=wire_family)
        if not wire_points:
            print(f"[plot-summary] warning: no data for wire={wire_family}; skipping")
            continue

        for geometry_group in geometry_groups:
            geometry_group_points = _filter_points(wire_points, geometry_group=geometry_group)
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
                        p.geometry_label == label and p.geometry_name in requested_geometry_names
                        for p in geometry_group_points
                    )
                ]
            else:
                geometry_labels = geometry_labels_here

            if not geometry_labels:
                continue

            for geometry_label in geometry_labels:
                geometry_points = _filter_points(
                    geometry_group_points,
                    geometry_label=geometry_label,
                )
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
                        print(
                            f"[plot-summary] warning: no data for geom={geometry_label}, "
                            f"wire={wire_family}, orientation={orientation_name}; skipping"
                        )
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
                        gases_to_plot = [
                            g for g in gases_requested if g in gases_for_slice
                        ] or gases_for_slice
                        if not gases_to_plot:
                            continue

                        for metric_name in (
                            "visible_fraction",
                            "median_peak_voltage",
                            "median_snr",
                            "median_gain",
                        ):
                            out_path = _plot_summary_metric(
                                points=slice_points,
                                wire_family=wire_family,
                                geometry_label=geometry_label,
                                gases=gases_to_plot,
                                orientation_name=orientation_name,
                                field_voltage_v=field_voltage_v,
                                metric_name=metric_name,
                                title_prefix=args.title_prefix,
                                output_dir=output_dir,
                                log_y=False,
                                show_visible_threshold_line=args.show_visible_threshold_line,
                                visible_threshold_v=visible_threshold_v,
                            )
                            written_paths.append(out_path)
                            print(f"[plot-summary] wrote {out_path}")

                            log_path = _plot_summary_metric(
                                points=slice_points,
                                wire_family=wire_family,
                                geometry_label=geometry_label,
                                gases=gases_to_plot,
                                orientation_name=orientation_name,
                                field_voltage_v=field_voltage_v,
                                metric_name=metric_name,
                                title_prefix=args.title_prefix,
                                output_dir=output_dir,
                                log_y=True,
                                show_visible_threshold_line=args.show_visible_threshold_line,
                                visible_threshold_v=visible_threshold_v,
                            )
                            written_paths.append(log_path)
                            print(f"[plot-summary] wrote {log_path}")

                        band_path = _plot_peak_voltage_band(
                            points=slice_points,
                            wire_family=wire_family,
                            geometry_label=geometry_label,
                            gases=gases_to_plot,
                            orientation_name=orientation_name,
                            field_voltage_v=field_voltage_v,
                            title_prefix=args.title_prefix,
                            output_dir=output_dir,
                            log_y=False,
                            show_visible_threshold_line=args.show_visible_threshold_line,
                            visible_threshold_v=visible_threshold_v,
                        )
                        written_paths.append(band_path)
                        print(f"[plot-summary] wrote {band_path}")

                        band_log_path = _plot_peak_voltage_band(
                            points=slice_points,
                            wire_family=wire_family,
                            geometry_label=geometry_label,
                            gases=gases_to_plot,
                            orientation_name=orientation_name,
                            field_voltage_v=field_voltage_v,
                            title_prefix=args.title_prefix,
                            output_dir=output_dir,
                            log_y=True,
                            show_visible_threshold_line=args.show_visible_threshold_line,
                            visible_threshold_v=visible_threshold_v,
                        )
                        written_paths.append(band_log_path)
                        print(f"[plot-summary] wrote {band_log_path}")

    print(f"[plot-summary] total_written={len(written_paths)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())