#!/usr/bin/env python3
import argparse
import glob
import os
import re
import subprocess
from collections import defaultdict

# Expected filename pattern from run_one_voltage.sh:
#   <TAG>_V####_N<NEVT>_<DATE>.root
PAT = re.compile(r"^(?P<tag>.+)_V(?P<v>\d+)_N(?P<nevt>\d+)_\d{8}_\d{6}\.root$")

def run(cmd):
    print("[cmd]", " ".join(cmd))
    return subprocess.call(cmd)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--indir", required=True, help="Directory containing per-voltage ROOT outputs")
    ap.add_argument("--outdir", default=None, help="Where to write merged files (default: indir)")
    ap.add_argument("--pattern", default="*.root", help="Glob pattern (default: *.root)")
    ap.add_argument("--by", default="tag", choices=["tag", "tag_nevt"], help="Grouping key")
    ap.add_argument("--analysis", default=None, help="Optional analysis script to run on merged outputs (e.g. scripts/analyze_threewire_root.py)")
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()

    indir = args.indir.rstrip("/")
    outdir = (args.outdir or indir).rstrip("/")
    os.makedirs(outdir, exist_ok=True)

    files = sorted(glob.glob(os.path.join(indir, args.pattern)))
    files = [f for f in files if os.path.isfile(f) and f.lower().endswith(".root")]
    if not files:
        raise SystemExit(f"No ROOT files found in {indir} pattern={args.pattern}")

    groups = defaultdict(list)
    unmatched = []

    for f in files:
        bn = os.path.basename(f)
        m = PAT.match(bn)
        if not m:
            unmatched.append(bn)
            continue
        tag = m.group("tag")
        nevt = m.group("nevt")
        if args.by == "tag":
            key = tag
        else:
            key = f"{tag}_N{nevt}"
        groups[key].append(f)

    if unmatched:
        print("[warn] Skipping files that don't match expected naming:")
        for u in unmatched[:20]:
            print("  ", u)
        if len(unmatched) > 20:
            print(f"  ... ({len(unmatched)-20} more)")

    if not groups:
        raise SystemExit("No files matched expected output naming; cannot merge.")

    merged = []
    for key, flist in sorted(groups.items()):
        out = os.path.join(outdir, f"{key}_merged.root")
        merged.append(out)
        if len(flist) == 1:
            print(f"[merge] Only one file for {key}; copying -> {out}")
            if not args.dry_run:
                run(["cp", "-f", flist[0], out])
            continue

        cmd = ["hadd", "-f", out] + flist
        print(f"[merge] {key}: {len(flist)} files -> {out}")
        if not args.dry_run:
            rc = run(cmd)
            if rc != 0:
                print(f"[error] hadd failed for {key} (rc={rc})")
                continue

        # optional analysis
        if args.analysis and os.path.exists(args.analysis) and not args.dry_run:
            aout = out.replace(".root", "_analysis.root")
            run(["python3", args.analysis, out, "-o", aout])

    print("\n[done] merged outputs:")
    for m in merged:
        print(" ", m)

if __name__ == "__main__":
    main()