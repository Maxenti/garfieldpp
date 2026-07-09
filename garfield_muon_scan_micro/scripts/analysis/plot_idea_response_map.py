#!/usr/bin/env python3
import argparse
from pathlib import Path
from typing import Iterable, List, Optional, Sequence, Tuple

import matplotlib.pyplot as plt
import numpy as np
import pandas as pd


CORE_REQUIRED_COLUMNS = [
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
    "success_fraction",
    "dead_region_fraction",
    "dead_region_flag",
    "mean_drift_time_ns",
    "rms_drift_time_ns",
]


NUMERIC_COLUMNS = [
    "sense_voltage_V",
    "field_voltage_V",
    "magnetic_field_T",
    "track_angle_deg",
    "r_bin",
    "phi_bin",
    "r_center_cm",
    "phi_center_deg",
    "success_fraction",
    "dead_region_fraction",
    "dead_region_flag",
    "mean_drift_time_ns",
    "rms_drift_time_ns",
]


SUMMARY_METRICS = [
    "min_success_fraction",
    "mean_success_fraction",
    "dead_region_bin_fraction",
    "min_mean_drift_time_ns",
    "max_mean_drift_time_ns",
    "median_rms_drift_time_ns",
    "p95_rms_drift_time_ns",
]


def require_columns(df: pd.DataFrame, cols: Sequence[str]) -> None:
    missing = [c for c in cols if c not in df.columns]
    if missing:
        raise RuntimeError(f"Missing required columns: {missing}")


def to_numeric(df: pd.DataFrame, cols: Sequence[str]) -> None:
    for c in cols:
        if c in df.columns:
            df[c] = pd.to_numeric(df[c], errors="coerce")


def choose_subset(
    df: pd.DataFrame,
    geometry: Optional[str],
    gas: Optional[str],
    sense_v: Optional[float],
    field_v: Optional[float],
    bfield: Optional[float],
    track_angle: Optional[float],
) -> pd.DataFrame:
    out = df.copy()
    if geometry is not None:
        out = out[out["geometry_name"] == geometry]
    if gas is not None:
        out = out[out["gas_source"] == gas]
    if sense_v is not None:
        out = out[np.isclose(out["sense_voltage_V"], sense_v)]
    if field_v is not None:
        out = out[np.isclose(out["field_voltage_V"], field_v)]
    if bfield is not None:
        out = out[np.isclose(out["magnetic_field_T"], bfield)]
    if track_angle is not None:
        out = out[np.isclose(out["track_angle_deg"], track_angle)]
    return out


def build_stem(
    geometry: Optional[str],
    gas: Optional[str],
    sense_v: Optional[float],
    field_v: Optional[float],
    bfield: Optional[float],
    track_angle: Optional[float],
) -> str:
    tag_parts: List[str] = []
    for label, value in [
        ("geom", geometry),
        ("gas", gas),
        ("Vs", sense_v),
        ("Vf", field_v),
        ("B", bfield),
        ("ang", track_angle),
    ]:
        if value is not None:
            tag_parts.append(f"{label}_{value}")
    return "__".join(tag_parts) if tag_parts else "all"


def sanitize_filename_part(text: str) -> str:
    out = text.replace("/", "_")
    out = out.replace(" ", "_")
    out = out.replace(",", "_")
    out = out.replace(";", "_")
    out = out.replace("=", "_")
    return out


def make_grid(df: pd.DataFrame, value_col: str) -> Tuple[np.ndarray, np.ndarray, np.ndarray]:
    piv = (
        df.pivot_table(index="r_bin", columns="phi_bin", values=value_col, aggfunc="mean")
        .sort_index()
        .sort_index(axis=1)
    )

    x_centers = (
        df.groupby("phi_bin")["phi_center_deg"]
        .mean()
        .sort_index()
        .to_numpy()
    )
    y_centers = (
        df.groupby("r_bin")["r_center_cm"]
        .mean()
        .sort_index()
        .to_numpy()
    )
    z = piv.to_numpy()
    return x_centers, y_centers, z


def plot_heatmap(
    df: pd.DataFrame,
    value_col: str,
    title: str,
    out_path: Path,
    cmap: str = "viridis",
) -> None:
    x, y, z = make_grid(df, value_col)

    fig, ax = plt.subplots(figsize=(10, 6))
    im = ax.imshow(
        z,
        origin="lower",
        aspect="auto",
        extent=[x.min(), x.max(), y.min(), y.max()],
        interpolation="nearest",
        cmap=cmap,
    )
    ax.set_xlabel("phi_center_deg")
    ax.set_ylabel("r_center_cm")
    ax.set_title(title)
    cbar = fig.colorbar(im, ax=ax)
    cbar.set_label(value_col)
    fig.tight_layout()
    fig.savefig(out_path, dpi=160)
    plt.close(fig)


def summarize_subset(df: pd.DataFrame) -> pd.DataFrame:
    group_cols = [
        "geometry_name",
        "gas_source",
        "sense_voltage_V",
        "field_voltage_V",
        "magnetic_field_T",
        "track_angle_deg",
    ]

    def p95(x: pd.Series) -> float:
        arr = pd.to_numeric(x, errors="coerce").dropna().to_numpy()
        if arr.size == 0:
            return np.nan
        return float(np.percentile(arr, 95))

    summary = (
        df.groupby(group_cols, dropna=False)
        .agg(
            min_success_fraction=("success_fraction", "min"),
            mean_success_fraction=("success_fraction", "mean"),
            dead_region_bin_fraction=("dead_region_flag", "mean"),
            min_mean_drift_time_ns=("mean_drift_time_ns", "min"),
            max_mean_drift_time_ns=("mean_drift_time_ns", "max"),
            median_rms_drift_time_ns=("rms_drift_time_ns", "median"),
            p95_rms_drift_time_ns=("rms_drift_time_ns", p95),
        )
        .reset_index()
    )

    return summary


def write_summary_tables(df: pd.DataFrame, out_dir: Path, stem: str) -> pd.DataFrame:
    summary = summarize_subset(df)
    csv_path = out_dir / f"{stem}__summary_table.csv"
    json_path = out_dir / f"{stem}__summary_table.json"
    summary.to_csv(csv_path, index=False)
    summary.to_json(json_path, orient="records", indent=2)
    return summary


def plot_metric_vs_axis(
    summary_df: pd.DataFrame,
    axis_col: str,
    metric_col: str,
    title: str,
    out_path: Path,
) -> None:
    plot_df = summary_df[[axis_col, metric_col]].copy().dropna()
    if plot_df.empty:
        return

    plot_df = plot_df.sort_values(axis_col)
    x = plot_df[axis_col].to_numpy()
    y = plot_df[metric_col].to_numpy()

    fig, ax = plt.subplots(figsize=(8, 5))
    ax.plot(x, y, marker="o")
    ax.set_xlabel(axis_col)
    ax.set_ylabel(metric_col)
    ax.set_title(title)
    ax.grid(True, alpha=0.3)
    fig.tight_layout()
    fig.savefig(out_path, dpi=160)
    plt.close(fig)


def make_single_curve_group_summary(df: pd.DataFrame) -> pd.DataFrame:
    summary = summarize_subset(df)
    return summary


def plot_axis_comparisons(
    df: pd.DataFrame,
    out_dir: Path,
    stem: str,
) -> None:
    summary = make_single_curve_group_summary(df)

    axis_metric_pairs = [
        ("magnetic_field_T", "mean_success_fraction"),
        ("magnetic_field_T", "dead_region_bin_fraction"),
        ("magnetic_field_T", "median_rms_drift_time_ns"),
        ("track_angle_deg", "mean_success_fraction"),
        ("track_angle_deg", "dead_region_bin_fraction"),
        ("track_angle_deg", "median_rms_drift_time_ns"),
        ("sense_voltage_V", "mean_success_fraction"),
        ("sense_voltage_V", "dead_region_bin_fraction"),
        ("sense_voltage_V", "median_rms_drift_time_ns"),
        ("sense_voltage_V", "min_success_fraction"),
        ("field_voltage_V", "mean_success_fraction"),
        ("field_voltage_V", "dead_region_bin_fraction"),
        ("field_voltage_V", "median_rms_drift_time_ns"),
    ]

    for axis_col, metric_col in axis_metric_pairs:
        if axis_col not in summary.columns or metric_col not in summary.columns:
            continue

        nunique = summary[axis_col].dropna().nunique()
        if nunique <= 1:
            continue

        out_path = out_dir / f"{stem}__compare_{axis_col}__{metric_col}.png"
        title = f"{metric_col} vs {axis_col} ({stem})"
        plot_metric_vs_axis(summary, axis_col, metric_col, title, out_path)


def plot_all_core_heatmaps(df: pd.DataFrame, out_dir: Path, stem: str) -> None:
    plot_heatmap(
        df,
        "success_fraction",
        f"Success fraction ({stem})",
        out_dir / f"{stem}__success_fraction.png",
        cmap="viridis",
    )
    plot_heatmap(
        df,
        "dead_region_fraction",
        f"Dead-region fraction ({stem})",
        out_dir / f"{stem}__dead_region_fraction.png",
        cmap="magma",
    )
    plot_heatmap(
        df,
        "dead_region_flag",
        f"Dead-region flag ({stem})",
        out_dir / f"{stem}__dead_region_flag.png",
        cmap="magma",
    )
    plot_heatmap(
        df,
        "mean_drift_time_ns",
        f"Mean drift time [ns] ({stem})",
        out_dir / f"{stem}__mean_drift_time_ns.png",
        cmap="plasma",
    )
    plot_heatmap(
        df,
        "rms_drift_time_ns",
        f"Drift-time RMS [ns] ({stem})",
        out_dir / f"{stem}__rms_drift_time_ns.png",
        cmap="cividis",
    )


def main() -> None:
    ap = argparse.ArgumentParser(
        description="Plot idea_response_map heatmaps and comparison summaries from merged CSV."
    )
    ap.add_argument("--input-csv", required=True)
    ap.add_argument("--output-dir", required=True)

    ap.add_argument("--geometry", default=None)
    ap.add_argument("--gas", default=None)
    ap.add_argument("--sense-voltage", type=float, default=None)
    ap.add_argument("--field-voltage", type=float, default=None)
    ap.add_argument("--bfield", type=float, default=None)
    ap.add_argument("--track-angle", type=float, default=None)

    args = ap.parse_args()

    out_dir = Path(args.output_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    df = pd.read_csv(args.input_csv)
    require_columns(df, CORE_REQUIRED_COLUMNS)
    to_numeric(df, NUMERIC_COLUMNS)

    sub = choose_subset(
        df,
        geometry=args.geometry,
        gas=args.gas,
        sense_v=args.sense_voltage,
        field_v=args.field_voltage,
        bfield=args.bfield,
        track_angle=args.track_angle,
    )

    if sub.empty:
        raise RuntimeError("No rows left after filtering.")

    stem = sanitize_filename_part(
        build_stem(
            geometry=args.geometry,
            gas=args.gas,
            sense_v=args.sense_voltage,
            field_v=args.field_voltage,
            bfield=args.bfield,
            track_angle=args.track_angle,
        )
    )

    # 1) Core heatmaps
    plot_all_core_heatmaps(sub, out_dir, stem)

    # 2) Summary tables
    write_summary_tables(sub, out_dir, stem)

    # 3) Comparison curves across remaining scan axes
    plot_axis_comparisons(sub, out_dir, stem)

    print(f"[done] wrote plots and summaries under {out_dir}")


if __name__ == "__main__":
    main()