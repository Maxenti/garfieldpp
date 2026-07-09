import sys
import numpy as np
import pandas as pd
import uproot

# Usage:
#   python analyze_threewire_summary.py root_files.txt out.csv
#
# Reads TTree "summary" from each ROOT file (via XRootD) and produces:
# - per-voltage percentiles for I_peak_abs_A and Q_induced_C
# - converts I_peak_abs_A to an equivalent scope voltage assuming R_ohm
# - computes P(V_peak > thresholds)

IN_LIST = sys.argv[1]
OUT_CSV = sys.argv[2]

TREE = "summary"
R_OHM = 50.0  # scope termination; change if you use something else

# "Scope-visible" thresholds in Volts
V_THRESHOLDS_V = [1e-3, 2e-3, 5e-3, 1e-2]  # 1,2,5,10 mV

def finite(a):
    a = np.asarray(a, dtype=float)
    return a[np.isfinite(a)]

def pct(x, p):
    return float(np.percentile(x, p)) if x.size else np.nan

rows = []
paths = [ln.strip() for ln in open(IN_LIST) if ln.strip()]

for eos_path in paths:
    url = "root://eosuser.cern.ch//" + eos_path.lstrip("/")
    try:
        with uproot.open(url) as f:
            t = f[TREE]
            V = finite(t["V"].array(library="np"))
            Ipk = finite(t["I_peak_abs_A"].array(library="np"))
            Qind = finite(t["Q_induced_C"].array(library="np"))
            Narr = finite(t["Narrivals"].array(library="np"))
            t0 = finite(t["t_first_arrival_ns"].array(library="np"))
    except Exception as e:
        rows.append({
            "file": eos_path,
            "file_voltage_V": np.nan,
            "n_events": 0,
            "error": f"open/read: {e}",
        })
        continue

    V_file = float(np.median(V)) if V.size else np.nan
    Vpk = Ipk * R_OHM

    row = {
        "file": eos_path,
        "file_voltage_V": V_file,
        "n_events": int(Ipk.size),

        "Ipk_mean_A": float(np.mean(Ipk)) if Ipk.size else np.nan,
        "Ipk_p50_A": pct(Ipk, 50),
        "Ipk_p90_A": pct(Ipk, 90),
        "Ipk_p99_A": pct(Ipk, 99),

        "Vpk_mean_V": float(np.mean(Vpk)) if Vpk.size else np.nan,
        "Vpk_p50_V": pct(Vpk, 50),
        "Vpk_p90_V": pct(Vpk, 90),
        "Vpk_p99_V": pct(Vpk, 99),

        "Qind_mean_C": float(np.mean(Qind)) if Qind.size else np.nan,
        "Qind_p50_C": pct(Qind, 50),
        "Qind_p90_C": pct(Qind, 90),
        "Qind_p99_C": pct(Qind, 99),

        "Narr_mean": float(np.mean(Narr)) if Narr.size else np.nan,
        "t_first_p50_ns": pct(t0, 50),
        "t_first_p90_ns": pct(t0, 90),

        "error": "",
    }

    for thr in V_THRESHOLDS_V:
        row[f"P_Vpk_gt_{thr:g}V"] = float(np.mean(Vpk > thr)) if Vpk.size else np.nan

    rows.append(row)

df = pd.DataFrame(rows)

good = df.dropna(subset=["file_voltage_V"]).copy()
if good.empty:
    df.to_csv(OUT_CSV, index=False)
    print("Wrote:", OUT_CSV, "rows:", len(df))
    print(df.head(10).to_string(index=False))
    sys.exit(0)

# Create a grouping key and keep it OUT of the columns we aggregate.
good["V_key"] = good["file_voltage_V"].round(6)

# Columns to aggregate (exclude identifiers + error fields + V_key itself)
exclude = {"file", "error", "file_voltage_V", "V_key"}
agg_cols = [c for c in good.columns if c not in exclude]

# Median across files for each voltage key
out = good.groupby("V_key", as_index=False)[agg_cols].median(numeric_only=True)

# Sum events across duplicates/retries
nevents = good.groupby("V_key", as_index=False)["n_events"].sum().rename(columns={"n_events": "n_events_sum"})
out = out.merge(nevents, on="V_key", how="left")
out = out.drop(columns=["n_events"]).rename(columns={"n_events_sum": "n_events"})

# Canonical voltage column
out = out.rename(columns={"V_key": "V"}).sort_values("V")

out.to_csv(OUT_CSV, index=False)
print("Wrote:", OUT_CSV, "rows:", len(out))
print(out.head(10).to_string(index=False))
