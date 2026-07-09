#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import math
import re
from collections import defaultdict
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt


def f(x):
    try:
        y = float(x)
        return y if math.isfinite(y) else float("nan")
    except Exception:
        return float("nan")


def mean(xs):
    vals = [x for x in xs if math.isfinite(x)]
    return sum(vals) / len(vals) if vals else float("nan")


def median(xs):
    vals = sorted(x for x in xs if math.isfinite(x))
    n = len(vals)
    if n == 0:
        return float("nan")
    return vals[n // 2] if n % 2 else 0.5 * (vals[n // 2 - 1] + vals[n // 2])


def safe_ratio(num, den):
    if not math.isfinite(num) or not math.isfinite(den) or den == 0.0:
        return float("nan")
    return num / den


def extract_diameter_um(geometry_name: str) -> float:
    m = re.search(r"diam_([0-9]+(?:p[0-9]+)?)um", geometry_name)
    return float(m.group(1).replace("p", ".")) if m else float("nan")


def btag(b):
    if abs(b - round(b)) < 1.0e-9:
        return f"B{int(round(b))}"
    return f"B{str(b).replace('.', 'p')}"


def dtag(d):
    if not math.isfinite(d):
        return "Dunknown"
    if abs(d - round(d)) < 1.0e-9:
        return f"D{int(round(d))}um"
    return f"D{str(d).replace('.', 'p')}um"


def write_csv(path: Path, rows, fields):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="", encoding="utf-8") as fout:
        w = csv.DictWriter(fout, fieldnames=fields)
        w.writeheader()
        w.writerows(rows)


def load_and_merge(root: Path, summary_root: Path):
    rows = []

    for path in sorted(root.rglob("response_map.csv")):
        with path.open(newline="", encoding="utf-8", errors="replace") as fin:
            reader = csv.DictReader(fin)
            for r in reader:
                geom = r.get("geometry_name", "")
                rr = {
                    "diameter_um": extract_diameter_um(geom),
                    "source_csv": str(path),
                }
                rr.update(r)
                rows.append(rr)

    rows.sort(
        key=lambda r: (
            f(r["diameter_um"]),
            f(r["magnetic_field_T"]),
            f(r["sense_voltage_V"]),
            f(r["track_angle_deg"]),
            int(r["r_bin"]),
            int(r["phi_bin"]),
        )
    )

    fields = [
        "diameter_um",
        "geometry_name",
        "gas_source",
        "sense_voltage_V",
        "field_voltage_V",
        "magnetic_field_T",
        "track_angle_deg",
        "r_bin",
        "phi_bin",
        "r_center_cm",
        "phi_center_deg",
        "x_center_cm",
        "y_center_cm",
        "side_label",
        "n_trials",
        "n_launched",
        "n_success",
        "success_fraction",
        "dead_region_fraction",
        "dead_region_flag",
        "mean_drift_time_ns",
        "rms_drift_time_ns",
        "mean_endpoint_x_cm",
        "mean_endpoint_y_cm",
        "mean_endpoint_r_to_sense_cm",
        "n_status_nonzero",
        "source_csv",
    ]

    out = summary_root / "merged_response_map_bfield_diameter.csv"
    write_csv(out, rows, fields)
    print("wrote", out)
    print("n_merged_rows", len(rows))
    return rows


def make_absolute_summary(rows, summary_root: Path):
    groups = defaultdict(list)
    for r in rows:
        groups[(f(r["diameter_um"]), f(r["magnetic_field_T"]))].append(r)

    out_rows = []

    for (diam, b), rs in sorted(groups.items()):
        mean_drift = [f(r["mean_drift_time_ns"]) for r in rs]
        rms_drift = [f(r["rms_drift_time_ns"]) for r in rs]
        endpoint_r_um = [1e4 * f(r["mean_endpoint_r_to_sense_cm"]) for r in rs]
        endpoint_x = [f(r["mean_endpoint_x_cm"]) for r in rs]
        endpoint_y = [f(r["mean_endpoint_y_cm"]) for r in rs]
        success = [f(r["success_fraction"]) for r in rs]
        dead = [f(r["dead_region_fraction"]) for r in rs]
        status = [f(r["n_status_nonzero"]) for r in rs]

        out_rows.append({
            "diameter_um": diam,
            "magnetic_field_T": b,
            "n_bins": len(rs),
            "n_trials_median": median([f(r["n_trials"]) for r in rs]),
            "success_fraction_mean": mean(success),
            "dead_region_fraction_mean": mean(dead),
            "mean_drift_time_mean_ns": mean(mean_drift),
            "mean_drift_time_median_ns": median(mean_drift),
            "rms_drift_time_mean_ns": mean(rms_drift),
            "rms_drift_time_median_ns": median(rms_drift),
            "endpoint_r_mean_um": mean(endpoint_r_um),
            "endpoint_r_median_um": median(endpoint_r_um),
            "endpoint_x_mean_cm": mean(endpoint_x),
            "endpoint_y_mean_cm": mean(endpoint_y),
            "n_status_nonzero_sum": sum(x for x in status if math.isfinite(x)),
        })

    fields = [
        "diameter_um",
        "magnetic_field_T",
        "n_bins",
        "n_trials_median",
        "success_fraction_mean",
        "dead_region_fraction_mean",
        "mean_drift_time_mean_ns",
        "mean_drift_time_median_ns",
        "rms_drift_time_mean_ns",
        "rms_drift_time_median_ns",
        "endpoint_r_mean_um",
        "endpoint_r_median_um",
        "endpoint_x_mean_cm",
        "endpoint_y_mean_cm",
        "n_status_nonzero_sum",
    ]

    out = summary_root / "Bfield_response_summary_by_diameter.csv"
    write_csv(out, out_rows, fields)
    print("wrote", out)
    return out_rows


def make_b2_comparisons(abs_rows, summary_root: Path):
    by_key = {(f(r["diameter_um"]), f(r["magnetic_field_T"])): r for r in abs_rows}
    diameters = sorted({f(r["diameter_um"]) for r in abs_rows})

    ratio_rows = []
    delta_rows = []

    for d in diameters:
        r0 = by_key.get((d, 0.0))
        r2 = by_key.get((d, 2.0))
        if not r0 or not r2:
            continue

        def val(row, key):
            return f(row[key])

        ratio_rows.append({
            "diameter_um": d,
            "B_num_T": 2.0,
            "B_den_T": 0.0,
            "success_fraction_ratio": safe_ratio(val(r2, "success_fraction_mean"), val(r0, "success_fraction_mean")),
            "mean_drift_time_median_ratio": safe_ratio(val(r2, "mean_drift_time_median_ns"), val(r0, "mean_drift_time_median_ns")),
            "rms_drift_time_median_ratio": safe_ratio(val(r2, "rms_drift_time_median_ns"), val(r0, "rms_drift_time_median_ns")),
            "endpoint_r_median_ratio": safe_ratio(val(r2, "endpoint_r_median_um"), val(r0, "endpoint_r_median_um")),
            "endpoint_x_mean_ratio": safe_ratio(val(r2, "endpoint_x_mean_cm"), val(r0, "endpoint_x_mean_cm")),
            "endpoint_y_mean_ratio": safe_ratio(val(r2, "endpoint_y_mean_cm"), val(r0, "endpoint_y_mean_cm")),
        })

        delta_rows.append({
            "diameter_um": d,
            "B_minus_T": 2.0,
            "B_reference_T": 0.0,
            "success_fraction_delta": val(r2, "success_fraction_mean") - val(r0, "success_fraction_mean"),
            "dead_region_fraction_delta": val(r2, "dead_region_fraction_mean") - val(r0, "dead_region_fraction_mean"),
            "mean_drift_time_median_delta_ns": val(r2, "mean_drift_time_median_ns") - val(r0, "mean_drift_time_median_ns"),
            "rms_drift_time_median_delta_ns": val(r2, "rms_drift_time_median_ns") - val(r0, "rms_drift_time_median_ns"),
            "endpoint_r_median_delta_um": val(r2, "endpoint_r_median_um") - val(r0, "endpoint_r_median_um"),
            "endpoint_x_mean_delta_cm": val(r2, "endpoint_x_mean_cm") - val(r0, "endpoint_x_mean_cm"),
            "endpoint_y_mean_delta_cm": val(r2, "endpoint_y_mean_cm") - val(r0, "endpoint_y_mean_cm"),
        })

    ratio_fields = [
        "diameter_um",
        "B_num_T",
        "B_den_T",
        "success_fraction_ratio",
        "mean_drift_time_median_ratio",
        "rms_drift_time_median_ratio",
        "endpoint_r_median_ratio",
        "endpoint_x_mean_ratio",
        "endpoint_y_mean_ratio",
    ]
    delta_fields = [
        "diameter_um",
        "B_minus_T",
        "B_reference_T",
        "success_fraction_delta",
        "dead_region_fraction_delta",
        "mean_drift_time_median_delta_ns",
        "rms_drift_time_median_delta_ns",
        "endpoint_r_median_delta_um",
        "endpoint_x_mean_delta_cm",
        "endpoint_y_mean_delta_cm",
    ]

    ratio_out = summary_root / "B2_over_B0_ratio_summary.csv"
    delta_out = summary_root / "B2_minus_B0_delta_summary.csv"
    write_csv(ratio_out, ratio_rows, ratio_fields)
    write_csv(delta_out, delta_rows, delta_fields)
    print("wrote", ratio_out)
    print("wrote", delta_out)
    return ratio_rows, delta_rows


def savefig(plot_root: Path, name: str):
    out = plot_root / name
    plt.tight_layout()
    plt.savefig(out, dpi=220, bbox_inches="tight")
    plt.close()
    print("wrote", out)


def plot_stacked_ratio(ratio_rows, plot_root: Path):
    ratio_rows = sorted(ratio_rows, key=lambda r: f(r["diameter_um"]))
    x = [f(r["diameter_um"]) for r in ratio_rows]

    panels = [
        ("mean_drift_time_median_ratio", "median mean drift time B2/B0", "Mean drift time"),
        ("rms_drift_time_median_ratio", "median drift RMS B2/B0", "Drift-time RMS"),
        ("endpoint_r_median_ratio", "endpoint radius B2/B0", "Endpoint radius"),
    ]

    fig, axes = plt.subplots(
        nrows=3,
        ncols=1,
        figsize=(7.2, 6.2),
        sharex=True,
        gridspec_kw={"hspace": 0.06},
    )

    for ax, (key, ylabel, title) in zip(axes, panels):
        y = [f(r[key]) for r in ratio_rows]
        ax.plot(x, y, marker="o", linewidth=1.8)
        ax.axhline(1.0, linestyle="--", linewidth=1.0)
        ax.grid(True, alpha=0.25)
        ax.set_ylabel(ylabel, fontsize=9)
        ax.text(0.02, 0.86, title, transform=ax.transAxes, fontsize=10, fontweight="bold", va="top")

        finite = [v for v in y if math.isfinite(v)]
        if finite:
            ymin, ymax = min(finite), max(finite)
            pad = max(0.03, 0.15 * (ymax - ymin))
            ax.set_ylim(ymin - pad, ymax + pad)

        for xx, yy in zip(x, y):
            if math.isfinite(yy):
                ax.text(xx, yy, f"{yy:.3f}", fontsize=7, ha="center", va="bottom")

    axes[-1].set_xlabel("effective sense-wire diameter [µm]")
    axes[-1].set_xticks(x)
    axes[-1].set_xticklabels([f"{v:g}" for v in x])

    fig.suptitle("IDEA response-map B-field ratios: B=2 T / B=0 T", fontsize=12, y=0.985)
    fig.text(0.01, 0.985, "Garfield++ response-map comparison", fontsize=9, fontweight="bold", va="top")
    fig.text(0.01, 0.955, r"Ar/CO$_2$ 85/15, $V_s=1000$ V, $V_f=0$ V, angle=0°, 25 trials/bin", fontsize=8, va="top")

    savefig(plot_root, "stack_B2_over_B0_ratio_by_diameter.png")


def plot_stacked_delta(delta_rows, plot_root: Path):
    delta_rows = sorted(delta_rows, key=lambda r: f(r["diameter_um"]))
    x = [f(r["diameter_um"]) for r in delta_rows]

    panels = [
        ("mean_drift_time_median_delta_ns", "Δ median mean drift time [ns]", "Mean drift time"),
        ("rms_drift_time_median_delta_ns", "Δ median drift RMS [ns]", "Drift-time RMS"),
        ("endpoint_r_median_delta_um", "Δ endpoint radius [µm]", "Endpoint radius"),
    ]

    fig, axes = plt.subplots(
        nrows=3,
        ncols=1,
        figsize=(7.2, 6.2),
        sharex=True,
        gridspec_kw={"hspace": 0.06},
    )

    for ax, (key, ylabel, title) in zip(axes, panels):
        y = [f(r[key]) for r in delta_rows]
        ax.plot(x, y, marker="o", linewidth=1.8)
        ax.axhline(0.0, linestyle="--", linewidth=1.0)
        ax.grid(True, alpha=0.25)
        ax.set_ylabel(ylabel, fontsize=9)
        ax.text(0.02, 0.86, title, transform=ax.transAxes, fontsize=10, fontweight="bold", va="top")

        finite = [v for v in y if math.isfinite(v)]
        if finite:
            ymin, ymax = min(finite), max(finite)
            pad = max(0.03, 0.15 * (ymax - ymin))
            ax.set_ylim(ymin - pad, ymax + pad)

        for xx, yy in zip(x, y):
            if math.isfinite(yy):
                ax.text(xx, yy, f"{yy:.3g}", fontsize=7, ha="center", va="bottom")

    axes[-1].set_xlabel("effective sense-wire diameter [µm]")
    axes[-1].set_xticks(x)
    axes[-1].set_xticklabels([f"{v:g}" for v in x])

    fig.suptitle("IDEA response-map B-field deltas: B=2 T minus B=0 T", fontsize=12, y=0.985)
    fig.text(0.01, 0.985, "Garfield++ response-map comparison", fontsize=9, fontweight="bold", va="top")
    fig.text(0.01, 0.955, r"Ar/CO$_2$ 85/15, $V_s=1000$ V, $V_f=0$ V, angle=0°, 25 trials/bin", fontsize=8, va="top")

    savefig(plot_root, "stack_B2_minus_B0_delta_by_diameter.png")


def make_heatmap(rows_by_key, diam, metric, mode, plot_root: Path):
    # rows_by_key[(diam, b, rbin, phibin)] -> row
    r_bins = sorted({k[2] for k in rows_by_key if k[0] == diam})
    phi_bins = sorted({k[3] for k in rows_by_key if k[0] == diam})

    z = []
    for rb in r_bins:
        row = []
        for pb in phi_bins:
            r0 = rows_by_key.get((diam, 0.0, rb, pb))
            r2 = rows_by_key.get((diam, 2.0, rb, pb))
            if not r0 or not r2:
                row.append(float("nan"))
                continue
            v0 = f(r0[metric])
            v2 = f(r2[metric])
            if mode == "delta":
                row.append(v2 - v0 if math.isfinite(v0) and math.isfinite(v2) else float("nan"))
            elif mode == "ratio":
                row.append(safe_ratio(v2, v0))
            else:
                row.append(float("nan"))
        z.append(row)

    title_metric = metric.replace("_", " ")
    if mode == "delta":
        title = f"{title_metric}: B2 - B0, D={diam:g} µm"
        cbar = f"Δ {title_metric}"
        fname = f"heatmap_delta_{metric}_{dtag(diam)}_B2minusB0.png"
    else:
        title = f"{title_metric}: B2 / B0, D={diam:g} µm"
        cbar = f"{title_metric} ratio"
        fname = f"heatmap_ratio_{metric}_{dtag(diam)}_B2overB0.png"

    plt.figure(figsize=(8.5, 5.5))
    im = plt.imshow(z, aspect="auto", origin="lower")
    plt.colorbar(im, label=cbar)
    plt.xticks(range(len(phi_bins)), [str(x) for x in phi_bins])
    plt.yticks(range(len(r_bins)), [str(x) for x in r_bins])
    plt.xlabel("phi bin")
    plt.ylabel("r bin")
    plt.title(title)
    savefig(plot_root, fname)


def plot_heatmaps(rows, plot_root: Path):
    rows_by_key = {}
    for r in rows:
        key = (
            f(r["diameter_um"]),
            f(r["magnetic_field_T"]),
            int(r["r_bin"]),
            int(r["phi_bin"]),
        )
        rows_by_key[key] = r

    diameters = sorted(d for d in {f(r["diameter_um"]) for r in rows} if math.isfinite(d))
    metrics = ["mean_drift_time_ns", "rms_drift_time_ns"]

    for d in diameters:
        for metric in metrics:
            make_heatmap(rows_by_key, d, metric, "delta", plot_root)
            make_heatmap(rows_by_key, d, metric, "ratio", plot_root)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--input-root", required=True, help="Campaign root containing response_map.csv files.")
    args = ap.parse_args()

    root = Path(args.input_root)
    summary_root = root / "summary"
    plot_root = root / "plots"
    summary_root.mkdir(parents=True, exist_ok=True)
    plot_root.mkdir(parents=True, exist_ok=True)

    rows = load_and_merge(root, summary_root)
    abs_rows = make_absolute_summary(rows, summary_root)
    ratio_rows, delta_rows = make_b2_comparisons(abs_rows, summary_root)

    plot_stacked_ratio(ratio_rows, plot_root)
    plot_stacked_delta(delta_rows, plot_root)
    plot_heatmaps(rows, plot_root)

    manifest = plot_root / "PLOT_MANIFEST.txt"
    with manifest.open("w", encoding="utf-8") as fman:
        for p in sorted(plot_root.glob("*.png")):
            fman.write(str(p) + "\n")
    print("wrote", manifest)
    print("n_plots", len(list(plot_root.glob("*.png"))))


if __name__ == "__main__":
    main()
