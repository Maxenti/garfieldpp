#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import math
import re
from collections import defaultdict
from datetime import datetime
from pathlib import Path
from typing import Any

import matplotlib.pyplot as plt


JOB_TIMING_RE = re.compile(
    r"\[job_timing\]\s+"
    r"run_tag=(?P<run_tag>\S+)\s+"
    r"geometry=(?P<geometry>\S+)\s+"
    r"gas=(?P<gas>\S+)\s+"
    r"sense_voltage_V=(?P<sense_voltage>\S+)\s+"
    r"field_voltage_V=(?P<field_voltage>\S+)\s+"
    r"mt_enable=(?P<mt_enable>\S+)\s+"
    r"n_threads=(?P<n_threads>\S+)\s+"
    r"n_events=(?P<n_events>\S+)\s+"
    r"chunk_size=(?P<chunk_size>\S+)\s+"
    r"average_events=(?P<average_events>\S+)\s+"
    r"start_utc=(?P<start_utc>\S+)\s+"
    r"end_utc=(?P<end_utc>\S+)\s+"
    r"start_epoch_s=(?P<start_epoch>\S+)\s+"
    r"end_epoch_s=(?P<end_epoch>\S+)\s+"
    r"elapsed_wall_s=(?P<elapsed_wall_s>\S+)\s+"
    r"exit_code=(?P<exit_code>\S+)"
)

OUTFILE_JOB_ID_RE = re.compile(r"(?P<cluster>\d+)_(?P<proc>\d+)\.out$")
ERRFILE_JOB_ID_RE = re.compile(r"(?P<cluster>\d+)_(?P<proc>\d+)\.err$")
LOGFILE_CLUSTER_RE = re.compile(r"(?P<cluster>\d+)\.log$")

CONDOR_EVENT_RE = re.compile(
    r"^(?P<code>\d{3})\s+\((?P<cluster>\d+)\.(?P<proc>\d+)\.\d+\)\s+"
    r"(?P<month>\d{2})/(?P<day>\d{2})\s+(?P<hour>\d{2}):(?P<minute>\d{2}):(?P<second>\d{2})"
)

CONDOR_HOLD_REASON_RE = re.compile(
    r"Error from .*?: Job has gone over cgroup memory limit of (?P<limit_mb>\d+) megabytes\."
    r"\s+Last measured usage: (?P<usage_mb>\d+) megabytes\.",
    re.IGNORECASE,
)

INVALID_DRIFT_REGION_RE = re.compile(
    r"is not in a valid drift region\.",
    re.IGNORECASE,
)

# Optional future-proof patterns if you later add /usr/bin/time -v or custom RSS logging.
MAX_RSS_RE_LIST = [
    re.compile(r"Maximum resident set size \(kbytes\):\s*(?P<rss_kb>\d+)", re.IGNORECASE),
    re.compile(r"Max RSS \(kB\)\s*[:=]\s*(?P<rss_kb>\d+)", re.IGNORECASE),
    re.compile(r"peak_rss_kb\s*[:=]\s*(?P<rss_kb>\d+)", re.IGNORECASE),
    re.compile(r"peak_rss_mb\s*[:=]\s*(?P<rss_mb>\d+(?:\.\d+)?)", re.IGNORECASE),
]


def parse_float(x: str | None) -> float | None:
    if x is None:
        return None
    try:
        return float(x)
    except Exception:
        return None


def parse_int(x: str | None) -> int | None:
    if x is None:
        return None
    try:
        return int(float(x))
    except Exception:
        return None


def safe_slug(text: str) -> str:
    return re.sub(r"[^A-Za-z0-9._-]+", "_", text).strip("_") or "unnamed"


def parse_outfile_job_id(path: Path) -> tuple[int, int] | None:
    m = OUTFILE_JOB_ID_RE.search(path.name)
    if not m:
        return None
    return int(m.group("cluster")), int(m.group("proc"))


def parse_errfile_job_id(path: Path) -> tuple[int, int] | None:
    m = ERRFILE_JOB_ID_RE.search(path.name)
    if not m:
        return None
    return int(m.group("cluster")), int(m.group("proc"))


def parse_logfile_cluster(path: Path) -> int | None:
    m = LOGFILE_CLUSTER_RE.search(path.name)
    if not m:
        return None
    return int(m.group("cluster"))


def condor_timestamp_to_epoch(
    month: int,
    day: int,
    hour: int,
    minute: int,
    second: int,
    reference_year: int,
) -> float:
    dt = datetime(reference_year, month, day, hour, minute, second)
    return dt.timestamp()


def discover_files(root: Path, suffix: str) -> list[Path]:
    return sorted(p for p in root.rglob(f"*{suffix}") if p.is_file())


def find_candidate_log_files(out_path: Path) -> list[Path]:
    candidates: list[Path] = []

    for p in out_path.parent.glob("*.log"):
        if p.is_file():
            candidates.append(p)

    parent2 = out_path.parent.parent
    if parent2.exists():
        for p in parent2.glob("*.log"):
            if p.is_file() and p not in candidates:
                candidates.append(p)

    return sorted(candidates)


def parse_condor_submit_epoch_for_job(
    out_path: Path,
    start_utc: str | None,
) -> float | None:
    job_id = parse_outfile_job_id(out_path)
    if job_id is None or not start_utc:
        return None

    try:
        reference_year = datetime.strptime(start_utc, "%Y-%m-%dT%H:%M:%SZ").year
    except Exception:
        return None

    cluster_target, proc_target = job_id
    log_files = find_candidate_log_files(out_path)
    if not log_files:
        return None

    for log_path in log_files:
        try:
            with log_path.open("r", encoding="utf-8", errors="replace") as f:
                for line in f:
                    m = CONDOR_EVENT_RE.match(line.strip())
                    if not m:
                        continue
                    cluster = int(m.group("cluster"))
                    proc = int(m.group("proc"))
                    code = m.group("code")
                    if cluster != cluster_target or proc != proc_target:
                        continue
                    if code != "000":
                        continue
                    return condor_timestamp_to_epoch(
                        int(m.group("month")),
                        int(m.group("day")),
                        int(m.group("hour")),
                        int(m.group("minute")),
                        int(m.group("second")),
                        reference_year,
                    )
        except Exception:
            continue

    return None


def find_job_timing_line(path: Path) -> dict[str, Any] | None:
    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except Exception:
        return None

    matches = list(JOB_TIMING_RE.finditer(text))
    if not matches:
        return None

    m = matches[-1]
    d = m.groupdict()

    row: dict[str, Any] = {
        "source_out_file": str(path),
        "run_tag": d["run_tag"],
        "geometry": d["geometry"],
        "gas": d["gas"],
        "sense_voltage_V": parse_float(d["sense_voltage"]),
        "field_voltage_V": parse_float(d["field_voltage"]),
        "mt_enable": d["mt_enable"],
        "n_threads": parse_int(d["n_threads"]),
        "n_events": parse_int(d["n_events"]),
        "chunk_size": parse_int(d["chunk_size"]),
        "average_events": d["average_events"],
        "start_utc": d["start_utc"],
        "end_utc": d["end_utc"],
        "start_epoch_s": parse_float(d["start_epoch"]),
        "end_epoch_s": parse_float(d["end_epoch"]),
        "elapsed_wall_s": parse_float(d["elapsed_wall_s"]),
        "exit_code": parse_int(d["exit_code"]),
    }

    submit_epoch_s = parse_condor_submit_epoch_for_job(path, row.get("start_utc"))
    row["submit_epoch_s"] = submit_epoch_s

    start_epoch_s = row.get("start_epoch_s")
    end_epoch_s = row.get("end_epoch_s")

    row["queue_wait_s"] = (
        None if submit_epoch_s is None or start_epoch_s is None
        else float(start_epoch_s) - float(submit_epoch_s)
    )
    row["total_turnaround_s"] = (
        None if submit_epoch_s is None or end_epoch_s is None
        else float(end_epoch_s) - float(submit_epoch_s)
    )

    job_id = parse_outfile_job_id(path)
    if job_id is not None:
        row["cluster_id"] = job_id[0]
        row["proc_id"] = job_id[1]

    return row


def parse_err_diagnostics(path: Path) -> dict[str, Any]:
    result: dict[str, Any] = {
        "source_err_file": str(path),
        "oom_killed": 0,
        "oom_limit_mb": None,
        "oom_usage_mb": None,
        "n_invalid_drift_region": 0,
        "peak_rss_mb": None,
    }

    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except Exception:
        return result

    hold_match = CONDOR_HOLD_REASON_RE.search(text)
    if hold_match:
        result["oom_killed"] = 1
        result["oom_limit_mb"] = parse_int(hold_match.group("limit_mb"))
        result["oom_usage_mb"] = parse_int(hold_match.group("usage_mb"))

    result["n_invalid_drift_region"] = len(INVALID_DRIFT_REGION_RE.findall(text))

    rss_candidates_mb: list[float] = []
    for pat in MAX_RSS_RE_LIST:
        for m in pat.finditer(text):
            if "rss_kb" in m.groupdict() and m.group("rss_kb") is not None:
                rss_candidates_mb.append(float(m.group("rss_kb")) / 1024.0)
            elif "rss_mb" in m.groupdict() and m.group("rss_mb") is not None:
                rss_candidates_mb.append(float(m.group("rss_mb")))

    if rss_candidates_mb:
        result["peak_rss_mb"] = max(rss_candidates_mb)

    job_id = parse_errfile_job_id(path)
    if job_id is not None:
        result["cluster_id"] = job_id[0]
        result["proc_id"] = job_id[1]

    return result


def parse_log_diagnostics(path: Path) -> list[dict[str, Any]]:
    rows: list[dict[str, Any]] = []
    cluster_id = parse_logfile_cluster(path)
    if cluster_id is None:
        return rows

    try:
        with path.open("r", encoding="utf-8", errors="replace") as f:
            for line in f:
                m = CONDOR_EVENT_RE.match(line.strip())
                if not m:
                    continue
                row = {
                    "source_log_file": str(path),
                    "cluster_id": int(m.group("cluster")),
                    "proc_id": int(m.group("proc")),
                    "event_code": m.group("code"),
                }
                if row["cluster_id"] != cluster_id:
                    continue
                rows.append(row)
    except Exception:
        return rows

    return rows


def build_log_status_map(log_paths: list[Path]) -> dict[tuple[int, int], dict[str, Any]]:
    grouped: dict[tuple[int, int], dict[str, Any]] = {}

    for log_path in log_paths:
        for event in parse_log_diagnostics(log_path):
            key = (event["cluster_id"], event["proc_id"])
            payload = grouped.setdefault(
                key,
                {
                    "source_log_file": event["source_log_file"],
                    "has_submit_event": 0,
                    "has_execute_event": 0,
                    "has_terminate_event": 0,
                    "has_hold_event": 0,
                    "has_abort_event": 0,
                    "has_evict_event": 0,
                },
            )
            code = event["event_code"]
            if code == "000":
                payload["has_submit_event"] = 1
            elif code == "001":
                payload["has_execute_event"] = 1
            elif code == "005":
                payload["has_terminate_event"] = 1
            elif code == "012":
                payload["has_hold_event"] = 1
            elif code == "009":
                payload["has_abort_event"] = 1
            elif code == "004":
                payload["has_evict_event"] = 1

    return grouped


def deduplicate_rows(rows: list[dict[str, Any]]) -> list[dict[str, Any]]:
    grouped: dict[tuple[Any, ...], list[dict[str, Any]]] = defaultdict(list)

    for row in rows:
        key = (
            row.get("geometry"),
            row.get("gas"),
            row.get("sense_voltage_V"),
            row.get("field_voltage_V"),
            row.get("n_threads"),
            row.get("n_events"),
            row.get("chunk_size"),
            row.get("run_tag"),
        )
        grouped[key].append(row)

    out: list[dict[str, Any]] = []
    for _, items in grouped.items():
        successful = [r for r in items if r.get("exit_code") == 0]
        chosen_pool = successful if successful else items
        chosen_pool.sort(
            key=lambda r: (
                r.get("end_epoch_s") if r.get("end_epoch_s") is not None else -1.0,
                str(r.get("source_out_file", "")),
            )
        )
        out.append(chosen_pool[-1])

    out.sort(
        key=lambda r: (
            str(r.get("geometry", "")),
            str(r.get("gas", "")),
            r.get("sense_voltage_V") if r.get("sense_voltage_V") is not None else -1.0,
            r.get("field_voltage_V") if r.get("field_voltage_V") is not None else -1.0,
            r.get("n_events") if r.get("n_events") is not None else -1,
            r.get("n_threads") if r.get("n_threads") is not None else -1,
            r.get("chunk_size") if r.get("chunk_size") is not None else -1,
            str(r.get("run_tag", "")),
        )
    )
    return out


def write_csv(path: Path, rows: list[dict[str, Any]]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    if not rows:
        path.write_text("", encoding="utf-8")
        return
    fieldnames = sorted({k for row in rows for k in row.keys()})
    with path.open("w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fieldnames)
        w.writeheader()
        w.writerows(rows)


def apply_filters(
    rows: list[dict[str, Any]],
    geometry: str | None,
    gas: str | None,
    n_threads: int | None,
    n_events: int | None,
    chunk_size: int | None,
    only_zero_exit: bool,
) -> list[dict[str, Any]]:
    out: list[dict[str, Any]] = []
    for r in rows:
        if geometry and r.get("geometry") != geometry:
            continue
        if gas and r.get("gas") != gas:
            continue
        if n_threads is not None and r.get("n_threads") != n_threads:
            continue
        if n_events is not None and r.get("n_events") != n_events:
            continue
        if chunk_size is not None and r.get("chunk_size") != chunk_size:
            continue
        if only_zero_exit and r.get("exit_code") != 0:
            continue
        out.append(r)
    return out


def aggregate_by_axes(
    rows: list[dict[str, Any]],
    x_key: str,
    y_key: str,
    metric_key: str,
    agg: str,
) -> dict[tuple[float, float], float]:
    grouped: dict[tuple[float, float], list[float]] = defaultdict(list)

    for r in rows:
        x = r.get(x_key)
        y = r.get(y_key)
        metric = r.get(metric_key)
        if x is None or y is None or metric is None:
            continue
        try:
            grouped[(float(x), float(y))].append(float(metric))
        except Exception:
            continue

    out: dict[tuple[float, float], float] = {}
    for key, vals in grouped.items():
        if not vals:
            continue
        if agg == "mean":
            out[key] = sum(vals) / float(len(vals))
        elif agg == "max":
            out[key] = max(vals)
        elif agg == "min":
            out[key] = min(vals)
        elif agg == "sum":
            out[key] = sum(vals)
        else:
            raise ValueError(f"Unsupported agg: {agg}")
    return out


def make_heatmap_from_axes(
    rows: list[dict[str, Any]],
    x_key: str,
    y_key: str,
    metric_key: str,
    agg: str,
    x_label: str,
    y_label: str,
    metric_label: str,
    title: str,
    outpath: Path,
) -> None:
    agg_map = aggregate_by_axes(rows, x_key, y_key, metric_key, agg)
    if not agg_map:
        return

    xs = sorted({k[0] for k in agg_map})
    ys = sorted({k[1] for k in agg_map})

    matrix: list[list[float]] = []
    for y in ys:
        row: list[float] = []
        for x in xs:
            row.append(agg_map.get((x, y), math.nan))
        matrix.append(row)

    fig, ax = plt.subplots(figsize=(1.25 * len(xs) + 2.5, 1.0 * len(ys) + 2.5))
    im = ax.imshow(matrix, aspect="auto", interpolation="nearest")

    ax.set_xticks(range(len(xs)))
    ax.set_xticklabels([f"{x:g}" for x in xs], rotation=45, ha="right")
    ax.set_xlabel(x_label)

    ax.set_yticks(range(len(ys)))
    ax.set_yticklabels([f"{y:g}" for y in ys])
    ax.set_ylabel(y_label)

    ax.set_title(title)

    cbar = plt.colorbar(im, ax=ax)
    cbar.set_label(metric_label)

    for iy, y in enumerate(ys):
        for ix, x in enumerate(xs):
            val = matrix[iy][ix]
            label = "NA" if math.isnan(val) else f"{val:.1f}"
            ax.text(ix, iy, label, ha="center", va="center", fontsize=8)

    fig.tight_layout()
    outpath.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(outpath, dpi=180, bbox_inches="tight")
    plt.close(fig)


def write_summary_report(path: Path, rows: list[dict[str, Any]]) -> None:
    if not rows:
        path.write_text("No rows matched.\n", encoding="utf-8")
        return

    n_total = len(rows)
    n_oom = sum(1 for r in rows if r.get("oom_killed") == 1)
    n_hold = sum(1 for r in rows if r.get("has_hold_event") == 1)
    n_bad_exit = sum(1 for r in rows if r.get("exit_code") not in (None, 0))
    n_invalid = sum(1 for r in rows if (r.get("n_invalid_drift_region") or 0) > 0)

    worst_oom = sorted(
        [r for r in rows if r.get("oom_usage_mb") is not None],
        key=lambda r: float(r["oom_usage_mb"]),
        reverse=True,
    )[:10]

    longest = sorted(
        [r for r in rows if r.get("elapsed_wall_s") is not None],
        key=lambda r: float(r["elapsed_wall_s"]),
        reverse=True,
    )[:10]

    lines = [
        f"n_rows = {n_total}",
        f"n_oom_killed = {n_oom}",
        f"n_has_hold_event = {n_hold}",
        f"n_nonzero_exit = {n_bad_exit}",
        f"n_invalid_drift_region_positive = {n_invalid}",
        "",
        "Top jobs by oom_usage_mb:",
    ]

    if worst_oom:
        for r in worst_oom:
            lines.append(
                f"  geometry={r.get('geometry')} gas={r.get('gas')} "
                f"Vs={r.get('sense_voltage_V')} Vf={r.get('field_voltage_V')} "
                f"usage_mb={r.get('oom_usage_mb')} limit_mb={r.get('oom_limit_mb')} "
                f"run_tag={r.get('run_tag')} out={r.get('source_out_file')}"
            )
    else:
        lines.append("  none")

    lines.append("")
    lines.append("Top jobs by elapsed_wall_s:")
    if longest:
        for r in longest:
            lines.append(
                f"  geometry={r.get('geometry')} gas={r.get('gas')} "
                f"Vs={r.get('sense_voltage_V')} Vf={r.get('field_voltage_V')} "
                f"runt_s={r.get('elapsed_wall_s')} "
                f"oom={r.get('oom_killed')} invalid={r.get('n_invalid_drift_region')} "
                f"run_tag={r.get('run_tag')}"
            )
    else:
        lines.append("  none")

    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Diagnose memory-hungry Garfield Condor jobs using .out/.err/.log files."
    )
    parser.add_argument("--input-root", required=True, help="Root condor_logs directory")
    parser.add_argument("--output-dir", required=True, help="Directory for CSV/plots/reports")

    parser.add_argument("--geometry", default=None)
    parser.add_argument("--gas", default=None)
    parser.add_argument("--n-threads", type=int, default=None)
    parser.add_argument("--n-events", type=int, default=None)
    parser.add_argument("--chunk-size", type=int, default=None)

    parser.add_argument(
        "--include-nonzero-exit",
        action="store_true",
        help="Include nonzero-exit rows in filtered plots",
    )

    parser.add_argument(
        "--fixed-sense-voltage",
        type=float,
        default=None,
        help="For distance vs field plots, hold sense voltage fixed",
    )
    parser.add_argument(
        "--fixed-field-voltage",
        type=float,
        default=None,
        help="For distance vs sense plots, hold field voltage fixed",
    )

    args = parser.parse_args()

    input_root = Path(args.input_root).resolve()
    output_dir = Path(args.output_dir).resolve()

    out_files = discover_files(input_root, ".out")
    err_files = discover_files(input_root, ".err")
    log_files = discover_files(input_root, ".log")

    timing_rows: list[dict[str, Any]] = []
    for p in out_files:
        row = find_job_timing_line(p)
        if row is not None:
            timing_rows.append(row)

    timing_rows = deduplicate_rows(timing_rows)

    err_map: dict[tuple[int, int], dict[str, Any]] = {}
    for p in err_files:
        row = parse_err_diagnostics(p)
        cluster_id = row.get("cluster_id")
        proc_id = row.get("proc_id")
        if cluster_id is None or proc_id is None:
            continue
        err_map[(int(cluster_id), int(proc_id))] = row

    log_map = build_log_status_map(log_files)

    merged_rows: list[dict[str, Any]] = []
    for row in timing_rows:
        key = (int(row["cluster_id"]), int(row["proc_id"]))
        merged = dict(row)

        err_info = err_map.get(key, {})
        for k, v in err_info.items():
            if k not in {"cluster_id", "proc_id"}:
                merged[k] = v

        log_info = log_map.get(key, {})
        for k, v in log_info.items():
            if k not in {"cluster_id", "proc_id"}:
                merged[k] = v

        merged.setdefault("oom_killed", 0)
        merged.setdefault("oom_limit_mb", None)
        merged.setdefault("oom_usage_mb", None)
        merged.setdefault("n_invalid_drift_region", 0)
        merged.setdefault("peak_rss_mb", None)
        merged.setdefault("has_submit_event", 0)
        merged.setdefault("has_execute_event", 0)
        merged.setdefault("has_terminate_event", 0)
        merged.setdefault("has_hold_event", 0)
        merged.setdefault("has_abort_event", 0)
        merged.setdefault("has_evict_event", 0)

        merged["memory_problem_flag"] = 1 if (
            merged.get("oom_killed") == 1
            or merged.get("has_hold_event") == 1
            or (merged.get("peak_rss_mb") is not None and float(merged["peak_rss_mb"]) > 0.0)
        ) else 0

        merged_rows.append(merged)

    write_csv(output_dir / "all_memory_diagnostics.csv", merged_rows)

    filtered = apply_filters(
        merged_rows,
        geometry=args.geometry,
        gas=args.gas,
        n_threads=args.n_threads,
        n_events=args.n_events,
        chunk_size=args.chunk_size,
        only_zero_exit=not args.include_nonzero_exit,
    )
    write_csv(output_dir / "filtered_memory_diagnostics.csv", filtered)
    write_summary_report(output_dir / "memory_summary.txt", filtered)

    if not filtered:
        print("No matching rows found.")
        print(f"Wrote {output_dir / 'all_memory_diagnostics.csv'}")
        print(f"Wrote {output_dir / 'filtered_memory_diagnostics.csv'}")
        print(f"Wrote {output_dir / 'memory_summary.txt'}")
        return 0

    base_title = "Memory diagnosis"
    if args.geometry:
        base_title += f" | {args.geometry}"
    if args.gas:
        base_title += f" | {args.gas}"
    if args.n_threads is not None:
        base_title += f" | t={args.n_threads}"
    if args.n_events is not None:
        base_title += f" | e={args.n_events}"
    if args.chunk_size is not None:
        base_title += f" | c={args.chunk_size}"

    # 1) Sense voltage vs field voltage
    make_heatmap_from_axes(
        filtered,
        x_key="sense_voltage_V",
        y_key="field_voltage_V",
        metric_key="elapsed_wall_s",
        agg="max",
        x_label="Sense voltage [V]",
        y_label="Field voltage [V]",
        metric_label="Max elapsed wall time [s]",
        title=f"{base_title} | elapsed wall time | sense vs field",
        outpath=output_dir / "heatmap_elapsed_sense_vs_field.png",
    )

    make_heatmap_from_axes(
        filtered,
        x_key="sense_voltage_V",
        y_key="field_voltage_V",
        metric_key="oom_usage_mb",
        agg="max",
        x_label="Sense voltage [V]",
        y_label="Field voltage [V]",
        metric_label="Max OOM usage [MB]",
        title=f"{base_title} | OOM usage | sense vs field",
        outpath=output_dir / "heatmap_oom_usage_sense_vs_field.png",
    )

    make_heatmap_from_axes(
        filtered,
        x_key="sense_voltage_V",
        y_key="field_voltage_V",
        metric_key="n_invalid_drift_region",
        agg="max",
        x_label="Sense voltage [V]",
        y_label="Field voltage [V]",
        metric_label="Max invalid-drift count",
        title=f"{base_title} | invalid drift | sense vs field",
        outpath=output_dir / "heatmap_invalid_drift_sense_vs_field.png",
    )

    make_heatmap_from_axes(
        filtered,
        x_key="sense_voltage_V",
        y_key="field_voltage_V",
        metric_key="memory_problem_flag",
        agg="max",
        x_label="Sense voltage [V]",
        y_label="Field voltage [V]",
        metric_label="Memory-problem flag",
        title=f"{base_title} | memory-problem flag | sense vs field",
        outpath=output_dir / "heatmap_memory_flag_sense_vs_field.png",
    )

    # 2) Distance vs sense voltage at fixed field voltage
    if args.fixed_field_voltage is not None:
        rows_fixed_field = [
            r for r in filtered
            if r.get("field_voltage_V") == args.fixed_field_voltage
        ]
        make_heatmap_from_axes(
            rows_fixed_field,
            x_key="sense_voltage_V",
            y_key="distance_cm",
            metric_key="elapsed_wall_s",
            agg="max",
            x_label="Sense voltage [V]",
            y_label="Distance [cm]",
            metric_label="Max elapsed wall time [s]",
            title=f"{base_title} | elapsed | distance vs sense | Vf={args.fixed_field_voltage:g} V",
            outpath=output_dir / f"heatmap_elapsed_distance_vs_sense_Vf_{safe_slug(str(args.fixed_field_voltage))}.png",
        )
        make_heatmap_from_axes(
            rows_fixed_field,
            x_key="sense_voltage_V",
            y_key="distance_cm",
            metric_key="oom_usage_mb",
            agg="max",
            x_label="Sense voltage [V]",
            y_label="Distance [cm]",
            metric_label="Max OOM usage [MB]",
            title=f"{base_title} | OOM usage | distance vs sense | Vf={args.fixed_field_voltage:g} V",
            outpath=output_dir / f"heatmap_oom_distance_vs_sense_Vf_{safe_slug(str(args.fixed_field_voltage))}.png",
        )
        make_heatmap_from_axes(
            rows_fixed_field,
            x_key="sense_voltage_V",
            y_key="distance_cm",
            metric_key="memory_problem_flag",
            agg="max",
            x_label="Sense voltage [V]",
            y_label="Distance [cm]",
            metric_label="Memory-problem flag",
            title=f"{base_title} | memory flag | distance vs sense | Vf={args.fixed_field_voltage:g} V",
            outpath=output_dir / f"heatmap_memory_flag_distance_vs_sense_Vf_{safe_slug(str(args.fixed_field_voltage))}.png",
        )

    # 3) Distance vs field voltage at fixed sense voltage
    if args.fixed_sense_voltage is not None:
        rows_fixed_sense = [
            r for r in filtered
            if r.get("sense_voltage_V") == args.fixed_sense_voltage
        ]
        make_heatmap_from_axes(
            rows_fixed_sense,
            x_key="field_voltage_V",
            y_key="distance_cm",
            metric_key="elapsed_wall_s",
            agg="max",
            x_label="Field voltage [V]",
            y_label="Distance [cm]",
            metric_label="Max elapsed wall time [s]",
            title=f"{base_title} | elapsed | distance vs field | Vs={args.fixed_sense_voltage:g} V",
            outpath=output_dir / f"heatmap_elapsed_distance_vs_field_Vs_{safe_slug(str(args.fixed_sense_voltage))}.png",
        )
        make_heatmap_from_axes(
            rows_fixed_sense,
            x_key="field_voltage_V",
            y_key="distance_cm",
            metric_key="oom_usage_mb",
            agg="max",
            x_label="Field voltage [V]",
            y_label="Distance [cm]",
            metric_label="Max OOM usage [MB]",
            title=f"{base_title} | OOM usage | distance vs field | Vs={args.fixed_sense_voltage:g} V",
            outpath=output_dir / f"heatmap_oom_distance_vs_field_Vs_{safe_slug(str(args.fixed_sense_voltage))}.png",
        )
        make_heatmap_from_axes(
            rows_fixed_sense,
            x_key="field_voltage_V",
            y_key="distance_cm",
            metric_key="memory_problem_flag",
            agg="max",
            x_label="Field voltage [V]",
            y_label="Distance [cm]",
            metric_label="Memory-problem flag",
            title=f"{base_title} | memory flag | distance vs field | Vs={args.fixed_sense_voltage:g} V",
            outpath=output_dir / f"heatmap_memory_flag_distance_vs_field_Vs_{safe_slug(str(args.fixed_sense_voltage))}.png",
        )

    print(f"Wrote {output_dir / 'all_memory_diagnostics.csv'}")
    print(f"Wrote {output_dir / 'filtered_memory_diagnostics.csv'}")
    print(f"Wrote {output_dir / 'memory_summary.txt'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())