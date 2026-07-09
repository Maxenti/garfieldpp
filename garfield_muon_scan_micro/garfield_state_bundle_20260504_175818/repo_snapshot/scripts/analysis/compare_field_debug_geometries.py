#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import json
import math
import statistics
from collections import Counter, defaultdict
from pathlib import Path
from typing import Any

import matplotlib.pyplot as plt


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(
        description="Compare merged field-debug drift JSONL outputs across geometries."
    )
    p.add_argument(
        "--case",
        action="append",
        nargs=2,
        metavar=("LABEL", "DRIFT_JSONL"),
        required=True,
        help="Comparison case: label plus merged_avalanche_drift_lines.jsonl path. Repeatable.",
    )
    p.add_argument("--outdir", required=True, help="Output directory.")
    p.add_argument("--title", default="Garfield geometry response comparison")
    return p.parse_args()


def safe_float(x: Any, default: float = math.nan) -> float:
    try:
        return float(x)
    except Exception:
        return default


def percentile(xs: list[float], q: float) -> float:
    vals = sorted(x for x in xs if math.isfinite(x))
    if not vals:
        return math.nan
    if len(vals) == 1:
        return vals[0]
    pos = q * (len(vals) - 1)
    lo = int(math.floor(pos))
    hi = int(math.ceil(pos))
    if lo == hi:
        return vals[lo]
    frac = pos - lo
    return vals[lo] * (1.0 - frac) + vals[hi] * frac


def stats(xs: list[float]) -> dict[str, float | int]:
    vals = [x for x in xs if math.isfinite(x)]
    if not vals:
        return {
            "n": 0,
            "mean": math.nan,
            "rms": math.nan,
            "median": math.nan,
            "p90": math.nan,
            "p95": math.nan,
            "min": math.nan,
            "max": math.nan,
        }

    mean = statistics.mean(vals)
    rms = math.sqrt(statistics.mean([x * x for x in vals]))
    return {
        "n": len(vals),
        "mean": mean,
        "rms": rms,
        "median": statistics.median(vals),
        "p90": percentile(vals, 0.90),
        "p95": percentile(vals, 0.95),
        "min": min(vals),
        "max": max(vals),
    }


def layer_category(label: str, is_readout: bool | None) -> str:
    if not label:
        return "unknown"

    if is_readout is True:
        if "_LmC_" in label:
            return "readout_center_layer"
        if "_L0_" in label:
            return "readout_reference_layer"
        return "readout"

    if "_LpT_" in label:
        return "nonreadout_top_plus"
    if "_LpB_" in label:
        return "nonreadout_bottom_plus"
    if "_Lp_" in label:
        return "nonreadout_stereo_plus"
    if "_Lm_" in label:
        return "nonreadout_stereo_minus"
    if "_G0_" in label or label.startswith("guard"):
        return "guard"
    if "_L0_" in label:
        return "nonreadout_reference_layer"

    if is_readout is False:
        return "nonreadout"

    return "unclassified"


def read_case(label: str, path: Path) -> dict[str, Any]:
    seed_pos: dict[tuple[int, int], tuple[float, float, float]] = {}
    terminal: dict[tuple[int, int], dict[str, Any]] = {}

    n_run_headers = 0
    n_geometry_headers = 0
    geometry_header = None
    n_drift_headers = 0
    n_drift_points = 0
    n_terminal_points = 0
    n_bad_field_all_points = 0
    n_all_points_with_field = 0

    all_emag = []
    all_potential = []
    term_emag = []
    term_potential = []
    term_nearest_dist = []

    with path.open("r", encoding="utf-8") as f:
        for line in f:
            if not line.strip():
                continue
            rec = json.loads(line)
            rt = rec.get("record_type")

            if rt == "run_header":
                n_run_headers += 1

            elif rt == "geometry_header":
                n_geometry_headers += 1
                if geometry_header is None:
                    geometry_header = rec

            elif rt == "seed":
                key = (int(rec.get("event_idx", -1)), int(rec.get("seed_idx", -1)))
                seed_pos[key] = (
                    safe_float(rec.get("x_cm")),
                    safe_float(rec.get("y_cm")),
                    safe_float(rec.get("z_cm")),
                )

            elif rt == "drift_line_header":
                n_drift_headers += 1

            elif rt == "drift_line_point":
                n_drift_points += 1

                fs = rec.get("field_status", rec.get("fieldStatus", None))
                if fs is not None:
                    n_all_points_with_field += 1
                    try:
                        if int(fs) != 0:
                            n_bad_field_all_points += 1
                    except Exception:
                        pass

                e = safe_float(rec.get("emag_V_per_cm", rec.get("emagVPerCm")))
                v = safe_float(rec.get("potential_V", rec.get("potentialV")))
                if math.isfinite(e):
                    all_emag.append(e)
                if math.isfinite(v):
                    all_potential.append(v)

                if rec.get("is_terminal_point") is True:
                    n_terminal_points += 1
                    key = (int(rec.get("event_idx", -1)), int(rec.get("seed_idx", -1)))
                    terminal[key] = rec

                    if math.isfinite(e):
                        term_emag.append(e)
                    if math.isfinite(v):
                        term_potential.append(v)

                    d = safe_float(
                        rec.get(
                            "nearest_sense_wire_distance_cm",
                            rec.get("nearestSenseWireDistanceCm"),
                        )
                    )
                    if math.isfinite(d):
                        term_nearest_dist.append(d)

    rows = []
    exact_wire_counter = Counter()
    category_counter = Counter()

    path_lengths = []
    dzs = []
    abs_dzs = []
    terminal_x = []
    terminal_y = []
    terminal_z = []
    terminal_field_bad = 0
    valid_terminal_count = 0
    nonreadout_count = 0
    readout_count = 0

    for key, seed_xyz in seed_pos.items():
        term = terminal.get(key)
        if term is None:
            continue

        valid_terminal_count += 1

        sx, sy, sz = seed_xyz
        tx = safe_float(term.get("x_cm"))
        ty = safe_float(term.get("y_cm"))
        tz = safe_float(term.get("z_cm"))

        terminal_x.append(tx)
        terminal_y.append(ty)
        terminal_z.append(tz)

        path_cm = safe_float(term.get("path_length_cm", term.get("pathLengthCm")))
        if math.isfinite(path_cm):
            path_lengths.append(path_cm)

        if math.isfinite(tz) and math.isfinite(sz):
            dz = tz - sz
            dzs.append(dz)
            abs_dzs.append(abs(dz))

        term_label = str(
            term.get(
                "nearest_sense_wire_label",
                term.get("nearestSenseWireLabel", ""),
            )
        )

        is_readout = term.get(
            "nearest_sense_wire_is_readout",
            term.get("nearestSenseWireIsReadout", None),
        )
        if isinstance(is_readout, str):
            is_readout = is_readout.lower() in ("1", "true", "yes")
        elif isinstance(is_readout, (int, float)):
            is_readout = bool(is_readout)

        if is_readout is True:
            readout_count += 1
        elif is_readout is False:
            nonreadout_count += 1

        exact_wire_counter[term_label] += 1
        category_counter[layer_category(term_label, is_readout)] += 1

        try:
            if int(term.get("field_status", 0)) != 0:
                terminal_field_bad += 1
        except Exception:
            pass

    n_seed = len(seed_pos)
    missing_count = n_seed - valid_terminal_count

    summary = {
        "label": label,
        "path": str(path),
        "geometry_name": (geometry_header or {}).get("geometry_name", ""),
        "n_seed": n_seed,
        "n_valid_terminal": valid_terminal_count,
        "valid_terminal_fraction": valid_terminal_count / n_seed if n_seed else math.nan,
        "n_missing_terminal": missing_count,
        "missing_terminal_fraction": missing_count / n_seed if n_seed else math.nan,
        "n_readout_terminal": readout_count,
        "readout_terminal_fraction": readout_count / valid_terminal_count if valid_terminal_count else math.nan,
        "n_nonreadout_terminal": nonreadout_count,
        "nonreadout_terminal_fraction": nonreadout_count / valid_terminal_count if valid_terminal_count else math.nan,
        "terminal_bad_field_fraction": terminal_field_bad / valid_terminal_count if valid_terminal_count else math.nan,
        "all_point_bad_field_fraction": n_bad_field_all_points / n_all_points_with_field if n_all_points_with_field else math.nan,
        "n_run_headers": n_run_headers,
        "n_geometry_headers": n_geometry_headers,
        "n_drift_headers": n_drift_headers,
        "n_drift_points": n_drift_points,
        "n_terminal_points": n_terminal_points,
        "path_length_cm": stats(path_lengths),
        "delta_z_cm": stats(dzs),
        "abs_delta_z_cm": stats(abs_dzs),
        "terminal_emag_V_per_cm": stats(term_emag),
        "all_emag_V_per_cm": stats(all_emag),
        "terminal_potential_V": stats(term_potential),
        "all_potential_V": stats(all_potential),
        "terminal_nearest_sense_distance_cm": stats(term_nearest_dist),
        "terminal_wire_counts": dict(exact_wire_counter),
        "terminal_category_counts": dict(category_counter),
        "raw_vectors": {
            "path_length_cm": path_lengths,
            "delta_z_cm": dzs,
            "abs_delta_z_cm": abs_dzs,
            "terminal_emag_V_per_cm": term_emag,
            "terminal_potential_V": term_potential,
            "terminal_nearest_sense_distance_cm": term_nearest_dist,
        },
    }
    return summary


def write_summary_table(cases: list[dict[str, Any]], out_csv: Path) -> None:
    fields = [
        "label",
        "geometry_name",
        "n_seed",
        "n_valid_terminal",
        "valid_terminal_fraction",
        "missing_terminal_fraction",
        "readout_terminal_fraction",
        "nonreadout_terminal_fraction",
        "terminal_bad_field_fraction",
        "all_point_bad_field_fraction",
        "path_mean_cm",
        "path_p95_cm",
        "dz_mean_cm",
        "dz_rms_cm",
        "abs_dz_median_cm",
        "abs_dz_p95_cm",
        "terminal_E_p95_V_per_cm",
        "terminal_potential_min_V",
        "terminal_potential_max_V",
        "terminal_nearest_sense_dist_p95_cm",
    ]

    with out_csv.open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        for c in cases:
            row = {
                "label": c["label"],
                "geometry_name": c["geometry_name"],
                "n_seed": c["n_seed"],
                "n_valid_terminal": c["n_valid_terminal"],
                "valid_terminal_fraction": c["valid_terminal_fraction"],
                "missing_terminal_fraction": c["missing_terminal_fraction"],
                "readout_terminal_fraction": c["readout_terminal_fraction"],
                "nonreadout_terminal_fraction": c["nonreadout_terminal_fraction"],
                "terminal_bad_field_fraction": c["terminal_bad_field_fraction"],
                "all_point_bad_field_fraction": c["all_point_bad_field_fraction"],
                "path_mean_cm": c["path_length_cm"]["mean"],
                "path_p95_cm": c["path_length_cm"]["p95"],
                "dz_mean_cm": c["delta_z_cm"]["mean"],
                "dz_rms_cm": c["delta_z_cm"]["rms"],
                "abs_dz_median_cm": c["abs_delta_z_cm"]["median"],
                "abs_dz_p95_cm": c["abs_delta_z_cm"]["p95"],
                "terminal_E_p95_V_per_cm": c["terminal_emag_V_per_cm"]["p95"],
                "terminal_potential_min_V": c["terminal_potential_V"]["min"],
                "terminal_potential_max_V": c["terminal_potential_V"]["max"],
                "terminal_nearest_sense_dist_p95_cm": c["terminal_nearest_sense_distance_cm"]["p95"],
            }
            w.writerow(row)


def write_category_table(cases: list[dict[str, Any]], out_csv: Path) -> None:
    with out_csv.open("w", newline="", encoding="utf-8") as f:
        fields = ["label", "category", "count", "fraction"]
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()

        for c in cases:
            total = c["n_valid_terminal"]
            for cat, count in sorted(c["terminal_category_counts"].items()):
                w.writerow({
                    "label": c["label"],
                    "category": cat,
                    "count": count,
                    "fraction": count / total if total else math.nan,
                })


def plot_hist(cases: list[dict[str, Any]], key: str, xlabel: str, out_png: Path, title: str) -> None:
    plt.figure(figsize=(9, 6))
    for c in cases:
        vals = c["raw_vectors"][key]
        vals = [v for v in vals if math.isfinite(v)]
        if not vals:
            continue
        plt.hist(vals, bins=60, histtype="step", density=True, label=c["label"])
    plt.xlabel(xlabel)
    plt.ylabel("normalized entries")
    plt.title(title)
    plt.grid(True, alpha=0.3)
    plt.legend()
    plt.tight_layout()
    plt.savefig(out_png, dpi=160)
    plt.close()


def plot_bar_metric(cases: list[dict[str, Any]], metric: str, ylabel: str, out_png: Path, title: str) -> None:
    labels = [c["label"] for c in cases]
    vals = [c[metric] for c in cases]
    plt.figure(figsize=(10, 5))
    plt.bar(labels, vals)
    plt.ylabel(ylabel)
    plt.title(title)
    plt.xticks(rotation=25, ha="right")
    plt.grid(True, axis="y", alpha=0.3)
    plt.tight_layout()
    plt.savefig(out_png, dpi=160)
    plt.close()


def main() -> int:
    args = parse_args()
    outdir = Path(args.outdir)
    outdir.mkdir(parents=True, exist_ok=True)

    cases = []
    for label, drift_path in args.case:
        cases.append(read_case(label, Path(drift_path)))

    with (outdir / "comparison_summary.json").open("w", encoding="utf-8") as f:
        dumpable = []
        for c in cases:
            cc = dict(c)
            cc.pop("raw_vectors", None)
            dumpable.append(cc)
        json.dump(dumpable, f, indent=2)

    write_summary_table(cases, outdir / "comparison_summary.csv")
    write_category_table(cases, outdir / "terminal_category_fractions.csv")

    plot_hist(
        cases,
        "path_length_cm",
        "terminal path length [cm]",
        outdir / "path_length_overlay.png",
        args.title + ": path length",
    )
    plot_hist(
        cases,
        "abs_delta_z_cm",
        "|terminal z - seed z| [cm]",
        outdir / "abs_delta_z_overlay.png",
        args.title + ": |Δz|",
    )
    plot_hist(
        cases,
        "terminal_nearest_sense_distance_cm",
        "terminal nearest-sense distance [cm]",
        outdir / "terminal_nearest_sense_distance_overlay.png",
        args.title + ": terminal nearest-sense distance",
    )

    plot_bar_metric(
        cases,
        "nonreadout_terminal_fraction",
        "fraction",
        outdir / "nonreadout_terminal_fraction.png",
        args.title + ": non-readout terminal fraction",
    )
    plot_bar_metric(
        cases,
        "missing_terminal_fraction",
        "fraction",
        outdir / "missing_terminal_fraction.png",
        args.title + ": missing terminal fraction",
    )
    plot_bar_metric(
        cases,
        "terminal_bad_field_fraction",
        "fraction",
        outdir / "terminal_bad_field_fraction.png",
        args.title + ": terminal bad-field fraction",
    )

    print(f"[done] wrote {outdir}")
    print(f"[done] summary table: {outdir / 'comparison_summary.csv'}")
    print(f"[done] category table: {outdir / 'terminal_category_fractions.csv'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())