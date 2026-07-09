#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import math
from pathlib import Path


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


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Rank merged visibility scan points using a simple weighted score."
    )
    parser.add_argument("--input-csv", required=True, type=Path)
    parser.add_argument("--output-csv", required=True, type=Path)
    parser.add_argument("--top-n", type=int, default=100)
    parser.add_argument("--w-visible", type=float, default=100.0)
    parser.add_argument("--w-snr", type=float, default=2.0)
    parser.add_argument("--w-peak", type=float, default=10.0)
    parser.add_argument("--w-gain", type=float, default=0.001)
    parser.add_argument("--w-voltage-penalty", type=float, default=0.01)
    args = parser.parse_args()

    rows: list[dict[str, object]] = []
    with args.input_csv.resolve().open("r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f)
        for row in reader:
            visible = _to_float(row.get("summary_visibility_visible")) or 0.0
            snr = _to_float(row.get("summary_visibility_snr")) or 0.0
            peak = _to_float(row.get("summary_noisy_shaped_voltage_peak_V")) or 0.0
            gain = _to_float(row.get("summary_effective_gain")) or 0.0
            voltage = _to_float(row.get("voltage_V")) or 0.0

            score = (
                args.w_visible * visible
                + args.w_snr * snr
                + args.w_peak * peak
                + args.w_gain * gain
                - args.w_voltage_penalty * voltage
            )

            out = dict(row)
            out["score"] = score
            rows.append(out)

    rows.sort(key=lambda r: float(r["score"]), reverse=True)
    if args.top_n > 0:
        rows = rows[: args.top_n]

    out_path = args.output_csv.resolve()
    out_path.parent.mkdir(parents=True, exist_ok=True)

    with out_path.open("w", encoding="utf-8", newline="") as f:
        fieldnames = list(rows[0].keys()) if rows else []
        writer = csv.DictWriter(f, fieldnames=fieldnames)
        if rows:
            writer.writeheader()
            writer.writerows(rows)

    print(f"[rank-configs] wrote {out_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())