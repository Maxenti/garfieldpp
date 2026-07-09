#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import math
import re
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable

import matplotlib.pyplot as plt
import matplotlib.ticker as mticker


@dataclass(frozen=True)
class Point:
    wire_family: str
    gas_name: str
    orientation_name: str
    voltage_v: float
    distance_cm: float
    peak_voltage_v: float | None
    snr: float | None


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
        x = float(text)
    except ValueError:
        return None
    if not math.isfinite(x):
        return None
    return x


def _unique_sorted(values: Iterable[float]) -> list[float]:
    return sorted(set(values))


def _unique_strings(values: Iterable[str]) -> list[str]:
    return sorted(set(values))


def _sanitize_token(text: str) -> str:
    token = text.strip()
    if not token:
        return "unknown"
    token = re.sub(r"[^A-Za-z0-9._-]+", "_", token)
    token = re.sub(r"_+", "_", token)
    return token.strip("_") or "unknown"


def _read_points(path: Path) -> list[Point]:
    points: list[Point] = []
    with path.open("r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f)
        required = {
            "wire_family",
            "gas_name",
            "orientation_name",
            "voltage_V",
            "distance_cm",
            "summary_noisy_shaped_voltage_peak_V",
            "summary_visibility_snr",
        }
        missing = required.difference(reader.fieldnames or [])
        if missing:
            raise ValueError(f"Missing required columns: {sorted(missing)}")

        for row in reader:
            wire_family = (row.get("wire_family") or "").strip() or "unknown_wire"
            gas_name = (row.get("gas_name") or "").strip()
            orientation_name = (row.get("orientation_name") or "").strip()
            voltage_v = _to_float(row.get("voltage_V"))
            distance_cm = _to_float(row.get("distance_cm"))
            if not gas_name or not orientation_name:
                continue
            if voltage_v is None or distance_cm is None:
                continue

            points.append(
                Point(
                    wire_family=wire_family,
                    gas_name=gas_name,
                    orientation_name=orientation_name,
                    voltage_v=voltage_v,
                    distance_cm=distance_cm,
                    peak_voltage_v=_to_float(row.get("summary_noisy_shaped_voltage_peak_V")),
                    snr=_to_float(row.get("summary_visibility_snr")),
                )
            )
    if not points:
        raise RuntimeError(f"No usable rows found in {path}")
    return points


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Plot peak-voltage and SNR margins above chosen thresholds."
    )
    parser.add_argument("--input-csv", required=True, type=Path)
    parser.add_argument("--output-dir", required=True, type=Path)
    parser.add_argument("--peak-threshold", type=float, default=0.005)
    parser.add_argument("--snr-threshold", type=float, default=5.0)
    args = parser.parse_args()

    points = _read_points(args.input_csv.resolve())
    outdir = args.output_dir.resolve()
    outdir.mkdir(parents=True, exist_ok=True)

    groups = sorted({(p.wire_family, p.orientation_name) for p in points})

    for wire_family, orientation_name in groups:
        subset = [
            p for p in points
            if p.wire_family == wire_family and p.orientation_name == orientation_name
        ]
        gases = _unique_strings(p.gas_name for p in subset)

        for metric_name, title, threshold in [
            ("peak", "Peak-voltage margin", args.peak_threshold),
            ("snr", "SNR margin", args.snr_threshold),
        ]:
            fig, axes = plt.subplots(
                1,
                len(gases),
                figsize=(max(5.0, 5.0 * len(gases)), 4.8),
                squeeze=False,
                constrained_layout=True,
            )

            for ax, gas_name in zip(axes[0], gases):
                gas_points = [p for p in subset if p.gas_name == gas_name]
                voltages = _unique_sorted(p.voltage_v for p in gas_points)
                distances = _unique_sorted(p.distance_cm for p in gas_points)

                lookup: dict[tuple[float, float], float] = {}
                for p in gas_points:
                    raw = p.peak_voltage_v if metric_name == "peak" else p.snr
                    if raw is None:
                        continue
                    lookup[(p.voltage_v, p.distance_cm)] = raw - threshold

                grid: list[list[float]] = []
                for v in voltages:
                    row: list[float] = []
                    for d in distances:
                        value = lookup.get((v, d))
                        row.append(float("nan") if value is None else value)
                    grid.append(row)

                im = ax.imshow(
                    grid,
                    aspect="auto",
                    origin="lower",
                    interpolation="nearest",
                    extent=[min(distances), max(distances), min(voltages), max(voltages)],
                )
                ax.set_title(gas_name)
                ax.set_xlabel("Distance to wire [cm]")
                ax.set_ylabel("Voltage [V]")
                ax.xaxis.set_major_locator(mticker.MaxNLocator(nbins=6))
                ax.yaxis.set_major_locator(mticker.MaxNLocator(nbins=6))
                cbar = fig.colorbar(im, ax=ax, shrink=0.95)
                cbar.set_label("Margin")

            fig.suptitle(f"{title} — wire={wire_family} — orientation={orientation_name}")
            out_path = outdir / (
                f"{metric_name}_margin__wire_{_sanitize_token(wire_family)}__"
                f"{_sanitize_token(orientation_name)}.png"
            )
            fig.savefig(out_path, dpi=180)
            plt.close(fig)
            print(f"[plot-margins] wrote {out_path}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())