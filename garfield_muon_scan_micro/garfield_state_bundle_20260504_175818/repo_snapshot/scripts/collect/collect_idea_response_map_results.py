#!/usr/bin/env python3
import argparse
import csv
import json
from pathlib import Path
from typing import Dict, List, Optional

def read_json(path: Path) -> Dict:
    with path.open("r", encoding="utf-8") as f:
        return json.load(f)

def collect_runs(input_root: Path) -> List[Dict]:
    rows: List[Dict] = []

    for meta_path in sorted(input_root.rglob("run_meta.json")):
        run_dir = meta_path.parent
        meta = read_json(meta_path)

        csv_path = run_dir / "response_map.csv"
        jsonl_path = run_dir / "response_map.jsonl"
        trials_path = run_dir / "response_trials.jsonl"

        if not csv_path.exists():
            continue

        with csv_path.open("r", encoding="utf-8", newline="") as f:
            reader = csv.DictReader(f)
            for row in reader:
                merged = dict(row)
                merged["run_dir"] = str(run_dir)
                merged["run_meta_path"] = str(meta_path)
                merged["response_map_csv_path"] = str(csv_path)
                merged["response_map_jsonl_path"] = str(jsonl_path) if jsonl_path.exists() else ""
                merged["response_trials_jsonl_path"] = str(trials_path) if trials_path.exists() else ""

                for k, v in meta.items():
                    merged[f"meta_{k}"] = v

                rows.append(merged)

    return rows

def write_csv(rows: List[Dict], out_csv: Path) -> None:
    if not rows:
      print(f"[warn] no rows found; writing empty file headerless: {out_csv}")
      out_csv.write_text("", encoding="utf-8")
      return

    fieldnames: List[str] = []
    seen = set()
    for row in rows:
        for key in row.keys():
            if key not in seen:
                seen.add(key)
                fieldnames.append(key)

    out_csv.parent.mkdir(parents=True, exist_ok=True)
    with out_csv.open("w", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=fieldnames)
        writer.writeheader()
        writer.writerows(rows)

def write_json(rows: List[Dict], out_json: Path) -> None:
    out_json.parent.mkdir(parents=True, exist_ok=True)
    with out_json.open("w", encoding="utf-8") as f:
        json.dump(rows, f, indent=2)

def main() -> None:
    ap = argparse.ArgumentParser(description="Collect idea_response_map outputs into one table.")
    ap.add_argument("--input-root", required=True, help="Root directory containing idea_response_map run directories.")
    ap.add_argument("--output-csv", required=True, help="Path to merged CSV output.")
    ap.add_argument("--output-json", default="", help="Optional merged JSON output.")
    args = ap.parse_args()

    input_root = Path(args.input_root).resolve()
    out_csv = Path(args.output_csv).resolve()

    rows = collect_runs(input_root)
    write_csv(rows, out_csv)

    if args.output_json:
        write_json(rows, Path(args.output_json).resolve())

    print(f"[done] collected {len(rows)} rows from {input_root}")
    print(f"[done] wrote CSV: {out_csv}")
    if args.output_json:
        print(f"[done] wrote JSON: {Path(args.output_json).resolve()}")

if __name__ == "__main__":
    main()