#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import math
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable


@dataclass(frozen=True)
class Point:
    wire_family: str
    gas_name: str
    orientation_name: str
    voltage_v: float
    distance_cm: float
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
        x = float(text)
    except ValueError:
        return None
    if not math.isfinite(x):
        return None
    return x


def _unique_sorted(values: Iterable[float]) -> list[float]:
    return sorted(set(values))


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
            "summary_visibility_visible",
            "summary_noisy_shaped_voltage_peak_V",
            "summary_visibility_snr",
            "summary_effective_gain",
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
                    visible=_to_float(row.get("summary_visibility_visible")),
                    peak_voltage_v=_to_float(row.get("summary_noisy_shaped_voltage_peak_V")),
                    snr=_to_float(row.get("summary_visibility_snr")),
                    gain=_to_float(row.get("summary_effective_gain")),
                )
            )
    if not points:
        raise RuntimeError(f"No usable rows found in {path}")
    return points


def _passes(point: Point, metric: str, threshold: float) -> bool:
    if metric == "visible":
        return point.visible is not None and point.visible >= threshold
    if metric == "peak_voltage":
        return point.peak_voltage_v is not None and point.peak_voltage_v >= threshold
    if metric == "snr":
        return point.snr is not None and point.snr >= threshold
    if metric == "gain":
        return point.gain is not None and point.gain >= threshold
    raise KeyError(f"Unsupported metric: {metric}")


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Extract threshold summaries from a merged visibility CSV."
    )
    parser.add_argument("--input-csv", required=True, type=Path)
    parser.add_argument("--output-dir", required=True, type=Path)
    parser.add_argument(
        "--metric",
        choices=["visible", "peak_voltage", "snr", "gain"],
        default="visible",
        help="Threshold metric to use.",
    )
    parser.add_argument(
        "--threshold",
        type=float,
        default=0.5,
        help="Threshold value; default 0.5 corresponds to visible==1 for binary visibility.",
    )
    args = parser.parse_args()

    points = _read_points(args.input_csv.resolve())
    outdir = args.output_dir.resolve()
    outdir.mkdir(parents=True, exist_ok=True)

    groups = sorted(
        {
            (p.wire_family, p.gas_name, p.orientation_name)
            for p in points
        }
    )

    max_distance_rows: list[dict[str, object]] = []
    min_voltage_rows: list[dict[str, object]] = []

    for wire_family, gas_name, orientation_name in groups:
        subset = [
            p for p in points
            if p.wire_family == wire_family
            and p.gas_name == gas_name
            and p.orientation_name == orientation_name
        ]
        voltages = _unique_sorted(p.voltage_v for p in subset)
        distances = _unique_sorted(p.distance_cm for p in subset)

        for voltage_v in voltages:
            passing = [
                p.distance_cm
                for p in subset
                if math.isclose(p.voltage_v, voltage_v, rel_tol=0.0, abs_tol=1e-12)
                and _passes(p, args.metric, args.threshold)
            ]
            max_distance_rows.append(
                {
                    "wire_family": wire_family,
                    "gas_name": gas_name,
                    "orientation_name": orientation_name,
                    "metric": args.metric,
                    "threshold": args.threshold,
                    "voltage_V": voltage_v,
                    "max_passing_distance_cm": max(passing) if passing else "",
                }
            )

        for distance_cm in distances:
            passing = [
                p.voltage_v
                for p in subset
                if math.isclose(p.distance_cm, distance_cm, rel_tol=0.0, abs_tol=1e-12)
                and _passes(p, args.metric, args.threshold)
            ]
            min_voltage_rows.append(
                {
                    "wire_family": wire_family,
                    "gas_name": gas_name,
                    "orientation_name": orientation_name,
                    "metric": args.metric,
                    "threshold": args.threshold,
                    "distance_cm": distance_cm,
                    "min_passing_voltage_V": min(passing) if passing else "",
                }
            )

    max_path = outdir / "max_distance_vs_voltage.csv"
    min_path = outdir / "min_voltage_vs_distance.csv"

    with max_path.open("w", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(max_distance_rows[0].keys()) if max_distance_rows else [])
        if max_distance_rows:
            writer.writeheader()
            writer.writerows(max_distance_rows)

    with min_path.open("w", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(min_voltage_rows[0].keys()) if min_voltage_rows else [])
        if min_voltage_rows:
            writer.writeheader()
            writer.writerows(min_voltage_rows)

    print(f"[extract-thresholds] wrote {max_path}")
    print(f"[extract-thresholds] wrote {min_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())