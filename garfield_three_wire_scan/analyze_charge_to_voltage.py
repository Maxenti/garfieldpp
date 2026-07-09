import sys
import numpy as np
import pandas as pd
import uproot

IN_LIST = sys.argv[1]
OUT_CSV = sys.argv[2]

TREE = "summary"
# Try a few plausible effective input capacitances (Farads)
C_LIST = [5e-12, 10e-12, 20e-12]  # 5,10,20 pF

def finite(a):
    a = np.asarray(a, dtype=float)
    return a[np.isfinite(a)]

def pct(x, p):
    return float(np.percentile(x, p)) if x.size else np.nan

rows = []
paths = [ln.strip() for ln in open(IN_LIST) if ln.strip()]

for eos_path in paths:
    url = "root://eosuser.cern.ch//" + eos_path.lstrip("/")
    with uproot.open(url) as f:
        t = f[TREE]
        V = finite(t["V"].array(library="np"))
        Q = finite(t["Q_induced_C"].array(library="np"))
    V_file = float(np.median(V)) if V.size else np.nan
    Qmag = np.abs(Q)

    row = {"V": V_file, "n": int(Qmag.size),
           "Q_p50_C": pct(Qmag,50), "Q_p90_C": pct(Qmag,90), "Q_p99_C": pct(Qmag,99)}

    for C in C_LIST:
        Vq = Qmag / C
        row[f"Vq_p50_C{C:g}"] = pct(Vq,50)
        row[f"Vq_p90_C{C:g}"] = pct(Vq,90)
        row[f"Vq_p99_C{C:g}"] = pct(Vq,99)
    rows.append(row)

df = pd.DataFrame(rows).sort_values("V")
df.to_csv(OUT_CSV, index=False)
print("Wrote", OUT_CSV, "rows", len(df))
print(df.head(10).to_string(index=False))
