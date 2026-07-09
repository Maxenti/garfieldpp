#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import json
import re
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, Iterable, List, Optional, Sequence, Tuple


BATCH_DIR_RE = re.compile(r"^batch_(\d+)_(\d+)$")


@dataclass(frozen=True)
class BatchDir:
    path: Path
    start_idx: int
    end_idx: int


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Merge field-debug seed replay batch outputs produced under "
            "<output_dir>/seed_batches/batch_<start>_<end>/ ..."
        )
    )
    parser.add_argument(
        "--input-root",
        required=True,
        help=(
            "Replay output root that contains seed_batches/, e.g. "
            "OUT/field_debug/seed_replay_from_catalog_test"
        ),
    )
    parser.add_argument(
        "--output-dir",
        required=True,
        help="Directory where merged outputs should be written.",
    )
    parser.add_argument(
        "--drift-filename",
        default="avalanche_drift_lines.jsonl",
        help="Per-batch drift JSONL filename.",
    )
    parser.add_argument(
        "--collisions-filename",
        default="avalanche_collisions.jsonl",
        help="Per-batch collision JSONL filename.",
    )
    parser.add_argument(
        "--endpoints-filename",
        default="avalanche_endpoints.csv",
        help="Per-batch endpoints CSV filename.",
    )
    parser.add_argument(
        "--merged-drift-filename",
        default="merged_avalanche_drift_lines.jsonl",
        help="Merged drift JSONL output filename.",
    )
    parser.add_argument(
        "--merged-collisions-filename",
        default="merged_avalanche_collisions.jsonl",
        help="Merged collisions JSONL output filename.",
    )
    parser.add_argument(
        "--merged-endpoints-filename",
        default="merged_avalanche_endpoints.csv",
        help="Merged endpoints CSV output filename.",
    )
    parser.add_argument(
        "--skip-drift",
        action="store_true",
        help="Do not merge drift JSONL files.",
    )
    parser.add_argument(
        "--skip-collisions",
        action="store_true",
        help="Do not merge collision JSONL files.",
    )
    parser.add_argument(
        "--skip-endpoints",
        action="store_true",
        help="Do not merge endpoint CSV files.",
    )
    parser.add_argument(
        "--allow-missing-per-batch-files",
        action="store_true",
        help=(
            "If set, a batch directory may omit one or more expected files. "
            "Missing files are skipped instead of raising an error."
        ),
    )
    parser.add_argument(
        "--no-sort-payload-records",
        action="store_true",
        help=(
            "By default, payload rows are sorted by event/seed/sub-index keys "
            "after merge. Use this flag to preserve batch/line order instead."
        ),
    )
    parser.add_argument(
        "--strict-seed-coverage",
        action="store_true",
        help=(
            "Fail if duplicate seed rows are found across merged JSONL inputs."
        ),
    )
    parser.add_argument(
        "--verbose",
        action="store_true",
        help="Print detailed progress.",
    )
    return parser.parse_args()


def discover_batch_dirs(seed_batches_root: Path) -> List[BatchDir]:
    if not seed_batches_root.is_dir():
        raise FileNotFoundError(
            f"Seed batch directory not found: {seed_batches_root}"
        )

    batch_dirs: List[BatchDir] = []
    for child in seed_batches_root.iterdir():
        if not child.is_dir():
            continue
        m = BATCH_DIR_RE.match(child.name)
        if not m:
            continue
        start_idx = int(m.group(1))
        end_idx = int(m.group(2))
        batch_dirs.append(BatchDir(path=child, start_idx=start_idx, end_idx=end_idx))

    batch_dirs.sort(key=lambda b: (b.start_idx, b.end_idx, b.path.name))
    return batch_dirs


def parse_jsonl_line(line: str, path: Path, line_no: int) -> dict:
    try:
        return json.loads(line)
    except json.JSONDecodeError as exc:
        raise ValueError(f"Failed to parse JSON at {path}:{line_no}: {exc}") from exc


def record_type_priority(record_type: str) -> int:
    header_order = {
        "run_header": 0,
        "geometry_header": 1,
        "event_header": 2,
        "seed": 3,
    }
    return header_order.get(record_type, 100)


def json_record_sort_key(record: dict) -> Tuple:
    record_type = record.get("record_type", "")
    base = (
        record_type_priority(record_type),
        str(record.get("run_tag", "")),
        int(record.get("event_idx", -1)) if record.get("event_idx") is not None else -1,
        int(record.get("seed_idx", -1)) if record.get("seed_idx") is not None else -1,
    )

    if record_type == "drift_line_header":
        return base + (
            int(record.get("drift_line_idx", -1)),
            -1,
            -1,
            "",
        )
    if record_type == "drift_line_point":
        return base + (
            int(record.get("drift_line_idx", -1)),
            int(record.get("point_idx", -1)),
            0,
            "",
        )
    if record_type == "electron_header":
        return base + (
            int(record.get("electron_idx", -1)),
            -1,
            -1,
            "",
        )
    if record_type == "electron_point":
        return base + (
            int(record.get("electron_idx", -1)),
            int(record.get("point_idx", -1)),
            0,
            "",
        )

    return base + (-1, -1, -1, "")


def read_jsonl_records(path: Path) -> List[dict]:
    records: List[dict] = []
    with path.open("r", encoding="utf-8") as f:
        for line_no, line in enumerate(f, start=1):
            stripped = line.strip()
            if not stripped:
                continue
            records.append(parse_jsonl_line(stripped, path, line_no))
    return records


def dedupe_header_records(
    records: Sequence[dict],
    strict_seed_coverage: bool = False,
) -> Tuple[List[dict], List[dict]]:
    """
    Returns:
      headers: unique run/geometry/event/seed records
      payload: all non-header records
    """
    seen_run = set()
    seen_geometry = set()
    seen_event = set()
    seen_seed = set()

    headers: List[dict] = []
    payload: List[dict] = []

    for rec in records:
        record_type = rec.get("record_type", "")
        if record_type == "run_header":
            key = (
                rec.get("run_tag"),
                rec.get("geometry_name"),
                rec.get("gas_name"),
                rec.get("sense_voltage_V"),
                rec.get("field_voltage_V"),
            )
            if key not in seen_run:
                seen_run.add(key)
                headers.append(rec)
        elif record_type == "geometry_header":
            key = (
                rec.get("geometry_name"),
                rec.get("run_tag"),
            )
            if key not in seen_geometry:
                seen_geometry.add(key)
                headers.append(rec)
        elif record_type == "event_header":
            key = (
                rec.get("run_tag"),
                rec.get("event_idx"),
            )
            if key not in seen_event:
                seen_event.add(key)
                headers.append(rec)
        elif record_type == "seed":
            key = (
                rec.get("run_tag"),
                rec.get("event_idx"),
                rec.get("seed_idx"),
            )
            if key in seen_seed:
                if strict_seed_coverage:
                    raise ValueError(f"Duplicate seed record encountered: {key}")
            else:
                seen_seed.add(key)
                headers.append(rec)
        else:
            payload.append(rec)

    return headers, payload


def merge_jsonl_files(
    batch_dirs: Sequence[BatchDir],
    filename: str,
    output_path: Path,
    allow_missing_per_batch_files: bool,
    no_sort_payload_records: bool,
    strict_seed_coverage: bool,
    verbose: bool,
) -> None:
    all_records: List[dict] = []

    for batch in batch_dirs:
        in_path = batch.path / filename
        if not in_path.exists():
            if allow_missing_per_batch_files:
                if verbose:
                    print(f"[merge-jsonl] skip missing: {in_path}")
                continue
            raise FileNotFoundError(f"Expected batch file not found: {in_path}")

        if verbose:
            print(f"[merge-jsonl] reading: {in_path}")
        all_records.extend(read_jsonl_records(in_path))

    headers, payload = dedupe_header_records(
        all_records,
        strict_seed_coverage=strict_seed_coverage,
    )

    headers.sort(key=json_record_sort_key)
    if not no_sort_payload_records:
        payload.sort(key=json_record_sort_key)

    output_path.parent.mkdir(parents=True, exist_ok=True)
    with output_path.open("w", encoding="utf-8") as out:
        for rec in headers:
            out.write(json.dumps(rec, separators=(",", ":")))
            out.write("\n")
        for rec in payload:
            out.write(json.dumps(rec, separators=(",", ":")))
            out.write("\n")


def merge_csv_files(
    batch_dirs: Sequence[BatchDir],
    filename: str,
    output_path: Path,
    allow_missing_per_batch_files: bool,
    verbose: bool,
) -> None:
    header: Optional[List[str]] = None
    rows: List[List[str]] = []

    for batch in batch_dirs:
        in_path = batch.path / filename
        if not in_path.exists():
            if allow_missing_per_batch_files:
                if verbose:
                    print(f"[merge-csv] skip missing: {in_path}")
                continue
            raise FileNotFoundError(f"Expected batch file not found: {in_path}")

        if verbose:
            print(f"[merge-csv] reading: {in_path}")

        with in_path.open("r", encoding="utf-8", newline="") as f:
            reader = csv.reader(f)
            try:
                this_header = next(reader)
            except StopIteration:
                continue

            if header is None:
                header = this_header
            elif this_header != header:
                raise ValueError(
                    f"CSV header mismatch in {in_path}\n"
                    f"expected: {header}\n"
                    f"got     : {this_header}"
                )

            for row in reader:
                if row:
                    rows.append(row)

    if header is None:
        raise ValueError(f"No CSV rows found for filename: {filename}")

    output_path.parent.mkdir(parents=True, exist_ok=True)
    with output_path.open("w", encoding="utf-8", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(header)
        writer.writerows(rows)


def main() -> int:
    args = parse_args()

    input_root = Path(args.input_root).resolve()
    output_dir = Path(args.output_dir).resolve()
    seed_batches_root = input_root / "seed_batches"

    batch_dirs = discover_batch_dirs(seed_batches_root)
    if not batch_dirs:
        raise FileNotFoundError(
            f"No batch_<start>_<end> directories found under: {seed_batches_root}"
        )

    if args.verbose:
        print(f"[merge] found {len(batch_dirs)} batch directories under {seed_batches_root}")

    output_dir.mkdir(parents=True, exist_ok=True)

    if not args.skip_drift:
        drift_out = output_dir / args.merged_drift_filename
        merge_jsonl_files(
            batch_dirs=batch_dirs,
            filename=args.drift_filename,
            output_path=drift_out,
            allow_missing_per_batch_files=args.allow_missing_per_batch_files,
            no_sort_payload_records=args.no_sort_payload_records,
            strict_seed_coverage=args.strict_seed_coverage,
            verbose=args.verbose,
        )
        print(f"[merge] wrote drift JSONL: {drift_out}")

    if not args.skip_collisions:
        coll_out = output_dir / args.merged_collisions_filename
        merge_jsonl_files(
            batch_dirs=batch_dirs,
            filename=args.collisions_filename,
            output_path=coll_out,
            allow_missing_per_batch_files=args.allow_missing_per_batch_files,
            no_sort_payload_records=args.no_sort_payload_records,
            strict_seed_coverage=args.strict_seed_coverage,
            verbose=args.verbose,
        )
        print(f"[merge] wrote collisions JSONL: {coll_out}")

    if not args.skip_endpoints:
        end_out = output_dir / args.merged_endpoints_filename
        merge_csv_files(
            batch_dirs=batch_dirs,
            filename=args.endpoints_filename,
            output_path=end_out,
            allow_missing_per_batch_files=args.allow_missing_per_batch_files,
            verbose=args.verbose,
        )
        print(f"[merge] wrote endpoints CSV: {end_out}")

    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except Exception as exc:
        print(f"[merge] ERROR: {exc}", file=sys.stderr)
        raise