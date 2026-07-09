#!/usr/bin/env python3

from __future__ import annotations

import argparse
import csv
import math
from pathlib import Path
from typing import Iterable

import matplotlib.pyplot as plt


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Plot Garfield cosmic scan outputs from manifest.csv and waveform CSV files."
        )
    )
    parser.add_argument(
        "--input-root",
        type=Path,
        default=Path("results"),
        help="Root output directory containing manifest.csv and per-run subdirectories.",
    )
    parser.add_argument(
        "--manifest",
        type=Path,
        default=None,
        help="Optional explicit path to manifest.csv. Overrides --input-root/manifest.csv.",
    )
    parser.add_argument(
        "--output-dir",
        type=Path,
        default=None,
        help="Directory for plot outputs. Default: <input-root>/plots",
    )
    parser.add_argument(
        "--geometry",
        action="append",
        default=[],
        help="Restrict plots to a geometry preset. May be repeated.",
    )
    parser.add_argument(
        "--gas",
        action="append",
        default=[],
        help="Restrict plots to a gas preset. May be repeated.",
    )
    parser.add_argument(
        "--overlay-voltages",
        type=str,
        default="500,1000,1500,2000,2500,3000",
        help="Comma-separated voltages to overlay in waveform plots.",
    )
    parser.add_argument(
        "--waveform-channel",
        choices=[
            "gas_induced_current_A",
            "direct_muon_image_current_A",
            "total_current_A",
            "raw_voltage_V",
            "shaped_voltage_V",
            "noisy_shaped_voltage_V",
        ],
        default="noisy_shaped_voltage_V",
        help="Waveform channel to overlay.",
    )
    parser.add_argument(
        "--dpi",
        type=int,
        default=140,
        help="PNG DPI.",
    )
    return parser.parse_args()


def safe_float(value: str) -> float:
    value = value.strip()
    if value == "" or value.lower() == "null":
        return float("nan")
    if value.lower() == "inf":
        return float("inf")
    if value.lower() == "-inf":
        return float("-inf")
    return float(value)


def load_manifest(path: Path) -> list[dict[str, object]]:
    if not path.exists():
        raise FileNotFoundError(f"Manifest not found: {path}")

    rows: list[dict[str, object]] = []
    with path.open("r", newline="") as f:
        reader = csv.DictReader(f)
        for row in reader:
            converted: dict[str, object] = dict(row)
            numeric_fields = [
                "high_voltage_V",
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
            ]
            integer_boolean_fields = ["visible", "success"]
            for key in numeric_fields:
                converted[key] = safe_float(str(row[key]))
            for key in integer_boolean_fields:
                converted[key] = str(row[key]).strip() in {"1", "true", "True", "TRUE"}
            rows.append(converted)
    return rows


def filter_rows(
    rows: list[dict[str, object]],
    geometries: set[str],
    gases: set[str],
) -> list[dict[str, object]]:
    filtered = []
    for row in rows:
        geometry = str(row["geometry_name"])
        gas = str(row["gas_name"])
        if geometries and geometry not in geometries:
            continue
        if gases and gas not in gases:
            continue
        filtered.append(row)
    return filtered


def group_by_geometry_gas(
    rows: list[dict[str, object]],
) -> dict[tuple[str, str], list[dict[str, object]]]:
    grouped: dict[tuple[str, str], list[dict[str, object]]] = {}
    for row in rows:
        key = (str(row["geometry_name"]), str(row["gas_name"]))
        grouped.setdefault(key, []).append(row)
    for key in grouped:
        grouped[key] = sorted(grouped[key], key=lambda r: float(r["high_voltage_V"]))  # type: ignore[arg-type]
    return grouped


def ensure_dir(path: Path) -> None:
    path.mkdir(parents=True, exist_ok=True)


def finite_pairs(x: Iterable[float], y: Iterable[float]) -> tuple[list[float], list[float]]:
    xf: list[float] = []
    yf: list[float] = []
    for xv, yv in zip(x, y):
        if math.isfinite(xv) and math.isfinite(yv):
            xf.append(xv)
            yf.append(yv)
    return xf, yf


def save_line_plot(
    xs: list[float],
    ys: list[float],
    xlabel: str,
    ylabel: str,
    title: str,
    outpath: Path,
    dpi: int,
) -> None:
    xf, yf = finite_pairs(xs, ys)
    if not xf:
        return
    plt.figure()
    plt.plot(xf, yf, marker="o")
    plt.xlabel(xlabel)
    plt.ylabel(ylabel)
    plt.title(title)
    plt.grid(True, alpha=0.35)
    plt.tight_layout()
    plt.savefig(outpath, dpi=dpi)
    plt.close()


def save_visibility_plot(
    xs: list[float],
    ys: list[bool],
    title: str,
    outpath: Path,
    dpi: int,
) -> None:
    xv = []
    yv = []
    for x, y in zip(xs, ys):
        if math.isfinite(x):
            xv.append(x)
            yv.append(1.0 if y else 0.0)
    if not xv:
        return
    plt.figure()
    plt.step(xv, yv, where="mid")
    plt.ylim(-0.05, 1.05)
    plt.yticks([0.0, 1.0], ["not visible", "visible"])
    plt.xlabel("Voltage [V]")
    plt.ylabel("Visibility")
    plt.title(title)
    plt.grid(True, alpha=0.35)
    plt.tight_layout()
    plt.savefig(outpath, dpi=dpi)
    plt.close()


def load_waveform_csv(path: Path) -> dict[str, list[float]]:
    if not path.exists():
        raise FileNotFoundError(f"Waveform CSV not found: {path}")

    columns: dict[str, list[float]] = {}
    with path.open("r", newline="") as f:
        reader = csv.DictReader(f)
        if reader.fieldnames is None:
            raise RuntimeError(f"No columns found in waveform CSV: {path}")
        for field in reader.fieldnames:
            columns[field] = []
        for row in reader:
            for field in reader.fieldnames:
                columns[field].append(safe_float(str(row[field])))
    return columns


def choose_overlay_rows(
    rows: list[dict[str, object]],
    requested_voltages: list[float],
) -> list[dict[str, object]]:
    chosen: list[dict[str, object]] = []
    used_indices: set[int] = set()

    row_voltages = [float(r["high_voltage_V"]) for r in rows]  # type: ignore[arg-type]
    for vreq in requested_voltages:
        best_idx = None
        best_delta = None
        for idx, v in enumerate(row_voltages):
            if idx in used_indices:
                continue
            delta = abs(v - vreq)
            if best_delta is None or delta < best_delta:
                best_delta = delta
                best_idx = idx
        if best_idx is not None:
            used_indices.add(best_idx)
            chosen.append(rows[best_idx])

    return chosen


def plot_waveform_overlay(
    rows: list[dict[str, object]],
    requested_voltages: list[float],
    waveform_channel: str,
    title: str,
    outpath: Path,
    dpi: int,
) -> None:
    chosen = choose_overlay_rows(rows, requested_voltages)
    if not chosen:
        return

    plt.figure()
    plotted_any = False

    for row in chosen:
        waveform_path = Path(str(row["waveform_csv_path"]))
        try:
            wave = load_waveform_csv(waveform_path)
        except FileNotFoundError:
            continue

        if "time_ns" not in wave or waveform_channel not in wave:
            continue

        x = wave["time_ns"]
        y = wave[waveform_channel]
        xf, yf = finite_pairs(x, y)
        if not xf:
            continue

        voltage = float(row["high_voltage_V"])  # type: ignore[arg-type]
        plt.plot(xf, yf, label=f"{voltage:.0f} V")
        plotted_any = True

    if not plotted_any:
        plt.close()
        return

    plt.xlabel("Time [ns]")
    plt.ylabel(waveform_channel)
    plt.title(title)
    plt.grid(True, alpha=0.35)
    plt.legend()
    plt.tight_layout()
    plt.savefig(outpath, dpi=dpi)
    plt.close()


def main() -> int:
    args = parse_args()

    manifest_path = args.manifest if args.manifest is not None else args.input_root / "manifest.csv"
    output_dir = args.output_dir if args.output_dir is not None else args.input_root / "plots"

    ensure_dir(output_dir)

    rows = load_manifest(manifest_path)
    rows = filter_rows(rows, set(args.geometry), set(args.gas))

    if not rows:
        raise RuntimeError("No manifest rows matched the requested filters.")

    overlay_voltages = [
        safe_float(v)
        for v in args.overlay_voltages.split(",")
        if v.strip() != ""
    ]

    grouped = group_by_geometry_gas(rows)

    for (geometry, gas), group_rows in grouped.items():
        combo_dir = output_dir / geometry / gas
        ensure_dir(combo_dir)

        voltages = [float(r["high_voltage_V"]) for r in group_rows]  # type: ignore[arg-type]
        wire_surface_field = [float(r["wire_surface_field_kV_per_cm"]) for r in group_rows]  # type: ignore[arg-type]
        effective_gain = [float(r["effective_gain"]) for r in group_rows]  # type: ignore[arg-type]
        raw_peak = [float(r["raw_peak_V"]) for r in group_rows]  # type: ignore[arg-type]
        scope_peak = [float(r["noisy_shaped_peak_V"]) for r in group_rows]  # type: ignore[arg-type]
        scope_snr = [float(r["scope_snr"]) for r in group_rows]  # type: ignore[arg-type]
        visible = [bool(r["visible"]) for r in group_rows]
        pulse_width = [float(r["noisy_shaped_fwhm_ns"]) for r in group_rows]  # type: ignore[arg-type]
        created_charge = [float(r["created_charge_C"]) for r in group_rows]  # type: ignore[arg-type]
        created_pairs = [float(r["n_primary_electrons"]) for r in group_rows]  # type: ignore[arg-type]

        base_title = f"{geometry} | {gas}"

        save_line_plot(
            voltages,
            wire_surface_field,
            "Voltage [V]",
            "Wire surface field [kV/cm]",
            f"{base_title} : wire surface field vs voltage",
            combo_dir / "wire_surface_field_vs_voltage.png",
            args.dpi,
        )
        save_line_plot(
            voltages,
            effective_gain,
            "Voltage [V]",
            "Effective gain",
            f"{base_title} : effective gain vs voltage",
            combo_dir / "effective_gain_vs_voltage.png",
            args.dpi,
        )
        save_line_plot(
            voltages,
            raw_peak,
            "Voltage [V]",
            "Raw peak voltage [V]",
            f"{base_title} : raw peak voltage vs voltage",
            combo_dir / "raw_peak_voltage_vs_voltage.png",
            args.dpi,
        )
        save_line_plot(
            voltages,
            scope_peak,
            "Voltage [V]",
            "Scope peak voltage [V]",
            f"{base_title} : scope peak voltage vs voltage",
            combo_dir / "scope_peak_voltage_vs_voltage.png",
            args.dpi,
        )
        save_line_plot(
            voltages,
            scope_snr,
            "Voltage [V]",
            "Scope SNR",
            f"{base_title} : scope SNR vs voltage",
            combo_dir / "scope_snr_vs_voltage.png",
            args.dpi,
        )
        save_visibility_plot(
            voltages,
            visible,
            f"{base_title} : visibility vs voltage",
            combo_dir / "visibility_vs_voltage.png",
            args.dpi,
        )
        save_line_plot(
            voltages,
            pulse_width,
            "Voltage [V]",
            "Pulse width FWHM [ns]",
            f"{base_title} : pulse width vs voltage",
            combo_dir / "pulse_width_vs_voltage.png",
            args.dpi,
        )
        save_line_plot(
            voltages,
            created_charge,
            "Voltage [V]",
            "Created charge [C]",
            f"{base_title} : created charge estimate vs voltage",
            combo_dir / "created_charge_vs_voltage.png",
            args.dpi,
        )
        save_line_plot(
            voltages,
            created_pairs,
            "Voltage [V]",
            "Simulated primary electrons",
            f"{base_title} : simulated primary electrons vs voltage",
            combo_dir / "created_pairs_vs_voltage.png",
            args.dpi,
        )
        plot_waveform_overlay(
            group_rows,
            overlay_voltages,
            args.waveform_channel,
            f"{base_title} : waveform overlays ({args.waveform_channel})",
            combo_dir / f"waveform_overlay_{args.waveform_channel}.png",
            args.dpi,
        )

    print(f"Wrote plots under: {output_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())