#!/usr/bin/env python3

from pathlib import Path
import re
import pandas as pd

log_path = Path("ltspice_4x4x4_error_log.txt")
out_path = Path("ltspice_4x4x4_measurements.csv")

text = log_path.read_text(errors="replace")
lines = text.splitlines()

steps = []
for line in lines:
    m = re.match(
        r"\.step\s+rsignalbleed=([0-9.eE+-]+)\s+cscope=([0-9.eE+-]+)\s+ccouple=([0-9.eE+-]+)",
        line.strip(),
    )
    if m:
        steps.append(
            {
                "step": len(steps) + 1,
                "Rsignalbleed_ohm": float(m.group(1)),
                "Cscope_F": float(m.group(2)),
                "Ccouple_F": float(m.group(3)),
            }
        )

if not steps:
    raise SystemExit("No .step lines found.")

rows = {row["step"]: dict(row) for row in steps}

i = 0
while i < len(lines):
    m = re.match(r"Measurement:\s+(.+)", lines[i].strip())
    if not m:
        i += 1
        continue

    meas_name = m.group(1).strip()
    j = i + 1

    while j < len(lines) and not lines[j].startswith("Measurement:"):
        parts = lines[j].strip().split()
        if parts and parts[0].isdigit():
            step = int(parts[0])
            value = float(parts[1])
            if step in rows:
                rows[step][meas_name] = value
        j += 1

    i = j

df = pd.DataFrame([rows[k] for k in sorted(rows)])

# Convenient engineering units
for col in [
    "Vscope_peak",
    "Vscope_min",
    "Vscope_at_1u",
    "Vscope_at_2u",
    "Vscope_at_5u",
    "Vscope_at_10u",
    "Vsig_peak",
]:
    if col in df.columns:
        df[col + "_mV"] = 1000.0 * df[col]

if "Vscope_peak" in df.columns and "Vscope_at_10u" in df.columns:
    df["tail10_fraction"] = df["Vscope_at_10u"] / df["Vscope_peak"]

if "Vscope_peak" in df.columns and "Vscope_at_5u" in df.columns:
    df["tail5_fraction"] = df["Vscope_at_5u"] / df["Vscope_peak"]

# Simple pass/fail flags
df["visible_gt_5mV"] = df["Vscope_peak"] > 0.005
df["comfortable_gt_20mV"] = df["Vscope_peak"] > 0.020
df["tail10_lt_10mV"] = df["Vscope_at_10u"] < 0.010
df["tail10_lt_20mV"] = df["Vscope_at_10u"] < 0.020
df["scope_peak_lt_1V"] = df["Vscope_peak"] < 1.0

df.to_csv(out_path, index=False)
print(f"Wrote {out_path}")
print(df.to_string(index=False))