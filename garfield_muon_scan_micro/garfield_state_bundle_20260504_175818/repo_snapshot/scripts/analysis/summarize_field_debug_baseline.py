#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import json
import math
import statistics
from collections import Counter, defaultdict
from dataclasses import dataclass, asdict
from pathlib import Path
from typing import Any


@dataclass
class SeedTerminalRecord:
    event_idx: int
    seed_idx: int
    x_seed_cm: float
    y_seed_cm: float
    z_seed_cm: float
    t_seed_ns: float
    energy_eV: float
    dx: float
    dy: float
    dz: float

    terminal_wire: str
    x_terminal_cm: float
    y_terminal_cm: float
    z_terminal_cm: float

    delta_x_cm: float
    delta_y_cm: float
    delta_z_cm: float
    abs_delta_z_cm: float

    r_terminal_cm: float
    path_length_cm: float
    emag_terminal_V_per_cm: float
    potential_terminal_V: float


@dataclass
class SummaryStats:
    n: int
    mean: float
    rms: float
    median: float
    p90: float
    p95: float
    min: float
    max: float


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(
        description=(
            "Summarize a baseline field-debug replay from merged JSONL outputs. "
            "Designed for the baseline reference-cell Garfield response deliverable."
        )
    )
    p.add_argument(
        "--drift-jsonl",
        required=True,
        help="Merged drift JSONL, e.g. merged_avalanche_drift_lines.jsonl",
    )
    p.add_argument(
        "--collisions-jsonl",
        default="",
        help="Optional merged collisions JSONL.",
    )
    p.add_argument(
        "--endpoints-csv",
        default="",
        help="Optional merged endpoints CSV.",
    )
    p.add_argument(
        "--output-dir",
        required=True,
        help="Directory where summary outputs will be written.",
    )
    p.add_argument(
        "--summary-json",
        default="baseline_summary.json",
        help="Output JSON summary filename.",
    )
    p.add_argument(
        "--summary-csv",
        default="baseline_summary.csv",
        help="Output one-row CSV summary filename.",
    )
    p.add_argument(
        "--terminal-wire-counts-csv",
        default="terminal_wire_counts.csv",
        help="Output terminal wire counts/fractions CSV filename.",
    )
    p.add_argument(
        "--seed-terminal-summary-csv",
        default="seed_terminal_summary.csv",
        help="Output per-seed summary CSV filename.",
    )
    p.add_argument(
        "--collisions-summary-csv",
        default="collisions_summary.csv",
        help="Output microscopic collisions summary CSV filename.",
    )
    p.add_argument(
        "--verbose",
        action="store_true",
        help="Print detailed progress.",
    )
    return p.parse_args()


def load_jsonl(path: Path) -> list[dict[str, Any]]:
    rows: list[dict[str, Any]] = []
    with path.open("r", encoding="utf-8") as f:
        for line_no, line in enumerate(f, start=1):
            s = line.strip()
            if not s:
                continue
            try:
                rows.append(json.loads(s))
            except json.JSONDecodeError as exc:
                raise RuntimeError(f"Failed to parse JSON at {path}:{line_no}: {exc}") from exc
    return rows


def load_csv_rows(path: Path) -> list[dict[str, str]]:
    with path.open("r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f)
        return list(reader)


def safe_float(value: Any, default: float = 0.0) -> float:
    try:
        return float(value)
    except Exception:
        return default


def percentile(values: list[float], q: float) -> float:
    if not values:
        return float("nan")
    vals = sorted(values)
    if len(vals) == 1:
        return vals[0]
    pos = (len(vals) - 1) * q
    lo = int(math.floor(pos))
    hi = int(math.ceil(pos))
    if lo == hi:
        return vals[lo]
    frac = pos - lo
    return vals[lo] * (1.0 - frac) + vals[hi] * frac


def rms(values: list[float]) -> float:
    if not values:
        return float("nan")
    return math.sqrt(sum(v * v for v in values) / len(values))


def summarize_values(values: list[float]) -> SummaryStats:
    if not values:
        return SummaryStats(
            n=0,
            mean=float("nan"),
            rms=float("nan"),
            median=float("nan"),
            p90=float("nan"),
            p95=float("nan"),
            min=float("nan"),
            max=float("nan"),
        )
    return SummaryStats(
        n=len(values),
        mean=statistics.mean(values),
        rms=rms(values),
        median=percentile(values, 0.50),
        p90=percentile(values, 0.90),
        p95=percentile(values, 0.95),
        min=min(values),
        max=max(values),
    )


def summary_stats_to_dict(stats: SummaryStats) -> dict[str, Any]:
    return asdict(stats)


def build_seed_terminal_records(
    drift_rows: list[dict[str, Any]],
    verbose: bool = False,
) -> tuple[list[SeedTerminalRecord], dict[str, Any]]:
    seed_rows: dict[tuple[int, int], dict[str, Any]] = {}
    terminal_rows: dict[tuple[int, int], dict[str, Any]] = {}
    drift_header_rows: dict[tuple[int, int], dict[str, Any]] = {}
    run_headers: list[dict[str, Any]] = []
    geometry_headers: list[dict[str, Any]] = []
    event_headers: list[dict[str, Any]] = []

    for row in drift_rows:
        rt = row.get("record_type", "")

        if rt == "run_header":
            run_headers.append(row)
        elif rt == "geometry_header":
            geometry_headers.append(row)
        elif rt == "event_header":
            event_headers.append(row)
        elif rt == "seed":
            key = (int(row["event_idx"]), int(row["seed_idx"]))
            seed_rows[key] = row
        elif rt == "drift_line_header":
            key = (int(row["event_idx"]), int(row["seed_idx"]))
            # For this baseline workflow each seed should produce one drift line.
            # Keep the last one if multiples somehow appear.
            drift_header_rows[key] = row
        elif rt == "drift_line_point" and row.get("is_terminal_point", False):
            key = (int(row["event_idx"]), int(row["seed_idx"]))
            terminal_rows[key] = row

    out: list[SeedTerminalRecord] = []
    missing_terminal: list[tuple[int, int]] = []

    for key, seed in sorted(seed_rows.items()):
        term = terminal_rows.get(key)
        if term is None:
            missing_terminal.append(key)
            continue

        rec = SeedTerminalRecord(
            event_idx=key[0],
            seed_idx=key[1],
            x_seed_cm=safe_float(seed.get("x_cm")),
            y_seed_cm=safe_float(seed.get("y_cm")),
            z_seed_cm=safe_float(seed.get("z_cm")),
            t_seed_ns=safe_float(seed.get("t_ns")),
            energy_eV=safe_float(seed.get("energy_eV")),
            dx=safe_float(seed.get("dx")),
            dy=safe_float(seed.get("dy")),
            dz=safe_float(seed.get("dz")),

            terminal_wire=str(term.get("nearest_sense_wire_label", "")),
            x_terminal_cm=safe_float(term.get("x_cm")),
            y_terminal_cm=safe_float(term.get("y_cm")),
            z_terminal_cm=safe_float(term.get("z_cm")),

            delta_x_cm=safe_float(term.get("x_cm")) - safe_float(seed.get("x_cm")),
            delta_y_cm=safe_float(term.get("y_cm")) - safe_float(seed.get("y_cm")),
            delta_z_cm=safe_float(term.get("z_cm")) - safe_float(seed.get("z_cm")),
            abs_delta_z_cm=abs(safe_float(term.get("z_cm")) - safe_float(seed.get("z_cm"))),

            r_terminal_cm=safe_float(term.get("r_cm")),
            path_length_cm=safe_float(term.get("path_length_cm")),
            emag_terminal_V_per_cm=safe_float(term.get("emag_V_per_cm")),
            potential_terminal_V=safe_float(term.get("potential_V")),
        )
        out.append(rec)

    metadata: dict[str, Any] = {
        "n_run_headers": len(run_headers),
        "n_geometry_headers": len(geometry_headers),
        "n_event_headers": len(event_headers),
        "n_seed_rows": len(seed_rows),
        "n_drift_line_headers": len(drift_header_rows),
        "n_terminal_points": len(terminal_rows),
        "n_matched_seed_terminal_records": len(out),
        "n_missing_terminal_points": len(missing_terminal),
        "missing_terminal_seed_keys": missing_terminal[:20],
    }

    if verbose:
        print("[baseline] seed rows              :", len(seed_rows))
        print("[baseline] drift line headers     :", len(drift_header_rows))
        print("[baseline] terminal drift points  :", len(terminal_rows))
        print("[baseline] matched seed terminals :", len(out))
        print("[baseline] missing terminals      :", len(missing_terminal))

    return out, metadata


def summarize_terminal_wires(seed_terminal_records: list[SeedTerminalRecord]) -> list[dict[str, Any]]:
    counts = Counter(r.terminal_wire for r in seed_terminal_records)
    total = sum(counts.values())
    rows: list[dict[str, Any]] = []
    for wire, count in sorted(counts.items(), key=lambda kv: (-kv[1], kv[0])):
        frac = (count / total) if total > 0 else float("nan")
        rows.append({
            "terminal_wire": wire,
            "count": count,
            "fraction": frac,
        })
    return rows


def summarize_collisions(collisions_rows: list[dict[str, Any]]) -> dict[str, Any]:
    seeds = {}
    electron_headers = []
    electron_points = []
    electrons_per_seed = Counter()
    points_per_seed = Counter()
    points_per_electron: Counter[tuple[int, int, int]] = Counter()

    for row in collisions_rows:
        rt = row.get("record_type", "")
        if rt == "seed":
            key = (int(row["event_idx"]), int(row["seed_idx"]))
            seeds[key] = row
        elif rt == "electron_header":
            key = (int(row["event_idx"]), int(row["seed_idx"]))
            electrons_per_seed[key] += 1
            electron_headers.append(row)
        elif rt == "electron_point":
            seed_key = (int(row["event_idx"]), int(row["seed_idx"]))
            ele_key = (
                int(row["event_idx"]),
                int(row["seed_idx"]),
                int(row["electron_idx"]),
            )
            points_per_seed[seed_key] += 1
            points_per_electron[ele_key] += 1
            electron_points.append(row)

    e_per_seed_vals = list(electrons_per_seed.values())
    p_per_seed_vals = list(points_per_seed.values())
    p_per_electron_vals = list(points_per_electron.values())

    return {
        "n_seed_rows": len(seeds),
        "n_electron_headers": len(electron_headers),
        "n_electron_points": len(electron_points),
        "electrons_per_seed": summary_stats_to_dict(summarize_values([float(x) for x in e_per_seed_vals])),
        "points_per_seed": summary_stats_to_dict(summarize_values([float(x) for x in p_per_seed_vals])),
        "points_per_electron": summary_stats_to_dict(summarize_values([float(x) for x in p_per_electron_vals])),
    }


def write_csv(path: Path, rows: list[dict[str, Any]]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)

    if not rows:
        with path.open("w", encoding="utf-8", newline="") as f:
            f.write("")
        return

    fieldnames = list(rows[0].keys())
    with path.open("w", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=fieldnames)
        writer.writeheader()
        for row in rows:
            writer.writerow(row)


def main() -> int:
    args = parse_args()

    drift_path = Path(args.drift_jsonl).resolve()
    collisions_path = Path(args.collisions_jsonl).resolve() if args.collisions_jsonl else None
    endpoints_path = Path(args.endpoints_csv).resolve() if args.endpoints_csv else None
    outdir = Path(args.output_dir).resolve()
    outdir.mkdir(parents=True, exist_ok=True)

    if args.verbose:
        print(f"[baseline] loading drift JSONL: {drift_path}")

    drift_rows = load_jsonl(drift_path)
    seed_terminal_records, drift_meta = build_seed_terminal_records(drift_rows, verbose=args.verbose)

    if not seed_terminal_records:
        raise RuntimeError("No matched seed/terminal records were built from the drift JSONL.")

    terminal_wire_rows = summarize_terminal_wires(seed_terminal_records)

    path_length_vals = [r.path_length_cm for r in seed_terminal_records]
    delta_z_vals = [r.delta_z_cm for r in seed_terminal_records]
    abs_delta_z_vals = [r.abs_delta_z_cm for r in seed_terminal_records]
    x_seed_vals = [r.x_seed_cm for r in seed_terminal_records]
    y_seed_vals = [r.y_seed_cm for r in seed_terminal_records]

    baseline_summary: dict[str, Any] = {
        "input_files": {
            "drift_jsonl": str(drift_path),
            "collisions_jsonl": str(collisions_path) if collisions_path else "",
            "endpoints_csv": str(endpoints_path) if endpoints_path else "",
        },
        "drift_metadata": drift_meta,
        "n_seed_terminal_records": len(seed_terminal_records),
        "terminal_wire_distribution": terminal_wire_rows,
        "path_length_cm": summary_stats_to_dict(summarize_values(path_length_vals)),
        "delta_z_cm": summary_stats_to_dict(summarize_values(delta_z_vals)),
        "abs_delta_z_cm": summary_stats_to_dict(summarize_values(abs_delta_z_vals)),
        "x_seed_cm": summary_stats_to_dict(summarize_values(x_seed_vals)),
        "y_seed_cm": summary_stats_to_dict(summarize_values(y_seed_vals)),
    }

    collisions_summary: dict[str, Any] = {}
    if collisions_path:
        if args.verbose:
            print(f"[baseline] loading collisions JSONL: {collisions_path}")
        collisions_rows = load_jsonl(collisions_path)
        collisions_summary = summarize_collisions(collisions_rows)
        baseline_summary["collisions_summary"] = collisions_summary

    if endpoints_path:
        if args.verbose:
            print(f"[baseline] loading endpoints CSV: {endpoints_path}")
        endpoint_rows = load_csv_rows(endpoints_path)
        baseline_summary["endpoints_summary"] = {
            "n_rows": len(endpoint_rows),
        }

    # Per-seed output table
    seed_terminal_summary_rows = [asdict(r) for r in seed_terminal_records]

    # Terminal wire counts CSV
    terminal_wire_count_rows = terminal_wire_rows

    # Flat one-row CSV summary
    summary_csv_row: dict[str, Any] = {
        "n_seed_terminal_records": len(seed_terminal_records),

        "path_length_cm_mean": baseline_summary["path_length_cm"]["mean"],
        "path_length_cm_rms": baseline_summary["path_length_cm"]["rms"],
        "path_length_cm_median": baseline_summary["path_length_cm"]["median"],
        "path_length_cm_p90": baseline_summary["path_length_cm"]["p90"],
        "path_length_cm_p95": baseline_summary["path_length_cm"]["p95"],

        "delta_z_cm_mean": baseline_summary["delta_z_cm"]["mean"],
        "delta_z_cm_rms": baseline_summary["delta_z_cm"]["rms"],
        "delta_z_cm_median": baseline_summary["delta_z_cm"]["median"],
        "delta_z_cm_p90": baseline_summary["delta_z_cm"]["p90"],
        "delta_z_cm_p95": baseline_summary["delta_z_cm"]["p95"],

        "abs_delta_z_cm_mean": baseline_summary["abs_delta_z_cm"]["mean"],
        "abs_delta_z_cm_rms": baseline_summary["abs_delta_z_cm"]["rms"],
        "abs_delta_z_cm_median": baseline_summary["abs_delta_z_cm"]["median"],
        "abs_delta_z_cm_p90": baseline_summary["abs_delta_z_cm"]["p90"],
        "abs_delta_z_cm_p95": baseline_summary["abs_delta_z_cm"]["p95"],
    }

    if terminal_wire_count_rows:
        for row in terminal_wire_count_rows:
            wire = str(row["terminal_wire"])
            safe_wire = (
                wire.replace("/", "_")
                    .replace(" ", "_")
                    .replace("-", "_")
                    .replace(".", "p")
            )
            summary_csv_row[f"terminal_wire_count__{safe_wire}"] = row["count"]
            summary_csv_row[f"terminal_wire_fraction__{safe_wire}"] = row["fraction"]

    if collisions_summary:
        summary_csv_row["collisions_n_seed_rows"] = collisions_summary.get("n_seed_rows", 0)
        summary_csv_row["collisions_n_electron_headers"] = collisions_summary.get("n_electron_headers", 0)
        summary_csv_row["collisions_n_electron_points"] = collisions_summary.get("n_electron_points", 0)

        eps = collisions_summary.get("electrons_per_seed", {})
        pps = collisions_summary.get("points_per_seed", {})
        ppe = collisions_summary.get("points_per_electron", {})
        for prefix, stats in [
            ("electrons_per_seed", eps),
            ("points_per_seed", pps),
            ("points_per_electron", ppe),
        ]:
            for k, v in stats.items():
                summary_csv_row[f"{prefix}__{k}"] = v

    summary_json_path = outdir / args.summary_json
    summary_csv_path = outdir / args.summary_csv
    terminal_wire_counts_csv_path = outdir / args.terminal_wire_counts_csv
    seed_terminal_summary_csv_path = outdir / args.seed_terminal_summary_csv
    collisions_summary_csv_path = outdir / args.collisions_summary_csv

    with summary_json_path.open("w", encoding="utf-8") as f:
        json.dump(baseline_summary, f, indent=2, sort_keys=True)

    write_csv(summary_csv_path, [summary_csv_row])
    write_csv(terminal_wire_counts_csv_path, terminal_wire_count_rows)
    write_csv(seed_terminal_summary_csv_path, seed_terminal_summary_rows)

    if collisions_summary:
        flat_collisions_summary: dict[str, Any] = {}
        for top_key, top_val in collisions_summary.items():
            if isinstance(top_val, dict):
                for sub_key, sub_val in top_val.items():
                    flat_collisions_summary[f"{top_key}__{sub_key}"] = sub_val
            else:
                flat_collisions_summary[top_key] = top_val
        write_csv(collisions_summary_csv_path, [flat_collisions_summary])

    print(f"[baseline] wrote summary JSON: {summary_json_path}")
    print(f"[baseline] wrote summary CSV: {summary_csv_path}")
    print(f"[baseline] wrote terminal wire CSV: {terminal_wire_counts_csv_path}")
    print(f"[baseline] wrote per-seed CSV: {seed_terminal_summary_csv_path}")
    if collisions_summary:
        print(f"[baseline] wrote collisions summary CSV: {collisions_summary_csv_path}")

    print("[baseline] key metrics:")
    print(f"  matched seeds             : {len(seed_terminal_records)}")
    print(f"  path_length mean [cm]     : {baseline_summary['path_length_cm']['mean']}")
    print(f"  path_length p95  [cm]     : {baseline_summary['path_length_cm']['p95']}")
    print(f"  delta_z mean     [cm]     : {baseline_summary['delta_z_cm']['mean']}")
    print(f"  delta_z rms      [cm]     : {baseline_summary['delta_z_cm']['rms']}")
    print(f"  |delta_z| median [cm]     : {baseline_summary['abs_delta_z_cm']['median']}")
    print(f"  |delta_z| p90    [cm]     : {baseline_summary['abs_delta_z_cm']['p90']}")
    print(f"  |delta_z| p95    [cm]     : {baseline_summary['abs_delta_z_cm']['p95']}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())