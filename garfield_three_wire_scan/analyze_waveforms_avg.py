import re
import sys
import numpy as np
import pandas as pd
import uproot

# Usage:
#   python analyze_waveforms_avg.py root_files.txt out_avgwave.csv
#
# For each ROOT file:
#  - reads V from summary tree
#  - reads V_####/Iavg and V_####/Savg histograms
#  - computes peak (max) and area (sum*binwidth) for each

IN_LIST = sys.argv[1]
OUT_CSV = sys.argv[2]

TREE = "summary"
patVdir = re.compile(r"V_(\d{4})")

def h1_stats(h):
    # uproot TH1 -> edges, values
    vals = h.values()
    edges = h.axis().edges()
    # bin widths
    widths = np.diff(edges)
    # peak and area
    peak = float(np.max(vals)) if vals.size else np.nan
    # signed area
    area = float(np.sum(vals * widths)) if vals.size else np.nan
    # absolute area
    area_abs = float(np.sum(np.abs(vals) * widths)) if vals.size else np.nan
    return peak, area, area_abs

rows = []
paths = [ln.strip() for ln in open(IN_LIST) if ln.strip()]

for eos_path in paths:
    url = "root://eosuser.cern.ch//" + eos_path.lstrip("/")
    try:
        with uproot.open(url) as f:
            # voltage from tree
            t = f[TREE]
            V = np.asarray(t["V"].array(library="np"), dtype=float)
            V = V[np.isfinite(V)]
            V_file = float(np.median(V)) if V.size else np.nan

            # find directory like V_0900
            vdirs = [k.split(";")[0] for k in f.keys() if patVdir.match(k.split(";")[0])]
            if not vdirs:
                rows.append({"V": V_file, "file": eos_path, "err": "no_V_dir"})
                continue

            # assume only one voltage dir per file
            vdir = sorted(vdirs)[0]

            # Iavg and Savg histograms live at V_####/Iavg and V_####/Savg
            Iavg = f[f"{vdir}/Iavg"]
            Savg = f[f"{vdir}/Savg"]

            Ipk, Iarea, Iarea_abs = h1_stats(Iavg)
            Spk, Sarea, Sarea_abs = h1_stats(Savg)

            rows.append({
                "V": V_file,
                "file": eos_path,
                "Vdir": vdir,
                "Iavg_peak": Ipk,
                "Iavg_area": Iarea,
                "Iavg_area_abs": Iarea_abs,
                "Savg_peak": Spk,
                "Savg_area": Sarea,
                "Savg_area_abs": Sarea_abs,
                "err": ""
            })
    except Exception as e:
        rows.append({"V": np.nan, "file": eos_path, "err": str(e)})

df = pd.DataFrame(rows).dropna(subset=["V"]).sort_values("V")

# If duplicates per V, take median
out = df.groupby(df["V"].round(6), as_index=False).median(numeric_only=True)
out = out.rename(columns={"V": "V"}).sort_values("V")
out.to_csv(OUT_CSV, index=False)
print("Wrote", OUT_CSV, "rows", len(out))
print(out.head(10).to_string(index=False))
