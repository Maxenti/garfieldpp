#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import json
from collections import Counter
from pathlib import Path
from typing import Any

import matplotlib.pyplot as plt


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(
        description=(
            "Create baseline response plots from summarize_field_debug_baseline.py "
            "outputs."
        )
    )
    p.add_argument(
        "--summary-json",
        required=True,
        help="Path to baseline_summary.json",
    )
    p.add_argument(
        "--seed-terminal-summary-csv",
        required=True,
        help="Path to seed_terminal_summary.csv",
    )
    p.add_argument(
        "--terminal-wire-counts-csv",
        required=True,
        help="Path to terminal_wire_counts.csv",
    )
    p.add_argument(
        "--output-dir",
        required=True,
        help="Directory where PNG plots will be written.",
    )
    p.add_argument(
        "--title-prefix",
        default="Baseline Garfield response",
        help="Prefix used in plot titles.",
    )
    p.add_argument(
        "--xy-point-size",
        type=float,
        default=18.0,
        help="Marker size for XY scatter plots.",
    )
    p.add_argument(
        "--dpi",
        type=int,
        default=160,
        help="PNG DPI.",
    )
    p.add_argument(
        "--verbose",
        action="store_true",
        help="Print progress.",
    )
    return p.parse_args()


def load_json(path: Path) -> dict[str, Any]:
    with path.open("r", encoding="utf-8") as f:
        return json.load(f)


def load_csv_dicts(path: Path) -> list[dict[str, str]]:
    with path.open("r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f)
        return list(reader)


def safe_float(value: Any, default: float = float("nan")) -> float:
    try:
        return float(value)
    except Exception:
        return default


def ensure_dir(path: Path) -> None:
    path.mkdir(parents=True, exist_ok=True)


def expand_if_too_narrow(vmin: float, vmax: float, min_span: float) -> tuple[float, float]:
    span = vmax - vmin
    if span >= min_span:
        pad = 0.05 * span
        return vmin - pad, vmax + pad
    center = 0.5 * (vmin + vmax)
    half = 0.5 * min_span
    return center - half, center + half


def sorted_wire_labels(rows: list[dict[str, str]]) -> list[str]:
    labels = [str(r.get("terminal_wire", "")) for r in rows]
    counts = Counter(labels)
    return [w for w, _ in sorted(counts.items(), key=lambda kv: (-kv[1], kv[0]))]


def make_color_map(labels: list[str]) -> dict[str, Any]:
    cmap = plt.get_cmap("tab10")
    out: dict[str, Any] = {}
    for i, lab in enumerate(labels):
        out[lab] = cmap(i % 10)
    return out


def save_histogram(
    values: list[float],
    outpath: Path,
    title: str,
    xlabel: str,
    ylabel: str = "Count",
    bins: int = 40,
    dpi: int = 160,
) -> None:
    fig, ax = plt.subplots(figsize=(7.0, 5.0))
    ax.hist(values, bins=bins)
    ax.set_title(title)
    ax.set_xlabel(xlabel)
    ax.set_ylabel(ylabel)
    ax.grid(True, alpha=0.3)
    fig.tight_layout()
    fig.savefig(outpath, dpi=dpi)
    plt.close(fig)


def save_scatter(
    xvals: list[float],
    yvals: list[float],
    outpath: Path,
    title: str,
    xlabel: str,
    ylabel: str,
    colors: list[Any] | None = None,
    s: float = 18.0,
    dpi: int = 160,
) -> None:
    fig, ax = plt.subplots(figsize=(7.0, 5.5))
    ax.scatter(xvals, yvals, c=colors, s=s)
    ax.set_title(title)
    ax.set_xlabel(xlabel)
    ax.set_ylabel(ylabel)
    ax.grid(True, alpha=0.3)
    fig.tight_layout()
    fig.savefig(outpath, dpi=dpi)
    plt.close(fig)


def save_bar_chart(
    labels: list[str],
    values: list[float],
    outpath: Path,
    title: str,
    ylabel: str,
    dpi: int = 160,
) -> None:
    fig, ax = plt.subplots(figsize=(7.0, 5.0))
    ax.bar(labels, values)
    ax.set_title(title)
    ax.set_ylabel(ylabel)
    ax.grid(True, axis="y", alpha=0.3)
    plt.setp(ax.get_xticklabels(), rotation=30, ha="right")
    fig.tight_layout()
    fig.savefig(outpath, dpi=dpi)
    plt.close(fig)


def save_seed_xy_by_wire(
    rows: list[dict[str, str]],
    outpath: Path,
    title: str,
    point_size: float,
    dpi: int,
) -> None:
    wire_labels = sorted_wire_labels(rows)
    color_map = make_color_map(wire_labels)

    fig, ax = plt.subplots(figsize=(7.0, 6.0))
    for wire in wire_labels:
        grp = [r for r in rows if str(r.get("terminal_wire", "")) == wire]
        xs = [safe_float(r.get("x_seed_cm")) for r in grp]
        ys = [safe_float(r.get("y_seed_cm")) for r in grp]
        ax.scatter(xs, ys, s=point_size, label=wire, color=color_map[wire])

    all_x = [safe_float(r.get("x_seed_cm")) for r in rows]
    all_y = [safe_float(r.get("y_seed_cm")) for r in rows]

    xmin, xmax = min(all_x), max(all_x)
    ymin, ymax = min(all_y), max(all_y)

    xmin, xmax = expand_if_too_narrow(xmin, xmax, 0.05)
    ymin, ymax = expand_if_too_narrow(ymin, ymax, 0.01)

    ax.set_xlim(xmin, xmax)
    ax.set_ylim(ymin, ymax)
    ax.set_title(title)
    ax.set_xlabel("Seed x [cm]")
    ax.set_ylabel("Seed y [cm]")
    ax.grid(True, alpha=0.3)
    ax.legend(loc="best", fontsize=8)

    fig.tight_layout()
    fig.savefig(outpath, dpi=dpi)
    plt.close(fig)


def save_seed_xy_by_abs_dz(
    rows: list[dict[str, str]],
    outpath: Path,
    title: str,
    point_size: float,
    dpi: int,
) -> None:
    xs = [safe_float(r.get("x_seed_cm")) for r in rows]
    ys = [safe_float(r.get("y_seed_cm")) for r in rows]
    vals = [safe_float(r.get("abs_delta_z_cm")) * 1.0e4 for r in rows]  # cm -> um

    fig, ax = plt.subplots(figsize=(7.0, 6.0))
    sc = ax.scatter(xs, ys, c=vals, s=point_size)

    xmin, xmax = min(xs), max(xs)
    ymin, ymax = min(ys), max(ys)

    xmin, xmax = expand_if_too_narrow(xmin, xmax, 0.05)
    ymin, ymax = expand_if_too_narrow(ymin, ymax, 0.01)

    ax.set_xlim(xmin, xmax)
    ax.set_ylim(ymin, ymax)
    ax.set_title(title)
    ax.set_xlabel("Seed x [cm]")
    ax.set_ylabel("Seed y [cm]")
    ax.grid(True, alpha=0.3)

    cbar = fig.colorbar(sc, ax=ax)
    cbar.set_label("|Δz| [µm]")

    fig.tight_layout()
    fig.savefig(outpath, dpi=dpi)
    plt.close(fig)


def save_abs_dz_vs_path_length(
    rows: list[dict[str, str]],
    outpath: Path,
    title: str,
    point_size: float,
    dpi: int,
) -> None:
    xs = [safe_float(r.get("path_length_cm")) for r in rows]
    ys = [safe_float(r.get("abs_delta_z_cm")) * 1.0e4 for r in rows]  # cm -> um

    fig, ax = plt.subplots(figsize=(7.0, 5.5))
    ax.scatter(xs, ys, s=point_size)
    ax.set_title(title)
    ax.set_xlabel("Path length [cm]")
    ax.set_ylabel("|Δz| [µm]")
    ax.grid(True, alpha=0.3)
    fig.tight_layout()
    fig.savefig(outpath, dpi=dpi)
    plt.close(fig)


def save_abs_dz_vs_x_seed(
    rows: list[dict[str, str]],
    outpath: Path,
    title: str,
    point_size: float,
    dpi: int,
) -> None:
    xs = [safe_float(r.get("x_seed_cm")) for r in rows]
    ys = [safe_float(r.get("abs_delta_z_cm")) * 1.0e4 for r in rows]  # cm -> um

    fig, ax = plt.subplots(figsize=(7.0, 5.5))
    ax.scatter(xs, ys, s=point_size)
    ax.set_title(title)
    ax.set_xlabel("Seed x [cm]")
    ax.set_ylabel("|Δz| [µm]")
    ax.grid(True, alpha=0.3)
    fig.tight_layout()
    fig.savefig(outpath, dpi=dpi)
    plt.close(fig)


def save_path_length_vs_x_seed(
    rows: list[dict[str, str]],
    outpath: Path,
    title: str,
    point_size: float,
    dpi: int,
) -> None:
    xs = [safe_float(r.get("x_seed_cm")) for r in rows]
    ys = [safe_float(r.get("path_length_cm")) for r in rows]

    fig, ax = plt.subplots(figsize=(7.0, 5.5))
    ax.scatter(xs, ys, s=point_size)
    ax.set_title(title)
    ax.set_xlabel("Seed x [cm]")
    ax.set_ylabel("Path length [cm]")
    ax.grid(True, alpha=0.3)
    fig.tight_layout()
    fig.savefig(outpath, dpi=dpi)
    plt.close(fig)


def save_text_summary(
    summary: dict[str, Any],
    outpath: Path,
    title_prefix: str,
    dpi: int,
) -> None:
    n = summary.get("n_seed_terminal_records", 0)

    dz = summary.get("delta_z_cm", {})
    abs_dz = summary.get("abs_delta_z_cm", {})
    path_stats = summary.get("path_length_cm", {})
    wire_rows = summary.get("terminal_wire_distribution", [])

    lines = [
        f"{title_prefix}",
        "",
        f"N matched seeds: {n}",
        "",
        "Path length [cm]:",
        f"  mean   = {path_stats.get('mean', float('nan')):.6g}",
        f"  rms    = {path_stats.get('rms', float('nan')):.6g}",
        f"  median = {path_stats.get('median', float('nan')):.6g}",
        f"  p90    = {path_stats.get('p90', float('nan')):.6g}",
        f"  p95    = {path_stats.get('p95', float('nan')):.6g}",
        "",
        "Δz [cm]:",
        f"  mean   = {dz.get('mean', float('nan')):.6g}",
        f"  rms    = {dz.get('rms', float('nan')):.6g}",
        f"  median = {dz.get('median', float('nan')):.6g}",
        f"  p90    = {dz.get('p90', float('nan')):.6g}",
        f"  p95    = {dz.get('p95', float('nan')):.6g}",
        "",
        "|Δz| [cm]:",
        f"  mean   = {abs_dz.get('mean', float('nan')):.6g}",
        f"  rms    = {abs_dz.get('rms', float('nan')):.6g}",
        f"  median = {abs_dz.get('median', float('nan')):.6g}",
        f"  p90    = {abs_dz.get('p90', float('nan')):.6g}",
        f"  p95    = {abs_dz.get('p95', float('nan')):.6g}",
        "",
        "Terminal wire distribution:",
    ]

    for row in wire_rows:
        lines.append(
            f"  {row.get('terminal_wire', '')}: "
            f"{row.get('count', 0)} "
            f"({100.0 * safe_float(row.get('fraction', 0.0), 0.0):.2f}%)"
        )

    fig, ax = plt.subplots(figsize=(8.0, 6.0))
    ax.axis("off")
    ax.text(
        0.01,
        0.99,
        "\n".join(lines),
        va="top",
        ha="left",
        family="monospace",
        fontsize=10,
    )
    fig.tight_layout()
    fig.savefig(outpath, dpi=dpi)
    plt.close(fig)


def main() -> int:
    args = parse_args()

    summary_json = Path(args.summary_json).resolve()
    seed_terminal_csv = Path(args.seed_terminal_summary_csv).resolve()
    terminal_wire_csv = Path(args.terminal_wire_counts_csv).resolve()
    outdir = Path(args.output_dir).resolve()
    ensure_dir(outdir)

    if args.verbose:
        print(f"[baseline-plot] loading summary JSON: {summary_json}")
        print(f"[baseline-plot] loading per-seed CSV : {seed_terminal_csv}")
        print(f"[baseline-plot] loading wire CSV     : {terminal_wire_csv}")

    summary = load_json(summary_json)
    seed_rows = load_csv_dicts(seed_terminal_csv)
    wire_rows = load_csv_dicts(terminal_wire_csv)

    if not seed_rows:
        raise RuntimeError("No rows found in seed_terminal_summary.csv")

    delta_z_cm = [safe_float(r.get("delta_z_cm")) for r in seed_rows]
    abs_delta_z_cm = [safe_float(r.get("abs_delta_z_cm")) for r in seed_rows]
    abs_delta_z_um = [x * 1.0e4 for x in abs_delta_z_cm]
    path_length_cm = [safe_float(r.get("path_length_cm")) for r in seed_rows]

    wire_labels = [str(r.get("terminal_wire", "")) for r in wire_rows]
    wire_counts = [safe_float(r.get("count"), 0.0) for r in wire_rows]
    wire_fracs = [100.0 * safe_float(r.get("fraction"), 0.0) for r in wire_rows]

    prefix = args.title_prefix

    save_histogram(
        values=delta_z_cm,
        outpath=outdir / "delta_z_hist.png",
        title=f"{prefix}: Δz distribution",
        xlabel="Δz [cm]",
        bins=40,
        dpi=args.dpi,
    )

    save_histogram(
        values=abs_delta_z_um,
        outpath=outdir / "abs_delta_z_hist.png",
        title=f"{prefix}: |Δz| distribution",
        xlabel="|Δz| [µm]",
        bins=40,
        dpi=args.dpi,
    )

    save_histogram(
        values=path_length_cm,
        outpath=outdir / "path_length_hist.png",
        title=f"{prefix}: path length distribution",
        xlabel="Path length [cm]",
        bins=40,
        dpi=args.dpi,
    )

    save_abs_dz_vs_path_length(
        rows=seed_rows,
        outpath=outdir / "abs_delta_z_vs_path_length.png",
        title=f"{prefix}: |Δz| vs path length",
        point_size=args.xy_point_size,
        dpi=args.dpi,
    )

    save_abs_dz_vs_x_seed(
        rows=seed_rows,
        outpath=outdir / "abs_delta_z_vs_x_seed.png",
        title=f"{prefix}: |Δz| vs seed x",
        point_size=args.xy_point_size,
        dpi=args.dpi,
    )

    save_path_length_vs_x_seed(
        rows=seed_rows,
        outpath=outdir / "path_length_vs_x_seed.png",
        title=f"{prefix}: path length vs seed x",
        point_size=args.xy_point_size,
        dpi=args.dpi,
    )

    save_seed_xy_by_wire(
        rows=seed_rows,
        outpath=outdir / "seed_xy_by_terminal_wire.png",
        title=f"{prefix}: seed XY by terminal wire",
        point_size=args.xy_point_size,
        dpi=args.dpi,
    )

    save_seed_xy_by_abs_dz(
        rows=seed_rows,
        outpath=outdir / "seed_xy_by_abs_delta_z.png",
        title=f"{prefix}: seed XY colored by |Δz|",
        point_size=args.xy_point_size,
        dpi=args.dpi,
    )

    save_bar_chart(
        labels=wire_labels,
        values=wire_counts,
        outpath=outdir / "terminal_wire_counts.png",
        title=f"{prefix}: terminal wire counts",
        ylabel="Count",
        dpi=args.dpi,
    )

    save_bar_chart(
        labels=wire_labels,
        values=wire_fracs,
        outpath=outdir / "terminal_wire_fractions.png",
        title=f"{prefix}: terminal wire fractions",
        ylabel="Fraction [%]",
        dpi=args.dpi,
    )

    save_text_summary(
        summary=summary,
        outpath=outdir / "baseline_summary_panel.png",
        title_prefix=prefix,
        dpi=args.dpi,
    )

    print(f"[baseline-plot] wrote plots to: {outdir}")
    print("[baseline-plot] files:")
    print(f"  {outdir / 'delta_z_hist.png'}")
    print(f"  {outdir / 'abs_delta_z_hist.png'}")
    print(f"  {outdir / 'path_length_hist.png'}")
    print(f"  {outdir / 'abs_delta_z_vs_path_length.png'}")
    print(f"  {outdir / 'abs_delta_z_vs_x_seed.png'}")
    print(f"  {outdir / 'path_length_vs_x_seed.png'}")
    print(f"  {outdir / 'seed_xy_by_terminal_wire.png'}")
    print(f"  {outdir / 'seed_xy_by_abs_delta_z.png'}")
    print(f"  {outdir / 'terminal_wire_counts.png'}")
    print(f"  {outdir / 'terminal_wire_fractions.png'}")
    print(f"  {outdir / 'baseline_summary_panel.png'}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())