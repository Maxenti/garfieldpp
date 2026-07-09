import re
import sys
import numpy as np
import pandas as pd
import uproot

# Usage:
#   python analyze_scope_threshold.py root_files.txt out.csv
#
# It will:
#  - open each EOS ROOT file via xrootd
#  - locate a plausible "pulse amplitude" branch in a summary-like TTree
#  - compute percentiles and probabilities above thresholds

IN_LIST = sys.argv[1]
OUT_CSV = sys.argv[2]

# Heuristic candidates for amplitude-like branches (edit after you inspect one.root)
BRANCH_CANDIDATES = [
    "peak_shaped", "shaped_peak", "Vpeak", "vpeak", "peakV", "peak_v",
    "Ipeak", "ipeak", "peakI", "imax", "Imax",
    "S_peak", "Speak", "Smax", "S_avg_peak",
    "Apeak", "amp", "ampl", "amplitude",
]

# Tree candidates
TREE_CANDIDATES = ["summary", "Summary", "t", "tree", "T", "scan", "Scan", "results", "Result"]

# Thresholds in *branch units* (edit later). Put a few placeholders.
THRESHOLDS = [1e-3, 2e-3, 5e-3, 1e-2]  # e.g. volts; adjust once you know units

patV = re.compile(r"_V_(\d+)\.root$")
paths = [ln.strip() for ln in open(IN_LIST) if ln.strip()]

def pick_tree_and_branch(rf: uproot.ReadOnlyDirectory):
    # pick a tree
    trees = [k for k in rf.keys() if rf[k].classname.startswith("TTree")]
    tree_name = None
    for cand in TREE_CANDIDATES:
        for t in trees:
            if t.split(";")[0] == cand:
                tree_name = t.split(";")[0]
                break
        if tree_name:
            break
    if tree_name is None and trees:
        tree_name = trees[0].split(";")[0]

    if tree_name is None:
        return None, None

    t = rf[tree_name]
    branches = set(t.keys())

    # find a branch
    for cand in BRANCH_CANDIDATES:
        if cand in branches:
            return tree_name, cand

    # heuristic: choose any float-like branch with "peak"/"max"/"amp"/"shap" in name
    best = None
    for b in branches:
        bl = b.lower()
        if any(s in bl for s in ("peak", "max", "amp", "ampl", "shap", "shaped", "voltage", "current")):
            best = b
            break
    return tree_name, best

rows = []
picked = None

for eos_path in paths:
    m = patV.search(eos_path)
    if not m:
        continue
    V = int(m.group(1))
    url = "root://eosuser.cern.ch//" + eos_path.lstrip("/")

    try:
        rf = uproot.open(url)
    except Exception as e:
        rows.append({"V": V, "n": 0, "mean": np.nan, "p50": np.nan, "p90": np.nan, "p99": np.nan, "branch": "", "tree": "", "err": f"open:{e}"})
        continue

    try:
        tree_name, branch = pick_tree_and_branch(rf)
        if tree_name is None or branch is None:
            rows.append({"V": V, "n": 0, "mean": np.nan, "p50": np.nan, "p90": np.nan, "p99": np.nan, "branch": branch or "", "tree": tree_name or "", "err": "no_tree_or_branch"})
            continue

        if picked is None:
            picked = (tree_name, branch)

        t = rf[tree_name]
        arr = t[branch].array(library="np")
        arr = np.asarray(arr, dtype=float)
        arr = arr[np.isfinite(arr)]
        n = int(arr.size)
        if n == 0:
            rows.append({"V": V, "n": 0, "mean": np.nan, "p50": np.nan, "p90": np.nan, "p99": np.nan, "branch": branch, "tree": tree_name, "err": ""})
            continue

        row = {
            "V": V,
            "n": n,
            "mean": float(np.mean(arr)),
            "p50": float(np.percentile(arr, 50)),
            "p90": float(np.percentile(arr, 90)),
            "p99": float(np.percentile(arr, 99)),
            "branch": branch,
            "tree": tree_name,
            "err": ""
        }
        for thr in THRESHOLDS:
            row[f"P_gt_{thr:g}"] = float(np.mean(arr > thr))
        rows.append(row)
    except Exception as e:
        rows.append({"V": V, "n": 0, "mean": np.nan, "p50": np.nan, "p90": np.nan, "p99": np.nan, "branch": "", "tree": "", "err": f"read:{e}"})

df = pd.DataFrame(rows).sort_values("V")
df.to_csv(OUT_CSV, index=False)

print("Wrote:", OUT_CSV)
if picked:
    print("First-picked (tree, branch):", picked)
else:
    print("No branch picked; inspect one.root and set TREE/BRANCH explicitly.")
print(df.head(10).to_string(index=False))
