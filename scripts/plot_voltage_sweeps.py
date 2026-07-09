#!/usr/bin/env python3
# FILE: plot_voltage_sweeps.py

from __future__ import annotations

import argparse
import json
from pathlib import Path
from typing import Any

import matplotlib.pyplot as plt


DEFAULT_METRICS = [
    "direct_muon_image_pulse.peak_current_nA",
    "direct_muon_image_pulse.timescale_ps",
    "direct_muon_image_pulse.peak_voltage_into_termination_uV",
    "direct_muon_image_pulse.minimum_scope_bandwidth_GHz",
    "muon_ionization.created_charge_fC",
    "muon_ionization.ion_pairs_created_mean",
    "muon_ionization.primary_clusters_mean",
    "electrostatics.wire_surface_field_kV_per_cm",
]


def nested_get(d: dict[str, Any], path: str) -> Any:
    value: Any = d
    for key in path.split("."):
        value = value[key]
    return value


def load_json_files(root: Path) -> list[dict[str, Any]]:
    records: list[dict[str, Any]] = []
    for path in sorted(root.rglob("*.json")):
        with path.open("r", encoding="utf-8") as f:
            records.append(json.load(f))
    return records


def make_group_key(record: dict[str, Any]) -> tuple[str, str]:
    return (
        record["inputs"]["wire_name"],
        record["inputs"]["gas_name"],
    )


def sanitize_metric_name(metric: str) -> str:
    return metric.replace(".", "__")


def plot_metric(
    records: list[dict[str, Any]],
    metric: str,
    outdir: Path,
    per_wire: bool,
) -> None:
    groups: dict[tuple[str, str], list[dict[str, Any]]] = {}
    for rec in records:
        key = make_group_key(rec)
        groups.setdefault(key, []).append(rec)

    if per_wire:
        wire_names = sorted({k[0] for k in groups})
        for wire_name in wire_names:
            plt.figure(figsize=(10, 6))
            any_plotted = False
            for (wname, gname), grecs in sorted(groups.items()):
                if wname != wire_name:
                    continue
                grecs_sorted = sorted(grecs, key=lambda r: float(r["inputs"]["wire_voltage_V"]))
                xs = [float(r["inputs"]["wire_voltage_V"]) for r in grecs_sorted]
                ys = [nested_get(r, metric) for r in grecs_sorted]
                ys_num = [float(y) if y is not None else float("nan") for y in ys]
                plt.plot(xs, ys_num, marker="o", label=gname)
                any_plotted = True

            if not any_plotted:
                plt.close()
                continue

            plt.xlabel("Wire voltage [V]")
            plt.ylabel(metric)
            plt.title(f"{metric} vs voltage | wire={wire_name}")
            plt.grid(True)
            plt.legend()
            outpath = outdir / f"{wire_name}__{sanitize_metric_name(metric)}.png"
            outpath.parent.mkdir(parents=True, exist_ok=True)
            plt.tight_layout()
            plt.savefig(outpath, dpi=150)
            plt.close()
    else:
        plt.figure(figsize=(10, 6))
        for (wname, gname), grecs in sorted(groups.items()):
            grecs_sorted = sorted(grecs, key=lambda r: float(r["inputs"]["wire_voltage_V"]))
            xs = [float(r["inputs"]["wire_voltage_V"]) for r in grecs_sorted]
            ys = [nested_get(r, metric) for r in grecs_sorted]
            ys_num = [float(y) if y is not None else float("nan") for y in ys]
            plt.plot(xs, ys_num, marker="o", label=f"{wname} | {gname}")

        plt.xlabel("Wire voltage [V]")
        plt.ylabel(metric)
        plt.title(f"{metric} vs voltage")
        plt.grid(True)
        plt.legend(fontsize=8)
        outpath = outdir / f"all__{sanitize_metric_name(metric)}.png"
        outpath.parent.mkdir(parents=True, exist_ok=True)
        plt.tight_layout()
        plt.savefig(outpath, dpi=150)
        plt.close()


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Plot saved voltage-sweep JSON outputs."
    )
    parser.add_argument("--input-root", type=Path, default=Path("sweep_outputs"))
    parser.add_argument("--plot-outdir", type=Path, default=Path("sweep_plots"))
    parser.add_argument(
        "--metrics",
        nargs="+",
        default=DEFAULT_METRICS,
        help="Dot-path metrics to plot.",
    )
    parser.add_argument(
        "--per-wire",
        action="store_true",
        help="Make one plot per wire, with gas types overlaid.",
    )
    args = parser.parse_args()

    records = load_json_files(args.input_root)
    if not records:
        raise SystemExit(f"No JSON files found under {args.input_root}")

    for metric in args.metrics:
        plot_metric(records, metric, args.plot_outdir, per_wire=args.per_wire)

    print(f"Wrote plots to: {args.plot_outdir}")


if __name__ == "__main__":
    main()