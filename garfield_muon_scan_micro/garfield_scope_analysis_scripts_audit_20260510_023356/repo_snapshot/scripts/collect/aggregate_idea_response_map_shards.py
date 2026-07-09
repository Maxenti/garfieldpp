#!/usr/bin/env python3
"""
DOC:
Summary:
  Aggregate statistically sharded idea_response_map CSV outputs into one
  response-map row per physical bin.

Status:
  authoritative

Usage:
  python3 scripts/collect/aggregate_idea_response_map_shards.py \\
    --input-csv merged_response_map_shards.csv \\
    --output-csv merged_response_map_aggregated.csv \\
    --output-json merged_response_map_aggregated_summary.json

Examples:
  # Standard sharded workflow:
  python3 "$REPO/scripts/collect/collect_idea_response_map_results.py" \\
    --input-root "$OUTROOT" \\
    --output-csv "$COLLECTED/merged_response_map_shards.csv" \\
    --output-json "$COLLECTED/merged_response_map_shards.json"

  python3 "$REPO/scripts/collect/aggregate_idea_response_map_shards.py" \\
    --input-csv "$COLLECTED/merged_response_map_shards.csv" \\
    --output-csv "$COLLECTED/merged_response_map_aggregated.csv" \\
    --output-json "$COLLECTED/merged_response_map_aggregated_summary.json" \\
    --dead-region-success-threshold 0.50

  python3 "$REPO/scripts/analysis/plot_idea_response_map.py" \\
    --input-csv "$COLLECTED/merged_response_map_aggregated.csv" \\
    --output-dir "$COLLECTED/plots_aggregated" \\
    --geometry idea_single_cell_25um_carbon_sense \\
    --gas arco2_85_15 \\
    --sense-voltage 1000 \\
    --field-voltage=-300 \\
    --bfield 0 \\
    --track-angle 0

Inputs:
  - A CSV created by collect_idea_response_map_results.py from multiple
    shard jobs.
  - Input rows may contain duplicate physical bins with different shard/run
    provenance.

Outputs:
  - Aggregated CSV with one row per physical response-map bin.
  - JSON summary containing row counts, aggregation checks, shard statistics,
    and warnings.

Collections:
  Input columns expected from idea_response_map response_map.csv:
    geometry_name, gas_source, sense_voltage_V, field_voltage_V,
    magnetic_field_T, track_angle_deg, r_bin, phi_bin, r_center_cm,
    phi_center_deg, x_center_cm, y_center_cm, side_label, n_trials,
    n_launched, n_success, success_fraction, dead_region_fraction,
    dead_region_flag, mean_drift_time_ns, rms_drift_time_ns,
    mean_endpoint_x_cm, mean_endpoint_y_cm, mean_endpoint_r_to_sense_cm,
    n_status_nonzero

Connects-To:
  Upstream:
    scripts/condor/submit_idea_response_map_family.sh
    scripts/condor/submit_idea_response_map_grid.sh
    scripts/collect/collect_idea_response_map_results.py

  Downstream:
    scripts/analysis/plot_idea_response_map.py

Arguments:
  --input-csv PATH
    Concatenated shard CSV.

  --output-csv PATH
    Aggregated CSV.

  --output-json PATH
    JSON summary/check report.

  --dead-region-success-threshold X
    Threshold used to recompute dead_region_flag from aggregated
    success_fraction. Default: 0.50.

  --key-columns CSV
    Optional override for physical-bin grouping columns.

  --keep-provenance-columns
    Preserve representative provenance-like columns if present. By default,
    unstable per-shard provenance columns are omitted from output.

  --strict
    Fail on suspicious input conditions instead of warning where possible.

Tags:
  idea_response_map, collector, aggregation, sharding, condor, Garfield
DOC_END
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import sys
from collections import Counter, defaultdict
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Dict, Iterable, List, Mapping, MutableMapping, Optional, Sequence, Tuple


DEFAULT_KEY_COLUMNS = [
    "geometry_name",
    "gas_source",
    "sense_voltage_V",
    "field_voltage_V",
    "magnetic_field_T",
    "track_angle_deg",
    "r_bin",
    "phi_bin",
    "r_center_cm",
    "phi_center_deg",
    "x_center_cm",
    "y_center_cm",
    "side_label",
]

COUNT_COLUMNS = [
    "n_trials",
    "n_launched",
    "n_success",
    "n_status_nonzero",
]

FRACTION_COLUMNS = [
    "success_fraction",
    "dead_region_fraction",
    "dead_region_flag",
]

SUCCESS_WEIGHTED_MEAN_COLUMNS = [
    "mean_drift_time_ns",
    "mean_endpoint_x_cm",
    "mean_endpoint_y_cm",
    "mean_endpoint_r_to_sense_cm",
]

# RMS columns are combined through second moments:
# E[x^2] = rms^2 + mean^2.
# The paired mean column must describe the same underlying quantity.
RMS_MEAN_PAIRS = {
    "rms_drift_time_ns": "mean_drift_time_ns",
}

# Per-shard/provenance columns are usually unstable under aggregation.
# They are intentionally not part of the default output unless requested.
PROVENANCE_LIKE_COLUMNS = {
    "run_dir",
    "response_map_path",
    "run_meta_path",
    "source_file",
    "input_file",
    "output_root",
    "run_tag",
    "scan_name",
    "description",
}


@dataclass
class WeightedAccumulator:
    """Weighted accumulator for a mean quantity."""

    weight_sum: float = 0.0
    weighted_sum: float = 0.0
    finite_count: int = 0
    skipped_count: int = 0

    def add(self, value: Optional[float], weight: float) -> None:
        if value is None or not math.isfinite(value) or weight <= 0:
            self.skipped_count += 1
            return
        self.weight_sum += weight
        self.weighted_sum += weight * value
        self.finite_count += 1

    def mean(self) -> Optional[float]:
        if self.weight_sum <= 0:
            return None
        return self.weighted_sum / self.weight_sum


@dataclass
class RMSAccumulator:
    """Accumulator for combining shard RMS values using first/second moments."""

    weight_sum: float = 0.0
    weighted_sum_x: float = 0.0
    weighted_sum_x2: float = 0.0
    finite_count: int = 0
    skipped_count: int = 0

    def add(self, mean_value: Optional[float], rms_value: Optional[float], weight: float) -> None:
        if (
            mean_value is None
            or rms_value is None
            or not math.isfinite(mean_value)
            or not math.isfinite(rms_value)
            or weight <= 0
        ):
            self.skipped_count += 1
            return

        # Defensively clamp tiny negative RMS values from formatting/noise.
        if rms_value < 0 and abs(rms_value) < 1.0e-12:
            rms_value = 0.0
        if rms_value < 0:
            self.skipped_count += 1
            return

        self.weight_sum += weight
        self.weighted_sum_x += weight * mean_value
        self.weighted_sum_x2 += weight * (rms_value * rms_value + mean_value * mean_value)
        self.finite_count += 1

    def mean_and_rms(self) -> Tuple[Optional[float], Optional[float]]:
        if self.weight_sum <= 0:
            return None, None
        mean = self.weighted_sum_x / self.weight_sum
        second = self.weighted_sum_x2 / self.weight_sum
        variance = second - mean * mean
        if variance < 0 and abs(variance) < 1.0e-9:
            variance = 0.0
        if variance < 0:
            # Numerical or input inconsistency. Do not emit imaginary RMS.
            return mean, None
        return mean, math.sqrt(variance)


@dataclass
class GroupAccumulator:
    """All aggregation state for one physical map bin."""

    key_values: Dict[str, str]
    representative: Dict[str, str]
    rows: int = 0
    counts: Counter = field(default_factory=Counter)
    mean_acc: Dict[str, WeightedAccumulator] = field(default_factory=dict)
    rms_acc: Dict[str, RMSAccumulator] = field(default_factory=dict)
    shard_ids: set = field(default_factory=set)
    run_tags: set = field(default_factory=set)
    warnings: List[str] = field(default_factory=list)

    def __post_init__(self) -> None:
        for col in SUCCESS_WEIGHTED_MEAN_COLUMNS:
            self.mean_acc[col] = WeightedAccumulator()
        for rms_col in RMS_MEAN_PAIRS:
            self.rms_acc[rms_col] = RMSAccumulator()


def parse_args(argv: Optional[Sequence[str]] = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Aggregate duplicate physical bins from sharded idea_response_map CSV outputs. "
            "Use this after collect_idea_response_map_results.py and before plotting."
        )
    )
    parser.add_argument(
        "--input-csv",
        required=True,
        help="Concatenated shard CSV from collect_idea_response_map_results.py.",
    )
    parser.add_argument(
        "--output-csv",
        required=True,
        help="Aggregated one-row-per-physical-bin CSV.",
    )
    parser.add_argument(
        "--output-json",
        default="",
        help="Optional JSON summary/check report. Recommended.",
    )
    parser.add_argument(
        "--dead-region-success-threshold",
        type=float,
        default=0.50,
        help="Threshold for aggregated dead_region_flag. Default: 0.50.",
    )
    parser.add_argument(
        "--key-columns",
        default=",".join(DEFAULT_KEY_COLUMNS),
        help=(
            "Comma-separated physical-bin key columns. Default is tuned for current "
            "idea_response_map output schema."
        ),
    )
    parser.add_argument(
        "--keep-provenance-columns",
        action="store_true",
        help=(
            "Keep representative provenance-like columns in the output. By default, "
            "per-shard provenance columns are omitted because they are not unique after aggregation."
        ),
    )
    parser.add_argument(
        "--strict",
        action="store_true",
        help="Treat suspicious input conditions as fatal errors instead of warnings when possible.",
    )
    parser.add_argument(
        "--float-format",
        default=".12g",
        help="Python format specifier for floating output values. Default: .12g.",
    )
    parser.add_argument(
        "--verbose",
        action="store_true",
        help="Print additional aggregation diagnostics.",
    )
    return parser.parse_args(argv)


def read_csv_rows(path: Path) -> Tuple[List[str], List[Dict[str, str]]]:
    if not path.exists():
        raise FileNotFoundError(f"Input CSV not found: {path}")
    if not path.is_file():
        raise FileNotFoundError(f"Input CSV is not a regular file: {path}")

    with path.open("r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f)
        if reader.fieldnames is None:
            raise ValueError(f"Input CSV has no header: {path}")
        rows = list(reader)

    return list(reader.fieldnames), rows


def parse_key_columns(text: str) -> List[str]:
    cols = [x.strip() for x in text.split(",") if x.strip()]
    if not cols:
        raise ValueError("--key-columns must contain at least one column")
    return cols


def finite_float(value: Any) -> Optional[float]:
    if value is None:
        return None
    text = str(value).strip()
    if text == "":
        return None
    lowered = text.lower()
    if lowered in {"nan", "+nan", "-nan", "inf", "+inf", "-inf", "none", "null"}:
        return None
    try:
        out = float(text)
    except Exception:
        return None
    if not math.isfinite(out):
        return None
    return out


def int_from_value(value: Any, default: int = 0) -> int:
    x = finite_float(value)
    if x is None:
        return default
    return int(round(x))


def format_float(value: Optional[float], fmt: str) -> str:
    if value is None or not math.isfinite(value):
        return "nan"
    return format(value, fmt)


def normalize_key_value(value: str) -> str:
    """Normalize key values enough to avoid 1000 vs 1000.0 mismatches.

    We keep strings as strings for exact categorical values, but convert numeric-looking
    values to a stable high-precision representation.
    """

    text = "" if value is None else str(value).strip()
    if text == "":
        return text

    x = finite_float(text)
    if x is None:
        return text

    # Integer-like values should remain compact; this helps r_bin/phi_bin.
    if abs(x - round(x)) < 1.0e-12:
        return str(int(round(x)))

    return format(x, ".12g")


def make_key(row: Mapping[str, str], key_columns: Sequence[str]) -> Tuple[str, ...]:
    return tuple(normalize_key_value(row.get(col, "")) for col in key_columns)


def infer_shard_id(row: Mapping[str, str]) -> Optional[str]:
    for col in ["shard_index", "trial_shard", "shard", "SHARD_INDEX"]:
        if col in row and str(row[col]).strip() != "":
            return str(row[col]).strip()

    run_tag = row.get("run_tag", "") or row.get("run_dir", "")
    marker = "__shard"
    if marker in run_tag:
        suffix = run_tag.split(marker, 1)[1]
        shard = []
        for ch in suffix:
            if ch.isdigit():
                shard.append(ch)
            else:
                break
        if shard:
            return "".join(shard)

    return None


def choose_output_columns(
    input_columns: Sequence[str],
    key_columns: Sequence[str],
    keep_provenance_columns: bool,
) -> List[str]:
    """Choose stable output columns compatible with plot_idea_response_map.py."""

    output: List[str] = []

    def add(col: str) -> None:
        if col in input_columns and col not in output:
            output.append(col)

    for col in key_columns:
        add(col)

    # Preserve common non-key but stable descriptors if present.
    for col in [
        "gas_name",
        "gas_file",
        "geometry_family",
        "gas_family",
        "track_angle_family",
    ]:
        add(col)

    for col in COUNT_COLUMNS:
        add(col)

    for col in FRACTION_COLUMNS:
        add(col)

    for col in SUCCESS_WEIGHTED_MEAN_COLUMNS:
        add(col)

    for col in RMS_MEAN_PAIRS:
        add(col)

    # Preserve any other stable metric columns that this script does not explicitly
    # understand by taking representative values only if they are likely descriptors.
    # Unknown numeric metrics are intentionally not silently aggregated.
    descriptor_allow = [
        "r_min_cm",
        "r_max_cm",
        "phi_min_deg",
        "phi_max_deg",
        "sampling_line_length_cm",
        "seed_z_cm",
        "seed_energy_eV",
        "seed_dx",
        "seed_dy",
        "seed_dz",
    ]
    for col in descriptor_allow:
        add(col)

    if keep_provenance_columns:
        for col in input_columns:
            if col in PROVENANCE_LIKE_COLUMNS:
                add(col)

    # Add useful aggregation diagnostics at the end.
    for col in [
        "n_shard_rows",
        "n_unique_shards",
        "aggregation_weight_success",
        "aggregation_note",
    ]:
        if col not in output:
            output.append(col)

    return output


def representative_value(group: GroupAccumulator, col: str) -> str:
    if col in group.key_values:
        return group.key_values[col]
    return group.representative.get(col, "")


def add_row_to_group(
    group: GroupAccumulator,
    row: Mapping[str, str],
    input_columns: Sequence[str],
) -> None:
    group.rows += 1

    for col in COUNT_COLUMNS:
        group.counts[col] += int_from_value(row.get(col), default=0)

    n_success = int_from_value(row.get("n_success"), default=0)

    for col in SUCCESS_WEIGHTED_MEAN_COLUMNS:
        group.mean_acc[col].add(finite_float(row.get(col)), n_success)

    for rms_col, mean_col in RMS_MEAN_PAIRS.items():
        group.rms_acc[rms_col].add(
            finite_float(row.get(mean_col)),
            finite_float(row.get(rms_col)),
            n_success,
        )

    shard_id = infer_shard_id(row)
    if shard_id is not None:
        group.shard_ids.add(shard_id)

    run_tag = row.get("run_tag", "")
    if run_tag:
        group.run_tags.add(run_tag)

    # Check key consistency for repeated numeric formatting/categorical surprises.
    for col, expected in group.key_values.items():
        actual = normalize_key_value(row.get(col, ""))
        if actual != expected:
            group.warnings.append(
                f"key column {col!r} changed within group: expected={expected!r}, got={actual!r}"
            )


def build_groups(
    rows: Sequence[Mapping[str, str]],
    input_columns: Sequence[str],
    key_columns: Sequence[str],
) -> Dict[Tuple[str, ...], GroupAccumulator]:
    groups: Dict[Tuple[str, ...], GroupAccumulator] = {}

    for row in rows:
        key = make_key(row, key_columns)
        if key not in groups:
            key_values = {
                col: normalize_key_value(row.get(col, ""))
                for col in key_columns
            }
            groups[key] = GroupAccumulator(
                key_values=key_values,
                representative={col: row.get(col, "") for col in input_columns},
            )

        add_row_to_group(groups[key], row, input_columns)

    return groups


def aggregate_group(
    group: GroupAccumulator,
    output_columns: Sequence[str],
    dead_region_success_threshold: float,
    float_format: str,
) -> Dict[str, str]:
    out: Dict[str, str] = {}

    n_trials = int(group.counts.get("n_trials", 0))
    n_launched = int(group.counts.get("n_launched", 0))
    n_success = int(group.counts.get("n_success", 0))
    n_status_nonzero = int(group.counts.get("n_status_nonzero", 0))

    success_fraction: Optional[float]
    dead_region_fraction: Optional[float]
    dead_region_flag: Optional[int]

    if n_trials > 0:
        success_fraction = n_success / n_trials
        dead_region_fraction = 1.0 - success_fraction
        dead_region_flag = 1 if success_fraction < dead_region_success_threshold else 0
    else:
        success_fraction = None
        dead_region_fraction = None
        dead_region_flag = 1

    mean_values = {
        col: acc.mean()
        for col, acc in group.mean_acc.items()
    }

    rms_values: Dict[str, Optional[float]] = {}
    for rms_col, acc in group.rms_acc.items():
        _, rms = acc.mean_and_rms()
        rms_values[rms_col] = rms

    for col in output_columns:
        if col == "n_trials":
            out[col] = str(n_trials)
        elif col == "n_launched":
            out[col] = str(n_launched)
        elif col == "n_success":
            out[col] = str(n_success)
        elif col == "n_status_nonzero":
            out[col] = str(n_status_nonzero)
        elif col == "success_fraction":
            out[col] = format_float(success_fraction, float_format)
        elif col == "dead_region_fraction":
            out[col] = format_float(dead_region_fraction, float_format)
        elif col == "dead_region_flag":
            out[col] = str(dead_region_flag)
        elif col in mean_values:
            out[col] = format_float(mean_values[col], float_format)
        elif col in rms_values:
            out[col] = format_float(rms_values[col], float_format)
        elif col == "n_shard_rows":
            out[col] = str(group.rows)
        elif col == "n_unique_shards":
            out[col] = str(len(group.shard_ids)) if group.shard_ids else ""
        elif col == "aggregation_weight_success":
            out[col] = str(n_success)
        elif col == "aggregation_note":
            notes = []
            if group.rows <= 1:
                notes.append("single_row")
            else:
                notes.append(f"aggregated_{group.rows}_rows")
            if group.warnings:
                notes.append(f"warnings_{len(group.warnings)}")
            out[col] = ";".join(notes)
        else:
            out[col] = representative_value(group, col)

    return out


def numeric_sort_key_for_row(row: Mapping[str, str], columns: Sequence[str]) -> Tuple[Any, ...]:
    key: List[Any] = []
    for col in columns:
        value = row.get(col, "")
        x = finite_float(value)
        if x is not None:
            key.append((0, x))
        else:
            key.append((1, value))
    return tuple(key)


def write_csv(path: Path, columns: Sequence[str], rows: Sequence[Mapping[str, str]]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(columns), extrasaction="ignore")
        writer.writeheader()
        for row in rows:
            writer.writerow(row)


def write_json(path: Path, payload: Mapping[str, Any]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8") as f:
        json.dump(payload, f, indent=2, sort_keys=True)
        f.write("\n")


def validate_input_columns(
    input_columns: Sequence[str],
    key_columns: Sequence[str],
    strict: bool,
) -> List[str]:
    warnings: List[str] = []

    missing_key = [col for col in key_columns if col not in input_columns]
    if missing_key:
        msg = f"Input CSV is missing required key columns: {missing_key}"
        if strict:
            raise ValueError(msg)
        raise ValueError(msg)

    missing_counts = [col for col in ["n_trials", "n_success"] if col not in input_columns]
    if missing_counts:
        msg = f"Input CSV is missing required count columns: {missing_counts}"
        if strict:
            raise ValueError(msg)
        raise ValueError(msg)

    for col in COUNT_COLUMNS:
        if col not in input_columns:
            warnings.append(f"Count column {col!r} is missing; it will be treated as zero.")

    for col in SUCCESS_WEIGHTED_MEAN_COLUMNS:
        if col not in input_columns:
            warnings.append(f"Mean column {col!r} is missing; output will omit it if absent.")

    for rms_col in RMS_MEAN_PAIRS:
        if rms_col not in input_columns:
            warnings.append(f"RMS column {rms_col!r} is missing; output will omit it if absent.")

    return warnings


def summarize_groups(groups: Mapping[Tuple[str, ...], GroupAccumulator]) -> Dict[str, Any]:
    row_multiplicities = Counter(group.rows for group in groups.values())
    unique_shard_counts = Counter(len(group.shard_ids) for group in groups.values())

    total_group_warnings = sum(len(group.warnings) for group in groups.values())

    examples: List[Dict[str, Any]] = []
    for group in list(groups.values())[:5]:
        examples.append(
            {
                "key_values": group.key_values,
                "n_rows": group.rows,
                "n_unique_shards": len(group.shard_ids),
                "n_trials": int(group.counts.get("n_trials", 0)),
                "n_success": int(group.counts.get("n_success", 0)),
            }
        )

    return {
        "n_groups": len(groups),
        "row_multiplicity_histogram": dict(sorted(row_multiplicities.items())),
        "unique_shard_count_histogram": dict(sorted(unique_shard_counts.items())),
        "total_group_warnings": total_group_warnings,
        "example_groups": examples,
    }


def main(argv: Optional[Sequence[str]] = None) -> int:
    args = parse_args(argv)

    input_csv = Path(args.input_csv).expanduser().resolve()
    output_csv = Path(args.output_csv).expanduser().resolve()
    output_json = Path(args.output_json).expanduser().resolve() if args.output_json else None

    key_columns = parse_key_columns(args.key_columns)

    input_columns, rows = read_csv_rows(input_csv)
    validation_warnings = validate_input_columns(input_columns, key_columns, args.strict)

    if not rows:
        raise SystemExit(f"Input CSV contains no data rows: {input_csv}")

    groups = build_groups(rows, input_columns, key_columns)

    output_columns = choose_output_columns(
        input_columns=input_columns,
        key_columns=key_columns,
        keep_provenance_columns=args.keep_provenance_columns,
    )

    aggregated_rows = [
        aggregate_group(
            group,
            output_columns,
            dead_region_success_threshold=args.dead_region_success_threshold,
            float_format=args.float_format,
        )
        for group in groups.values()
    ]

    # Stable sort, with physics/filter axes first and bin indices naturally ordered.
    sort_cols = [
        col
        for col in [
            "geometry_name",
            "gas_source",
            "sense_voltage_V",
            "field_voltage_V",
            "magnetic_field_T",
            "track_angle_deg",
            "r_bin",
            "phi_bin",
            "r_center_cm",
            "phi_center_deg",
        ]
        if col in output_columns
    ]
    aggregated_rows.sort(key=lambda row: numeric_sort_key_for_row(row, sort_cols))

    write_csv(output_csv, output_columns, aggregated_rows)

    summary = {
        "input_csv": str(input_csv),
        "output_csv": str(output_csv),
        "n_input_rows": len(rows),
        "n_output_rows": len(aggregated_rows),
        "n_duplicate_rows_removed_by_aggregation": len(rows) - len(aggregated_rows),
        "key_columns": key_columns,
        "output_columns": output_columns,
        "dead_region_success_threshold": args.dead_region_success_threshold,
        "validation_warnings": validation_warnings,
        "group_summary": summarize_groups(groups),
    }

    if output_json is not None:
        write_json(output_json, summary)

    print(f"[aggregate] input_csv:  {input_csv}")
    print(f"[aggregate] output_csv: {output_csv}")
    print(f"[aggregate] input rows:  {len(rows)}")
    print(f"[aggregate] output rows: {len(aggregated_rows)}")
    print(f"[aggregate] duplicate rows combined: {len(rows) - len(aggregated_rows)}")
    print(
        "[aggregate] row multiplicities:",
        summary["group_summary"]["row_multiplicity_histogram"],
    )
    print(
        "[aggregate] unique shard counts:",
        summary["group_summary"]["unique_shard_count_histogram"],
    )
    if output_json is not None:
        print(f"[aggregate] output_json: {output_json}")

    if validation_warnings:
        print("[aggregate] warnings:", file=sys.stderr)
        for warning in validation_warnings:
            print(f"  - {warning}", file=sys.stderr)

    total_group_warnings = summary["group_summary"]["total_group_warnings"]
    if total_group_warnings:
        msg = f"{total_group_warnings} group-level warnings were recorded"
        if args.strict:
            raise SystemExit(msg)
        print(f"[aggregate] warning: {msg}", file=sys.stderr)

    return 0


if __name__ == "__main__":
    raise SystemExit(main())