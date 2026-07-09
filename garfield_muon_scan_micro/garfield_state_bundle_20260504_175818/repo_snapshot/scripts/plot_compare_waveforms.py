import argparse
from typing import Optional

import pandas as pd
import matplotlib.pyplot as plt


def find_time_col(df: pd.DataFrame) -> str:
    candidates = ["time_ns", "t_ns", "time", "t"]
    for c in candidates:
        if c in df.columns:
            return c
    raise ValueError(f"Could not find a time column. Columns: {list(df.columns)}")


def find_signal_col(df: pd.DataFrame, preferred: Optional[str] = None) -> str:
    if preferred is not None:
        if preferred in df.columns:
            return preferred
        raise ValueError(
            f"Requested signal column '{preferred}' not found. Columns: {list(df.columns)}"
        )

    candidates = [
        "corrected_centered_V",
        "input_centered_V",
        "corrected_signal_V",
        "input_signal_V",
        "raw_voltage_V",
        "shaped_voltage_V",
        "noisy_shaped_voltage_V",
        "voltage_V",
        "scope_voltage_V",
        "corrected_voltage_V",
        "signal_V",
        "current_A",
        "induced_current_A",
        "signal_A",
    ]
    for c in candidates:
        if c in df.columns:
            return c
    raise ValueError(f"Could not find a signal column. Columns: {list(df.columns)}")


def detect_polarity(series: pd.Series) -> str:
    s = pd.to_numeric(series, errors="coerce").dropna()
    if s.empty:
        return "positive"

    smax = s.max()
    smin = s.min()

    if abs(smin) > abs(smax):
        return "negative"
    return "positive"


def transform_signal(series: pd.Series, mode: str, polarity: str) -> pd.Series:
    s = pd.to_numeric(series, errors="coerce")

    if mode == "signed":
        return s

    if mode == "absolute":
        return s.abs()

    if mode == "upright":
        if polarity == "negative":
            return -s
        return s

    raise ValueError(f"Unknown plot mode: {mode}")


def peak_value(series: pd.Series, polarity: str, mode: str) -> float:
    s = pd.to_numeric(series, errors="coerce").dropna()
    if s.empty:
        return float("nan")

    if mode == "signed":
        return float(s.min()) if polarity == "negative" else float(s.max())
    return float(s.abs().max())


def main():
    parser = argparse.ArgumentParser(description="Overlay two waveform CSVs.")
    parser.add_argument("--orig", required=True, help="Original Garfield waveform CSV")
    parser.add_argument("--post", required=True, help="Postprocessed waveform CSV")
    parser.add_argument("--orig-label", default="Original")
    parser.add_argument("--post-label", default="Postprocessed")
    parser.add_argument("--orig-col", default=None, help="Column to plot from original CSV")
    parser.add_argument("--post-col", default=None, help="Column to plot from postprocessed CSV")
    parser.add_argument(
        "--plot-mode",
        choices=["signed", "upright", "absolute"],
        default="upright",
        help=(
            "signed: plot raw signed signal; "
            "upright: automatically flip negative-going pulses upward; "
            "absolute: plot abs(signal)"
        ),
    )
    parser.add_argument(
        "--polarity-mode",
        choices=["auto", "orig", "post", "negative", "positive"],
        default="auto",
        help=(
            "How to determine plotting polarity. "
            "auto detects each waveform separately. "
            "orig/post uses one detected polarity for both curves."
        ),
    )
    parser.add_argument("--title", default="Waveform Comparison")
    parser.add_argument("--out", default="waveform_comparison.png")
    args = parser.parse_args()

    df_orig = pd.read_csv(args.orig)
    df_post = pd.read_csv(args.post)

    t1 = find_time_col(df_orig)
    y1 = find_signal_col(df_orig, args.orig_col)

    t2 = find_time_col(df_post)
    y2 = find_signal_col(df_post, args.post_col)

    orig_series = pd.to_numeric(df_orig[y1], errors="coerce")
    post_series = pd.to_numeric(df_post[y2], errors="coerce")

    orig_polarity = detect_polarity(orig_series)
    post_polarity = detect_polarity(post_series)

    if args.polarity_mode == "auto":
        plot_orig_polarity = orig_polarity
        plot_post_polarity = post_polarity
    elif args.polarity_mode == "orig":
        plot_orig_polarity = orig_polarity
        plot_post_polarity = orig_polarity
    elif args.polarity_mode == "post":
        plot_orig_polarity = post_polarity
        plot_post_polarity = post_polarity
    else:
        plot_orig_polarity = args.polarity_mode
        plot_post_polarity = args.polarity_mode

    orig_plot = transform_signal(orig_series, args.plot_mode, plot_orig_polarity)
    post_plot = transform_signal(post_series, args.plot_mode, plot_post_polarity)

    orig_peak = peak_value(orig_series, orig_polarity, args.plot_mode)
    post_peak = peak_value(post_series, post_polarity, args.plot_mode)

    plt.figure(figsize=(10, 6))
    plt.plot(df_orig[t1], orig_plot, label=f"{args.orig_label} ({y1})")
    plt.plot(df_post[t2], post_plot, label=f"{args.post_label} ({y2})")

    ylabel = "Signal"
    if args.plot_mode == "upright":
        ylabel = "Signal (polarity-normalized)"
    elif args.plot_mode == "absolute":
        ylabel = "|Signal|"

    plt.xlabel("Time [ns]")
    plt.ylabel(ylabel)
    plt.title(args.title)
    plt.legend()
    plt.grid(True)
    plt.tight_layout()
    plt.savefig(args.out, dpi=200)
    plt.show()

    print("Original column:", y1)
    print("Original detected polarity:", orig_polarity)
    print("Original plotted peak:", orig_peak)
    print("Post column:", y2)
    print("Post detected polarity:", post_polarity)
    print("Post plotted peak:", post_peak)


if __name__ == "__main__":
    main()