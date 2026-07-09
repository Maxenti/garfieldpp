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
        description="Write compact visibility summary tables from a merged CSV."
    )
    parser.add_argument("--input-csv", required=True, type=Path)
    parser.add_argument("--output-dir", required=True, type=Path)
    args = parser.parse_args()

    rows: list[dict[str, object]] = []
    with args.input_csv.resolve().open("r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f)
        for row in reader:
            wire_family = (row.get("wire_family") or "").strip() or "unknown_wire"
            gas_name = (row.get("gas_name") or "").strip()
            orientation_name = (row.get("orientation_name") or "").strip()
            voltage_v = _to_float(row.get("voltage_V"))
            distance_cm = _to_float(row.get("distance_cm"))
            visible = _to_float(row.get("summary_visibility_visible"))
            peak = _to_float(row.get("summary_noisy_shaped_voltage_peak_V"))
            snr = _to_float(row.get("summary_visibility_snr"))
            gain = _to_float(row.get("summary_effective_gain"))

            if not gas_name or not orientation_name:
                continue
            if voltage_v is None or distance_cm is None:
                continue

            rows.append(
                {
                    "wire_family": wire_family,
                    "gas_name": gas_name,
                    "orientation_name": orientation_name,
                    "voltage_V": voltage_v,
                    "distance_cm": distance_cm,
                    "visible": visible,
                    "peak_voltage_V": peak,
                    "snr": snr,
                    "gain": gain,
                }
            )

    outdir = args.output_dir.resolve()
    outdir.mkdir(parents=True, exist_ok=True)

    by_group: dict[tuple[str, str, str], list[dict[str, object]]] = {}
    for row in rows:
        key = (
            str(row["wire_family"]),
            str(row["gas_name"]),
            str(row["orientation_name"]),
        )
        by_group.setdefault(key, []).append(row)

    summary_rows: list[dict[str, object]] = []
    for (wire_family, gas_name, orientation_name), group_rows in sorted(by_group.items()):
        visible_rows = [r for r in group_rows if (r["visible"] or 0.0) >= 0.5]
        max_visible_distance = max((float(r["distance_cm"]) for r in visible_rows), default="")
        min_visible_voltage = min((float(r["voltage_V"]) for r in visible_rows), default="")

        summary_rows.append(
            {
                "wire_family": wire_family,
                "gas_name": gas_name,
                "orientation_name": orientation_name,
                "n_points": len(group_rows),
                "n_visible_points": len(visible_rows),
                "max_visible_distance_cm": max_visible_distance,
                "min_visible_voltage_V": min_visible_voltage,
                "max_peak_voltage_V": max(
                    (_to_float(str(r["peak_voltage_V"])) or 0.0) for r in group_rows
                ),
                "max_snr": max((_to_float(str(r["snr"])) or 0.0) for r in group_rows),
                "max_gain": max((_to_float(str(r["gain"])) or 0.0) for r in group_rows),
            }
        )

    csv_path = outdir / "visibility_summary_table.csv"
    with csv_path.open("w", encoding="utf-8", newline="") as f:
        fieldnames = list(summary_rows[0].keys()) if summary_rows else []
        writer = csv.DictWriter(f, fieldnames=fieldnames)
        if summary_rows:
            writer.writeheader()
            writer.writerows(summary_rows)

    md_path = outdir / "visibility_summary_table.md"
    with md_path.open("w", encoding="utf-8") as f:
        if summary_rows:
            headers = list(summary_rows[0].keys())
            f.write("| " + " | ".join(headers) + " |\n")
            f.write("| " + " | ".join(["---"] * len(headers)) + " |\n")
            for row in summary_rows:
                f.write("| " + " | ".join(str(row[h]) for h in headers) + " |\n")

    print(f"[make-tables] wrote {csv_path}")
    print(f"[make-tables] wrote {md_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())