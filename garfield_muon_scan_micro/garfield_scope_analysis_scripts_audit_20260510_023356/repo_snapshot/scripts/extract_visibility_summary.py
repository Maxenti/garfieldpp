#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import json
import sys
from pathlib import Path
from typing import Any, Dict, Iterable, List, Optional


def get_nested(d: Dict[str, Any], path: Iterable[str], default: Any = None) -> Any:
    cur: Any = d
    for key in path:
        if not isinstance(cur, dict) or key not in cur:
            return default
        cur = cur[key]
    return cur


def parse_repeat_from_run_tag(run_tag: str) -> Optional[int]:
    # Example: air_V1800_rep003
    marker = "_rep"
    if marker not in run_tag:
        return None
    try:
        return int(run_tag.split(marker)[-1])
    except Exception:
        return None


def extract_row(data: Dict[str, Any], json_path: Path) -> Dict[str, Any]:
    config = data.get("config", {})
    geometry = get_nested(config, ["geometry", "name"], "")
    gas = get_nested(config, ["gas", "name"], "")
    run_tag = config.get("run_tag", "")
    run_id = data.get("run_id", "")

    sense_voltage = get_nested(data, ["derived", "sense_wire_voltage_V"], None)
    if sense_voltage is None:
        sense_voltage = get_nested(config, ["geometry", "wires"], [])
        if isinstance(sense_voltage, list):
            sense_values = [
                w.get("voltage_V")
                for w in sense_voltage
                if isinstance(w, dict) and w.get("role") == "sense"
            ]
            sense_voltage = sense_values[0] if sense_values else None

    row = {
        "json_path": str(json_path),
        "run_id": run_id,
        "run_tag": run_tag,
        "repeat": parse_repeat_from_run_tag(run_tag),
        "geometry": geometry,
        "gas": gas,
        "voltage_V": sense_voltage,
        "visible": get_nested(data, ["visibility", "visible"], None),
        "snr": get_nested(data, ["visibility", "snr"], None),
        "peakV_noisy_shaped": get_nested(
            data, ["noisy_shaped_voltage_metrics", "absolute_peak_value"], None
        ),
        "peakV_shaped": get_nested(
            data, ["shaped_voltage_metrics", "absolute_peak_value"], None
        ),
        "peakV_raw": get_nested(
            data, ["raw_voltage_metrics", "absolute_peak_value"], None
        ),
        "effective_gain": get_nested(data, ["avalanche", "effective_gain"], None),
        "primary_electrons": get_nested(
            data, ["ionization", "n_primary_electrons"], None
        ),
        "clusters": get_nested(data, ["ionization", "n_clusters"], None),
        "avalanche_electrons": get_nested(
            data, ["avalanche", "n_avalanche_electrons"], None
        ),
        "avalanche_ions": get_nested(
            data, ["avalanche", "n_avalanche_ions"], None
        ),
        "drifted_primary_electrons": get_nested(
            data, ["avalanche", "n_drifted_primary_electrons"], None
        ),
        "track_length_cm": get_nested(data, ["ionization", "track_length_cm"], None),
        "used_garfield_transport": get_nested(
            data, ["status", "used_garfield_transport"], None
        ),
        "success": get_nested(data, ["status", "success"], None),
        "message": get_nested(data, ["status", "message"], ""),
    }
    return row


def find_json_files(root: Path) -> List[Path]:
    return sorted(p for p in root.rglob("*.json") if p.is_file())


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Extract compact summary rows from garfield_cosmic_scope_scan JSON outputs."
    )
    parser.add_argument(
        "--input-root",
        required=True,
        help="Root directory containing per-run JSON files.",
    )
    parser.add_argument(
        "--csv-out",
        required=True,
        help="Output CSV summary path.",
    )
    parser.add_argument(
        "--jsonl-out",
        default="",
        help="Optional JSONL summary path.",
    )
    args = parser.parse_args()

    input_root = Path(args.input_root).resolve()
    csv_out = Path(args.csv_out).resolve()
    jsonl_out = Path(args.jsonl_out).resolve() if args.jsonl_out else None

    if not input_root.exists():
        print(f"ERROR: input root does not exist: {input_root}", file=sys.stderr)
        return 2

    json_files = find_json_files(input_root)
    if not json_files:
        print(f"ERROR: no JSON files found under {input_root}", file=sys.stderr)
        return 2

    rows: List[Dict[str, Any]] = []
    skipped = 0

    for path in json_files:
        try:
            with path.open("r", encoding="utf-8") as f:
                data = json.load(f)
            rows.append(extract_row(data, path))
        except Exception as e:
            skipped += 1
            print(f"WARNING: failed to parse {path}: {e}", file=sys.stderr)

    if not rows:
        print("ERROR: all JSON files failed to parse.", file=sys.stderr)
        return 2

    csv_out.parent.mkdir(parents=True, exist_ok=True)
    fieldnames = list(rows[0].keys())

    with csv_out.open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=fieldnames)
        writer.writeheader()
        writer.writerows(rows)

    if jsonl_out is not None:
        jsonl_out.parent.mkdir(parents=True, exist_ok=True)
        with jsonl_out.open("w", encoding="utf-8") as f:
            for row in rows:
                f.write(json.dumps(row, sort_keys=True) + "\n")

    print(f"Wrote {len(rows)} rows to CSV: {csv_out}")
    if jsonl_out is not None:
        print(f"Wrote {len(rows)} rows to JSONL: {jsonl_out}")
    if skipped:
        print(f"Skipped {skipped} JSON files that failed to parse.", file=sys.stderr)

    return 0


if __name__ == "__main__":
    raise SystemExit(main())