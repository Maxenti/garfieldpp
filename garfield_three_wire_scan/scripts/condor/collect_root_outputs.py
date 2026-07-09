# FILE: scripts/condor/collect_root_outputs.py
#!/usr/bin/env python3
import argparse, glob, os, subprocess, sys

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--indir", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--pattern", default="*.root")
    args = ap.parse_args()

    files = sorted(glob.glob(os.path.join(args.indir, args.pattern)))
    if not files:
        print(f"[collect] No files found in {args.indir} matching {args.pattern}", file=sys.stderr)
        return 2

    cmd = ["hadd", "-f", args.out] + files
    print("[collect] running:", " ".join(cmd))
    return subprocess.call(cmd)

if __name__ == "__main__":
    raise SystemExit(main())