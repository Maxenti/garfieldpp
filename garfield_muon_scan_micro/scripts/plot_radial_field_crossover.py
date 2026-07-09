#!/usr/bin/env python3
import argparse
import math
import os
from typing import Optional

import pandas as pd
import matplotlib.pyplot as plt


def choose_direction(df: pd.DataFrame, requested: Optional[str]) -> str:
    directions = sorted(df["direction"].dropna().unique().tolist())
    if not directions:
        raise ValueError("No 'direction' values found in CSV.")
    if requested is not None:
        if requested not in directions:
            raise ValueError(
                f"Requested direction '{requested}' not found. Available: {directions}"
            )
        return requested
    return directions[0]


def load_direction(csv_path: str, direction: Optional[str]) -> pd.DataFrame:
    df = pd.read_csv(csv_path)
    required = {"direction", "radius_cm", "field_V_per_cm"}
    missing = required - set(df.columns)
    if missing:
        raise ValueError(f"{csv_path} missing required columns: {sorted(missing)}")

    chosen = choose_direction(df, direction)
    out = df[df["direction"] == chosen].copy()
    out = out.sort_values("radius_cm").reset_index(drop=True)
    return out


def find_crossover_radius(df: pd.DataFrame) -> Optional[float]:
    if len(df) < 2:
        return None

    prev_r = df.loc[0, "radius_cm"]
    prev_d = df.loc[0, "field_diff_V_per_cm"]

    for i in range(1, len(df)):
        r = df.loc[i, "radius_cm"]
        d = df.loc[i, "field_diff_V_per_cm"]

        if prev_d == 0:
            return float(prev_r)
        if d == 0:
            return float(r)

        if (prev_d < 0 and d > 0) or (prev_d > 0 and d < 0):
            # Linear interpolation
            frac = abs(prev_d) / (abs(prev_d) + abs(d))
            return float(prev_r + frac * (r - prev_r))

        prev_r = r
        prev_d = d

    return None


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Overlay 25um vs thin-wire radial field profiles and plot crossover."
    )
    parser.add_argument("--csv-25um", required=True,
                        help="Path to 25um radial_field_profiles.csv")
    parser.add_argument("--csv-thin", required=True,
                        help="Path to thin-wire radial_field_profiles.csv")
    parser.add_argument("--direction", default=None,
                        help="Direction label to use. Default: first direction in file.")
    parser.add_argument("--output-dir", required=True,
                        help="Directory for output plots/CSV")
    parser.add_argument("--label-25um", default="25 um")
    parser.add_argument("--label-thin", default="8.3 um")
    parser.add_argument("--title-prefix", default="Radial field crossover")
    args = parser.parse_args()

    os.makedirs(args.output_dir, exist_ok=True)

    df25 = load_direction(args.csv_25um, args.direction)
    chosen_direction = df25["direction"].iloc[0]
    dfthin = load_direction(args.csv_thin, chosen_direction)

    merged = pd.merge(
        df25[["radius_cm", "field_V_per_cm"]].rename(columns={"field_V_per_cm": "field_25um_V_per_cm"}),
        dfthin[["radius_cm", "field_V_per_cm"]].rename(columns={"field_V_per_cm": "field_thin_V_per_cm"}),
        on="radius_cm",
        how="inner",
    )

    if merged.empty:
        raise ValueError("No overlapping radius grid found between the two CSV files.")

    merged["field_diff_V_per_cm"] = merged["field_25um_V_per_cm"] - merged["field_thin_V_per_cm"]
    merged["field_ratio_25um_over_thin"] = merged["field_25um_V_per_cm"] / merged["field_thin_V_per_cm"]

    crossover_r = find_crossover_radius(merged)

    summary_path = os.path.join(args.output_dir, "radial_field_crossover_summary.csv")
    merged.to_csv(summary_path, index=False)

    # Plot 1: overlay
    plt.figure(figsize=(10, 7))
    plt.plot(merged["radius_cm"], merged["field_25um_V_per_cm"], label=args.label_25um, linewidth=2)
    plt.plot(merged["radius_cm"], merged["field_thin_V_per_cm"], label=args.label_thin, linewidth=2)
    if crossover_r is not None:
        plt.axvline(crossover_r, linestyle="--", linewidth=1.5,
                    label=f"crossover ~ {crossover_r:.6f} cm")
    plt.yscale("log")
    plt.xlabel("Radius from sense-wire center [cm]")
    plt.ylabel("|E| [V/cm]")
    plt.title(f"{args.title_prefix}: field overlay ({chosen_direction})")
    plt.legend()
    plt.grid(True, which="both", alpha=0.3)
    plt.tight_layout()
    plt.savefig(os.path.join(args.output_dir, "radial_field_overlay.png"), dpi=180)
    plt.close()

    # Plot 2: difference
    plt.figure(figsize=(10, 7))
    plt.plot(merged["radius_cm"], merged["field_diff_V_per_cm"], linewidth=2)
    plt.axhline(0.0, linestyle="--", linewidth=1.2)
    if crossover_r is not None:
        plt.axvline(crossover_r, linestyle="--", linewidth=1.5,
                    label=f"crossover ~ {crossover_r:.6f} cm")
        plt.legend()
    plt.xlabel("Radius from sense-wire center [cm]")
    plt.ylabel(r"$E_{25\mu m} - E_{8.3\mu m}$ [V/cm]")
    plt.title(f"{args.title-prefix if False else args.title_prefix}: field difference ({chosen_direction})")
    plt.grid(True, alpha=0.3)
    plt.tight_layout()
    plt.savefig(os.path.join(args.output_dir, "radial_field_difference.png"), dpi=180)
    plt.close()

    # Plot 3: ratio
    plt.figure(figsize=(10, 7))
    plt.plot(merged["radius_cm"], merged["field_ratio_25um_over_thin"], linewidth=2)
    plt.axhline(1.0, linestyle="--", linewidth=1.2)
    if crossover_r is not None:
        plt.axvline(crossover_r, linestyle="--", linewidth=1.5,
                    label=f"crossover ~ {crossover_r:.6f} cm")
        plt.legend()
    plt.xlabel("Radius from sense-wire center [cm]")
    plt.ylabel(r"$E_{25\mu m} / E_{8.3\mu m}$")
    plt.title(f"{args.title_prefix}: field ratio ({chosen_direction})")
    plt.grid(True, alpha=0.3)
    plt.tight_layout()
    plt.savefig(os.path.join(args.output_dir, "radial_field_ratio.png"), dpi=180)
    plt.close()

    # Write a small text summary
    txt_path = os.path.join(args.output_dir, "radial_field_crossover_report.txt")
    with open(txt_path, "w", encoding="utf-8") as f:
        f.write(f"Direction used: {chosen_direction}\n")
        if crossover_r is None:
            f.write("No crossover found over the sampled radius range.\n")
            first_diff = merged['field_diff_V_per_cm'].iloc[0]
            last_diff = merged['field_diff_V_per_cm'].iloc[-1]
            f.write(f"field_diff at min radius = {first_diff:.6f} V/cm\n")
            f.write(f"field_diff at max radius = {last_diff:.6f} V/cm\n")
        else:
            f.write(f"Crossover radius ~ {crossover_r:.9f} cm\n")

    print(f"Wrote crossover outputs to: {args.output_dir}")
    print(f"Direction used: {chosen_direction}")
    if crossover_r is None:
        print("No crossover found over sampled radius range.")
    else:
        print(f"Crossover radius ~ {crossover_r:.9f} cm")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())