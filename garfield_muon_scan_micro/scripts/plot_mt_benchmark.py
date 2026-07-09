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

RUN_TAG_FALLBACK_RE = re.compile(
    r"(?:^|_)t(?P<t>\d+)_e(?P<e>\d+)_c(?P<c>\d+)(?:_|$)"
)

OUTFILE_JOB_ID_RE = re.compile(r"(?P<cluster>\d+)_(?P<proc>\d+)\.out$")

CONDOR_EVENT_RE = re.compile(
    r"^(?P<code>\d{3})\s+\((?P<cluster>\d+)\.(?P<proc>\d+)\.\d+\)\s+"
    r"(?P<month>\d{2})/(?P<day>\d{2})\s+(?P<hour>\d{2}):(?P<minute>\d{2}):(?P<second>\d{2})"
)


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


def parse_csv_list(raw: str | None) -> list[str]:
    if raw is None:
        return []
    return [x.strip() for x in raw.split(",") if x.strip()]


def geometry_family_name(geometry: str) -> str:
    g = geometry.strip()
    if g.startswith("single_wire"):
        return "single_wire"
    if g.startswith("three_wire"):
        return "three_wire"
    if g.startswith("five_wire"):
        return "five_wire"
    if g.startswith("seven_wire"):
        return "seven_wire"
    if g.startswith("nine_wire"):
        return "nine_wire"
    return g


def geometry_sort_key(geometry: str) -> tuple[int, str]:
    fam = geometry_family_name(geometry)
    order = {
        "single_wire": 0,
        "three_wire": 1,
        "five_wire": 2,
        "seven_wire": 3,
        "nine_wire": 4,
    }
    return (order.get(fam, 999), geometry)


def parse_outfile_job_id(path: Path) -> tuple[int, int] | None:
    m = OUTFILE_JOB_ID_RE.search(path.name)
    if not m:
        return None
    return int(m.group("cluster")), int(m.group("proc"))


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
        "source_file": str(path),
        "run_tag": d["run_tag"],
        "geometry": d["geometry"],
        "geometry_family": geometry_family_name(d["geometry"]),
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

    if row["n_threads"] is None or row["n_events"] is None or row["chunk_size"] is None:
        fb = RUN_TAG_FALLBACK_RE.search(row["run_tag"])
        if fb:
            row["n_threads"] = row["n_threads"] or parse_int(fb.group("t"))
            row["n_events"] = row["n_events"] or parse_int(fb.group("e"))
            row["chunk_size"] = row["chunk_size"] or parse_int(fb.group("c"))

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

    return row


def discover_out_files(root: Path) -> list[Path]:
    return sorted(p for p in root.rglob("*.out") if p.is_file())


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
        )
        grouped[key].append(row)

    out: list[dict[str, Any]] = []
    for _, items in grouped.items():
        successful = [r for r in items if r.get("exit_code") == 0]
        chosen_pool = successful if successful else items
        chosen_pool.sort(
            key=lambda r: (
                r.get("end_epoch_s") or -1.0,
                r.get("source_file", ""),
            )
        )
        out.append(chosen_pool[-1])

    out.sort(
        key=lambda r: (
            geometry_sort_key(str(r.get("geometry", ""))),
            str(r.get("gas", "")),
            r.get("sense_voltage_V") if r.get("sense_voltage_V") is not None else -1.0,
            r.get("field_voltage_V") if r.get("field_voltage_V") is not None else -1.0,
            r.get("n_events") if r.get("n_events") is not None else -1,
            r.get("n_threads") if r.get("n_threads") is not None else -1,
            r.get("chunk_size") if r.get("chunk_size") is not None else -1,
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


def filter_rows(
    rows: list[dict[str, Any]],
    geometries: list[str],
    gases: list[str],
    sense_voltage: float | None,
    field_voltage: float | None,
    events: int | None,
    exit_code_only_zero: bool,
) -> list[dict[str, Any]]:
    geom_set = set(geometries)
    gas_set = set(gases)

    out: list[dict[str, Any]] = []
    for r in rows:
        if geom_set and r.get("geometry") not in geom_set:
            continue
        if gas_set and r.get("gas") not in gas_set:
            continue
        if sense_voltage is not None and r.get("sense_voltage_V") != sense_voltage:
            continue
        if field_voltage is not None and r.get("field_voltage_V") != field_voltage:
            continue
        if events is not None and r.get("n_events") != events:
            continue
        if exit_code_only_zero and r.get("exit_code") != 0:
            continue
        out.append(r)
    return out


def aggregate_best_by_metric(
    rows: list[dict[str, Any]],
    metric_key: str,
) -> list[dict[str, Any]]:
    best: dict[tuple[str, str, float, float, int, int, int], dict[str, Any]] = {}
    for r in rows:
        t = r.get("n_threads")
        e = r.get("n_events")
        c = r.get("chunk_size")
        metric = r.get(metric_key)
        if None in (t, e, c, metric):
            continue
        key = (
            str(r["geometry"]),
            str(r["gas"]),
            float(r["sense_voltage_V"]),
            float(r["field_voltage_V"]),
            int(t),
            int(e),
            int(c),
        )
        if key not in best or float(metric) < float(best[key][metric_key]):
            best[key] = r
    return list(best.values())


def make_heatmap(
    rows: list[dict[str, Any]],
    events_value: int,
    outpath: Path,
    title: str,
    metric_key: str,
    metric_label: str,
) -> None:
    subset = [r for r in rows if r.get("n_events") == events_value]
    if not subset:
        return

    threads = sorted({int(r["n_threads"]) for r in subset if r.get("n_threads") is not None})
    chunks = sorted({int(r["chunk_size"]) for r in subset if r.get("chunk_size") is not None})
    if not threads or not chunks:
        return

    matrix = []
    for t in threads:
        row = []
        for c in chunks:
            match = [
                r for r in subset
                if int(r["n_threads"]) == t and int(r["chunk_size"]) == c
            ]
            if not match or match[0].get(metric_key) is None:
                row.append(math.nan)
            else:
                row.append(float(match[0][metric_key]))
        matrix.append(row)

    fig, ax = plt.subplots(figsize=(1.4 * len(chunks) + 2.5, 1.0 * len(threads) + 2.5))
    im = ax.imshow(matrix, aspect="auto", interpolation="nearest")

    ax.set_xticks(range(len(chunks)))
    ax.set_xticklabels([str(c) for c in chunks])
    ax.set_xlabel("Chunk size")

    ax.set_yticks(range(len(threads)))
    ax.set_yticklabels([str(t) for t in threads])
    ax.set_ylabel("Threads")

    ax.set_title(title)

    cbar = plt.colorbar(im, ax=ax)
    cbar.set_label(metric_label)

    for iy, _t in enumerate(threads):
        for ix, _c in enumerate(chunks):
            val = matrix[iy][ix]
            label = "NA" if math.isnan(val) else f"{val:.1f}"
            ax.text(ix, iy, label, ha="center", va="center", fontsize=9)

    fig.tight_layout()
    outpath.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(outpath, dpi=180, bbox_inches="tight")
    plt.close(fig)


def make_scatter(
    rows: list[dict[str, Any]],
    outpath: Path,
    title: str,
    metric_key: str,
    metric_label: str,
) -> None:
    usable = [
        r for r in rows
        if r.get("n_threads") is not None
        and r.get("n_events") is not None
        and r.get("chunk_size") is not None
        and r.get(metric_key) is not None
    ]
    if not usable:
        return

    usable.sort(
        key=lambda r: (
            geometry_sort_key(str(r["geometry"])),
            int(r["n_events"]),
            int(r["n_threads"]),
            int(r["chunk_size"]),
        )
    )

    fig, ax = plt.subplots(figsize=(12, 6))
    x = list(range(len(usable)))
    y = [float(r[metric_key]) for r in usable]
    labels = [
        f"{r['geometry']}|e{int(r['n_events'])}|t{int(r['n_threads'])}|c{int(r['chunk_size'])}"
        for r in usable
    ]

    ax.scatter(x, y)
    ax.set_xticks(x)
    ax.set_xticklabels(labels, rotation=75, ha="right")
    ax.set_ylabel(metric_label)
    ax.set_title(title)
    fig.tight_layout()

    outpath.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(outpath, dpi=180, bbox_inches="tight")
    plt.close(fig)


def write_best_result(path: Path, rows: list[dict[str, Any]], metric_key: str, label: str) -> None:
    if not rows:
        path.write_text(f"No rows available for {label}.\n", encoding="utf-8")
        return

    usable = [r for r in rows if r.get(metric_key) is not None]
    if not usable:
        path.write_text(f"No usable rows for {label}.\n", encoding="utf-8")
        return

    best = min(usable, key=lambda r: float(r[metric_key]))
    txt = (
        f"Best result by {label}:\n"
        f"  threads            = {best['n_threads']}\n"
        f"  events             = {best['n_events']}\n"
        f"  chunk              = {best['chunk_size']}\n"
        f"  elapsed_wall_s     = {best.get('elapsed_wall_s')}\n"
        f"  total_turnaround_s = {best.get('total_turnaround_s')}\n"
        f"  queue_wait_s       = {best.get('queue_wait_s')}\n"
        f"  submit_epoch_s     = {best.get('submit_epoch_s')}\n"
        f"  start_epoch_s      = {best.get('start_epoch_s')}\n"
        f"  end_epoch_s        = {best.get('end_epoch_s')}\n"
        f"  geometry           = {best['geometry']}\n"
        f"  geometry_family    = {best['geometry_family']}\n"
        f"  gas                = {best['gas']}\n"
        f"  sense_voltage_V    = {best['sense_voltage_V']}\n"
        f"  field_voltage_V    = {best['field_voltage_V']}\n"
        f"  run_tag            = {best['run_tag']}\n"
        f"  source             = {best['source_file']}\n"
    )
    path.write_text(txt, encoding="utf-8")


def best_row_by_geometry_events(
    rows: list[dict[str, Any]],
    metric_key: str,
) -> list[dict[str, Any]]:
    best: dict[tuple[str, int], dict[str, Any]] = {}
    for r in rows:
        g = r.get("geometry")
        e = r.get("n_events")
        metric = r.get(metric_key)
        if g is None or e is None or metric is None:
            continue
        key = (str(g), int(e))
        if key not in best or float(metric) < float(best[key][metric_key]):
            best[key] = r
    result = list(best.values())
    result.sort(key=lambda r: (geometry_sort_key(str(r["geometry"])), int(r["n_events"])))
    return result


def baseline_one_thread_by_geometry_events(
    rows: list[dict[str, Any]],
    metric_key: str,
) -> dict[tuple[str, int], dict[str, Any]]:
    best: dict[tuple[str, int], dict[str, Any]] = {}
    for r in rows:
        if r.get("n_threads") != 1:
            continue
        g = r.get("geometry")
        e = r.get("n_events")
        metric = r.get(metric_key)
        if g is None or e is None or metric is None:
            continue
        key = (str(g), int(e))
        if key not in best or float(metric) < float(best[key][metric_key]):
            best[key] = r
    return best


def add_speedup_efficiency(
    rows: list[dict[str, Any]],
    metric_key: str,
) -> list[dict[str, Any]]:
    baselines = baseline_one_thread_by_geometry_events(rows, metric_key)
    out: list[dict[str, Any]] = []
    for r in rows:
        new_r = dict(r)
        g = r.get("geometry")
        e = r.get("n_events")
        t = r.get("n_threads")
        metric = r.get(metric_key)
        if g is None or e is None or t is None or metric is None:
            new_r["speedup_vs_best_t1"] = None
            new_r["efficiency_vs_best_t1"] = None
            out.append(new_r)
            continue

        base = baselines.get((str(g), int(e)))
        if base is None or base.get(metric_key) is None:
            new_r["speedup_vs_best_t1"] = None
            new_r["efficiency_vs_best_t1"] = None
            out.append(new_r)
            continue

        base_metric = float(base[metric_key])
        cur_metric = float(metric)
        if cur_metric <= 0.0:
            new_r["speedup_vs_best_t1"] = None
            new_r["efficiency_vs_best_t1"] = None
        else:
            speedup = base_metric / cur_metric
            efficiency = speedup / float(t)
            new_r["speedup_vs_best_t1"] = speedup
            new_r["efficiency_vs_best_t1"] = efficiency
        out.append(new_r)
    return out


def make_geometry_events_heatmap(
    rows: list[dict[str, Any]],
    outpath: Path,
    title: str,
    metric_key: str,
    metric_label: str,
    fmt: str = "{:.1f}",
) -> None:
    usable = [r for r in rows if r.get(metric_key) is not None and r.get("n_events") is not None]
    if not usable:
        return

    geometries = sorted({str(r["geometry"]) for r in usable}, key=geometry_sort_key)
    events_values = sorted({int(r["n_events"]) for r in usable})

    matrix: list[list[float]] = []
    for g in geometries:
        row: list[float] = []
        for e in events_values:
            match = [r for r in usable if str(r["geometry"]) == g and int(r["n_events"]) == e]
            if not match:
                row.append(math.nan)
            else:
                row.append(float(match[0][metric_key]))
        matrix.append(row)

    fig, ax = plt.subplots(figsize=(1.5 * len(events_values) + 3.5, 0.8 * len(geometries) + 2.5))
    im = ax.imshow(matrix, aspect="auto", interpolation="nearest")

    ax.set_xticks(range(len(events_values)))
    ax.set_xticklabels([str(e) for e in events_values])
    ax.set_xlabel("Events")

    ax.set_yticks(range(len(geometries)))
    ax.set_yticklabels(geometries)
    ax.set_ylabel("Geometry")

    ax.set_title(title)
    cbar = plt.colorbar(im, ax=ax)
    cbar.set_label(metric_label)

    for iy, _g in enumerate(geometries):
        for ix, _e in enumerate(events_values):
            val = matrix[iy][ix]
            label = "NA" if math.isnan(val) else fmt.format(val)
            ax.text(ix, iy, label, ha="center", va="center", fontsize=8)

    fig.tight_layout()
    outpath.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(outpath, dpi=180, bbox_inches="tight")
    plt.close(fig)


def make_geometry_events_config_label_heatmap(
    rows: list[dict[str, Any]],
    outpath: Path,
    title: str,
    label_kind: str,
) -> None:
    usable = [r for r in rows if r.get("n_events") is not None]
    if not usable:
        return

    geometries = sorted({str(r["geometry"]) for r in usable}, key=geometry_sort_key)
    events_values = sorted({int(r["n_events"]) for r in usable})

    fig, ax = plt.subplots(figsize=(1.6 * len(events_values) + 3.5, 0.8 * len(geometries) + 2.5))
    ax.set_xlim(-0.5, len(events_values) - 0.5)
    ax.set_ylim(len(geometries) - 0.5, -0.5)

    ax.set_xticks(range(len(events_values)))
    ax.set_xticklabels([str(e) for e in events_values])
    ax.set_xlabel("Events")

    ax.set_yticks(range(len(geometries)))
    ax.set_yticklabels(geometries)
    ax.set_ylabel("Geometry")
    ax.set_title(title)

    for iy, g in enumerate(geometries):
        for ix, e in enumerate(events_values):
            match = [r for r in usable if str(r["geometry"]) == g and int(r["n_events"]) == e]
            ax.add_patch(plt.Rectangle((ix - 0.5, iy - 0.5), 1.0, 1.0, fill=False))
            if not match:
                label = "NA"
            else:
                r = match[0]
                if label_kind == "threads":
                    label = str(r.get("n_threads"))
                elif label_kind == "chunk":
                    label = str(r.get("chunk_size"))
                else:
                    raise ValueError(f"Unknown label_kind: {label_kind}")
            ax.text(ix, iy, label, ha="center", va="center", fontsize=9)

    fig.tight_layout()
    outpath.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(outpath, dpi=180, bbox_inches="tight")
    plt.close(fig)


def write_per_geometry_best_summary(
    path: Path,
    rows: list[dict[str, Any]],
    metric_key: str,
    title: str,
) -> None:
    grouped: dict[str, list[dict[str, Any]]] = defaultdict(list)
    for r in rows:
        if r.get(metric_key) is None:
            continue
        grouped[str(r["geometry"])].append(r)

    lines = [title, ""]
    if not grouped:
        lines.append("No usable rows.")
        path.write_text("\n".join(lines) + "\n", encoding="utf-8")
        return

    for geometry in sorted(grouped.keys(), key=geometry_sort_key):
        best = min(grouped[geometry], key=lambda r: float(r[metric_key]))
        lines.extend(
            [
                f"{geometry}",
                f"  geometry_family    = {best.get('geometry_family')}",
                f"  n_threads          = {best.get('n_threads')}",
                f"  n_events           = {best.get('n_events')}",
                f"  chunk_size         = {best.get('chunk_size')}",
                f"  elapsed_wall_s     = {best.get('elapsed_wall_s')}",
                f"  total_turnaround_s = {best.get('total_turnaround_s')}",
                f"  queue_wait_s       = {best.get('queue_wait_s')}",
                f"  speedup_vs_best_t1 = {best.get('speedup_vs_best_t1')}",
                f"  efficiency_vs_t1   = {best.get('efficiency_vs_best_t1')}",
                f"  run_tag            = {best.get('run_tag')}",
                f"  source             = {best.get('source_file')}",
                "",
            ]
        )

    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Collect Condor .out timing lines and plot MT benchmark heatmaps."
    )
    parser.add_argument(
        "--input-root",
        required=True,
        help="Root directory to scan recursively, usually condor_logs/",
    )
    parser.add_argument(
        "--output-dir",
        required=True,
        help="Directory to write CSV summary and plots.",
    )
    parser.add_argument("--geometry", default=None, help="Single geometry filter")
    parser.add_argument("--geometries", default=None, help="Comma-separated geometry filters")
    parser.add_argument("--gas", default=None, help="Single gas filter")
    parser.add_argument("--gases", default=None, help="Comma-separated gas filters")
    parser.add_argument("--sense-voltage", type=float, default=None)
    parser.add_argument("--field-voltage", type=float, default=None)
    parser.add_argument("--events", type=int, default=None, help="Optional fixed events filter")
    parser.add_argument(
        "--include-nonzero-exit",
        action="store_true",
        help="Include nonzero-exit jobs in the plotting/filter output.",
    )
    args = parser.parse_args()

    input_root = Path(args.input_root).resolve()
    output_dir = Path(args.output_dir).resolve()

    geometries = parse_csv_list(args.geometries)
    if args.geometry:
        geometries.append(args.geometry)
    geometries = sorted(set(geometries), key=geometry_sort_key)

    gases = parse_csv_list(args.gases)
    if args.gas:
        gases.append(args.gas)
    gases = sorted(set(gases))

    out_files = discover_out_files(input_root)
    rows: list[dict[str, Any]] = []
    for p in out_files:
        row = find_job_timing_line(p)
        if row is not None:
            rows.append(row)

    rows = deduplicate_rows(rows)
    write_csv(output_dir / "all_job_timings.csv", rows)

    filtered = filter_rows(
        rows,
        geometries=geometries,
        gases=gases,
        sense_voltage=args.sense_voltage,
        field_voltage=args.field_voltage,
        events=args.events,
        exit_code_only_zero=not args.include_nonzero_exit,
    )
    filtered = add_speedup_efficiency(filtered, "elapsed_wall_s")
    write_csv(output_dir / "filtered_job_timings.csv", filtered)

    filtered_best_wall = aggregate_best_by_metric(filtered, "elapsed_wall_s")
    filtered_best_wall = add_speedup_efficiency(filtered_best_wall, "elapsed_wall_s")

    filtered_best_total = aggregate_best_by_metric(filtered, "total_turnaround_s")
    filtered_best_total = add_speedup_efficiency(filtered_best_total, "total_turnaround_s")

    write_csv(output_dir / "filtered_best_wall_job_timings.csv", filtered_best_wall)
    write_csv(output_dir / "filtered_best_total_job_timings.csv", filtered_best_total)

    if not filtered:
        print("No matching timing rows found.")
        print(f"Wrote {output_dir / 'all_job_timings.csv'}")
        print(f"Wrote {output_dir / 'filtered_job_timings.csv'}")
        print(f"Wrote {output_dir / 'filtered_best_wall_job_timings.csv'}")
        print(f"Wrote {output_dir / 'filtered_best_total_job_timings.csv'}")
        return 0

    events_values_wall = sorted({
        int(r["n_events"]) for r in filtered_best_wall if r.get("n_events") is not None
    })
    events_values_total = sorted({
        int(r["n_events"]) for r in filtered_best_total if r.get("n_events") is not None
    })

    base_title = "MT benchmark"
    if geometries:
        base_title += f" | geometries={','.join(geometries)}"
    if gases:
        base_title += f" | gases={','.join(gases)}"
    if args.sense_voltage is not None:
        base_title += f" | Vs={args.sense_voltage:g} V"
    if args.field_voltage is not None:
        base_title += f" | Vf={args.field_voltage:g} V"
    if args.events is not None:
        base_title += f" | events={args.events}"

    # Global maps
    for e in events_values_wall:
        make_heatmap(
            [r for r in filtered_best_wall if int(r["n_events"]) == e],
            e,
            output_dir / f"heatmap_wall_events_{e}.png",
            f"{base_title} | wall time | events={e}",
            "elapsed_wall_s",
            "Elapsed wall time [s]",
        )

    for e in events_values_total:
        make_heatmap(
            [r for r in filtered_best_total if int(r["n_events"]) == e],
            e,
            output_dir / f"heatmap_total_events_{e}.png",
            f"{base_title} | total turnaround | events={e}",
            "total_turnaround_s",
            "Total turnaround time [s]",
        )

    # Per-geometry maps
    geometries_present = sorted(
        {str(r["geometry"]) for r in filtered},
        key=geometry_sort_key,
    )
    for geometry in geometries_present:
        geom_rows_wall = [r for r in filtered_best_wall if str(r["geometry"]) == geometry]
        geom_rows_total = [r for r in filtered_best_total if str(r["geometry"]) == geometry]

        geom_events_wall = sorted({
            int(r["n_events"]) for r in geom_rows_wall if r.get("n_events") is not None
        })
        geom_events_total = sorted({
            int(r["n_events"]) for r in geom_rows_total if r.get("n_events") is not None
        })

        geom_slug = safe_slug(geometry)

        for e in geom_events_wall:
            make_heatmap(
                geom_rows_wall,
                e,
                output_dir / f"{geom_slug}__heatmap_wall_events_{e}.png",
                f"{base_title} | {geometry} | wall time | events={e}",
                "elapsed_wall_s",
                "Elapsed wall time [s]",
            )

        for e in geom_events_total:
            make_heatmap(
                geom_rows_total,
                e,
                output_dir / f"{geom_slug}__heatmap_total_events_{e}.png",
                f"{base_title} | {geometry} | total turnaround | events={e}",
                "total_turnaround_s",
                "Total turnaround time [s]",
            )

    # Comparison summaries across geometries
    best_by_geom_events_wall = best_row_by_geometry_events(filtered_best_wall, "elapsed_wall_s")
    best_by_geom_events_wall = add_speedup_efficiency(best_by_geom_events_wall, "elapsed_wall_s")
    write_csv(output_dir / "best_by_geometry_events_wall.csv", best_by_geom_events_wall)

    make_geometry_events_heatmap(
        best_by_geom_events_wall,
        output_dir / "compare_best_wall_by_geometry_events.png",
        f"{base_title} | best wall time by geometry/events",
        "elapsed_wall_s",
        "Best elapsed wall time [s]",
    )

    make_geometry_events_heatmap(
        best_by_geom_events_wall,
        output_dir / "compare_best_speedup_by_geometry_events.png",
        f"{base_title} | best speedup vs best t=1 by geometry/events",
        "speedup_vs_best_t1",
        "Speedup vs best 1-thread baseline",
        fmt="{:.2f}",
    )

    make_geometry_events_heatmap(
        best_by_geom_events_wall,
        output_dir / "compare_best_efficiency_by_geometry_events.png",
        f"{base_title} | best efficiency vs best t=1 by geometry/events",
        "efficiency_vs_best_t1",
        "Parallel efficiency",
        fmt="{:.2f}",
    )

    make_geometry_events_config_label_heatmap(
        best_by_geom_events_wall,
        output_dir / "compare_best_threads_by_geometry_events.png",
        f"{base_title} | best threads by geometry/events",
        "threads",
    )

    make_geometry_events_config_label_heatmap(
        best_by_geom_events_wall,
        output_dir / "compare_best_chunk_by_geometry_events.png",
        f"{base_title} | best chunk by geometry/events",
        "chunk",
    )

    write_per_geometry_best_summary(
        output_dir / "per_geometry_best_wall_summary.txt",
        filtered_best_wall,
        "elapsed_wall_s",
        "Best wall-time configuration per geometry",
    )

    write_per_geometry_best_summary(
        output_dir / "per_geometry_best_total_summary.txt",
        filtered_best_total,
        "total_turnaround_s",
        "Best total-turnaround configuration per geometry",
    )

    # Scatters
    make_scatter(
        filtered_best_wall,
        output_dir / "scatter_wall_all_points.png",
        f"{base_title} | wall time",
        "elapsed_wall_s",
        "Elapsed wall time [s]",
    )

    make_scatter(
        filtered_best_total,
        output_dir / "scatter_total_all_points.png",
        f"{base_title} | total turnaround",
        "total_turnaround_s",
        "Total turnaround time [s]",
    )

    # Global best outputs
    write_best_result(
        output_dir / "best_wall_result.txt",
        filtered_best_wall,
        "elapsed_wall_s",
        "elapsed_wall_s",
    )
    write_best_result(
        output_dir / "best_total_result.txt",
        filtered_best_total,
        "total_turnaround_s",
        "total_turnaround_s",
    )

    print(f"Wrote {output_dir / 'all_job_timings.csv'}")
    print(f"Wrote {output_dir / 'filtered_job_timings.csv'}")
    print(f"Wrote {output_dir / 'filtered_best_wall_job_timings.csv'}")
    print(f"Wrote {output_dir / 'filtered_best_total_job_timings.csv'}")
    print(f"Wrote {output_dir / 'best_by_geometry_events_wall.csv'}")
    print(f"Wrote {output_dir / 'best_wall_result.txt'}")
    print(f"Wrote {output_dir / 'best_total_result.txt'}")
    print(f"Wrote {output_dir / 'per_geometry_best_wall_summary.txt'}")
    print(f"Wrote {output_dir / 'per_geometry_best_total_summary.txt'}")
    print(f"Wrote {output_dir / 'compare_best_wall_by_geometry_events.png'}")
    print(f"Wrote {output_dir / 'compare_best_speedup_by_geometry_events.png'}")
    print(f"Wrote {output_dir / 'compare_best_efficiency_by_geometry_events.png'}")
    print(f"Wrote {output_dir / 'compare_best_threads_by_geometry_events.png'}")
    print(f"Wrote {output_dir / 'compare_best_chunk_by_geometry_events.png'}")
    for e in events_values_wall:
        print(f"Wrote {output_dir / f'heatmap_wall_events_{e}.png'}")
    for e in events_values_total:
        print(f"Wrote {output_dir / f'heatmap_total_events_{e}.png'}")
    for geometry in geometries_present:
        geom_slug = safe_slug(geometry)
        geom_events_wall = sorted({
            int(r["n_events"])
            for r in filtered_best_wall
            if str(r["geometry"]) == geometry and r.get("n_events") is not None
        })
        geom_events_total = sorted({
            int(r["n_events"])
            for r in filtered_best_total
            if str(r["geometry"]) == geometry and r.get("n_events") is not None
        })
        for e in geom_events_wall:
            print(f"Wrote {output_dir / f'{geom_slug}__heatmap_wall_events_{e}.png'}")
        for e in geom_events_total:
            print(f"Wrote {output_dir / f'{geom_slug}__heatmap_total_events_{e}.png'}")
    print(f"Wrote {output_dir / 'scatter_wall_all_points.png'}")
    print(f"Wrote {output_dir / 'scatter_total_all_points.png'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())