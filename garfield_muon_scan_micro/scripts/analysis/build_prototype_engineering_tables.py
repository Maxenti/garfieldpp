#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import math
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt


def f(x, default=float("nan")):
    try:
        y = float(x)
        return y if math.isfinite(y) else default
    except Exception:
        return default


def read_csv(path: Path):
    with path.open(newline="", encoding="utf-8", errors="replace") as fin:
        return list(csv.DictReader(fin))


def write_csv(path: Path, rows, fields):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="", encoding="utf-8") as fout:
        w = csv.DictWriter(fout, fieldnames=fields)
        w.writeheader()
        w.writerows(rows)
    print("wrote", path)


def nearest_row(rows, target_diameter, voltage):
    candidates = [
        r for r in rows
        if abs(f(r["sense_voltage_V"]) - voltage) < 1e-9
    ]
    if not candidates:
        return None
    return min(candidates, key=lambda r: abs(f(r["diameter_um"]) - target_diameter))


def make_real_wire_proxy_table(diam_rows, out_dir: Path):
    # Prototype-relevant effective diameters.
    # D7.5 is the closest existing scan point to ~7.7--8.3 um thin Ni-coated CF.
    # D25 is the direct proxy for 25 um CF.
    real_cases = [
        {
            "prototype_case": "thin_Ni_coated_CF_proxy",
            "nominal_description": "7.7--8.3 um effective thin Ni-coated CF, represented by nearest scanned D7.5um",
            "target_diameter_um": 8.3,
        },
        {
            "prototype_case": "thick_CF_proxy",
            "nominal_description": "25 um CF, represented by scanned D25um",
            "target_diameter_um": 25.0,
        },
    ]

    voltages = sorted({f(r["sense_voltage_V"]) for r in diam_rows})
    rows = []

    for case in real_cases:
        for v in voltages:
            r = nearest_row(diam_rows, case["target_diameter_um"], v)
            if r is None:
                continue

            rows.append({
                "prototype_case": case["prototype_case"],
                "nominal_description": case["nominal_description"],
                "target_diameter_um": case["target_diameter_um"],
                "scan_diameter_label": r["diameter_label"],
                "scan_diameter_um": f(r["diameter_um"]),
                "sense_voltage_V": f(r["sense_voltage_V"]),
                "visible_fraction": f(r["visible_fraction"]),
                "shaped_peak_median_V": f(r["shaped_peak_median_V"]),
                "snr_median": f(r["snr_median"]),
                "gain_median": f(r["gain_median"]),
                "collected_charge_median_C": f(r["collected_charge_median_C"]),
                "wire_surface_field_median_kV_per_cm": f(r["wire_surface_field_median_kV_per_cm"]),
            })

    fields = [
        "prototype_case",
        "nominal_description",
        "target_diameter_um",
        "scan_diameter_label",
        "scan_diameter_um",
        "sense_voltage_V",
        "visible_fraction",
        "shaped_peak_median_V",
        "snr_median",
        "gain_median",
        "collected_charge_median_C",
        "wire_surface_field_median_kV_per_cm",
    ]

    out = out_dir / "prototype_real_wire_proxy_voltage_table.csv"
    write_csv(out, rows, fields)
    return rows


def make_same_visibility_voltage_table(diam_rows, out_dir: Path):
    # For engineering use: first voltage where a diameter reaches visibility thresholds.
    thresholds = [0.5, 0.8, 0.9, 0.95]
    groups = {}

    for r in diam_rows:
        d = f(r["diameter_um"])
        groups.setdefault(d, []).append(r)

    out_rows = []

    for d, rs in sorted(groups.items()):
        rs = sorted(rs, key=lambda r: f(r["sense_voltage_V"]))
        row = {
            "diameter_um": d,
            "diameter_label": rs[0]["diameter_label"],
        }

        for thr in thresholds:
            key = f"first_voltage_for_visible_fraction_ge_{str(thr).replace('.', 'p')}_V"
            chosen = None
            for r in rs:
                if f(r["visible_fraction"]) >= thr:
                    chosen = r
                    break
            row[key] = f(chosen["sense_voltage_V"]) if chosen else ""

        # Also store values at highest scanned voltage.
        rmax = rs[-1]
        row.update({
            "max_scanned_voltage_V": f(rmax["sense_voltage_V"]),
            "visible_fraction_at_max_voltage": f(rmax["visible_fraction"]),
            "snr_median_at_max_voltage": f(rmax["snr_median"]),
            "shaped_peak_median_at_max_voltage_V": f(rmax["shaped_peak_median_V"]),
            "surface_field_at_max_voltage_kV_per_cm": f(rmax["wire_surface_field_median_kV_per_cm"]),
        })

        out_rows.append(row)

    fields = [
        "diameter_um",
        "diameter_label",
        "first_voltage_for_visible_fraction_ge_0p5_V",
        "first_voltage_for_visible_fraction_ge_0p8_V",
        "first_voltage_for_visible_fraction_ge_0p9_V",
        "first_voltage_for_visible_fraction_ge_0p95_V",
        "max_scanned_voltage_V",
        "visible_fraction_at_max_voltage",
        "snr_median_at_max_voltage",
        "shaped_peak_median_at_max_voltage_V",
        "surface_field_at_max_voltage_kV_per_cm",
    ]

    out = out_dir / "diameter_visibility_threshold_voltage_table.csv"
    write_csv(out, out_rows, fields)
    return out_rows


def make_geometry_engineering_table(geom_rows, out_dir: Path):
    out_rows = []

    for r in sorted(geom_rows, key=lambda x: f(x["sense_voltage_V"])):
        gv = f(r["ground_visible_fraction"])
        sv = f(r["single_visible_fraction"])
        out_rows.append({
            "sense_voltage_V": f(r["sense_voltage_V"]),
            "n_events": f(r["n_events"]),
            "ground_visible_fraction": gv,
            "single_visible_fraction": sv,
            "ground_minus_single_visible_fraction": gv - sv,
            "ground_over_single_visible_fraction": gv / sv if sv else float("nan"),
            "peak_ratio_median_ground_over_single": f(r["peak_ratio_median"]),
            "snr_ratio_median_ground_over_single": f(r["snr_ratio_median"]),
            "gain_ratio_median_ground_over_single": f(r["gain_ratio_median"]),
            "n_ground_peak_better": f(r["n_ground_peak_better"]),
            "n_single_peak_better": f(r["n_single_peak_better"]),
            "ground_peak_better_fraction": f(r["n_ground_peak_better"]) / f(r["n_events"]) if f(r["n_events"]) else float("nan"),
        })

    fields = [
        "sense_voltage_V",
        "n_events",
        "ground_visible_fraction",
        "single_visible_fraction",
        "ground_minus_single_visible_fraction",
        "ground_over_single_visible_fraction",
        "peak_ratio_median_ground_over_single",
        "snr_ratio_median_ground_over_single",
        "gain_ratio_median_ground_over_single",
        "n_ground_peak_better",
        "n_single_peak_better",
        "ground_peak_better_fraction",
    ]

    out = out_dir / "grounded_field_wire_geometry_engineering_table.csv"
    write_csv(out, out_rows, fields)
    return out_rows


def plot_diameter_voltage(diam_rows, out_dir: Path):
    metrics = [
        ("visible_fraction", "Visible fraction"),
        ("snr_median", "Median SNR"),
        ("shaped_peak_median_V", "Median shaped peak [V]"),
        ("gain_median", "Median gain proxy"),
        ("wire_surface_field_median_kV_per_cm", "Surface field [kV/cm]"),
    ]

    diameters = sorted({f(r["diameter_um"]) for r in diam_rows})
    keep_diams = [7.5, 10.0, 20.0, 25.0, 30.0, 50.0]

    for metric, ylabel in metrics:
        plt.figure(figsize=(8, 5.2))

        for d in keep_diams:
            rs = [
                r for r in diam_rows
                if abs(f(r["diameter_um"]) - d) < 1e-9
            ]
            if not rs:
                continue
            rs = sorted(rs, key=lambda r: f(r["sense_voltage_V"]))
            x = [f(r["sense_voltage_V"]) for r in rs]
            y = [f(r[metric]) for r in rs]
            plt.plot(x, y, marker="o", linewidth=1.8, label=f"D{d:g} µm")

        plt.xlabel("sense voltage [V]")
        plt.ylabel(ylabel)
        plt.grid(True, alpha=0.25)
        plt.legend(fontsize=8)
        plt.title(f"Prototype voltage dependence by effective wire diameter: {ylabel}")
        out = out_dir / f"diameter_voltage_{metric}.png"
        plt.tight_layout()
        plt.savefig(out, dpi=220, bbox_inches="tight")
        plt.close()
        print("wrote", out)


def plot_geometry(geom_rows, out_dir: Path):
    rows = sorted(geom_rows, key=lambda r: f(r["sense_voltage_V"]))
    x = [f(r["sense_voltage_V"]) for r in rows]

    plt.figure(figsize=(8, 5.2))
    plt.plot(x, [f(r["ground_visible_fraction"]) for r in rows], marker="o", linewidth=1.8, label="grounded five-wire")
    plt.plot(x, [f(r["single_visible_fraction"]) for r in rows], marker="o", linewidth=1.8, label="single wire")
    plt.xlabel("sense voltage [V]")
    plt.ylabel("visible fraction")
    plt.grid(True, alpha=0.25)
    plt.legend()
    plt.title("Visibility: grounded five-wire geometry vs single-wire geometry")
    out = out_dir / "geometry_visibility_grounded_vs_single.png"
    plt.tight_layout()
    plt.savefig(out, dpi=220, bbox_inches="tight")
    plt.close()
    print("wrote", out)

    plt.figure(figsize=(8, 5.2))
    plt.plot(x, [f(r["peak_ratio_median_ground_over_single"]) for r in rows], marker="o", linewidth=1.8, label="median peak ratio")
    plt.plot(x, [f(r["snr_ratio_median_ground_over_single"]) for r in rows], marker="o", linewidth=1.8, label="median SNR ratio")
    plt.plot(x, [f(r["gain_ratio_median_ground_over_single"]) for r in rows], marker="o", linewidth=1.8, label="median gain ratio")
    plt.axhline(1.0, linestyle="--", linewidth=1.0)
    plt.xlabel("sense voltage [V]")
    plt.ylabel("grounded five-wire / single-wire ratio")
    plt.grid(True, alpha=0.25)
    plt.legend()
    plt.title("Grounded five-wire geometry relative to single-wire geometry")
    out = out_dir / "geometry_ratios_grounded_over_single.png"
    plt.tight_layout()
    plt.savefig(out, dpi=220, bbox_inches="tight")
    plt.close()
    print("wrote", out)


def write_markdown_note(
    out_dir: Path,
    diam_root: Path,
    geom_root: Path,
    proxy_rows,
    threshold_rows,
    geometry_rows,
):
    # Pull compact values for text.
    def case_rows(case):
        return [r for r in proxy_rows if r["prototype_case"] == case]

    thin = case_rows("thin_Ni_coated_CF_proxy")
    thick = case_rows("thick_CF_proxy")

    def row_at(rows, v):
        for r in rows:
            if abs(f(r["sense_voltage_V"]) - v) < 1e-9:
                return r
        return None

    thin_800 = row_at(thin, 800.0)
    thick_800 = row_at(thick, 800.0)
    thin_1200 = row_at(thin, 1200.0)
    thick_1200 = row_at(thick, 1200.0)

    lines = []
    lines.append("# Prototype Garfield++ engineering extraction note")
    lines.append("")
    lines.append("## Inputs")
    lines.append("")
    lines.append("Diameter / voltage scan root:")
    lines.append("")
    lines.append("```text")
    lines.append(str(diam_root))
    lines.append("```")
    lines.append("")
    lines.append("Geometry / grounded-field-wire scan root:")
    lines.append("")
    lines.append("```text")
    lines.append(str(geom_root))
    lines.append("```")
    lines.append("")
    lines.append("## Scope")
    lines.append("")
    lines.append(
        "This note extracts engineering-facing conclusions from existing Garfield++ "
        "scope-model scans. It is intended to support early CF wire chamber prototype "
        "choices: voltage staging by wire diameter, whether grounded field wires are "
        "acceptable in the first prototype geometry, and what remains missing before "
        "a gas-choice recommendation is fully defensible."
    )
    lines.append("")
    lines.append("## Main conclusions")
    lines.append("")
    lines.append("### 1. Voltage should be diameter-dependent")
    lines.append("")
    lines.append(
        "At fixed voltage, smaller effective wire diameter produces larger surface field, "
        "larger gain proxy, larger shaped peak, and larger SNR. Therefore the thin "
        "Ni-coated CF wire and the 25 µm CF wire should not be treated as requiring "
        "the same operating voltage."
    )
    lines.append("")

    if thin_800 and thick_800:
        lines.append("At 800 V in the existing Ar/CO2 85/15 single-wire scan:")
        lines.append("")
        lines.append("| prototype proxy | scanned diameter | visible fraction | median SNR | median shaped peak [V] | surface field [kV/cm] |")
        lines.append("|---|---:|---:|---:|---:|---:|")
        lines.append(
            f"| thin Ni-coated CF proxy | {f(thin_800['scan_diameter_um']):.1f} µm | "
            f"{f(thin_800['visible_fraction']):.3f} | {f(thin_800['snr_median']):.3g} | "
            f"{f(thin_800['shaped_peak_median_V']):.3g} | "
            f"{f(thin_800['wire_surface_field_median_kV_per_cm']):.1f} |"
        )
        lines.append(
            f"| 25 µm CF proxy | {f(thick_800['scan_diameter_um']):.1f} µm | "
            f"{f(thick_800['visible_fraction']):.3f} | {f(thick_800['snr_median']):.3g} | "
            f"{f(thick_800['shaped_peak_median_V']):.3g} | "
            f"{f(thick_800['wire_surface_field_median_kV_per_cm']):.1f} |"
        )
        lines.append("")

    if thin_1200 and thick_1200:
        lines.append("At 1200 V in the same scan:")
        lines.append("")
        lines.append("| prototype proxy | scanned diameter | visible fraction | median SNR | median shaped peak [V] | surface field [kV/cm] |")
        lines.append("|---|---:|---:|---:|---:|---:|")
        lines.append(
            f"| thin Ni-coated CF proxy | {f(thin_1200['scan_diameter_um']):.1f} µm | "
            f"{f(thin_1200['visible_fraction']):.3f} | {f(thin_1200['snr_median']):.3g} | "
            f"{f(thin_1200['shaped_peak_median_V']):.3g} | "
            f"{f(thin_1200['wire_surface_field_median_kV_per_cm']):.1f} |"
        )
        lines.append(
            f"| 25 µm CF proxy | {f(thick_1200['scan_diameter_um']):.1f} µm | "
            f"{f(thick_1200['visible_fraction']):.3f} | {f(thick_1200['snr_median']):.3g} | "
            f"{f(thick_1200['shaped_peak_median_V']):.3g} | "
            f"{f(thick_1200['wire_surface_field_median_kV_per_cm']):.1f} |"
        )
        lines.append("")

    lines.append("Engineering interpretation:")
    lines.append("")
    lines.append(
        "The thin wire should use a more cautious lower-voltage start and smaller HV steps, "
        "because it reaches higher surface field at the same voltage. The 25 µm wire likely "
        "requires higher voltage to reach comparable visibility, but has more surface-field "
        "margin at a given voltage."
    )
    lines.append("")
    lines.append("### 2. Grounded field wires are supported by the existing geometry scan")
    lines.append("")
    lines.append(
        "The grounded five-wire geometry has equal or better visible fraction than the "
        "single-wire geometry at all scanned voltages, and the median peak/SNR ratios are "
        "above unity. This supports using grounded field wires in the first prototype "
        "as an engineering choice, provided the actual bench geometry matches the simulated "
        "layout closely enough."
    )
    lines.append("")
    lines.append("| sense voltage [V] | grounded visible fraction | single-wire visible fraction | median peak ratio ground/single | median SNR ratio ground/single |")
    lines.append("|---:|---:|---:|---:|---:|")
    for r in geometry_rows:
        lines.append(
            f"| {f(r['sense_voltage_V']):.0f} | "
            f"{f(r['ground_visible_fraction']):.3f} | "
            f"{f(r['single_visible_fraction']):.3f} | "
            f"{f(r['peak_ratio_median_ground_over_single']):.3f} | "
            f"{f(r['snr_ratio_median_ground_over_single']):.3f} |"
        )
    lines.append("")
    lines.append("### 3. What remains missing")
    lines.append("")
    lines.append("The existing scans do not yet fully justify the gas choice. The next missing campaign should be a clean gas-mixture scan:")
    lines.append("")
    lines.append("```text")
    lines.append("Ar/CO2 70/30, 75/25, 80/20, 85/15, 90/10")
    lines.append("for thin-wire proxy and 25 µm wire")
    lines.append("with the same visibility / peak / SNR / gain / surface-field outputs")
    lines.append("```")
    lines.append("")
    lines.append("Air should be treated as a negative-control / debug medium, not as a recommended proportional operating gas.")
    lines.append("")
    lines.append("## Output files")
    lines.append("")
    lines.append("```text")
    lines.append("prototype_real_wire_proxy_voltage_table.csv")
    lines.append("diameter_visibility_threshold_voltage_table.csv")
    lines.append("grounded_field_wire_geometry_engineering_table.csv")
    lines.append("diameter_voltage_visible_fraction.png")
    lines.append("diameter_voltage_snr_median.png")
    lines.append("diameter_voltage_shaped_peak_median_V.png")
    lines.append("diameter_voltage_gain_median.png")
    lines.append("diameter_voltage_wire_surface_field_median_kV_per_cm.png")
    lines.append("geometry_visibility_grounded_vs_single.png")
    lines.append("geometry_ratios_grounded_over_single.png")
    lines.append("```")
    lines.append("")

    out = out_dir / "PROTOTYPE_ENGINEERING_EXTRACTION_NOTE.md"
    out.write_text("\n".join(lines), encoding="utf-8")
    print("wrote", out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--diam-root", required=True)
    ap.add_argument("--geom-root", required=True)
    ap.add_argument("--output-root", required=True)
    args = ap.parse_args()

    diam_root = Path(args.diam_root)
    geom_root = Path(args.geom_root)
    out_root = Path(args.output_root)

    tables_dir = out_root / "tables"
    plots_dir = out_root / "plots"
    tables_dir.mkdir(parents=True, exist_ok=True)
    plots_dir.mkdir(parents=True, exist_ok=True)

    diam_agg = diam_root / "summary" / "diameter_scan_aggregate_summary.csv"
    geom_agg = geom_root / "summary" / "voltage_sweep_aggregate_summary.csv"

    diam_rows = read_csv(diam_agg)
    geom_rows = read_csv(geom_agg)

    proxy_rows = make_real_wire_proxy_table(diam_rows, tables_dir)
    threshold_rows = make_same_visibility_voltage_table(diam_rows, tables_dir)
    geometry_rows = make_geometry_engineering_table(geom_rows, tables_dir)

    plot_diameter_voltage(diam_rows, plots_dir)
    plot_geometry(geometry_rows, plots_dir)

    write_markdown_note(
        out_root,
        diam_root,
        geom_root,
        proxy_rows,
        threshold_rows,
        geometry_rows,
    )


if __name__ == "__main__":
    main()
