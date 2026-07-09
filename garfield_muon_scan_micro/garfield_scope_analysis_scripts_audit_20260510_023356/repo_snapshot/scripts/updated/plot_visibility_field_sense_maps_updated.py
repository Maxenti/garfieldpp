
from __future__ import annotations

import argparse
import csv
import math
import re
import statistics
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable, List, Sequence, Callable

import matplotlib.pyplot as plt
import matplotlib.ticker as mticker
from matplotlib.colors import LogNorm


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
    waveform_visible: float | None
    waveform_peak_voltage_v: float | None
    waveform_snr: float | None
    waveform_gain: float | None
    event_visible_fraction: float | None
    event_peak_mean_v: float | None
    event_peak_median_v: float | None
    event_peak_p75_v: float | None
    event_peak_p90_v: float | None
    event_snr_mean: float | None
    event_snr_median: float | None
    event_gain_mean: float | None
    event_gain_median: float | None
    event_collected_charge_mean_c: float | None
    event_collected_charge_median_c: float | None
    event_distribution_metrics_available: float | None
    summary_observable_mode: str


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


def _wrap_plot_title(*parts: str, width: int = 78) -> str:
    words: list[str] = []
    for part in parts:
        part = (part or "").strip()
        if part:
            words.extend(part.split())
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
    if not values:
        return None
    return float(statistics.median(values))


def _unique_sorted(values: Iterable[float]) -> List[float]:
    return sorted(set(values))


def _unique_strings(values: Iterable[str]) -> List[str]:
    return sorted(set(values))


def _filter_points(
    points: Sequence[Point],
    *,
    wire_family: str | None = None,
    geometry_group: str | None = None,
    geometry_name: str | None = None,
    geometry_label: str | None = None,
    gas_name: str | None = None,
    orientation_name: str | None = None,
    distance_cm: float | None = None,
    field_voltage_v: float | None = None,
) -> List[Point]:
    out: List[Point] = []
    for p in points:
        if wire_family is not None and p.wire_family != wire_family:
            continue
        if geometry_group is not None and p.geometry_group != geometry_group:
            continue
        if geometry_name is not None and p.geometry_name != geometry_name:
            continue
        if geometry_label is not None and p.geometry_label != geometry_label:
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


METRIC_SPECS = {
    # Backward-compatible legacy aliases (saved waveform / legacy summary fields).
    "visible_fraction": {
        "title": "Waveform visible fraction",
        "ylabel": "Waveform visible fraction",
        "filename": "waveform_visible_fraction",
        "log_y": False,
        "extractor": lambda p: p.waveform_visible,
        "aggregate": "mean",
    },
    "median_peak_voltage": {
        "title": "Waveform noisy shaped peak voltage",
        "ylabel": "Waveform noisy shaped peak voltage [V]",
        "filename": "waveform_peak_voltage",
        "log_y": True,
        "extractor": lambda p: p.waveform_peak_voltage_v,
        "aggregate": "median",
    },
    "median_snr": {
        "title": "Waveform visibility SNR",
        "ylabel": "Waveform visibility SNR",
        "filename": "waveform_snr",
        "log_y": True,
        "extractor": lambda p: p.waveform_snr,
        "aggregate": "median",
    },
    "median_gain": {
        "title": "Waveform / legacy gain",
        "ylabel": "Gain",
        "filename": "waveform_gain",
        "log_y": True,
        "extractor": lambda p: p.waveform_gain,
        "aggregate": "median",
    },

    # Explicit waveform metrics.
    "waveform_visible_fraction": {
        "title": "Waveform visible fraction",
        "ylabel": "Waveform visible fraction",
        "filename": "waveform_visible_fraction",
        "log_y": False,
        "extractor": lambda p: p.waveform_visible,
        "aggregate": "mean",
    },
    "waveform_peak_voltage": {
        "title": "Waveform noisy shaped peak voltage",
        "ylabel": "Waveform noisy shaped peak voltage [V]",
        "filename": "waveform_peak_voltage",
        "log_y": True,
        "extractor": lambda p: p.waveform_peak_voltage_v,
        "aggregate": "median",
    },
    "waveform_snr": {
        "title": "Waveform visibility SNR",
        "ylabel": "Waveform visibility SNR",
        "filename": "waveform_snr",
        "log_y": True,
        "extractor": lambda p: p.waveform_snr,
        "aggregate": "median",
    },
    "waveform_gain": {
        "title": "Waveform / legacy gain",
        "ylabel": "Gain",
        "filename": "waveform_gain",
        "log_y": True,
        "extractor": lambda p: p.waveform_gain,
        "aggregate": "median",
    },

    # Event-distribution metrics.
    "event_visible_fraction": {
        "title": "Event visible fraction",
        "ylabel": "Event visible fraction",
        "filename": "event_visible_fraction",
        "log_y": False,
        "extractor": lambda p: p.event_visible_fraction,
        "aggregate": "mean",
    },
    "event_peak_mean_voltage": {
        "title": "Event peak mean voltage",
        "ylabel": "Event peak mean voltage [V]",
        "filename": "event_peak_mean_voltage",
        "log_y": True,
        "extractor": lambda p: p.event_peak_mean_v,
        "aggregate": "median",
    },
    "event_peak_median_voltage": {
        "title": "Event peak median voltage",
        "ylabel": "Event peak median voltage [V]",
        "filename": "event_peak_median_voltage",
        "log_y": True,
        "extractor": lambda p: p.event_peak_median_v,
        "aggregate": "median",
    },
    "event_peak_p75_voltage": {
        "title": "Event peak p75 voltage",
        "ylabel": "Event peak p75 voltage [V]",
        "filename": "event_peak_p75_voltage",
        "log_y": True,
        "extractor": lambda p: p.event_peak_p75_v,
        "aggregate": "median",
    },
    "event_peak_p90_voltage": {
        "title": "Event peak p90 voltage",
        "ylabel": "Event peak p90 voltage [V]",
        "filename": "event_peak_p90_voltage",
        "log_y": True,
        "extractor": lambda p: p.event_peak_p90_v,
        "aggregate": "median",
    },
    "event_snr_mean": {
        "title": "Event SNR mean",
        "ylabel": "Event SNR mean",
        "filename": "event_snr_mean",
        "log_y": True,
        "extractor": lambda p: p.event_snr_mean,
        "aggregate": "median",
    },
    "event_snr_median": {
        "title": "Event SNR median",
        "ylabel": "Event SNR median",
        "filename": "event_snr_median",
        "log_y": True,
        "extractor": lambda p: p.event_snr_median,
        "aggregate": "median",
    },
    "event_gain_mean": {
        "title": "Event gain mean",
        "ylabel": "Event gain mean",
        "filename": "event_gain_mean",
        "log_y": True,
        "extractor": lambda p: p.event_gain_mean,
        "aggregate": "median",
    },
    "event_gain_median": {
        "title": "Event gain median",
        "ylabel": "Event gain median",
        "filename": "event_gain_median",
        "log_y": True,
        "extractor": lambda p: p.event_gain_median,
        "aggregate": "median",
    },
    "event_collected_charge_mean": {
        "title": "Event collected charge mean",
        "ylabel": "Event collected charge mean [C]",
        "filename": "event_collected_charge_mean",
        "log_y": True,
        "extractor": lambda p: p.event_collected_charge_mean_c,
        "aggregate": "median",
    },
    "event_collected_charge_median": {
        "title": "Event collected charge median",
        "ylabel": "Event collected charge median [C]",
        "filename": "event_collected_charge_median",
        "log_y": True,
        "extractor": lambda p: p.event_collected_charge_median_c,
        "aggregate": "median",
    },
}


def _metric_value(points: Sequence[Point], metric_name: str) -> float | None:
    spec = METRIC_SPECS[metric_name]
    extractor: Callable[[Point], float | None] = spec["extractor"]
    vals = [extractor(p) for p in points]
    vals = [v for v in vals if v is not None and math.isfinite(v)]
    if not vals:
        return None
    if spec["aggregate"] == "mean":
        return sum(vals) / float(len(vals))
    if spec["aggregate"] == "median":
        return _median(vals)
    raise KeyError(f"Unsupported aggregate for {metric_name}: {spec['aggregate']}")


def _read_points(path: Path) -> List[Point]:
    points: List[Point] = []
    with path.open("r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f)
        required = {"gas_name", "orientation_name", "voltage_V", "distance_cm"}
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
                    waveform_visible=_to_float(row.get("summary_waveform_visible") or row.get("summary_visibility_visible")),
                    waveform_peak_voltage_v=_to_float(row.get("summary_waveform_noisy_shaped_peak_V") or row.get("summary_noisy_shaped_voltage_peak_V")),
                    waveform_snr=_to_float(row.get("summary_waveform_visibility_snr") or row.get("summary_visibility_snr")),
                    waveform_gain=_to_float(row.get("summary_effective_gain")),
                    event_visible_fraction=_to_float(row.get("summary_event_visible_fraction") or row.get("event_visible_fraction")),
                    event_peak_mean_v=_to_float(row.get("summary_event_peak_mean_V") or row.get("event_peak_mean_V")),
                    event_peak_median_v=_to_float(row.get("summary_event_peak_median_V") or row.get("event_peak_median_V")),
                    event_peak_p75_v=_to_float(row.get("summary_event_peak_p75_V") or row.get("event_peak_p75_V")),
                    event_peak_p90_v=_to_float(row.get("summary_event_peak_p90_V") or row.get("event_peak_p90_V")),
                    event_snr_mean=_to_float(row.get("summary_event_snr_mean") or row.get("event_snr_mean")),
                    event_snr_median=_to_float(row.get("summary_event_snr_median") or row.get("event_snr_median")),
                    event_gain_mean=_to_float(row.get("summary_event_gain_mean") or row.get("event_gain_mean")),
                    event_gain_median=_to_float(row.get("summary_event_gain_median") or row.get("event_gain_median")),
                    event_collected_charge_mean_c=_to_float(row.get("summary_event_collected_charge_mean_C") or row.get("event_collected_charge_mean_C")),
                    event_collected_charge_median_c=_to_float(row.get("summary_event_collected_charge_median_C") or row.get("event_collected_charge_median_C")),
                    event_distribution_metrics_available=_to_float(row.get("event_distribution_metrics_available")),
                    summary_observable_mode=(row.get("summary_observable_mode") or "").strip(),
                )
            )

    if not points:
        raise RuntimeError(f"No usable rows found in {path}")
    return points


MAP_SPECS = {
    "waveform_visible": {"title": "Waveform visible", "colorbar": "Visible (0/1)", "filename": "waveform_visible", "binary": True, "extractor": lambda p: p.waveform_visible},
    "waveform_peak_voltage": {"title": "Waveform noisy shaped peak voltage", "colorbar": "Peak voltage [V]", "filename": "waveform_peak_voltage", "binary": False, "extractor": lambda p: p.waveform_peak_voltage_v},
    "waveform_snr": {"title": "Waveform visibility SNR", "colorbar": "SNR", "filename": "waveform_snr", "binary": False, "extractor": lambda p: p.waveform_snr},
    "waveform_gain": {"title": "Waveform / legacy gain", "colorbar": "Gain", "filename": "waveform_gain", "binary": False, "extractor": lambda p: p.waveform_gain},
    "event_visible_fraction": {"title": "Event visible fraction", "colorbar": "Visible fraction", "filename": "event_visible_fraction", "binary": False, "extractor": lambda p: p.event_visible_fraction},
    "event_peak_mean_voltage": {"title": "Event peak mean voltage", "colorbar": "Peak mean [V]", "filename": "event_peak_mean_voltage", "binary": False, "extractor": lambda p: p.event_peak_mean_v},
    "event_peak_median_voltage": {"title": "Event peak median voltage", "colorbar": "Peak median [V]", "filename": "event_peak_median_voltage", "binary": False, "extractor": lambda p: p.event_peak_median_v},
    "event_peak_p75_voltage": {"title": "Event peak p75 voltage", "colorbar": "Peak p75 [V]", "filename": "event_peak_p75_voltage", "binary": False, "extractor": lambda p: p.event_peak_p75_v},
    "event_peak_p90_voltage": {"title": "Event peak p90 voltage", "colorbar": "Peak p90 [V]", "filename": "event_peak_p90_voltage", "binary": False, "extractor": lambda p: p.event_peak_p90_v},
    "event_snr_mean": {"title": "Event SNR mean", "colorbar": "SNR mean", "filename": "event_snr_mean", "binary": False, "extractor": lambda p: p.event_snr_mean},
    "event_snr_median": {"title": "Event SNR median", "colorbar": "SNR median", "filename": "event_snr_median", "binary": False, "extractor": lambda p: p.event_snr_median},
    "event_gain_mean": {"title": "Event gain mean", "colorbar": "Gain mean", "filename": "event_gain_mean", "binary": False, "extractor": lambda p: p.event_gain_mean},
    "event_gain_median": {"title": "Event gain median", "colorbar": "Gain median", "filename": "event_gain_median", "binary": False, "extractor": lambda p: p.event_gain_median},
}

def _build_grid(points: Sequence[Point], gas_name: str, map_type: str, field_voltages: Sequence[float], sense_voltages: Sequence[float]) -> List[List[float]]:
    lookup = {}
    extractor = MAP_SPECS[map_type]["extractor"]
    for point in points:
        if point.gas_name != gas_name:
            continue
        lookup[(point.field_voltage_v, point.sense_voltage_v)] = extractor(point)
    grid = []
    for sense_voltage in sense_voltages:
        row = []
        for field_voltage in field_voltages:
            value = lookup.get((field_voltage, sense_voltage))
            row.append(float("nan") if value is None else value)
        grid.append(row)
    return grid

def _figure_size(n_panels: int):
    return (max(5.0, 5.0 * n_panels), 4.8)

def _finite_values(grid):
    return [value for row in grid for value in row if math.isfinite(value)]

def _figure_path(output_dir: Path, stem: str, wire_family: str, geometry_label: str, orientation_name: str, distance_cm: float) -> Path:
    output_dir.mkdir(parents=True, exist_ok=True)
    return output_dir / (
        f"{stem}__geom_{_sanitize_token(geometry_label)}__wire_{_sanitize_token(wire_family)}"
        f"__{_sanitize_token(orientation_name)}__dist_{_sanitize_token(_format_float_token(distance_cm))}.png"
    )

def _plot_one_map(points: Sequence[Point], wire_family: str, geometry_label: str, gases: Sequence[str],
                  orientation_name: str, distance_cm: float, map_type: str, output_dir: Path, title_prefix: str) -> Path:
    spec = MAP_SPECS[map_type]
    field_voltages = _unique_sorted(p.field_voltage_v for p in points if p.field_voltage_v is not None)
    sense_voltages = _unique_sorted(p.sense_voltage_v for p in points)
    fig, axes = plt.subplots(1, len(gases), figsize=_figure_size(len(gases)), squeeze=False, constrained_layout=True)
    axes_row = axes[0]
    global_vmin = None
    global_vmax = None
    norm = None
    if spec["binary"]:
        global_vmin, global_vmax = 0.0, 1.0
    else:
        all_positive = []
        for gas_name in gases:
            grid = _build_grid(points, gas_name, map_type, field_voltages, sense_voltages)
            all_positive.extend(v for v in _finite_values(grid) if v > 0.0)
        if all_positive:
            global_vmin = min(all_positive)
            global_vmax = max(all_positive)
            if math.isclose(global_vmin, global_vmax, rel_tol=0.0, abs_tol=1e-15):
                global_vmax = global_vmin * 10.0
            norm = LogNorm(vmin=global_vmin, vmax=global_vmax)
        else:
            norm = LogNorm(vmin=1.0, vmax=10.0)

    last_im = None
    for ax, gas_name in zip(axes_row, gases):
        grid = _build_grid(points, gas_name, map_type, field_voltages, sense_voltages)
        if spec["binary"]:
            im = ax.imshow(grid, aspect="auto", origin="lower", interpolation="nearest",
                           extent=[min(field_voltages), max(field_voltages), min(sense_voltages), max(sense_voltages)],
                           vmin=global_vmin, vmax=global_vmax)
        else:
            masked = [[float("nan") if (not math.isfinite(v) or v <= 0.0) else v for v in row] for row in grid]
            im = ax.imshow(masked, aspect="auto", origin="lower", interpolation="nearest",
                           extent=[min(field_voltages), max(field_voltages), min(sense_voltages), max(sense_voltages)],
                           norm=norm)
        last_im = im
        ax.set_title(gas_name)
        ax.set_xlabel("Field voltage [V]")
        ax.set_ylabel("Sense voltage [V]")
        ax.xaxis.set_major_locator(mticker.MaxNLocator(nbins=6))
        ax.yaxis.set_major_locator(mticker.MaxNLocator(nbins=6))

    if last_im is not None:
        cbar = fig.colorbar(last_im, ax=axes_row, shrink=0.95)
        cbar.set_label(spec["colorbar"])

    full_title = spec["title"] if not title_prefix else f"{title_prefix} — {spec['title']}"
    fig.suptitle(f"{full_title} — geom={geometry_label} — wire={wire_family} — orientation={orientation_name} — distance={distance_cm:g} cm")
    output_path = _figure_path(output_dir, spec["filename"], wire_family, geometry_label, orientation_name, distance_cm)
    fig.savefig(output_path, dpi=180)
    plt.close(fig)
    return output_path

def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Plot field-vs-sense-voltage heatmaps from merged visibility scan CSV.")
    parser.add_argument("--input-csv", required=True, type=Path)
    parser.add_argument("--output-dir", required=True, type=Path)
    parser.add_argument("--wire-families", nargs="*", default=None)
    parser.add_argument("--geometry-groups", nargs="*", default=None)
    parser.add_argument("--geometry-names", nargs="*", default=None)
    parser.add_argument("--distances", nargs="*", type=float, default=None)
    parser.add_argument("--gases", nargs="*", default=None)
    parser.add_argument("--orientations", nargs="*", default=None)
    parser.add_argument("--map-types", nargs="*", default=["waveform_visible", "waveform_peak_voltage", "event_visible_fraction", "event_peak_p75_voltage", "event_peak_p90_voltage", "event_gain_median"])
    parser.add_argument("--title-prefix", default="")
    return parser

def main(argv: Sequence[str] | None = None) -> int:
    args = build_arg_parser().parse_args(argv)
    if not args.input_csv.exists():
        raise FileNotFoundError(f"Input CSV not found: {args.input_csv}")
    for map_type in args.map_types:
        if map_type not in MAP_SPECS:
            raise ValueError(f"Unsupported map type '{map_type}'. Valid: {sorted(MAP_SPECS)}")
    points = _read_points(args.input_csv.resolve())
    all_wire_families = _unique_strings(p.wire_family for p in points)
    wire_families = [name for name in (args.wire_families or all_wire_families) if name in all_wire_families]
    all_geometry_groups = _unique_strings(p.geometry_group for p in points)
    geometry_groups = [name for name in (args.geometry_groups or all_geometry_groups) if name in all_geometry_groups]
    requested_geometry_names = set(args.geometry_names or [])
    all_gases = _unique_strings(p.gas_name for p in points)
    gases_requested = [gas for gas in (args.gases or all_gases) if gas in all_gases]
    all_orientations = _unique_strings(p.orientation_name for p in points)
    orientations = [name for name in (args.orientations or all_orientations) if name in all_orientations]
    all_distances = _unique_sorted(point.distance_cm for point in points)
    requested_distances = None if args.distances is None else sorted(set(d for d in all_distances if any(math.isclose(d, req, rel_tol=0.0, abs_tol=1e-12) for req in args.distances)))

    written_paths = []
    for wire_family in wire_families:
        wire_points = _filter_points(points, wire_family=wire_family)
        for geometry_group in geometry_groups:
            geometry_group_points = _filter_points(wire_points, geometry_group=geometry_group)
            if not geometry_group_points:
                continue
            geometry_labels_here = _unique_strings(point.geometry_label for point in geometry_group_points)
            geometry_labels = [label for label in geometry_labels_here if not requested_geometry_names or any(p.geometry_label == label and p.geometry_name in requested_geometry_names for p in geometry_group_points)]
            for geometry_label in geometry_labels:
                geometry_points = _filter_points(geometry_group_points, geometry_label=geometry_label)
                distances_here = _unique_sorted(point.distance_cm for point in geometry_points)
                distance_slices = distances_here if requested_distances is None else [d for d in distances_here if any(math.isclose(d, req, rel_tol=0.0, abs_tol=1e-12) for req in requested_distances)]
                for orientation_name in orientations:
                    orientation_points = _filter_points(geometry_points, orientation_name=orientation_name)
                    if not orientation_points:
                        continue
                    for distance_cm in distance_slices:
                        slice_points = _filter_points(orientation_points, distance_cm=distance_cm)
                        if not slice_points:
                            continue
                        gases = [g for g in gases_requested if g in _unique_strings(point.gas_name for point in slice_points)]
                        if not gases:
                            continue
                        for map_type in args.map_types:
                            output_path = _plot_one_map(slice_points, wire_family, geometry_label, gases, orientation_name, distance_cm, map_type, args.output_dir.resolve(), args.title_prefix)
                            written_paths.append(output_path)
                            print(f"[plot-field-sense-maps] wrote {output_path}")
    print(f"[plot-field-sense-maps] total_written={len(written_paths)}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
