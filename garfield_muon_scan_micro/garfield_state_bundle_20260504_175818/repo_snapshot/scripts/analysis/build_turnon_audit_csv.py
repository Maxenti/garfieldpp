#!/usr/bin/env python3

from __future__ import annotations

import argparse
import csv
import json
import math
import re
from pathlib import Path
from typing import Any, Dict, Iterable, List, Optional, Tuple


# -----------------------------------------------------------------------------
# Canonical field helpers
# -----------------------------------------------------------------------------

ALIASES = {
    "batch": ["batch", "batch_name", "run_batch", "batch_prefix_from_path"],
    "geometry": ["geometry", "geometry_name", "preset", "preset_name"],
    "gas": ["gas", "gas_name", "gas_type"],
    "orientation": ["orientation", "track_orientation", "crossing_orientation"],
    "sense_voltage": ["sense_voltage", "sense_voltage_V", "high_voltage_V", "voltage", "voltage_V"],
    "field_voltage": ["field_voltage", "field_voltage_V"],
    "plot_name": ["plot_name", "name", "plot", "figure_name"],
    "png_path": ["png_path", "image_path", "path", "file_path", "output_png"],
}

SIM_NUMERIC_KEYS = [
    "n_clusters",
    "n_primary_electrons",
    "n_avalanche_electrons",
    "effective_gain",
    "created_charge_C",
    "collected_charge_C",
    "raw_peak_V",
    "shaped_peak_V",
    "noisy_shaped_peak_V",
    "scope_noise_rms_V",
    "scope_snr",
    "visible",
    "wire_surface_field_kV_per_cm",
    "surface_field_kV_per_cm",
]

FIELD_METRIC_KEYS = [
    "wire_surface_field_kV_per_cm",
    "surface_field_kV_per_cm",
    "threshold_radius_cm",
    "threshold_radius_mm",
    "threshold_radius_um",
    "threshold_radius_m",
]

PLOT_NAMES_OF_INTEREST = {
    "radial_field_profiles_raw",
    "radial_field_profiles_compensated",
    "radial_field_directional_spread",
    "threshold_radius_map",
    "field_magnitude_log10",
}


def to_str(x: Any) -> str:
    return str(x).strip()


def try_float(x: Any) -> Optional[float]:
    if x is None:
        return None
    if isinstance(x, (int, float)):
        return float(x)
    s = str(x).strip()
    if s == "":
        return None
    s2 = s.replace("V", "").replace("v", "").strip()
    try:
        return float(s2)
    except Exception:
        return None


def maybe_int_like(x: Any) -> Any:
    f = try_float(x)
    if f is None:
        return x
    if abs(f - round(f)) < 1e-9:
        return int(round(f))
    return f


def get_first_present(d: Dict[str, Any], keys: List[str]) -> Any:
    for k in keys:
        if k in d and d[k] is not None and d[k] != "":
            return d[k]
    return None


def canon(d: Dict[str, Any]) -> Dict[str, Any]:
    out = dict(d)
    for k, aliases in ALIASES.items():
        val = get_first_present(d, aliases)
        if val is not None:
            out[k] = val
    if "sense_voltage" in out:
        out["sense_voltage"] = maybe_int_like(out["sense_voltage"])
    if "field_voltage" in out:
        out["field_voltage"] = maybe_int_like(out["field_voltage"])
    return out


def parse_csv_list(x: Optional[str]) -> Optional[List[str]]:
    if x is None:
        return None
    vals = [v.strip() for v in x.split(",") if v.strip()]
    return vals or None


def matches(value: Any, allowed: Optional[List[str]]) -> bool:
    if allowed is None:
        return True
    if value is None:
        return False
    s = str(value)
    return s in allowed


def extract_dicts(obj: Any) -> Iterable[Dict[str, Any]]:
    if isinstance(obj, dict):
        yield obj
        for v in obj.values():
            yield from extract_dicts(v)
    elif isinstance(obj, list):
        for x in obj:
            yield from extract_dicts(x)


def load_json(path: Path) -> Optional[Any]:
    try:
        with path.open("r", encoding="utf-8") as f:
            return json.load(f)
    except Exception:
        return None


# -----------------------------------------------------------------------------
# Field-debug collection
# -----------------------------------------------------------------------------

def infer_from_path(png_path: Path, fd_root: Path) -> Dict[str, Any]:
    rel = png_path.relative_to(fd_root)
    parts = rel.parts

    out: Dict[str, Any] = {
        "png_path": str(png_path),
        "plot_name": png_path.stem,
    }

    if len(parts) >= 1:
        out["batch"] = parts[0]
    if len(parts) >= 5:
        out["geometry"] = parts[1]
        out["gas"] = parts[2]
        out["orientation"] = parts[3]

    joined = "/".join(parts)
    m = re.search(r"Vs(-?\d+)", joined)
    if m:
        out["sense_voltage"] = int(m.group(1))
    m = re.search(r"Vf(-?\d+)", joined)
    if m:
        out["field_voltage"] = int(m.group(1))

    m = re.search(r"voltage_(\d+)V", joined)
    if m and "sense_voltage" not in out:
        out["sense_voltage"] = int(m.group(1))
    m = re.search(r"field_voltage_(\d+)V", joined)
    if m and "field_voltage" not in out:
        out["field_voltage"] = int(m.group(1))

    return canon(out)


def best_field_metadata(png_path: Path, fd_root: Path) -> Dict[str, Any]:
    fallback = infer_from_path(png_path, fd_root)
    best = dict(fallback)
    best_score = -1

    candidates = []
    stem_json = png_path.with_suffix(".json")
    if stem_json.exists():
        candidates.append(stem_json)
    manifest_json = png_path.parent / "manifest.json"
    if manifest_json.exists():
        candidates.append(manifest_json)
    candidates.extend(sorted(png_path.parent.glob("*.json")))

    seen = set()
    unique_candidates = []
    for c in candidates:
        if c not in seen:
            unique_candidates.append(c)
            seen.add(c)

    for jp in unique_candidates:
        obj = load_json(jp)
        if obj is None:
            continue
        for d in extract_dicts(obj):
            cd = canon(d)
            score = 0
            if cd.get("png_path") == str(png_path):
                score += 100
            elif Path(str(cd.get("png_path", ""))).name == png_path.name:
                score += 50
            if cd.get("plot_name") == png_path.stem:
                score += 10
            if score > best_score:
                merged = dict(fallback)
                merged.update(cd)
                best = canon(merged)
                best_score = score

    best["png_path"] = str(png_path)
    return best


def collect_field_debug_rows(
    fd_root: Path,
    geometries: Optional[List[str]],
    gases: Optional[List[str]],
    orientations: Optional[List[str]],
) -> List[Dict[str, Any]]:
    rows: List[Dict[str, Any]] = []

    for png_path in sorted(fd_root.rglob("*.png")):
        md = best_field_metadata(png_path, fd_root)

        if not matches(md.get("geometry"), geometries):
            continue
        if not matches(md.get("gas"), gases):
            continue
        if not matches(md.get("orientation"), orientations):
            continue

        if md.get("plot_name") not in PLOT_NAMES_OF_INTEREST:
            continue

        row = {
            "batch": md.get("batch"),
            "geometry": md.get("geometry"),
            "gas": md.get("gas"),
            "orientation": md.get("orientation"),
            "sense_voltage": md.get("sense_voltage"),
            "field_voltage": md.get("field_voltage"),
            "plot_name": md.get("plot_name"),
            "png_path": md.get("png_path"),
        }

        for k in FIELD_METRIC_KEYS:
            if k in md:
                row[k] = md.get(k)

        rows.append(row)

    return rows


def pivot_field_rows(rows: List[Dict[str, Any]]) -> List[Dict[str, Any]]:
    grouped: Dict[Tuple[Any, Any, Any, Any, Any, Any], Dict[str, Any]] = {}

    for r in rows:
        key = (
            r.get("batch"),
            r.get("geometry"),
            r.get("gas"),
            r.get("orientation"),
            r.get("sense_voltage"),
            r.get("field_voltage"),
        )
        if key not in grouped:
            grouped[key] = {
                "batch": r.get("batch"),
                "geometry": r.get("geometry"),
                "gas": r.get("gas"),
                "orientation": r.get("orientation"),
                "sense_voltage": r.get("sense_voltage"),
                "field_voltage": r.get("field_voltage"),
            }

        plot_name = r.get("plot_name")
        if plot_name:
            grouped[key][f"{plot_name}_png"] = r.get("png_path")

        for k in FIELD_METRIC_KEYS:
            if r.get(k) is not None and grouped[key].get(k) is None:
                grouped[key][k] = r.get(k)

    return list(grouped.values())


# -----------------------------------------------------------------------------
# Visibility / simulation collection
# -----------------------------------------------------------------------------

def row_has_sim_content(row: Dict[str, Any]) -> bool:
    keys = set(row.keys())

    has_geometry = any(k in keys for k in ["geometry", "geometry_name", "geometry_group", "wire_family"])
    has_gas = any(k in keys for k in ["gas", "gas_name"])
    has_voltage = any(k in keys for k in ["sense_voltage", "sense_voltage_V", "high_voltage_V", "voltage_V"])
    has_sim = any(k in keys for k in (
        SIM_NUMERIC_KEYS + [
            "event_visible_fraction",
            "event_peak_mean_V",
            "event_peak_median_V",
            "event_gain_mean",
            "event_gain_median",
            "event_collected_charge_mean_C",
            "event_collected_charge_median_C",
        ]
    ))

    return has_geometry and has_gas and has_voltage and has_sim


def collect_sim_rows_from_csv(
    path: Path,
    geometries: Optional[List[str]],
    gases: Optional[List[str]],
    orientations: Optional[List[str]],
) -> List[Dict[str, Any]]:
    out: List[Dict[str, Any]] = []
    try:
        with path.open("r", encoding="utf-8", newline="") as f:
            reader = csv.DictReader(f)
            if reader.fieldnames is None:
                return out
            for raw in reader:
                cd = canon(raw)

                if not matches(cd.get("geometry"), geometries):
                    continue
                if not matches(cd.get("gas"), gases):
                    continue
                if not matches(cd.get("orientation"), orientations):
                    continue

                if not row_has_sim_content(cd):
                    continue

                row = {
                    "source_csv": str(path),
                    "batch": cd.get("batch"),
                    "geometry": cd.get("geometry") or cd.get("geometry_name") or cd.get("geometry_group") or cd.get("wire_family"),
                    "gas": cd.get("gas") or cd.get("gas_name"),
                    "orientation": cd.get("orientation") or cd.get("orientation_name"),
                    "sense_voltage": maybe_int_like(cd.get("sense_voltage") if cd.get("sense_voltage") is not None else cd.get("sense_voltage_V")),
                    "field_voltage": maybe_int_like(cd.get("field_voltage") if cd.get("field_voltage") is not None else cd.get("field_voltage_V")),
                    "distance_cm": cd.get("distance_cm"),
                }
                for k in SIM_NUMERIC_KEYS:
                    if k in cd and cd[k] not in (None, ""):
                        row[k] = cd[k]

                for k in [
                    "success",
                    "event_aggregates_available",
                    "event_n_total",
                    "event_n_visible",
                    "event_visible_fraction",
                    "event_peak_mean_V",
                    "event_peak_median_V",
                    "event_peak_p75_V",
                    "event_peak_p90_V",
                    "event_snr_mean",
                    "event_snr_median",
                    "event_gain_mean",
                    "event_gain_median",
                    "event_collected_charge_mean_C",
                    "event_collected_charge_median_C",
                ]:
                    if k in cd and cd[k] not in (None, ""):
                        row[k] = cd[k]

                out.append(row)
    except Exception:
        return out
    return out


def collect_sim_rows_from_json(
    path: Path,
    geometries: Optional[List[str]],
    gases: Optional[List[str]],
    orientations: Optional[List[str]],
) -> List[Dict[str, Any]]:
    out: List[Dict[str, Any]] = []
    obj = load_json(path)
    if obj is None:
        return out

    for d in extract_dicts(obj):
        cd = canon(d)

        if not matches(cd.get("geometry"), geometries):
            continue
        if not matches(cd.get("gas"), gases):
            continue
        if not matches(cd.get("orientation"), orientations):
            continue

        if not row_has_sim_content(cd):
            continue

        row = {
            "source_json": str(path),
            "batch": cd.get("batch"),
            "geometry": cd.get("geometry"),
            "gas": cd.get("gas"),
            "orientation": cd.get("orientation"),
            "sense_voltage": maybe_int_like(cd.get("sense_voltage")),
            "field_voltage": maybe_int_like(cd.get("field_voltage")),
        }
        for k in SIM_NUMERIC_KEYS:
            if k in cd and cd[k] not in (None, ""):
                row[k] = cd[k]
        out.append(row)

    return out


def dedupe_sim_rows(rows: List[Dict[str, Any]]) -> List[Dict[str, Any]]:
    seen = set()
    out = []
    for r in rows:
        key = (
            r.get("batch"),
            r.get("geometry"),
            r.get("gas"),
            r.get("orientation"),
            r.get("sense_voltage"),
            r.get("field_voltage"),
            r.get("n_clusters"),
            r.get("n_primary_electrons"),
            r.get("n_avalanche_electrons"),
            r.get("effective_gain"),
            r.get("created_charge_C"),
            r.get("collected_charge_C"),
            r.get("raw_peak_V"),
            r.get("shaped_peak_V"),
            r.get("noisy_shaped_peak_V"),
            r.get("scope_snr"),
            r.get("visible"),
        )
        if key in seen:
            continue
        seen.add(key)
        out.append(r)
    return out


# -----------------------------------------------------------------------------
# Merge
# -----------------------------------------------------------------------------

def merge_sim_and_field(
    sim_rows: List[Dict[str, Any]],
    field_rows: List[Dict[str, Any]],
) -> List[Dict[str, Any]]:
    field_map: Dict[Tuple[Any, Any, Any, Any, Any, Any], Dict[str, Any]] = {}

    for fr in field_rows:
        key = (
            fr.get("geometry"),
            fr.get("gas"),
            fr.get("orientation"),
            fr.get("sense_voltage"),
            fr.get("field_voltage"),
        )
        field_map[key] = fr

    merged: List[Dict[str, Any]] = []
    for sr in sim_rows:
        key = (
            sr.get("geometry"),
            sr.get("gas"),
            sr.get("orientation"),
            sr.get("sense_voltage"),
            sr.get("field_voltage"),
        )
        row = dict(sr)
        fr = field_map.get(key, {})
        for k, v in fr.items():
            if k not in row or row[k] in (None, ""):
                row[k] = v
        merged.append(row)

    return merged


def write_csv(path: Path, rows: List[Dict[str, Any]]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    fieldnames: List[str] = []
    seen = set()
    for r in rows:
        for k in r.keys():
            if k not in seen:
                seen.add(k)
                fieldnames.append(k)

    with path.open("w", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=fieldnames)
        writer.writeheader()
        for r in rows:
            writer.writerow(r)


# -----------------------------------------------------------------------------
# Main
# -----------------------------------------------------------------------------

def main() -> int:
    ap = argparse.ArgumentParser(description="Build single-wire turn-on audit CSVs from Garfield outputs.")
    ap.add_argument("--fd-root", required=True, type=Path)
    ap.add_argument("--vis-root", required=True, type=Path)
    ap.add_argument("--output-dir", required=True, type=Path)
    ap.add_argument("--geometries", type=str, default=None)
    ap.add_argument("--gases", type=str, default=None)
    ap.add_argument("--orientations", type=str, default=None)
    args = ap.parse_args()

    geometries = parse_csv_list(args.geometries)
    gases = parse_csv_list(args.gases)
    orientations = parse_csv_list(args.orientations)

    print(f"[INFO] Field-debug root: {args.fd_root}")
    print(f"[INFO] Visibility root: {args.vis_root}")
    print(f"[INFO] Output dir: {args.output_dir}")

    field_rows_long = collect_field_debug_rows(
        fd_root=args.fd_root,
        geometries=geometries,
        gases=gases,
        orientations=orientations,
    )
    print(f"[INFO] Collected {len(field_rows_long)} field-debug long rows")

    field_rows_pivot = pivot_field_rows(field_rows_long)
    print(f"[INFO] Pivoted to {len(field_rows_pivot)} field-debug key rows")

    sim_rows: List[Dict[str, Any]] = []
    for path in sorted(args.vis_root.rglob("*.csv")):
        sim_rows.extend(
            collect_sim_rows_from_csv(
                path=path,
                geometries=geometries,
                gases=gases,
                orientations=orientations,
            )
        )
    for path in sorted(args.vis_root.rglob("*.json")):
        sim_rows.extend(
            collect_sim_rows_from_json(
                path=path,
                geometries=geometries,
                gases=gases,
                orientations=orientations,
            )
        )

    sim_rows = dedupe_sim_rows(sim_rows)
    print(f"[INFO] Collected {len(sim_rows)} unique sim rows")

    merged_rows = merge_sim_and_field(sim_rows=sim_rows, field_rows=field_rows_pivot)
    print(f"[INFO] Merged to {len(merged_rows)} rows")

    outdir = args.output_dir
    write_csv(outdir / "field_debug_long.csv", field_rows_long)
    write_csv(outdir / "field_debug_pivot.csv", field_rows_pivot)
    write_csv(outdir / "visibility_sim_rows.csv", sim_rows)
    write_csv(outdir / "turnon_audit_merged.csv", merged_rows)

    print(f"[INFO] Wrote: {outdir / 'field_debug_long.csv'}")
    print(f"[INFO] Wrote: {outdir / 'field_debug_pivot.csv'}")
    print(f"[INFO] Wrote: {outdir / 'visibility_sim_rows.csv'}")
    print(f"[INFO] Wrote: {outdir / 'turnon_audit_merged.csv'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
