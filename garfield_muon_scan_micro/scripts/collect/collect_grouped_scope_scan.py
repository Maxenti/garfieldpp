#!/usr/bin/env python3
"""
Generic collector for Garfield grouped scope replay scans.

Expected modern output layout from submit_grouped_scope_scan.sh:

  <scan-root>/
    replay_by_voltage_point_event/
      sense_1000V/
        <point_label>/
          <geometry_name>/
            primary_seeds_event_<N>/
              *_summary.csv

The collector is intentionally scan-factor agnostic. The point can mean:
  - diameter
  - wire/coating variant
  - gas point
  - geometry point
  - any future scan label/value

Outputs:
  <scan-root>/summary/event_level_scope_summary.csv
  <scan-root>/summary/aggregate_by_voltage_point.csv
  <scan-root>/summary/pairwise_ratios_vs_baseline.csv  [if --baseline-point is provided]
"""

from __future__ import annotations

import argparse
import csv
import math
import re
from collections import defaultdict
from pathlib import Path
from typing import Dict, Iterable, List, Optional, Tuple


def as_float(x, default: float = float("nan")) -> float:
    try:
        y = float(x)
        return y if math.isfinite(y) else default
    except Exception:
        return default


def as_int_from_event_name(name: str) -> int:
    m = re.search(r"primary_seeds_event_([0-9]+)", name)
    return int(m.group(1)) if m else -1


def as_voltage_from_dir(name: str) -> float:
    m = re.search(r"sense_([0-9.+-eE]+)V", name)
    return as_float(m.group(1)) if m else float("nan")


def pick(row: Dict[str, str], keys: Iterable[str], default: str = "") -> str:
    for key in keys:
        val = row.get(key, "")
        if str(val).strip() != "":
            return val
    return default


def mean(xs: Iterable[float]) -> float:
    vals = [x for x in xs if math.isfinite(x)]
    return sum(vals) / len(vals) if vals else float("nan")


def median(xs: Iterable[float]) -> float:
    vals = sorted(x for x in xs if math.isfinite(x))
    n = len(vals)
    if n == 0:
        return float("nan")
    return vals[n // 2] if n % 2 else 0.5 * (vals[n // 2 - 1] + vals[n // 2])


def quantile(xs: Iterable[float], q: float) -> float:
    vals = sorted(x for x in xs if math.isfinite(x))
    if not vals:
        return float("nan")
    if len(vals) == 1:
        return vals[0]
    pos = q * (len(vals) - 1)
    lo = int(math.floor(pos))
    hi = int(math.ceil(pos))
    if lo == hi:
        return vals[lo]
    return vals[lo] * (hi - pos) + vals[hi] * (pos - lo)


def safe_ratio(num: float, den: float) -> float:
    if not math.isfinite(num) or not math.isfinite(den) or den == 0.0:
        return float("nan")
    return num / den


def discover_replay_root(scan_root: Path, explicit: Optional[str]) -> Path:
    if explicit:
        p = Path(explicit)
        return p if p.is_absolute() else scan_root / p

    candidates = [
        scan_root / "replay_by_voltage_point_event",
        scan_root / "replay_by_voltage_diameter_event",
        scan_root / "replay_by_voltage_variant_event",
        scan_root / "replay_by_voltage_event",
    ]

    for c in candidates:
        if c.exists():
            return c

    raise FileNotFoundError(
        "Could not find replay output directory. Tried:\n"
        + "\n".join(f"  {c}" for c in candidates)
        + "\nUse --replay-subdir if needed."
    )


def parse_summary_path(replay_root: Path, path: Path) -> Tuple[float, str, str, str, int]:
    """
    Return:
      sense_voltage_V, point_label, geometry, event_name, event_idx

    Modern layout:
      sense_1000V / point_label / geometry / primary_seeds_event_N / file.csv

    Older two-geometry layout may be:
      sense_1000V / geometry / primary_seeds_event_N / file.csv
    In that case point_label = geometry.
    """
    rel = path.relative_to(replay_root).parts

    voltage_dir = rel[0] if len(rel) > 0 else ""
    sense_voltage = as_voltage_from_dir(voltage_dir)

    if len(rel) >= 5:
        point_label = rel[1]
        geometry = rel[2]
        event_name = rel[3]
    elif len(rel) >= 4:
        geometry = rel[1]
        point_label = geometry
        event_name = rel[2]
    else:
        point_label = ""
        geometry = ""
        event_name = ""

    event_idx = as_int_from_event_name(event_name)
    return sense_voltage, point_label, geometry, event_name, event_idx


def collect_event_rows(
    scan_root: Path,
    replay_root: Path,
    point_values: Dict[str, str],
) -> List[Dict[str, str]]:
    rows: List[Dict[str, str]] = []

    paths = sorted(replay_root.rglob("*_summary.csv"))
    if not paths:
        raise FileNotFoundError(f"No *_summary.csv files found under {replay_root}")

    for path in paths:
        sense_voltage, point_label, geometry_from_path, event_name, event_idx = parse_summary_path(
            replay_root, path
        )

        with path.open(newline="", encoding="utf-8", errors="replace") as f:
            reader = csv.DictReader(f)
            for r in reader:
                geometry = pick(r, ["geometry_name", "geometry"], geometry_from_path)
                gas = pick(r, ["gas_name", "gas"])

                rows.append(
                    {
                        "sense_voltage_V": f"{sense_voltage:.12g}",
                        "point_label": point_label,
                        "point_value": point_values.get(point_label, ""),
                        "geometry": geometry,
                        "event_name": event_name,
                        "event_idx": str(event_idx),
                        "gas": gas,
                        "field_voltage_V": pick(r, ["field_voltage_V"]),
                        "wire_surface_field_kV_per_cm": pick(
                            r,
                            [
                                "wire_surface_field_kV_per_cm",
                                "surface_field_kV_per_cm",
                            ],
                        ),
                        "n_primary_electrons": pick(r, ["n_primary_electrons"]),
                        "n_avalanche_electrons": pick(r, ["n_avalanche_electrons"]),
                        "n_avalanche_ions": pick(r, ["n_avalanche_ions"]),
                        "effective_gain": pick(r, ["effective_gain", "gain"]),
                        "collected_charge_C": pick(r, ["collected_charge_C"]),
                        "raw_peak_V": pick(r, ["raw_peak_V"]),
                        "shaped_peak_V": pick(r, ["shaped_peak_V", "peakV", "peak_V"]),
                        "noisy_shaped_peak_V": pick(r, ["noisy_shaped_peak_V"]),
                        "scope_snr": pick(r, ["scope_snr", "snr"]),
                        "visible": pick(r, ["visible"]),
                        "success": pick(r, ["success"]),
                        "source_csv": str(path),
                    }
                )

    rows.sort(
        key=lambda x: (
            as_float(x["sense_voltage_V"]),
            x["point_label"],
            as_float(x["point_value"]),
            int(x["event_idx"]) if x["event_idx"].lstrip("-").isdigit() else -1,
        )
    )
    return rows


def aggregate_rows(rows: List[Dict[str, str]]) -> List[Dict[str, str]]:
    groups: Dict[Tuple[float, str], List[Dict[str, str]]] = defaultdict(list)

    for r in rows:
        key = (as_float(r["sense_voltage_V"]), r["point_label"])
        groups[key].append(r)

    out: List[Dict[str, str]] = []

    for (voltage, point_label), rs in sorted(groups.items(), key=lambda kv: (kv[0][0], kv[0][1])):
        point_values = [r["point_value"] for r in rs if r.get("point_value", "") != ""]
        point_value = point_values[0] if point_values else ""

        shaped = [as_float(r["shaped_peak_V"]) for r in rs]
        raw = [as_float(r["raw_peak_V"]) for r in rs]
        noisy = [as_float(r["noisy_shaped_peak_V"]) for r in rs]
        snr = [as_float(r["scope_snr"]) for r in rs]
        gain = [as_float(r["effective_gain"]) for r in rs]
        charge = [as_float(r["collected_charge_C"]) for r in rs]
        surf = [as_float(r["wire_surface_field_kV_per_cm"]) for r in rs]
        nprim = [as_float(r["n_primary_electrons"]) for r in rs]
        nav = [as_float(r["n_avalanche_electrons"]) for r in rs]

        visible = [
            1.0
            if str(r.get("visible", "")).strip().lower() in {"1", "true", "yes"}
            else 0.0
            for r in rs
        ]
        success = [
            1.0
            if str(r.get("success", "")).strip().lower() in {"1", "true", "yes"}
            else 0.0
            for r in rs
        ]

        geometries = sorted({r["geometry"] for r in rs if r.get("geometry", "")})
        gases = sorted({r["gas"] for r in rs if r.get("gas", "")})

        out.append(
            {
                "sense_voltage_V": f"{voltage:.12g}",
                "point_label": point_label,
                "point_value": point_value,
                "geometry": ";".join(geometries),
                "gas": ";".join(gases),
                "n_events": str(len(rs)),
                "success_count": str(int(sum(success))),
                "success_fraction": f"{mean(success):.12g}",
                "visible_count": str(int(sum(visible))),
                "visible_fraction": f"{mean(visible):.12g}",
                "shaped_peak_median_V": f"{median(shaped):.12g}",
                "shaped_peak_mean_V": f"{mean(shaped):.12g}",
                "shaped_peak_p16_V": f"{quantile(shaped, 0.16):.12g}",
                "shaped_peak_p84_V": f"{quantile(shaped, 0.84):.12g}",
                "shaped_peak_min_V": f"{min([x for x in shaped if math.isfinite(x)], default=float('nan')):.12g}",
                "shaped_peak_max_V": f"{max([x for x in shaped if math.isfinite(x)], default=float('nan')):.12g}",
                "raw_peak_median_V": f"{median(raw):.12g}",
                "noisy_shaped_peak_median_V": f"{median(noisy):.12g}",
                "snr_median": f"{median(snr):.12g}",
                "snr_mean": f"{mean(snr):.12g}",
                "snr_p16": f"{quantile(snr, 0.16):.12g}",
                "snr_p84": f"{quantile(snr, 0.84):.12g}",
                "gain_median": f"{median(gain):.12g}",
                "gain_mean": f"{mean(gain):.12g}",
                "collected_charge_median_C": f"{median(charge):.12g}",
                "collected_charge_mean_C": f"{mean(charge):.12g}",
                "wire_surface_field_median_kV_per_cm": f"{median(surf):.12g}",
                "wire_surface_field_mean_kV_per_cm": f"{mean(surf):.12g}",
                "n_primary_electrons_median": f"{median(nprim):.12g}",
                "n_avalanche_electrons_median": f"{median(nav):.12g}",
            }
        )

    return out


def make_ratios(
    agg: List[Dict[str, str]],
    baseline_point: str,
) -> List[Dict[str, str]]:
    by_key = {
        (as_float(r["sense_voltage_V"]), r["point_label"]): r
        for r in agg
    }

    voltages = sorted({as_float(r["sense_voltage_V"]) for r in agg})
    points = sorted({r["point_label"] for r in agg})

    out: List[Dict[str, str]] = []

    for v in voltages:
        base = by_key.get((v, baseline_point))
        if not base:
            continue

        for point in points:
            cur = by_key.get((v, point))
            if not cur or point == baseline_point:
                continue

            def ratio(key: str) -> float:
                return safe_ratio(as_float(cur[key]), as_float(base[key]))

            def delta(key: str) -> float:
                a = as_float(cur[key])
                b = as_float(base[key])
                return a - b if math.isfinite(a) and math.isfinite(b) else float("nan")

            out.append(
                {
                    "sense_voltage_V": f"{v:.12g}",
                    "point_label": point,
                    "baseline_point_label": baseline_point,
                    "point_value": cur.get("point_value", ""),
                    "baseline_point_value": base.get("point_value", ""),
                    "visible_fraction_ratio": f"{ratio('visible_fraction'):.12g}",
                    "visible_fraction_delta": f"{delta('visible_fraction'):.12g}",
                    "shaped_peak_median_ratio": f"{ratio('shaped_peak_median_V'):.12g}",
                    "snr_median_ratio": f"{ratio('snr_median'):.12g}",
                    "gain_median_ratio": f"{ratio('gain_median'):.12g}",
                    "charge_median_ratio": f"{ratio('collected_charge_median_C'):.12g}",
                    "surface_field_median_ratio": f"{ratio('wire_surface_field_median_kV_per_cm'):.12g}",
                }
            )

    return out


def write_csv(path: Path, rows: List[Dict[str, str]], fields: List[str]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        w.writerows(rows)


def parse_point_value_args(items: List[str]) -> Dict[str, str]:
    out: Dict[str, str] = {}
    for item in items:
        if "=" not in item:
            raise ValueError(f"--point-value must be LABEL=VALUE, got {item!r}")
        k, v = item.split("=", 1)
        out[k.strip()] = v.strip()
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--scan-root", required=True, help="Campaign root directory.")
    ap.add_argument(
        "--replay-subdir",
        default=None,
        help="Replay subdir relative to scan root, if nonstandard.",
    )
    ap.add_argument(
        "--baseline-point",
        default=None,
        help="Optional point_label to use as denominator for ratio table.",
    )
    ap.add_argument(
        "--point-value",
        action="append",
        default=[],
        help="Optional LABEL=VALUE mapping for point values if not otherwise inferable.",
    )
    args = ap.parse_args()

    scan_root = Path(args.scan_root)
    replay_root = discover_replay_root(scan_root, args.replay_subdir)
    summary_root = scan_root / "summary"
    point_values = parse_point_value_args(args.point_value)

    event_rows = collect_event_rows(scan_root, replay_root, point_values)
    agg_rows = aggregate_rows(event_rows)

    event_fields = [
        "sense_voltage_V",
        "point_label",
        "point_value",
        "geometry",
        "event_name",
        "event_idx",
        "gas",
        "field_voltage_V",
        "wire_surface_field_kV_per_cm",
        "n_primary_electrons",
        "n_avalanche_electrons",
        "n_avalanche_ions",
        "effective_gain",
        "collected_charge_C",
        "raw_peak_V",
        "shaped_peak_V",
        "noisy_shaped_peak_V",
        "scope_snr",
        "visible",
        "success",
        "source_csv",
    ]

    agg_fields = [
        "sense_voltage_V",
        "point_label",
        "point_value",
        "geometry",
        "gas",
        "n_events",
        "success_count",
        "success_fraction",
        "visible_count",
        "visible_fraction",
        "shaped_peak_median_V",
        "shaped_peak_mean_V",
        "shaped_peak_p16_V",
        "shaped_peak_p84_V",
        "shaped_peak_min_V",
        "shaped_peak_max_V",
        "raw_peak_median_V",
        "noisy_shaped_peak_median_V",
        "snr_median",
        "snr_mean",
        "snr_p16",
        "snr_p84",
        "gain_median",
        "gain_mean",
        "collected_charge_median_C",
        "collected_charge_mean_C",
        "wire_surface_field_median_kV_per_cm",
        "wire_surface_field_mean_kV_per_cm",
        "n_primary_electrons_median",
        "n_avalanche_electrons_median",
    ]

    write_csv(summary_root / "event_level_scope_summary.csv", event_rows, event_fields)
    write_csv(summary_root / "aggregate_by_voltage_point.csv", agg_rows, agg_fields)

    print(f"[collect] scan_root={scan_root}")
    print(f"[collect] replay_root={replay_root}")
    print(f"[collect] n_event_rows={len(event_rows)}")
    print(f"[collect] n_aggregate_rows={len(agg_rows)}")
    print(f"[collect] wrote {summary_root / 'event_level_scope_summary.csv'}")
    print(f"[collect] wrote {summary_root / 'aggregate_by_voltage_point.csv'}")

    if args.baseline_point:
        ratio_rows = make_ratios(agg_rows, args.baseline_point)
        ratio_fields = [
            "sense_voltage_V",
            "point_label",
            "baseline_point_label",
            "point_value",
            "baseline_point_value",
            "visible_fraction_ratio",
            "visible_fraction_delta",
            "shaped_peak_median_ratio",
            "snr_median_ratio",
            "gain_median_ratio",
            "charge_median_ratio",
            "surface_field_median_ratio",
        ]
        write_csv(summary_root / "pairwise_ratios_vs_baseline.csv", ratio_rows, ratio_fields)
        print(f"[collect] n_ratio_rows={len(ratio_rows)}")
        print(f"[collect] wrote {summary_root / 'pairwise_ratios_vs_baseline.csv'}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
