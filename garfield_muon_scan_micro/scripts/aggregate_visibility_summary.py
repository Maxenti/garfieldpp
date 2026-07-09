#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import math
from collections import defaultdict
from pathlib import Path
from statistics import mean, median
from typing import Any, Dict, List


def maybe_float(x: Any) -> float | None:
    if x is None or x == "":
        return None
    try:
        return float(x)
    except Exception:
        return None


def maybe_bool(x: Any) -> bool | None:
    if x is None or x == "":
        return None
    s = str(x).strip().lower()
    if s in {"true", "1", "yes"}:
        return True
    if s in {"false", "0", "no"}:
        return False
    return None


def safe_mean(values: List[float]) -> float | None:
    return mean(values) if values else None


def safe_median(values: List[float]) -> float | None:
    return median(values) if values else None


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Aggregate compact Garfield visibility summary CSV by voltage and gas."
    )
    parser.add_argument("--input-csv", required=True)
    parser.add_argument("--output-csv", required=True)
    args = parser.parse_args()

    input_csv = Path(args.input_csv).resolve()
    output_csv = Path(args.output_csv).resolve()

    groups: Dict[tuple, List[Dict[str, Any]]] = defaultdict(list)

    with input_csv.open("r", newline="", encoding="utf-8") as f:
        reader = csv.DictReader(f)
        for row in reader:
            key = (
                row.get("geometry", ""),
                row.get("gas", ""),
                row.get("voltage_V", ""),
            )
            groups[key].append(row)

    output_rows: List[Dict[str, Any]] = []

    for (geometry, gas, voltage_V), rows in sorted(
        groups.items(),
        key=lambda kv: (kv[0][0], kv[0][1], float(kv[0][2]))
    ):
        snrs = [x for x in (maybe_float(r.get("snr")) for r in rows) if x is not None]
        gains = [x for x in (maybe_float(r.get("effective_gain")) for r in rows) if x is not None]
        peaks = [x for x in (maybe_float(r.get("peakV_noisy_shaped")) for r in rows) if x is not None]
        visibles = [x for x in (maybe_bool(r.get("visible")) for r in rows) if x is not None]

        visible_fraction = None
        if visibles:
            visible_fraction = sum(1 for v in visibles if v) / len(visibles)

        output_rows.append({
            "geometry": geometry,
            "gas": gas,
            "voltage_V": voltage_V,
            "n_runs": len(rows),
            "visible_fraction": visible_fraction,
            "mean_snr": safe_mean(snrs),
            "median_snr": safe_median(snrs),
            "mean_gain": safe_mean(gains),
            "median_gain": safe_median(gains),
            "mean_peakV_noisy_shaped": safe_mean(peaks),
            "median_peakV_noisy_shaped": safe_median(peaks),
        })

    output_csv.parent.mkdir(parents=True, exist_ok=True)
    with output_csv.open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=list(output_rows[0].keys()))
        writer.writeheader()
        writer.writerows(output_rows)

    print(f"Wrote {len(output_rows)} aggregated rows to {output_csv}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())