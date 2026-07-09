#!/usr/bin/env python3
# FILE: scripts/plot_sweep.py

from __future__ import annotations

import argparse
import csv
import json
from pathlib import Path
from typing import Any

import matplotlib.pyplot as plt


DEFAULT_METRICS = [
    "electrostatics.wire_surface_field_kV_per_cm",
    "muon_ionization.ion_pairs_created_mean",
    "muon_ionization.created_charge_fC",
    "direct_muon_image_pulse.peak_current_nA",
    "direct_muon_image_pulse.timescale_ps",
    "direct_muon_image_pulse.peak_voltage_into_termination_uV",
    "direct_muon_image_pulse.minimum_scope_bandwidth_GHz",
]


def nested_get(d: dict[str, Any], path: str) -> Any:
    cur: Any = d
    for key in path.split("."):
        cur = cur[key]
    return cur


def load_json_records(root: Path) -> list[dict[str, Any]]:
    records: list[dict[str, Any]] = []
    for path in sorted(root.rglob("*.json")):
        if path.name == "manifest.json":
            continue
        with path.open("r", encoding="utf-8") as f:
            records.append(json.load(f))
    return records


def group_key(record: dict[str, Any]) -> tuple[str, str]:
    return (
        record["inputs"]["wire_name"],
        record["inputs"]["gas_name"],
    )


def sanitize_metric_name(metric: str) -> str:
    return metric.replace(".", "__")


def plot_metric(records: list[dict[str, Any]], metric: str, outdir: Path, per_wire: bool) -> None:
    groups: dict[tuple[str, str], list[dict[str, Any]]] = {}
    for rec in records:
        groups.setdefault(group_key(rec), []).append(rec)

    if per_wire:
        wire_names = sorted({k[0] for k in groups})
        for wire_name in wire_names:
            plt.figure(figsize=(10, 6))
            plotted = False
            for (wname, gname), grecs in sorted(groups.items()):
                if wname != wire_name:
                    continue
                grecs = sorted(grecs, key=lambda r: float(r["inputs"]["wire_voltage_V"]))
                xs = [float(r["inputs"]["wire_voltage_V"]) for r in grecs]
                ys = [nested_get(r, metric) for r in grecs]
                ys = [float("nan") if y is None else float(y) for y in ys]
                plt.plot(xs, ys, marker="o", label=gname)
                plotted = True

            if not plotted:
                plt.close()
                continue

            plt.xlabel("Wire voltage [V]")
            plt.ylabel(metric)
            plt.title(f"{metric} vs voltage | wire={wire_name}")
            plt.grid(True)
            plt.legend()
            outdir.mkdir(parents=True, exist_ok=True)
            outpath = outdir / f"{wire_name}__{sanitize_metric_name(metric)}.png"
            plt.tight_layout()
            plt.savefig(outpath, dpi=150)
            plt.close()
    else:
        plt.figure(figsize=(10, 6))
        for (wname, gname), grecs in sorted(groups.items()):
            grecs = sorted(grecs, key=lambda r: float(r["inputs"]["wire_voltage_V"]))
            xs = [float(r["inputs"]["wire_voltage_V"]) for r in grecs]
            ys = [nested_get(r, metric) for r in grecs]
            ys = [float("nan") if y is None else float(y) for y in ys]
            plt.plot(xs, ys, marker="o", label=f"{wname} | {gname}")

        plt.xlabel("Wire voltage [V]")
        plt.ylabel(metric)
        plt.title(f"{metric} vs voltage")
        plt.grid(True)
        plt.legend(fontsize=8)
        outdir.mkdir(parents=True, exist_ok=True)
        outpath = outdir / f"all__{sanitize_metric_name(metric)}.png"
        plt.tight_layout()
        plt.savefig(outpath, dpi=150)
        plt.close()


def plot_waveform_overlay(input_root: Path, outdir: Path, wire: str, gas: str, voltages: list[int]) -> None:
    plt.figure(figsize=(10, 6))
    plotted = False

    for voltage in voltages:
        path = input_root / wire / gas / f"voltage_{voltage:04d}V_waveform.csv"
        if not path.exists():
            continue

        t_ns: list[float] = []
        i_A: list[float] = []
        with path.open("r", encoding="utf-8") as f:
            reader = csv.DictReader(f)
            for row in reader:
                t_ns.append(float(row["t_ns"]))
                i_A.append(float(row["i_A"]))
        plt.plot(t_ns, i_A, label=f"{voltage} V")
        plotted = True

    if not plotted:
        plt.close()
        return

    plt.xlabel("Time [ns]")
    plt.ylabel("Induced current [A]")
    plt.title(f"Direct muon waveform overlay | wire={wire} | gas={gas}")
    plt.grid(True)
    plt.legend(fontsize=8)
    outdir.mkdir(parents=True, exist_ok=True)
    outpath = outdir / f"waveform_overlay__{wire}__{gas}.png"
    plt.tight_layout()
    plt.savefig(outpath, dpi=150)
    plt.close()


def main() -> None:
    parser = argparse.ArgumentParser(description="Plot Garfield-linked hand-estimate sweep outputs.")
    parser.add_argument("--input-root", type=Path, default=Path("sweep_outputs"))
    parser.add_argument("--plot-outdir", type=Path, default=Path("sweep_plots"))
    parser.add_argument("--metrics", nargs="+", default=DEFAULT_METRICS)
    parser.add_argument("--per-wire", action="store_true")
    parser.add_argument("--plot-waveforms", action="store_true")
    parser.add_argument("--waveform-voltages", nargs="+", type=int, default=[0, 500, 1000, 2000, 3000])
    args = parser.parse_args()

    records = load_json_records(args.input_root)
    if not records:
      raise SystemExit(f"No JSON files found under {args.input_root}")

    for metric in args.metrics:
        plot_metric(records, metric, args.plot_outdir, per_wire=args.per_wire)

    if args.plot_waveforms:
        wires = sorted({r["inputs"]["wire_name"] for r in records})
        gases = sorted({r["inputs"]["gas_name"] for r in records})
        for wire in wires:
            for gas in gases:
                plot_waveform_overlay(
                    args.input_root,
                    args.plot_outdir,
                    wire,
                    gas,
                    args.waveform_voltages,
                )

    print(f"Wrote plots to: {args.plot_outdir}")


if __name__ == "__main__":
    main()