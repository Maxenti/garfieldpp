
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


def _variant_label_from_suffix(suffix: str) -> str:
    if suffix == "_25um_carbon_sense":
        return "25 um carbon sense"
    if suffix == "_7p7um_carbon_0p3um_nickel_sense":
        return "7.7 um carbon + 0.3 um nickel sense"
    if suffix == "_20um_tungsten_0p3um_gold_sense":
        return "20 um tungsten + 0.3 um gold sense"
    return suffix.lstrip("_")

def _matches_variant(geometry_name: str, variant_suffix: str) -> bool:
    return (geometry_name or "").strip().endswith(variant_suffix)

def _base_family_label(geometry_name: str, geometry_group: str) -> str:
    text = (geometry_group or "").strip()
    if text:
        return text
    text = (geometry_name or "").strip()
    for suffix in ["_25um_carbon_sense", "_7p7um_carbon_0p3um_nickel_sense", "_20um_tungsten_0p3um_gold_sense"]:
        if text.endswith(suffix):
            return text[: -len(suffix)]
    return text or "unknown"

def _figure_path(output_dir: Path, stem: str, variant_suffix: str, gas_name: str, orientation_name: str, distance_cm: float, field_voltage_v: float) -> Path:
    output_dir.mkdir(parents=True, exist_ok=True)
    return output_dir / (
        f"{stem}__variant_{_sanitize_token(variant_suffix)}__gas_{_sanitize_token(gas_name)}"
        f"__{_sanitize_token(orientation_name)}__dist_{_sanitize_token(_format_float_token(distance_cm))}"
        f"__field_{_sanitize_token(_format_float_token(field_voltage_v))}.png"
    )

def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Plot geometry-comparison curves from merged visibility CSV.")
    parser.add_argument("--input-csv", required=True, type=Path)
    parser.add_argument("--output-dir", required=True, type=Path)
    parser.add_argument("--geometry-groups", nargs="*", default=None)
    parser.add_argument("--variant-suffixes", nargs="*", default=["_25um_carbon_sense", "_7p7um_carbon_0p3um_nickel_sense"])
    parser.add_argument("--gases", nargs="*", default=None)
    parser.add_argument("--orientations", nargs="*", default=None)
    parser.add_argument("--distances", nargs="*", type=float, default=None)
    parser.add_argument("--field-voltages", nargs="*", type=float, default=None)
    parser.add_argument("--metrics", nargs="*", default=["waveform_visible_fraction", "waveform_peak_voltage", "event_visible_fraction", "event_peak_p75_voltage", "event_peak_p90_voltage", "event_gain_median"])
    parser.add_argument("--title-prefix", default="")
    parser.add_argument("--show-peak-threshold-line", action="store_true")
    parser.add_argument("--peak-threshold-mv", type=float, default=30.0)
    return parser

def main(argv: Sequence[str] | None = None) -> int:
    args = build_arg_parser().parse_args(argv)
    if not args.input_csv.exists():
        raise FileNotFoundError(args.input_csv)
    for m in args.metrics:
        if m not in METRIC_SPECS:
            raise ValueError(f"Unsupported metric '{m}'")
    points = _read_points(args.input_csv.resolve())
    peak_threshold_v = args.peak_threshold_mv * 1.0e-3
    geometry_groups = [g for g in (args.geometry_groups or _unique_strings(p.geometry_group for p in points))]
    gases = [g for g in (args.gases or _unique_strings(p.gas_name for p in points))]
    orientations = [o for o in (args.orientations or _unique_strings(p.orientation_name for p in points))]
    all_distances = _unique_sorted(p.distance_cm for p in points)
    all_fields = _unique_sorted(p.field_voltage_v for p in points if p.field_voltage_v is not None)
    distances = all_distances if args.distances is None else [d for d in all_distances if any(math.isclose(d, req, rel_tol=0.0, abs_tol=1e-12) for req in args.distances)]
    field_voltages = all_fields if args.field_voltages is None else [fv for fv in all_fields if any(math.isclose(fv, req, rel_tol=0.0, abs_tol=1e-12) for req in args.field_voltages)]
    written = []
    for variant_suffix in args.variant_suffixes:
        for gas_name in gases:
            gas_points = [p for p in points if p.gas_name == gas_name]
            if not gas_points:
                continue
            for orientation in orientations:
                orient_points = [p for p in gas_points if p.orientation_name == orientation]
                if not orient_points:
                    continue
                for distance_cm in distances:
                    dist_points = [p for p in orient_points if math.isclose(p.distance_cm, distance_cm, rel_tol=0.0, abs_tol=1e-12)]
                    if not dist_points:
                        continue
                    for field_voltage_v in field_voltages:
                        slice_points = [p for p in dist_points if p.field_voltage_v is not None and math.isclose(p.field_voltage_v, field_voltage_v, rel_tol=0.0, abs_tol=1e-12) and p.geometry_group in geometry_groups and _matches_variant(p.geometry_name or p.geometry_label, variant_suffix)]
                        if not slice_points:
                            continue
                        sense_values = _unique_sorted(p.sense_voltage_v for p in slice_points)
                        families_here = _unique_strings(_base_family_label(p.geometry_name or p.geometry_label, p.geometry_group) for p in slice_points)
                        for metric in args.metrics:
                            spec = METRIC_SPECS[metric]
                            log_y = bool(spec["log_y"])
                            fig, ax = plt.subplots(figsize=(7.2, 5.3), constrained_layout=True)
                            wrote_any = False
                            for family in families_here:
                                fam_points = [p for p in slice_points if _base_family_label(p.geometry_name or p.geometry_label, p.geometry_group) == family]
                                xs, ys = [], []
                                for sense_v in sense_values:
                                    subset = [p for p in fam_points if math.isclose(p.sense_voltage_v, sense_v, rel_tol=0.0, abs_tol=1e-12)]
                                    y = _metric_value(subset, metric)
                                    if y is None:
                                        continue
                                    xs.append(sense_v)
                                    ys.append(y)
                                if log_y:
                                    xs, ys = _filter_positive_pairs(xs, ys)
                                if xs:
                                    ax.plot(xs, ys, marker="o", linewidth=1.8, markersize=4, label=family)
                                    wrote_any = True
                            if metric in {"waveform_peak_voltage", "median_peak_voltage", "event_peak_mean_voltage", "event_peak_median_voltage", "event_peak_p75_voltage", "event_peak_p90_voltage"} and args.show_peak_threshold_line and peak_threshold_v > 0.0:
                                ax.axhline(peak_threshold_v, linestyle="--", linewidth=1.5, alpha=0.8, label=f"{args.peak_threshold_mv:.0f} mV threshold")
                            ax.set_xlabel("Sense voltage [V]")
                            ax.set_ylabel(spec["ylabel"])
                            ax.grid(True, alpha=0.3, which="both" if log_y else "major")
                            ax.xaxis.set_major_locator(mticker.MaxNLocator(nbins=7))
                            _configure_y_axis(ax, log_y)
                            if wrote_any:
                                ax.legend(loc="best", fontsize=8)
                            else:
                                ax.text(0.5, 0.5, "No data", transform=ax.transAxes, ha="center", va="center")
                            full_title = spec["title"] if not args.title_prefix else f"{args.title_prefix} — {spec['title']}"
                            if log_y:
                                full_title = f"{full_title} (log y)"
                            ax.set_title(_wrap_plot_title(full_title, f"variant={_variant_label_from_suffix(variant_suffix)}", f"gas={gas_name}", f"orientation={orientation}", f"distance={distance_cm:g} cm", f"field={field_voltage_v:g} V"))
                            out_path = _figure_path(args.output_dir.resolve(), spec["filename"], variant_suffix, gas_name, orientation, distance_cm, field_voltage_v)
                            fig.savefig(out_path, dpi=180)
                            plt.close(fig)
                            written.append(out_path)
                            print(f"[geometry-comparison] wrote {out_path}")
    print(f"[geometry-comparison] total_written={len(written)}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
