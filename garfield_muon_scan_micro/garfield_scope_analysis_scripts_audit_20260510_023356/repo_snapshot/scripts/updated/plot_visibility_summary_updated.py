#!/usr/bin/env python3
"""
Plot summary-level visibility metrics from collected scans.

Updated for the final collector/schema split between:
- saved-waveform metrics
- event-distribution metrics

Primary use
-----------
For fixed slices of:
- wire_family
- geometry_group / geometry_name
- orientation_name
- field_voltage_V

this script compares gases as a function of sense voltage.

Supported metric families
-------------------------
Backward-compatible aliases:
- visible_fraction            -> waveform_visible_fraction
- median_peak_voltage         -> waveform_peak_voltage
- median_snr                  -> waveform_snr
- median_gain                 -> waveform_gain

Explicit waveform metrics:
- waveform_visible_fraction
- waveform_peak_voltage
- waveform_snr
- waveform_gain

Explicit event-distribution metrics:
- event_visible_fraction
- event_peak_mean_voltage
- event_peak_median_voltage
- event_peak_p75_voltage
- event_peak_p90_voltage
- event_snr_mean
- event_snr_median
- event_gain_mean
- event_gain_median
- event_collected_charge_mean
- event_collected_charge_median

Percentile-band plots are available for:
- waveform_peak_band
- event_peak_band

Usage
-----
python scripts/plot_visibility_summary.py \
  --input-csv OUT/visibility_collected/all_macro/merged_points.csv \
  --output-dir OUT/visibility_plots/all_macro/summary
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
    distance_cm: float | None

    waveform_visible_fraction: float | None
    waveform_peak_voltage_v: float | None
    waveform_snr: float | None
    waveform_gain: float | None

    event_distribution_metrics_available: float | None
    event_visible_fraction: float | None
    event_peak_mean_voltage_v: float | None
    event_peak_median_voltage_v: float | None
    event_peak_p10_voltage_v: float | None
    event_peak_p75_voltage_v: float | None
    event_peak_p90_voltage_v: float | None
    event_snr_mean: float | None
    event_snr_median: float | None
    event_gain_mean: float | None
    event_gain_median: float | None
    event_collected_charge_mean_c: float | None
    event_collected_charge_median_c: float | None


METRIC_SPECS: dict[str, dict[str, object]] = {
    # Backward-compatible aliases
    "visible_fraction": {
        "title": "Visible fraction vs sense voltage",
        "ylabel": "Visible fraction",
        "filename": "visible_fraction_vs_voltage",
        "log_y": False,
        "kind": "series",
        "value_attr": "waveform_visible_fraction",
    },
    "median_peak_voltage": {
        "title": "Waveform peak voltage vs sense voltage",
        "ylabel": "Peak voltage [V]",
        "filename": "median_peak_voltage_vs_voltage",
        "log_y": True,
        "kind": "series",
        "value_attr": "waveform_peak_voltage_v",
    },
    "median_snr": {
        "title": "Waveform SNR vs sense voltage",
        "ylabel": "SNR",
        "filename": "median_snr_vs_voltage",
        "log_y": True,
        "kind": "series",
        "value_attr": "waveform_snr",
    },
    "median_gain": {
        "title": "Waveform gain vs sense voltage",
        "ylabel": "Gain",
        "filename": "median_gain_vs_voltage",
        "log_y": True,
        "kind": "series",
        "value_attr": "waveform_gain",
    },
    # Explicit waveform metrics
    "waveform_visible_fraction": {
        "title": "Waveform visible fraction vs sense voltage",
        "ylabel": "Visible fraction",
        "filename": "waveform_visible_fraction_vs_voltage",
        "log_y": False,
        "kind": "series",
        "value_attr": "waveform_visible_fraction",
    },
    "waveform_peak_voltage": {
        "title": "Waveform peak voltage vs sense voltage",
        "ylabel": "Peak voltage [V]",
        "filename": "waveform_peak_voltage_vs_voltage",
        "log_y": True,
        "kind": "series",
        "value_attr": "waveform_peak_voltage_v",
    },
    "waveform_snr": {
        "title": "Waveform SNR vs sense voltage",
        "ylabel": "SNR",
        "filename": "waveform_snr_vs_voltage",
        "log_y": True,
        "kind": "series",
        "value_attr": "waveform_snr",
    },
    "waveform_gain": {
        "title": "Waveform gain vs sense voltage",
        "ylabel": "Gain",
        "filename": "waveform_gain_vs_voltage",
        "log_y": True,
        "kind": "series",
        "value_attr": "waveform_gain",
    },
    # Event metrics
    "event_visible_fraction": {
        "title": "Event visible fraction vs sense voltage",
        "ylabel": "Event visible fraction",
        "filename": "event_visible_fraction_vs_voltage",
        "log_y": False,
        "kind": "series",
        "value_attr": "event_visible_fraction",
        "require_event_metrics": True,
    },
    "event_peak_mean_voltage": {
        "title": "Event mean peak voltage vs sense voltage",
        "ylabel": "Event mean peak voltage [V]",
        "filename": "event_peak_mean_voltage_vs_voltage",
        "log_y": True,
        "kind": "series",
        "value_attr": "event_peak_mean_voltage_v",
        "require_event_metrics": True,
    },
    "event_peak_median_voltage": {
        "title": "Event median peak voltage vs sense voltage",
        "ylabel": "Event median peak voltage [V]",
        "filename": "event_peak_median_voltage_vs_voltage",
        "log_y": True,
        "kind": "series",
        "value_attr": "event_peak_median_voltage_v",
        "require_event_metrics": True,
    },
    "event_peak_p75_voltage": {
        "title": "Event p75 peak voltage vs sense voltage",
        "ylabel": "Event p75 peak voltage [V]",
        "filename": "event_peak_p75_voltage_vs_voltage",
        "log_y": True,
        "kind": "series",
        "value_attr": "event_peak_p75_voltage_v",
        "require_event_metrics": True,
    },
    "event_peak_p90_voltage": {
        "title": "Event p90 peak voltage vs sense voltage",
        "ylabel": "Event p90 peak voltage [V]",
        "filename": "event_peak_p90_voltage_vs_voltage",
        "log_y": True,
        "kind": "series",
        "value_attr": "event_peak_p90_voltage_v",
        "require_event_metrics": True,
    },
    "event_snr_mean": {
        "title": "Event mean SNR vs sense voltage",
        "ylabel": "Event mean SNR",
        "filename": "event_snr_mean_vs_voltage",
        "log_y": True,
        "kind": "series",
        "value_attr": "event_snr_mean",
        "require_event_metrics": True,
    },
    "event_snr_median": {
        "title": "Event median SNR vs sense voltage",
        "ylabel": "Event median SNR",
        "filename": "event_snr_median_vs_voltage",
        "log_y": True,
        "kind": "series",
        "value_attr": "event_snr_median",
        "require_event_metrics": True,
    },
    "event_gain_mean": {
        "title": "Event mean gain vs sense voltage",
        "ylabel": "Event mean gain",
        "filename": "event_gain_mean_vs_voltage",
        "log_y": True,
        "kind": "series",
        "value_attr": "event_gain_mean",
        "require_event_metrics": True,
    },
    "event_gain_median": {
        "title": "Event median gain vs sense voltage",
        "ylabel": "Event median gain",
        "filename": "event_gain_median_vs_voltage",
        "log_y": True,
        "kind": "series",
        "value_attr": "event_gain_median",
        "require_event_metrics": True,
    },
    "event_collected_charge_mean": {
        "title": "Event mean collected charge vs sense voltage",
        "ylabel": "Event mean collected charge [C]",
        "filename": "event_collected_charge_mean_vs_voltage",
        "log_y": True,
        "kind": "series",
        "value_attr": "event_collected_charge_mean_c",
        "require_event_metrics": True,
    },
    "event_collected_charge_median": {
        "title": "Event median collected charge vs sense voltage",
        "ylabel": "Event median collected charge [C]",
        "filename": "event_collected_charge_median_vs_voltage",
        "log_y": True,
        "kind": "series",
        "value_attr": "event_collected_charge_median_c",
        "require_event_metrics": True,
    },
    # Band plots
    "waveform_peak_band": {
        "title": "Waveform peak voltage percentile band vs sense voltage",
        "ylabel": "Peak voltage [V]",
        "filename": "waveform_peak_band_vs_voltage",
        "log_y": True,
        "kind": "band",
        "p10_attr": "waveform_peak_voltage_v",
        "p50_attr": "waveform_peak_voltage_v",
        "p90_attr": "waveform_peak_voltage_v",
    },
    "event_peak_band": {
        "title": "Event peak voltage percentile band vs sense voltage",
        "ylabel": "Peak voltage [V]",
        "filename": "event_peak_band_vs_voltage",
        "log_y": True,
        "kind": "band",
        "p10_attr": "event_peak_p10_voltage_v",
        "p50_attr": "event_peak_median_voltage_v",
        "p90_attr": "event_peak_p90_voltage_v",
        "require_event_metrics": True,
    },
}

DEFAULT_METRICS = [
    "visible_fraction",
    "median_peak_voltage",
    "median_snr",
    "median_gain",
    "event_visible_fraction",
    "event_peak_p75_voltage",
    "event_peak_p90_voltage",
    "event_gain_mean",
    "event_peak_band",
]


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


def _wrap_plot_title(*parts: str, width: int = 68) -> str:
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
            "summary_waveform_visible",
            "summary_waveform_noisy_shaped_peak_V",
            "summary_waveform_visibility_snr",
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
            wire_family = ((row.get("wire_family") or "").strip() if has_wire_family else "") or "unknown_wire"
            geometry_group = ((row.get("geometry_group") or "").strip() if has_geometry_group else "")
            geometry_name = ((row.get("geometry_name") or "").strip() if has_geometry_name else "")
            geometry_label = geometry_name or geometry_group or wire_family
            gas_name = (row.get("gas_name") or "").strip()
            orientation_name = (row.get("orientation_name") or "").strip()

            sense_voltage_v = _to_float(
                row.get("sense_voltage_V") if has_sense_voltage else row.get("voltage_V")
            )
            if sense_voltage_v is None:
                sense_voltage_v = _to_float(row.get("voltage_V"))

            field_voltage_v = _to_float(row.get("field_voltage_V")) if has_field_voltage else None

            if not gas_name or not orientation_name or sense_voltage_v is None:
                continue

            event_distribution_metrics_available = _to_float(row.get("event_distribution_metrics_available"))
            if event_distribution_metrics_available is None:
                event_distribution_metrics_available = _to_float(row.get("event_aggregates_available"))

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
                    waveform_visible_fraction=_to_float(row.get("summary_waveform_visible")),
                    waveform_peak_voltage_v=_to_float(row.get("summary_waveform_noisy_shaped_peak_V")),
                    waveform_snr=_to_float(row.get("summary_waveform_visibility_snr")),
                    waveform_gain=_to_float(row.get("summary_effective_gain")),
                    event_distribution_metrics_available=event_distribution_metrics_available,
                    event_visible_fraction=_to_float(row.get("summary_event_visible_fraction")),
                    event_peak_mean_voltage_v=_to_float(row.get("summary_event_peak_mean_V")),
                    event_peak_median_voltage_v=_to_float(row.get("summary_event_peak_median_V")),
                    event_peak_p10_voltage_v=_to_float(row.get("event_peak_p10_V")),
                    event_peak_p75_voltage_v=_to_float(row.get("summary_event_peak_p75_V")),
                    event_peak_p90_voltage_v=_to_float(row.get("summary_event_peak_p90_V")),
                    event_snr_mean=_to_float(row.get("summary_event_snr_mean")),
                    event_snr_median=_to_float(row.get("summary_event_snr_median")),
                    event_gain_mean=_to_float(row.get("summary_event_gain_mean")),
                    event_gain_median=_to_float(row.get("summary_event_gain_median")),
                    event_collected_charge_mean_c=_to_float(row.get("summary_event_collected_charge_mean_C")),
                    event_collected_charge_median_c=_to_float(row.get("summary_event_collected_charge_median_C")),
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
        if sense_voltage_v is not None and not math.isclose(point.sense_voltage_v, sense_voltage_v, rel_tol=0.0, abs_tol=1e-12):
            continue
        if field_voltage_v is not ... and not _float_match(point.field_voltage_v, field_voltage_v):
            continue
        result.append(point)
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


def _log_output_dir(output_dir: Path) -> Path:
    return output_dir / "LOG"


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


def _maybe_draw_visible_threshold_line(
    ax: plt.Axes,
    *,
    show_visible_threshold_line: bool,
    visible_threshold_v: float,
) -> None:
    if not show_visible_threshold_line or visible_threshold_v <= 0.0:
        return
    ax.axhline(
        visible_threshold_v,
        linestyle="--",
        linewidth=1.5,
        alpha=0.8,
        label=f"visible threshold ({visible_threshold_v * 1000.0:.0f} mV)",
    )


def _row_supports_event_metrics(point: Point) -> bool:
    return point.event_distribution_metrics_available is not None and point.event_distribution_metrics_available > 0.5


def _aggregate_series(
    points: Sequence[Point],
    wire_family: str,
    geometry_label: str,
    gases: Sequence[str],
    orientation_name: str,
    field_voltage_v: float | None,
    value_attr: str,
    *,
    require_event_metrics: bool = False,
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
            if require_event_metrics:
                subset = [p for p in subset if _row_supports_event_metrics(p)]
            vals = [getattr(point, value_attr) for point in subset if getattr(point, value_attr) is not None]
            if not vals:
                continue
            # collector already gives one normalized row per point, so use mean over any remaining duplicates
            metric_value = sum(vals) / float(len(vals))
            xs.append(sense_voltage_v)
            ys.append(metric_value)
        result[gas_name] = (xs, ys)

    return result


def _aggregate_band(
    points: Sequence[Point],
    wire_family: str,
    geometry_label: str,
    gases: Sequence[str],
    orientation_name: str,
    field_voltage_v: float | None,
    p10_attr: str,
    p50_attr: str,
    p90_attr: str,
    *,
    require_event_metrics: bool = False,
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
            if require_event_metrics:
                subset = [p for p in subset if _row_supports_event_metrics(p)]
            p10_vals = [getattr(point, p10_attr) for point in subset if getattr(point, p10_attr) is not None]
            p50_vals = [getattr(point, p50_attr) for point in subset if getattr(point, p50_attr) is not None]
            p90_vals = [getattr(point, p90_attr) for point in subset if getattr(point, p90_attr) is not None]
            if not p10_vals or not p50_vals or not p90_vals:
                continue
            xs.append(sense_voltage_v)
            p10s.append(sum(p10_vals) / float(len(p10_vals)))
            p50s.append(sum(p50_vals) / float(len(p50_vals)))
            p90s.append(sum(p90_vals) / float(len(p90_vals)))
        result[gas_name] = (xs, p10s, p50s, p90s)

    return result


def _plot_series_metric(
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
    spec = METRIC_SPECS[metric_name]
    assert spec["kind"] == "series"

    series = _aggregate_series(
        points=points,
        wire_family=wire_family,
        geometry_label=geometry_label,
        gases=gases,
        orientation_name=orientation_name,
        field_voltage_v=field_voltage_v,
        value_attr=str(spec["value_attr"]),
        require_event_metrics=bool(spec.get("require_event_metrics", False)),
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

    if metric_name in {"median_peak_voltage", "waveform_peak_voltage", "event_peak_mean_voltage", "event_peak_median_voltage", "event_peak_p75_voltage", "event_peak_p90_voltage"}:
        _maybe_draw_visible_threshold_line(
            ax,
            show_visible_threshold_line=show_visible_threshold_line,
            visible_threshold_v=visible_threshold_v,
        )

    ax.set_xlabel("Sense voltage [V]")
    ax.set_ylabel(str(spec["ylabel"]))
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

    full_title = str(spec["title"])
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
        )
    )

    out_dir = _log_output_dir(output_dir) if log_y else output_dir
    out_path = _figure_path(
        output_dir=out_dir,
        stem=str(spec["filename"]),
        wire_family=wire_family,
        geometry_label=geometry_label,
        orientation_name=orientation_name,
        field_voltage_v=field_voltage_v,
    )
    fig.savefig(out_path, dpi=180)
    plt.close(fig)
    return out_path


def _plot_band_metric(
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
    spec = METRIC_SPECS[metric_name]
    assert spec["kind"] == "band"

    band = _aggregate_band(
        points=points,
        wire_family=wire_family,
        geometry_label=geometry_label,
        gases=gases,
        orientation_name=orientation_name,
        field_voltage_v=field_voltage_v,
        p10_attr=str(spec["p10_attr"]),
        p50_attr=str(spec["p50_attr"]),
        p90_attr=str(spec["p90_attr"]),
        require_event_metrics=bool(spec.get("require_event_metrics", False)),
    )

    fig, ax = plt.subplots(figsize=(6.8, 5.2), constrained_layout=True)
    wrote_any = False
    for gas_name in gases:
        xs, p10s, p50s, p90s = band.get(gas_name, ([], [], [], []))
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
    )

    ax.set_xlabel("Sense voltage [V]")
    ax.set_ylabel(str(spec["ylabel"]))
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

    full_title = str(spec["title"])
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
        )
    )

    out_dir = _log_output_dir(output_dir) if log_y else output_dir
    out_path = _figure_path(
        output_dir=out_dir,
        stem=str(spec["filename"]),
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
    parser.add_argument("--input-csv", required=True, type=Path)
    parser.add_argument("--output-dir", required=True, type=Path)
    parser.add_argument("--wire-families", nargs="*", default=None)
    parser.add_argument("--geometry-groups", nargs="*", default=None)
    parser.add_argument("--geometry-names", nargs="*", default=None)
    parser.add_argument("--field-voltages", nargs="*", type=float, default=None)
    parser.add_argument("--orientations", nargs="*", default=None)
    parser.add_argument("--gases", nargs="*", default=None)
    parser.add_argument("--metrics", nargs="*", default=DEFAULT_METRICS)
    parser.add_argument("--title-prefix", default="")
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

    for metric_name in args.metrics:
        if metric_name not in METRIC_SPECS:
            raise ValueError(f"Unsupported metric '{metric_name}'. Valid: {sorted(METRIC_SPECS)}")

    points = _read_points(input_csv)
    visible_threshold_v = args.visible_threshold_mv * 1.0e-3

    all_wire_families = _unique_strings(point.wire_family for point in points)
    wire_families = [wire for wire in (args.wire_families or all_wire_families) if wire in all_wire_families]

    all_geometry_groups = _unique_strings(point.geometry_group for point in points)
    geometry_groups = [name for name in (args.geometry_groups or all_geometry_groups) if name in all_geometry_groups]
    requested_geometry_names = set(args.geometry_names or [])

    all_gases = _unique_strings(point.gas_name for point in points)
    gases_requested = [gas for gas in (args.gases or all_gases) if gas in all_gases]

    all_orientations = _unique_strings(point.orientation_name for point in points)
    orientations = [name for name in (args.orientations or all_orientations) if name in all_orientations]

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
                print(f"[plot-summary] warning: requested field voltage not found in data: {requested}")
        if not matched:
            raise RuntimeError("No requested field-voltage slices were found in the data.")
        requested_field_slices = _unique_optional_floats(matched)

    written_paths: List[Path] = []

    for wire_family in wire_families:
        wire_points = _filter_points(points, wire_family=wire_family)
        if not wire_points:
            continue

        for geometry_group in geometry_groups:
            geometry_group_points = _filter_points(wire_points, geometry_group=geometry_group)
            if not geometry_group_points:
                continue

            geometry_labels_here = _unique_strings(point.geometry_label for point in geometry_group_points)
            if requested_geometry_names:
                geometry_labels = [
                    label for label in geometry_labels_here
                    if any(p.geometry_label == label and p.geometry_name in requested_geometry_names for p in geometry_group_points)
                ]
            else:
                geometry_labels = geometry_labels_here
            if not geometry_labels:
                continue

            for geometry_label in geometry_labels:
                geometry_points = _filter_points(geometry_group_points, geometry_label=geometry_label)
                if not geometry_points:
                    continue

                field_slices_here = _unique_optional_floats(point.field_voltage_v for point in geometry_points)
                if requested_field_slices is not None:
                    field_slices = [fv for fv in field_slices_here if any(_float_match(fv, req) for req in requested_field_slices)]
                else:
                    field_slices = field_slices_here

                for orientation_name in orientations:
                    orientation_points = _filter_points(geometry_points, orientation_name=orientation_name)
                    if not orientation_points:
                        continue

                    for field_voltage_v in field_slices:
                        slice_points = _filter_points(orientation_points, field_voltage_v=field_voltage_v)
                        if not slice_points:
                            continue

                        gases_for_slice = _unique_strings(point.gas_name for point in slice_points)
                        gases_to_plot = [g for g in gases_requested if g in gases_for_slice] or gases_for_slice
                        if not gases_to_plot:
                            continue

                        for metric_name in args.metrics:
                            spec = METRIC_SPECS[metric_name]
                            if str(spec["kind"]) == "series":
                                out_path = _plot_series_metric(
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

                                if bool(spec["log_y"]):
                                    log_path = _plot_series_metric(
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
                            else:
                                out_path = _plot_band_metric(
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

                                if bool(spec["log_y"]):
                                    log_path = _plot_band_metric(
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

    print(f"[plot-summary] total_written={len(written_paths)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
