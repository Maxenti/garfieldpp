#!/usr/bin/env python3
"""
Post-process Garfield waveform output with a simple first-order wire-response correction
based on measured R/L and estimated C/L.

Recommended Garfield usage:
- Use Garfield waveform CSV output.
- Prefer input column raw_voltage_V for an external wire/readout correction.
- Negative pulses are handled correctly by centering on baseline before correction
  and restoring the baseline afterward.

Wire presets:
- cf25   : 25 um carbon-fiber wire, default R/L = 440 ohm/m = 4.4 ohm/cm
- nicf8p3: 8.3 um Ni-coated carbon-fiber wire, default R/L = 800 ohm/m = 8.0 ohm/cm
"""

from __future__ import annotations

import argparse
import math
from dataclasses import dataclass
from pathlib import Path
from typing import Optional, Tuple

import numpy as np
import pandas as pd


WIRE_PRESETS_OHM_PER_CM = {
    "cf25": 4.4,      # 440 ohm/m
    "nicf8p3": 8.0,   # 800 ohm/m
}

TIME_CANDIDATES = [
    "time_ns",
    "t_ns",
    "time",
    "t",
    "Time_ns",
    "Time",
    "time [ns]",
    "t [ns]",
]

# Prefer Garfield voltage columns for external post-processing.
VOLTAGE_CANDIDATES = [
    "raw_voltage_V",
    "shaped_voltage_V",
    "noisy_shaped_voltage_V",
    "voltage_V",
    "voltage",
    "signal_V",
    "v_V",
    "v",
    "scope_voltage_V",
]

CURRENT_CANDIDATES = [
    "total_current_A",
    "gas_induced_current_A",
    "induced_current_A",
    "current_A",
    "current",
    "signal_A",
    "i_A",
    "i",
    "sensor_current_A",
]


@dataclass
class WaveformData:
    time_ns: np.ndarray
    signal: np.ndarray
    signal_kind: str  # "current" or "voltage"
    time_col: str
    signal_col: str


@dataclass
class CorrectionResult:
    time_ns: np.ndarray
    input_signal: np.ndarray
    corrected_signal: np.ndarray
    baseline_in: float
    baseline_out: float
    polarity: str
    tau_wire_s: float
    attenuation: float
    f_eff_hz: float
    dt_s: float
    peak_in: float
    peak_out: float
    signed_peak_in: float
    signed_peak_out: float
    area_in: float
    area_out: float
    rms_pre: float
    rms_post: float
    snr_in: float
    snr_out: float


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(description="Post-process Garfield waveforms with an RC wire correction.")
    p.add_argument("--input", required=True, help="Input waveform CSV or manifest CSV.")
    p.add_argument("--output-dir", required=True, help="Directory for corrected CSVs and summary CSV.")

    p.add_argument(
        "--wire-type",
        choices=["cf25", "nicf8p3"],
        default="cf25",
        help="Wire preset used to set default R/L. cf25=440 ohm/m, nicf8p3=800 ohm/m.",
    )
    p.add_argument(
        "--r-per-cm",
        type=float,
        default=None,
        help="Measured wire resistance per cm [ohm/cm]. Overrides --wire-type default if provided.",
    )
    p.add_argument(
        "--c-per-cm",
        type=float,
        required=True,
        help="Estimated wire capacitance per cm [F/cm].",
    )

    p.add_argument("--distance-cm", type=float, default=None, help="Propagation distance from hit to readout [cm].")
    p.add_argument("--distance-column", default=None, help="Manifest column giving propagation distance [cm].")
    p.add_argument("--termination-ohm", type=float, default=50.0, help="Readout termination [ohm].")

    p.add_argument(
        "--signal-kind",
        choices=["auto", "current", "voltage"],
        default="voltage",
        help="Default is voltage for Garfield waveform CSV post-processing.",
    )
    p.add_argument(
        "--signal-column",
        default=None,
        help="Explicit waveform column to use, e.g. raw_voltage_V or shaped_voltage_V.",
    )

    p.add_argument(
        "--broadening-factor",
        type=float,
        default=1.0,
        help="Scale factor multiplying tau_wire = factor * R' C' z^2.",
    )
    p.add_argument(
        "--attenuation-factor",
        type=float,
        default=1.0,
        help="Scale factor multiplying the RC-line attenuation exponent.",
    )
    p.add_argument(
        "--noise-window-frac",
        type=float,
        default=0.15,
        help="Fraction of earliest samples used to estimate baseline RMS.",
    )

    p.add_argument("--waveform-root", default=None, help="Optional base directory prepended to relative waveform_csv_path entries.")
    p.add_argument("--manifest-waveform-column", default="waveform_csv_path", help="Waveform path column in manifest mode.")
    p.add_argument("--summary-name", default="wire_response_summary.csv", help="Output summary CSV filename.")
    p.add_argument("--suffix", default="_wirecorr", help="Suffix appended to corrected waveform filenames.")
    return p.parse_args()


def resolved_r_per_cm(args: argparse.Namespace) -> float:
    if args.r_per_cm is not None:
        return float(args.r_per_cm)
    return float(WIRE_PRESETS_OHM_PER_CM[args.wire_type])


def ensure_dir(path: Path) -> None:
    path.mkdir(parents=True, exist_ok=True)


def is_manifest(df: pd.DataFrame, waveform_col: str) -> bool:
    return waveform_col in df.columns


def find_first_matching(columns: list[str], candidates: list[str]) -> Optional[str]:
    lower_map = {c.lower(): c for c in columns}
    for cand in candidates:
        if cand.lower() in lower_map:
            return lower_map[cand.lower()]
    return None


def autodetect_waveform_columns(
    df: pd.DataFrame,
    requested_kind: str,
    requested_column: Optional[str],
) -> Tuple[str, str, str]:
    cols = list(df.columns)
    time_col = find_first_matching(cols, TIME_CANDIDATES)
    if time_col is None:
        raise ValueError(f"Could not auto-detect a time column from: {cols}")

    if requested_column is not None:
        if requested_column not in df.columns:
            raise ValueError(
                f"Requested signal column '{requested_column}' not found. Available columns: {cols}"
            )
        if requested_kind == "current":
            return time_col, requested_column, "current"
        if requested_kind == "voltage":
            return time_col, requested_column, "voltage"
        guessed_kind = "current" if requested_column.lower().endswith("_a") else "voltage"
        return time_col, requested_column, guessed_kind

    if requested_kind == "current":
        signal_col = find_first_matching(cols, CURRENT_CANDIDATES)
        if signal_col is None:
            raise ValueError("Requested current waveform, but no current-like column was found.")
        return time_col, signal_col, "current"

    if requested_kind == "voltage":
        signal_col = find_first_matching(cols, VOLTAGE_CANDIDATES)
        if signal_col is None:
            raise ValueError("Requested voltage waveform, but no voltage-like column was found.")
        return time_col, signal_col, "voltage"

    # auto: prefer voltage first for Garfield postprocess use
    voltage_col = find_first_matching(cols, VOLTAGE_CANDIDATES)
    current_col = find_first_matching(cols, CURRENT_CANDIDATES)

    if voltage_col is not None:
        return time_col, voltage_col, "voltage"
    if current_col is not None:
        return time_col, current_col, "current"

    numeric_cols = [c for c in cols if c != time_col and pd.api.types.is_numeric_dtype(df[c])]
    if len(numeric_cols) == 1:
        return time_col, numeric_cols[0], "voltage"

    raise ValueError(
        "Could not auto-detect a signal column. "
        f"Available columns: {cols}. Consider passing --signal-column."
    )


def load_waveform(csv_path: Path, requested_kind: str, requested_column: Optional[str]) -> WaveformData:
    df = pd.read_csv(csv_path)
    time_col, signal_col, signal_kind = autodetect_waveform_columns(df, requested_kind, requested_column)

    time_ns = pd.to_numeric(df[time_col], errors="coerce").to_numpy(dtype=float)
    signal = pd.to_numeric(df[signal_col], errors="coerce").to_numpy(dtype=float)

    good = np.isfinite(time_ns) & np.isfinite(signal)
    time_ns = time_ns[good]
    signal = signal[good]

    if len(time_ns) < 3:
        raise ValueError(f"Waveform {csv_path} has too few valid points.")

    order = np.argsort(time_ns)
    time_ns = time_ns[order]
    signal = signal[order]

    return WaveformData(
        time_ns=time_ns,
        signal=signal,
        signal_kind=signal_kind,
        time_col=time_col,
        signal_col=signal_col,
    )


def estimate_dt_s(time_ns: np.ndarray) -> float:
    dt_ns = np.diff(time_ns)
    dt_ns = dt_ns[np.isfinite(dt_ns) & (dt_ns > 0)]
    if len(dt_ns) == 0:
        raise ValueError("Could not determine positive time spacing.")
    return float(np.median(dt_ns) * 1e-9)


def estimate_baseline(signal: np.ndarray, frac: float) -> Tuple[float, float]:
    n = max(3, int(round(len(signal) * frac)))
    baseline = signal[:n]
    if len(baseline) < 3:
        baseline = signal
    mean = float(np.mean(baseline))
    rms = float(np.std(baseline))
    return mean, rms


def detect_polarity(centered_signal: np.ndarray) -> str:
    smax = float(np.max(centered_signal))
    smin = float(np.min(centered_signal))
    return "negative" if abs(smin) > abs(smax) else "positive"


def estimate_effective_frequency_hz(time_ns: np.ndarray, signal_centered: np.ndarray, dt_s: float) -> float:
    y = np.abs(signal_centered)
    ymax = float(np.max(y))
    if ymax <= 0:
        return 1.0 / max(dt_s, 1e-18)

    ipeak = int(np.argmax(y))
    y10 = 0.10 * ymax
    y90 = 0.90 * ymax

    i10 = None
    i90 = None
    for i in range(0, ipeak + 1):
        if y[i] >= y10 and i10 is None:
            i10 = i
        if y[i] >= y90 and i90 is None:
            i90 = i
            break

    if i10 is not None and i90 is not None and i90 > i10:
        tr_s = (time_ns[i90] - time_ns[i10]) * 1e-9
        if tr_s > 0:
            return 0.35 / tr_s

    half = 0.50 * ymax
    above = np.where(y >= half)[0]
    if len(above) >= 2:
        fwhm_s = (time_ns[above[-1]] - time_ns[above[0]]) * 1e-9
        if fwhm_s > 0:
            sigma_s = fwhm_s / 2.355
            return 1.0 / (2.0 * math.pi * sigma_s)

    return 1.0 / max(10.0 * dt_s, 1e-18)


def exponential_kernel(dt_s: float, tau_s: float, max_span_tau: float = 8.0) -> np.ndarray:
    if tau_s <= 0:
        return np.array([1.0], dtype=float)
    n = max(3, int(math.ceil(max_span_tau * tau_s / dt_s)))
    t = np.arange(n, dtype=float) * dt_s
    k = np.exp(-t / tau_s)
    s = np.sum(k)
    if s > 0:
        k /= s
    return k


def convolve_preserve_edges(signal: np.ndarray, kernel: np.ndarray) -> np.ndarray:
    if len(signal) == 0:
        return signal.copy()
    if len(kernel) == 1:
        return signal.copy()

    pad = len(kernel) // 2
    padded = np.pad(signal, pad_width=pad, mode="edge")
    out = np.convolve(padded, kernel, mode="valid")
    return out[: len(signal)]


def apply_wire_correction(
    time_ns: np.ndarray,
    signal: np.ndarray,
    signal_kind: str,
    r_per_cm: float,
    c_per_cm: float,
    distance_cm: float,
    termination_ohm: float,
    broadening_factor: float,
    attenuation_factor: float,
    noise_window_frac: float,
) -> CorrectionResult:
    dt_s = estimate_dt_s(time_ns)

    if signal_kind == "current":
        input_signal = signal * termination_ohm
    else:
        input_signal = signal.copy()

    baseline_in, rms_pre = estimate_baseline(input_signal, noise_window_frac)
    centered_in = input_signal - baseline_in
    polarity = detect_polarity(centered_in)

    f_eff_hz = estimate_effective_frequency_hz(time_ns, centered_in, dt_s)

    tau_wire_s = float(max(0.0, broadening_factor * r_per_cm * c_per_cm * (distance_cm ** 2)))
    expo = attenuation_factor * distance_cm * math.sqrt(max(0.0, math.pi * f_eff_hz * r_per_cm * c_per_cm))
    attenuation = float(math.exp(-expo))

    kernel = exponential_kernel(dt_s, tau_wire_s)
    broadened_centered = convolve_preserve_edges(centered_in, kernel)
    corrected_centered = attenuation * broadened_centered
    corrected_signal = corrected_centered + baseline_in

    baseline_out, rms_post = estimate_baseline(corrected_signal, noise_window_frac)

    peak_in = float(np.max(np.abs(centered_in)))
    peak_out = float(np.max(np.abs(corrected_signal - baseline_out)))

    if polarity == "negative":
        signed_peak_in = float(np.min(centered_in))
        signed_peak_out = float(np.min(corrected_signal - baseline_out))
    else:
        signed_peak_in = float(np.max(centered_in))
        signed_peak_out = float(np.max(corrected_signal - baseline_out))

    area_in = float(np.trapz(centered_in, x=time_ns * 1e-9))
    area_out = float(np.trapz(corrected_signal - baseline_out, x=time_ns * 1e-9))

    snr_in = peak_in / rms_pre if rms_pre > 0 else float("inf")
    snr_out = peak_out / rms_post if rms_post > 0 else float("inf")

    return CorrectionResult(
        time_ns=time_ns,
        input_signal=input_signal,
        corrected_signal=corrected_signal,
        baseline_in=baseline_in,
        baseline_out=baseline_out,
        polarity=polarity,
        tau_wire_s=tau_wire_s,
        attenuation=attenuation,
        f_eff_hz=f_eff_hz,
        dt_s=dt_s,
        peak_in=peak_in,
        peak_out=peak_out,
        signed_peak_in=signed_peak_in,
        signed_peak_out=signed_peak_out,
        area_in=area_in,
        area_out=area_out,
        rms_pre=rms_pre,
        rms_post=rms_post,
        snr_in=snr_in,
        snr_out=snr_out,
    )


def resolve_waveform_path(raw_path: str, waveform_root: Optional[str]) -> Path:
    p = Path(raw_path)
    if p.is_absolute() or waveform_root is None:
        return p
    return Path(waveform_root) / p


def corrected_waveform_name(src: Path, suffix: str) -> str:
    return f"{src.stem}{suffix}{src.suffix}"


def save_corrected_csv(out_path: Path, result: CorrectionResult) -> None:
    df = pd.DataFrame(
        {
            "time_ns": result.time_ns,
            "input_signal_V": result.input_signal,
            "corrected_signal_V": result.corrected_signal,
            "input_centered_V": result.input_signal - result.baseline_in,
            "corrected_centered_V": result.corrected_signal - result.baseline_out,
        }
    )
    df.to_csv(out_path, index=False)


def process_single_waveform(args: argparse.Namespace, input_csv: Path, out_dir: Path, r_per_cm: float) -> pd.DataFrame:
    if args.distance_cm is None:
        raise ValueError("Single-waveform mode requires --distance-cm.")

    wf = load_waveform(input_csv, args.signal_kind, args.signal_column)
    result = apply_wire_correction(
        time_ns=wf.time_ns,
        signal=wf.signal,
        signal_kind=wf.signal_kind,
        r_per_cm=r_per_cm,
        c_per_cm=args.c_per_cm,
        distance_cm=args.distance_cm,
        termination_ohm=args.termination_ohm,
        broadening_factor=args.broadening_factor,
        attenuation_factor=args.attenuation_factor,
        noise_window_frac=args.noise_window_frac,
    )

    out_csv = out_dir / corrected_waveform_name(input_csv, args.suffix)
    save_corrected_csv(out_csv, result)

    row = {
        "source_waveform_csv": str(input_csv),
        "corrected_waveform_csv": str(out_csv),
        "wire_type": args.wire_type,
        "signal_kind_detected": wf.signal_kind,
        "time_column": wf.time_col,
        "signal_column": wf.signal_col,
        "distance_cm": args.distance_cm,
        "r_per_cm_ohm": r_per_cm,
        "c_per_cm_F": args.c_per_cm,
        "termination_ohm": args.termination_ohm,
        "polarity": result.polarity,
        "baseline_in_V": result.baseline_in,
        "baseline_out_V": result.baseline_out,
        "f_eff_hz": result.f_eff_hz,
        "tau_wire_s": result.tau_wire_s,
        "attenuation_factor_applied": result.attenuation,
        "peak_in_abs_V": result.peak_in,
        "peak_out_abs_V": result.peak_out,
        "signed_peak_in_V": result.signed_peak_in,
        "signed_peak_out_V": result.signed_peak_out,
        "area_in_Vs": result.area_in,
        "area_out_Vs": result.area_out,
        "rms_pre_V": result.rms_pre,
        "rms_post_V": result.rms_post,
        "snr_in": result.snr_in,
        "snr_out": result.snr_out,
    }
    return pd.DataFrame([row])


def process_manifest(args: argparse.Namespace, manifest_csv: Path, out_dir: Path, r_per_cm: float) -> pd.DataFrame:
    manifest = pd.read_csv(manifest_csv)
    waveform_col = args.manifest_waveform_column
    if waveform_col not in manifest.columns:
        raise ValueError(
            f"Manifest mode requires a '{waveform_col}' column. Found columns: {list(manifest.columns)}"
        )

    rows = []
    for _, row in manifest.iterrows():
        raw_path = row[waveform_col]
        if not isinstance(raw_path, str) or not raw_path.strip():
            continue

        src = resolve_waveform_path(raw_path, args.waveform_root)
        if not src.exists():
            print(f"[warn] Skipping missing waveform: {src}")
            continue

        if args.distance_column is not None:
            if args.distance_column not in manifest.columns:
                raise ValueError(f"Distance column '{args.distance_column}' not found in manifest.")
            distance_cm = float(row[args.distance_column])
        elif args.distance_cm is not None:
            distance_cm = float(args.distance_cm)
        else:
            raise ValueError("Manifest mode requires --distance-cm or --distance-column.")

        try:
            wf = load_waveform(src, args.signal_kind, args.signal_column)
            result = apply_wire_correction(
                time_ns=wf.time_ns,
                signal=wf.signal,
                signal_kind=wf.signal_kind,
                r_per_cm=r_per_cm,
                c_per_cm=args.c_per_cm,
                distance_cm=distance_cm,
                termination_ohm=args.termination_ohm,
                broadening_factor=args.broadening_factor,
                attenuation_factor=args.attenuation_factor,
                noise_window_frac=args.noise_window_frac,
            )

            out_csv = out_dir / corrected_waveform_name(src, args.suffix)
            save_corrected_csv(out_csv, result)

            out_row = dict(row)
            out_row.update(
                {
                    "source_waveform_csv": str(src),
                    "corrected_waveform_csv": str(out_csv),
                    "wire_type": args.wire_type,
                    "signal_kind_detected": wf.signal_kind,
                    "time_column": wf.time_col,
                    "signal_column": wf.signal_col,
                    "distance_cm": distance_cm,
                    "r_per_cm_ohm": r_per_cm,
                    "c_per_cm_F": args.c_per_cm,
                    "termination_ohm": args.termination_ohm,
                    "polarity": result.polarity,
                    "baseline_in_V": result.baseline_in,
                    "baseline_out_V": result.baseline_out,
                    "f_eff_hz": result.f_eff_hz,
                    "tau_wire_s": result.tau_wire_s,
                    "attenuation_factor_applied": result.attenuation,
                    "peak_in_abs_V": result.peak_in,
                    "peak_out_abs_V": result.peak_out,
                    "signed_peak_in_V": result.signed_peak_in,
                    "signed_peak_out_V": result.signed_peak_out,
                    "area_in_Vs": result.area_in,
                    "area_out_Vs": result.area_out,
                    "rms_pre_V": result.rms_pre,
                    "rms_post_V": result.rms_post,
                    "snr_in": result.snr_in,
                    "snr_out": result.snr_out,
                }
            )
            rows.append(out_row)
        except Exception as exc:
            print(f"[warn] Failed on {src}: {exc}")
            continue

    return pd.DataFrame(rows)


def main() -> None:
    args = parse_args()
    r_per_cm = resolved_r_per_cm(args)

    out_dir = Path(args.output_dir)
    ensure_dir(out_dir)

    input_path = Path(args.input)
    if not input_path.exists():
        raise FileNotFoundError(f"Input not found: {input_path}")

    probe = pd.read_csv(input_path, nrows=5)
    if is_manifest(probe, args.manifest_waveform_column):
        summary = process_manifest(args, input_path, out_dir, r_per_cm)
    else:
        summary = process_single_waveform(args, input_path, out_dir, r_per_cm)

    summary_csv = out_dir / args.summary_name
    summary.to_csv(summary_csv, index=False)

    print(f"Wrote summary: {summary_csv}")
    print(f"Processed rows: {len(summary)}")
    print(f"Wire type: {args.wire_type}")
    print(f"R/L used: {r_per_cm} ohm/cm")


if __name__ == "__main__":
    main()