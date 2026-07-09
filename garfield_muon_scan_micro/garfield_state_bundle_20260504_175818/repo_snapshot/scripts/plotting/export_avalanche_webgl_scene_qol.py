#!/usr/bin/env python3
from __future__ import annotations

import argparse
import colorsys
import json
import math
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path
from typing import Any

import numpy as np


TIME_FIELD_CANDIDATES = ["t_ns", "time_ns", "time", "t"]

UNIT_FACTORS = {
    "cm": 1.0,
    "mm": 10.0,
    "um": 10000.0,
}

TAB10_HEX = [
    "#1f77b4", "#ff7f0e", "#2ca02c", "#d62728", "#9467bd",
    "#8c564b", "#e377c2", "#7f7f7f", "#bcbd22", "#17becf",
]

TAB20_HEX = [
    "#1f77b4", "#aec7e8", "#ff7f0e", "#ffbb78", "#2ca02c",
    "#98df8a", "#d62728", "#ff9896", "#9467bd", "#c5b0d5",
    "#8c564b", "#c49c94", "#e377c2", "#f7b6d2", "#7f7f7f",
    "#c7c7c7", "#bcbd22", "#dbdb8d", "#17becf", "#9edae5",
]


@dataclass
class Track:
    key: tuple[int, int, int]
    event_idx: int
    seed_idx: int
    local_track_idx: int
    points_xyz_cm: np.ndarray
    times: np.ndarray
    point_idx: np.ndarray
    terminal_wire: str
    seed_xyz_cm: np.ndarray | None


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(
        description=(
            "Export merged Garfield JSONL into a high-performance WebGL scene "
            "using metadata JSON plus binary numeric buffers."
        )
    )

    p.add_argument("--input", required=True, help="Input merged JSONL.")
    p.add_argument("--outdir", required=True, help="Output directory.")

    p.add_argument("--show-wires", action="store_true", help="Include static wire overlay objects.")
    p.add_argument(
        "--wire-source",
        choices=["geometry_header", "none"],
        default="geometry_header",
        help="Source for wire overlay. geometry_header reads wires from the JSONL geometry_header.",
    )
    p.add_argument(
        "--wire-z-mode",
        choices=["track_bounds", "geometry_full", "manual"],
        default="track_bounds",
        help=(
            "How to choose displayed wire z extent. track_bounds uses the plotted trajectory z bounds; "
            "geometry_full uses +/- half_length_cm from geometry_header; manual uses --wire-z-min/--wire-z-max."
        ),
    )
    p.add_argument("--wire-z-min", type=float, default=-1.0, help="Manual wire z minimum in display units.")
    p.add_argument("--wire-z-max", type=float, default=1.0, help="Manual wire z maximum in display units.")
    p.add_argument("--wire-line-width", type=float, default=2.0, help="Wire line width for line-render mode.")

    # New QoL wire-rendering controls.  These are scene defaults; the generated HTML also exposes them.
    p.add_argument(
        "--wire-render-mode",
        choices=["line", "cylinder"],
        default="cylinder",
        help="Default HTML wire renderer. cylinder supports realistic/display radii; line is faster but radiusless.",
    )
    p.add_argument(
        "--wire-radius-mode",
        choices=["visible", "realistic"],
        default="visible",
        help="Default HTML wire radius mode for cylinder rendering.",
    )
    p.add_argument(
        "--wire-visible-radius-scale",
        type=float,
        default=50.0,
        help="Multiplier applied to true wire radius in visible mode before applying the minimum radius.",
    )
    p.add_argument(
        "--wire-min-visible-radius",
        type=float,
        default=0.05,
        help="Minimum displayed wire radius in current --unit-scale units for visible mode.",
    )
    p.add_argument(
        "--wire-cylinder-segments",
        type=int,
        default=24,
        help="Number of radial segments used for wire cylinders in the HTML viewer.",
    )

    p.add_argument("--track-kind", choices=["auto", "drift_line", "electron"], default="auto", help="Track family to export.")
    p.add_argument(
        "--time-mode",
        choices=["auto", "physical", "normalized"],
        default="auto",
        help="Playback time mode. auto prefers physical time fields and falls back to normalized point order.",
    )
    p.add_argument("--mode", choices=["trail", "cumulative", "head"], default="trail", help="Playback visibility mode.")
    p.add_argument(
        "--trail-window",
        type=float,
        default=0.10,
        help="Trail window in playback-time units: ns for physical time, fraction for normalized time.",
    )

    p.add_argument("--n-frames", type=int, default=180, help="Number of output frames.")
    p.add_argument("--fps", type=float, default=20.0, help="Recommended playback FPS.")

    p.add_argument("--max-tracks", type=int, default=0, help="Maximum tracks after filtering/striding. 0 means all.")
    p.add_argument("--track-stride", type=int, default=1, help="Keep every Nth track after sorting/filtering.")
    p.add_argument("--point-stride", type=int, default=1, help="Keep every Nth point along each track.")
    p.add_argument("--min-points", type=int, default=2, help="Minimum points required per track.")

    p.add_argument("--event-idx", type=int, default=-1, help="If >= 0, keep only tracks with this event_idx.")
    p.add_argument("--seed-start", type=int, default=-1, help="If >= 0, keep only tracks with seed_idx >= this value.")
    p.add_argument("--seed-stop", type=int, default=-1, help="If >= 0, keep only tracks with seed_idx <= this value.")
    p.add_argument("--terminal-wire", action="append", default=[], help="Keep only tracks whose terminal wire matches this label. Repeatable.")

    # New near-wire/focus controls.  Length values are in the chosen display unit, not cm.
    p.add_argument(
        "--focus-wire-label",
        default="",
        help="Initial wire label to focus the HTML camera on. Also used by --crop-to-focus-radius.",
    )
    p.add_argument(
        "--focus-radius",
        type=float,
        default=1.0,
        help="Initial camera/crop focus radius in current --unit-scale units.",
    )
    p.add_argument(
        "--crop-to-focus-radius",
        action="store_true",
        help=(
            "Crop track points to transverse radius around --focus-wire-label before writing the scene. "
            "Useful for true near-wire closeups. Requires --focus-wire-label."
        ),
    )
    p.add_argument(
        "--near-terminal-window",
        type=float,
        default=0.0,
        help=(
            "If >0, crop each trajectory to points within this transverse distance of its terminal wire. "
            "Distance is in current --unit-scale units. This is usually the best near-avalanche closeup mode."
        ),
    )

    p.add_argument("--color-mode", choices=["track", "seed", "terminal_wire"], default="terminal_wire", help="Coloring scheme.")
    p.add_argument("--unit-scale", choices=["cm", "mm", "um"], default="mm", help="Display units stored in the exported scene.")

    p.add_argument("--show-seeds", action="store_true", help="Include static seed markers.")
    p.add_argument("--show-heads", action="store_true", help="Include animated head markers.")

    p.add_argument("--title", default="Garfield WebGL Avalanche Viewer", help="Scene/viewer title.")
    p.add_argument("--scene-filename", default="scene.json", help="Metadata JSON filename.")
    p.add_argument("--html-filename", default="viewer.html", help="Viewer HTML filename.")
    p.add_argument("--summary-filename", default="scene_summary.json", help="Scene summary JSON filename.")

    p.add_argument("--segments-positions-filename", default="segments_positions.bin", help="Binary file for segment positions.")
    p.add_argument("--segments-colorids-filename", default="segments_color_ids.bin", help="Binary file for segment color IDs.")
    p.add_argument("--heads-positions-filename", default="heads_positions.bin", help="Binary file for head positions.")
    p.add_argument("--heads-colorids-filename", default="heads_color_ids.bin", help="Binary file for head color IDs.")
    p.add_argument("--seeds-positions-filename", default="seeds_positions.bin", help="Binary file for seed positions.")
    p.add_argument("--seeds-colorids-filename", default="seeds_color_ids.bin", help="Binary file for seed color IDs.")

    p.add_argument("--verbose", action="store_true", help="Print progress.")
    return p.parse_args()


def safe_float(value: Any, default: float = math.nan) -> float:
    try:
        return float(value)
    except Exception:
        return default


def safe_int(value: Any, default: int = -1) -> int:
    try:
        return int(value)
    except Exception:
        return default


def hex_to_rgb01(h: str) -> list[float]:
    h = h.strip().lstrip("#")
    if len(h) != 6:
        raise ValueError(f"Invalid hex color: {h}")
    return [int(h[0:2], 16) / 255.0, int(h[2:4], 16) / 255.0, int(h[4:6], 16) / 255.0]


def rgb01_to_hex(rgb: tuple[float, float, float]) -> str:
    def clamp01(x: float) -> float:
        return max(0.0, min(1.0, x))
    r = int(round(clamp01(rgb[0]) * 255.0))
    g = int(round(clamp01(rgb[1]) * 255.0))
    b = int(round(clamp01(rgb[2]) * 255.0))
    return f"#{r:02x}{g:02x}{b:02x}"


def make_track_palette(n: int) -> list[str]:
    if n <= 0:
        return []
    if n <= len(TAB20_HEX):
        return TAB20_HEX[:n]
    palette: list[str] = []
    for i in range(n):
        rgb = colorsys.hsv_to_rgb(i / max(1, n), 0.65, 0.90)
        palette.append(rgb01_to_hex(rgb))
    return palette


def load_jsonl(path: Path) -> list[dict[str, Any]]:
    rows: list[dict[str, Any]] = []
    with path.open("r", encoding="utf-8") as f:
        for line_no, line in enumerate(f, start=1):
            s = line.strip()
            if not s:
                continue
            try:
                rows.append(json.loads(s))
            except json.JSONDecodeError as exc:
                raise RuntimeError(f"Failed to parse JSON at {path}:{line_no}: {exc}") from exc
    return rows


def infer_track_kind(rows: list[dict[str, Any]]) -> str:
    has_drift = any(r.get("record_type") == "drift_line_point" for r in rows)
    has_ele = any(r.get("record_type") == "electron_point" for r in rows)
    if has_drift and not has_ele:
        return "drift_line"
    if has_ele and not has_drift:
        return "electron"
    if has_drift:
        return "drift_line"
    if has_ele:
        return "electron"
    raise RuntimeError("Could not infer track kind: no drift_line_point or electron_point rows found.")


def point_record_type(track_kind: str) -> str:
    return "electron_point" if track_kind == "electron" else "drift_line_point"


def local_track_index_name(track_kind: str) -> str:
    return "electron_idx" if track_kind == "electron" else "drift_line_idx"


def collect_seed_positions(rows: list[dict[str, Any]]) -> dict[tuple[int, int], np.ndarray]:
    out: dict[tuple[int, int], np.ndarray] = {}
    for row in rows:
        if row.get("record_type") != "seed":
            continue
        key = (safe_int(row.get("event_idx")), safe_int(row.get("seed_idx")))
        x, y, z = safe_float(row.get("x_cm")), safe_float(row.get("y_cm")), safe_float(row.get("z_cm"))
        if math.isfinite(x) and math.isfinite(y) and math.isfinite(z):
            out[key] = np.array([x, y, z], dtype=np.float32)
    return out


def detect_time_field(rows: list[dict[str, Any]], rec_type: str) -> str | None:
    for candidate in TIME_FIELD_CANDIDATES:
        found_any = False
        all_finite = True
        for row in rows:
            if row.get("record_type") != rec_type:
                continue
            if candidate in row:
                found_any = True
                if not math.isfinite(safe_float(row.get(candidate))):
                    all_finite = False
                    break
        if found_any and all_finite:
            return candidate
    return None


def find_geometry_header(rows: list[dict[str, Any]]) -> dict[str, Any] | None:
    for row in rows:
        if row.get("record_type") == "geometry_header":
            return row
    return None


def wire_lookup_cm_from_geometry_header(geometry_header: dict[str, Any] | None) -> dict[str, dict[str, Any]]:
    if geometry_header is None:
        return {}
    raw_wires = geometry_header.get("wires", [])
    if not isinstance(raw_wires, list):
        return {}
    readout_labels = set(str(x) for x in geometry_header.get("readout_wire_labels", []) if x is not None)
    primary_label = str(geometry_header.get("primary_readout_wire_label", "") or "")
    out: dict[str, dict[str, Any]] = {}
    for w in raw_wires:
        if not isinstance(w, dict):
            continue
        name = str(w.get("name", w.get("readout_label", "")) or "")
        label = str(w.get("readout_label", name) or name)
        x_cm = safe_float(w.get("x_cm"))
        y_cm = safe_float(w.get("y_cm"))
        radius_cm = safe_float(w.get("radius_cm"), 0.0)
        if not label or not math.isfinite(x_cm) or not math.isfinite(y_cm):
            continue
        item = {
            "label": label,
            "name": name,
            "kind": str(w.get("role", "unknown")),
            "x_cm": x_cm,
            "y_cm": y_cm,
            "radius_cm": radius_cm if math.isfinite(radius_cm) else 0.0,
            "is_readout": bool(w.get("is_readout", label in readout_labels)),
            "is_primary": label == primary_label or name == primary_label,
        }
        out[label] = item
        if name and name not in out:
            out[name] = item
    return out


def build_tracks(
    rows: list[dict[str, Any]],
    track_kind: str,
    time_mode: str,
    min_points: int,
    point_stride: int,
    max_tracks: int,
    track_stride: int,
    event_idx_filter: int,
    seed_start: int,
    seed_stop: int,
    terminal_wire_filters: set[str],
    verbose: bool,
) -> tuple[list[Track], str]:
    rec_type = point_record_type(track_kind)
    idx_name = local_track_index_name(track_kind)
    seed_positions = collect_seed_positions(rows)

    grouped: dict[tuple[int, int, int], list[dict[str, Any]]] = defaultdict(list)
    for row in rows:
        if row.get("record_type") != rec_type:
            continue
        event_idx = safe_int(row.get("event_idx"))
        seed_idx = safe_int(row.get("seed_idx"))
        local_idx = safe_int(row.get(idx_name))
        if event_idx < 0 or seed_idx < 0 or local_idx < 0:
            continue
        if event_idx_filter >= 0 and event_idx != event_idx_filter:
            continue
        if seed_start >= 0 and seed_idx < seed_start:
            continue
        if seed_stop >= 0 and seed_idx > seed_stop:
            continue
        grouped[(event_idx, seed_idx, local_idx)].append(row)

    if not grouped:
        raise RuntimeError(f"No {rec_type} rows survived initial filtering.")

    requested_time_mode = time_mode
    actual_time_mode = time_mode
    if time_mode == "auto":
        actual_time_mode = "physical" if detect_time_field(rows, rec_type) is not None else "normalized"

    time_field = detect_time_field(rows, rec_type) if actual_time_mode == "physical" else None
    if actual_time_mode == "physical" and time_field is None:
        if requested_time_mode == "physical":
            raise RuntimeError(
                f"Requested physical time mode, but no usable time field was found for record_type={rec_type}. "
                f"Tried: {TIME_FIELD_CANDIDATES}"
            )
        actual_time_mode = "normalized"

    tracks: list[Track] = []
    for key, pts in grouped.items():
        pts_sorted = sorted(pts, key=lambda r: safe_int(r.get("point_idx"), 0))
        if point_stride > 1:
            pts_sorted = pts_sorted[::point_stride]
            if len(pts_sorted) == 1 and len(pts) > 1:
                pts_sorted = [pts_sorted[0], pts[-1]]
        if len(pts_sorted) < min_points:
            continue

        xyz_list: list[list[float]] = []
        filtered_pts: list[dict[str, Any]] = []
        for row in pts_sorted:
            x, y, z = safe_float(row.get("x_cm")), safe_float(row.get("y_cm")), safe_float(row.get("z_cm"))
            if math.isfinite(x) and math.isfinite(y) and math.isfinite(z):
                xyz_list.append([x, y, z])
                filtered_pts.append(row)
        if len(xyz_list) < min_points:
            continue

        xyz = np.asarray(xyz_list, dtype=np.float32)
        point_idx = np.asarray([safe_int(r.get("point_idx"), 0) for r in filtered_pts], dtype=np.int32)

        if actual_time_mode == "physical":
            assert time_field is not None
            times = np.asarray([safe_float(r.get(time_field)) for r in filtered_pts], dtype=np.float32)
            if not np.isfinite(times).all():
                continue
            order = np.argsort(times, kind="stable")
            times = times[order]
            xyz = xyz[order]
            point_idx = point_idx[order]
            filtered_pts = [filtered_pts[i] for i in order.tolist()]
        else:
            times = np.linspace(0.0, 1.0, xyz.shape[0], dtype=np.float32) if xyz.shape[0] > 1 else np.asarray([0.0], dtype=np.float32)

        terminal_wire = str(filtered_pts[-1].get("nearest_sense_wire_label", "") or "")
        if terminal_wire_filters and terminal_wire not in terminal_wire_filters:
            continue

        event_idx, seed_idx, local_idx = key
        tracks.append(
            Track(
                key=key,
                event_idx=event_idx,
                seed_idx=seed_idx,
                local_track_idx=local_idx,
                points_xyz_cm=xyz,
                times=times,
                point_idx=point_idx,
                terminal_wire=terminal_wire,
                seed_xyz_cm=seed_positions.get((event_idx, seed_idx)),
            )
        )

    tracks.sort(key=lambda t: t.key)
    if track_stride > 1:
        tracks = tracks[::track_stride]
    if max_tracks > 0:
        tracks = tracks[:max_tracks]
    if not tracks:
        raise RuntimeError("No tracks survived filtering/striding.")

    if verbose:
        print(f"[webgl-export] built {len(tracks)} tracks")
        print(f"[webgl-export] track_kind : {track_kind}")
        print(f"[webgl-export] time_mode  : {actual_time_mode}")
        if time_field is not None:
            print(f"[webgl-export] time field : {time_field}")
    return tracks, actual_time_mode


def clone_track_with_mask(track: Track, mask: np.ndarray) -> Track | None:
    if mask.dtype != bool:
        mask = mask.astype(bool)
    if int(np.count_nonzero(mask)) < 2:
        return None
    return Track(
        key=track.key,
        event_idx=track.event_idx,
        seed_idx=track.seed_idx,
        local_track_idx=track.local_track_idx,
        points_xyz_cm=track.points_xyz_cm[mask].copy(),
        times=track.times[mask].copy(),
        point_idx=track.point_idx[mask].copy(),
        terminal_wire=track.terminal_wire,
        seed_xyz_cm=track.seed_xyz_cm,
    )


def apply_focus_crops(
    tracks: list[Track],
    wire_lookup_cm: dict[str, dict[str, Any]],
    unit_factor: float,
    args: argparse.Namespace,
    verbose: bool,
) -> list[Track]:
    cropped = tracks

    if args.crop_to_focus_radius:
        if not args.focus_wire_label:
            raise ValueError("--crop-to-focus-radius requires --focus-wire-label")
        wire = wire_lookup_cm.get(args.focus_wire_label)
        if wire is None:
            known = ", ".join(sorted(wire_lookup_cm.keys())[:20])
            raise ValueError(f"Unknown --focus-wire-label '{args.focus_wire_label}'. First known labels: {known}")
        radius_cm = args.focus_radius / unit_factor
        x0, y0 = float(wire["x_cm"]), float(wire["y_cm"])
        out: list[Track] = []
        for trk in cropped:
            dxy = np.sqrt((trk.points_xyz_cm[:, 0] - x0) ** 2 + (trk.points_xyz_cm[:, 1] - y0) ** 2)
            nt = clone_track_with_mask(trk, dxy <= radius_cm)
            if nt is not None:
                out.append(nt)
        if verbose:
            print(
                f"[webgl-export] focus crop: kept {len(out)}/{len(cropped)} tracks "
                f"within {args.focus_radius:g} {args.unit_scale} of {args.focus_wire_label}"
            )
        cropped = out

    if args.near_terminal_window > 0:
        radius_cm = args.near_terminal_window / unit_factor
        out: list[Track] = []
        for trk in cropped:
            wire = wire_lookup_cm.get(trk.terminal_wire)
            if wire is None:
                # Fallback: use the final point's transverse position if the terminal label is missing.
                x0, y0 = float(trk.points_xyz_cm[-1, 0]), float(trk.points_xyz_cm[-1, 1])
            else:
                x0, y0 = float(wire["x_cm"]), float(wire["y_cm"])
            dxy = np.sqrt((trk.points_xyz_cm[:, 0] - x0) ** 2 + (trk.points_xyz_cm[:, 1] - y0) ** 2)
            nt = clone_track_with_mask(trk, dxy <= radius_cm)
            if nt is not None:
                out.append(nt)
        if verbose:
            print(
                f"[webgl-export] near-terminal crop: kept {len(out)}/{len(cropped)} tracks "
                f"within {args.near_terminal_window:g} {args.unit_scale} of each terminal wire"
            )
        cropped = out

    if not cropped:
        raise RuntimeError("No tracks survived focus/near-terminal cropping.")
    return cropped


def compute_time_range(tracks: list[Track], time_mode: str) -> tuple[float, float]:
    if time_mode == "normalized":
        return 0.0, 1.0
    tmin = min(float(t.times.min()) for t in tracks)
    tmax = max(float(t.times.max()) for t in tracks)
    if not math.isfinite(tmin) or not math.isfinite(tmax):
        raise RuntimeError("Non-finite global time range.")
    if tmax <= tmin:
        tmax = tmin + 1.0e-9
    return tmin, tmax


def compute_bounds(tracks: list[Track], unit_factor: float) -> dict[str, list[float]]:
    pts = []
    for trk in tracks:
        pts.append(trk.points_xyz_cm)
        if trk.seed_xyz_cm is not None:
            pts.append(trk.seed_xyz_cm.reshape(1, 3))
    if not pts:
        raise RuntimeError("Cannot compute bounds for an empty track list.")
    all_xyz = np.concatenate(pts, axis=0) * unit_factor

    def pad(lo: float, hi: float) -> list[float]:
        span = hi - lo
        if span <= 0:
            span = 1.0
        extra = 0.08 * span
        return [lo - extra, hi + extra]

    return {
        "x": pad(float(all_xyz[:, 0].min()), float(all_xyz[:, 0].max())),
        "y": pad(float(all_xyz[:, 1].min()), float(all_xyz[:, 1].max())),
        "z": pad(float(all_xyz[:, 2].min()), float(all_xyz[:, 2].max())),
    }


def build_wire_overlay_from_geometry_header(
    geometry_header: dict[str, Any] | None,
    bounds: dict[str, list[float]],
    unit_factor: float,
    args: argparse.Namespace,
) -> dict[str, Any]:
    if not args.show_wires or args.wire_source == "none":
        return {"enabled": False, "source": "none", "line_width": args.wire_line_width, "wires": []}
    if geometry_header is None:
        return {
            "enabled": False,
            "source": "missing_geometry_header",
            "line_width": args.wire_line_width,
            "wires": [],
            "warning": "No geometry_header record was found in the input JSONL.",
        }

    raw_wires = geometry_header.get("wires", [])
    if not isinstance(raw_wires, list):
        return {
            "enabled": False,
            "source": "invalid_geometry_header_wires",
            "line_width": args.wire_line_width,
            "wires": [],
            "warning": "geometry_header.wires was not a list.",
        }

    if args.wire_z_mode == "geometry_full":
        half_length_cm = safe_float(geometry_header.get("half_length_cm"), 5.0)
        z_min = -half_length_cm * unit_factor
        z_max = +half_length_cm * unit_factor
    elif args.wire_z_mode == "manual":
        z_min = args.wire_z_min
        z_max = args.wire_z_max
    else:
        z_min = float(bounds["z"][0])
        z_max = float(bounds["z"][1])

    readout_labels = set(str(x) for x in geometry_header.get("readout_wire_labels", []) if x is not None)
    primary_label = str(geometry_header.get("primary_readout_wire_label", "") or "")
    min_visible_radius = max(0.0, float(args.wire_min_visible_radius))
    scale = max(0.0, float(args.wire_visible_radius_scale))

    wires: list[dict[str, Any]] = []
    for w in raw_wires:
        if not isinstance(w, dict):
            continue
        role = str(w.get("role", "unknown") or "unknown")
        name = str(w.get("name", w.get("readout_label", "")) or "")
        readout_label = str(w.get("readout_label", name) or name)
        x_cm = safe_float(w.get("x_cm"))
        y_cm = safe_float(w.get("y_cm"))
        radius_cm = safe_float(w.get("radius_cm"), 0.0)
        if not math.isfinite(x_cm) or not math.isfinite(y_cm):
            continue
        if not math.isfinite(radius_cm) or radius_cm < 0:
            radius_cm = 0.0

        is_readout = bool(w.get("is_readout", readout_label in readout_labels))
        is_primary = readout_label == primary_label or name == primary_label
        if role == "sense":
            color = "#ff3333" if is_primary else "#ffcc00"
            opacity = 0.95
        elif role == "field":
            color = "#aaaaaa"
            opacity = 0.45
        else:
            color = "#66ccff"
            opacity = 0.65

        radius_true = radius_cm * unit_factor
        radius_visible = max(radius_true * scale, min_visible_radius)
        wires.append(
            {
                "label": readout_label or name,
                "name": name,
                "kind": role,
                "preset_name": str(w.get("preset_name", "") or ""),
                "x": x_cm * unit_factor,
                "y": y_cm * unit_factor,
                "x_cm": x_cm,
                "y_cm": y_cm,
                "z_min": z_min,
                "z_max": z_max,
                "radius": radius_true,               # backward-compatible true radius in display units
                "radius_true": radius_true,
                "radius_visible": radius_visible,
                "radius_cm": radius_cm,
                "voltage_V": safe_float(w.get("voltage_V"), 0.0),
                "is_readout": is_readout,
                "is_primary": is_primary,
                "color": color,
                "opacity": opacity,
            }
        )

    return {
        "enabled": True,
        "source": "geometry_header",
        "geometry_name": geometry_header.get("geometry_name", ""),
        "unit_scale": args.unit_scale,
        "line_width": args.wire_line_width,
        "z_mode": args.wire_z_mode,
        "primary_readout_wire_label": primary_label,
        "n_wires": len(wires),
        "render_mode_default": args.wire_render_mode,
        "radius_mode_default": args.wire_radius_mode,
        "visible_radius_scale": args.wire_visible_radius_scale,
        "min_visible_radius": args.wire_min_visible_radius,
        "cylinder_segments": max(6, int(args.wire_cylinder_segments)),
        "wires": wires,
    }


def visible_mask(track: Track, frame_t: float, mode: str, trail_window: float) -> np.ndarray:
    tt = track.times
    if mode == "cumulative":
        return tt <= frame_t
    if mode == "head":
        base = tt <= frame_t
        if not np.any(base):
            return base
        out = np.zeros_like(base, dtype=bool)
        out[np.where(base)[0][-1]] = True
        return out
    if mode == "trail":
        return (tt <= frame_t) & (tt >= frame_t - trail_window)
    raise RuntimeError(f"Unsupported mode: {mode}")


def build_palette_and_track_color_ids(tracks: list[Track], color_mode: str) -> tuple[list[str], dict[tuple[int, int, int], int]]:
    if color_mode == "terminal_wire":
        labels = sorted({t.terminal_wire for t in tracks})
        palette = TAB10_HEX.copy()
        label_to_idx = {lab: i % len(palette) for i, lab in enumerate(labels)}
        return palette, {t.key: label_to_idx[t.terminal_wire] for t in tracks}
    if color_mode == "seed":
        seed_keys = sorted({(t.event_idx, t.seed_idx) for t in tracks})
        palette = TAB20_HEX.copy()
        seed_to_idx = {sk: i % len(palette) for i, sk in enumerate(seed_keys)}
        return palette, {t.key: seed_to_idx[(t.event_idx, t.seed_idx)] for t in tracks}
    palette = make_track_palette(len(tracks))
    return palette, {t.key: i for i, t in enumerate(tracks)}


def build_seed_buffers(tracks: list[Track], unit_factor: float, track_color_ids: dict[tuple[int, int, int], int]) -> tuple[np.ndarray, np.ndarray, list[str]]:
    positions: list[float] = []
    color_ids: list[int] = []
    labels: list[str] = []
    seen: set[tuple[int, int]] = set()
    for trk in tracks:
        if trk.seed_xyz_cm is None:
            continue
        sk = (trk.event_idx, trk.seed_idx)
        if sk in seen:
            continue
        seen.add(sk)
        xyz = trk.seed_xyz_cm * unit_factor
        positions.extend(xyz.tolist())
        color_ids.append(track_color_ids[trk.key])
        labels.append(f"event={trk.event_idx}, seed={trk.seed_idx}")
    pos_arr = np.asarray(positions, dtype=np.float32)
    color_dtype = np.uint16 if (max(color_ids, default=0) <= 65535) else np.uint32
    color_arr = np.asarray(color_ids, dtype=color_dtype)
    return pos_arr, color_arr, labels


def choose_color_id_dtype(palette_size: int) -> np.dtype:
    return np.uint16 if palette_size <= 65535 else np.uint32


def build_frame_buffers(
    tracks: list[Track],
    frame_times: np.ndarray,
    mode: str,
    trail_window: float,
    unit_factor: float,
    track_color_ids: dict[tuple[int, int, int], int],
    include_heads: bool,
    color_id_dtype: np.dtype,
    verbose: bool,
) -> tuple[dict[str, Any], dict[str, np.ndarray]]:
    seg_positions_chunks: list[np.ndarray] = []
    seg_color_chunks: list[np.ndarray] = []
    head_positions_chunks: list[np.ndarray] = []
    head_color_chunks: list[np.ndarray] = []

    seg_frame_offsets: list[int] = []
    seg_frame_counts: list[int] = []
    head_frame_offsets: list[int] = []
    head_frame_counts: list[int] = []
    visible_track_counts: list[int] = []

    seg_cursor = 0
    head_cursor = 0
    max_seg_count = 0
    max_head_count = 0

    for i, frame_t in enumerate(frame_times):
        if verbose and (i % max(1, len(frame_times) // 10) == 0 or i == len(frame_times) - 1):
            print(f"[webgl-export] building frame {i + 1}/{len(frame_times)}")

        frame_seg_positions: list[float] = []
        frame_seg_color_ids: list[int] = []
        frame_head_positions: list[float] = []
        frame_head_color_ids: list[int] = []
        visible_tracks = 0

        for trk in tracks:
            mask = visible_mask(trk, float(frame_t), mode, trail_window)
            visible_pts = trk.points_xyz_cm[mask]
            if visible_pts.shape[0] == 0:
                continue
            visible_tracks += 1
            cid = track_color_ids[trk.key]
            if include_heads:
                frame_head_positions.extend((visible_pts[-1] * unit_factor).tolist())
                frame_head_color_ids.append(cid)
            if mode != "head" and visible_pts.shape[0] >= 2:
                segs0 = visible_pts[:-1] * unit_factor
                segs1 = visible_pts[1:] * unit_factor
                nseg = segs0.shape[0]
                merged = np.empty((nseg, 6), dtype=np.float32)
                merged[:, 0:3] = segs0
                merged[:, 3:6] = segs1
                frame_seg_positions.extend(merged.reshape(-1).tolist())
                frame_seg_color_ids.extend([cid] * nseg)

        seg_count = len(frame_seg_color_ids)
        head_count = len(frame_head_color_ids)
        max_seg_count = max(max_seg_count, seg_count)
        max_head_count = max(max_head_count, head_count)
        seg_frame_offsets.append(seg_cursor)
        seg_frame_counts.append(seg_count)
        head_frame_offsets.append(head_cursor)
        head_frame_counts.append(head_count)
        visible_track_counts.append(visible_tracks)

        if seg_count > 0:
            seg_positions_chunks.append(np.asarray(frame_seg_positions, dtype=np.float32))
            seg_color_chunks.append(np.asarray(frame_seg_color_ids, dtype=color_id_dtype))
        if head_count > 0:
            head_positions_chunks.append(np.asarray(frame_head_positions, dtype=np.float32))
            head_color_chunks.append(np.asarray(frame_head_color_ids, dtype=color_id_dtype))
        seg_cursor += seg_count
        head_cursor += head_count

    arrays = {
        "segments_positions": np.concatenate(seg_positions_chunks, axis=0) if seg_positions_chunks else np.empty((0,), dtype=np.float32),
        "segments_color_ids": np.concatenate(seg_color_chunks, axis=0) if seg_color_chunks else np.empty((0,), dtype=color_id_dtype),
        "heads_positions": np.concatenate(head_positions_chunks, axis=0) if head_positions_chunks else np.empty((0,), dtype=np.float32),
        "heads_color_ids": np.concatenate(head_color_chunks, axis=0) if head_color_chunks else np.empty((0,), dtype=color_id_dtype),
    }
    frame_meta = {
        "frame_times": frame_times.tolist(),
        "segment_frame_offsets": seg_frame_offsets,
        "segment_frame_counts": seg_frame_counts,
        "head_frame_offsets": head_frame_offsets,
        "head_frame_counts": head_frame_counts,
        "visible_track_counts": visible_track_counts,
        "max_segment_count": max_seg_count,
        "max_head_count": max_head_count,
    }
    return frame_meta, arrays


def make_scene(tracks: list[Track], rows: list[dict[str, Any]], args: argparse.Namespace, actual_time_mode: str) -> tuple[dict[str, Any], dict[str, np.ndarray]]:
    unit_factor = UNIT_FACTORS[args.unit_scale]
    bounds = compute_bounds(tracks, unit_factor)
    geometry_header = find_geometry_header(rows)
    wire_overlay = build_wire_overlay_from_geometry_header(geometry_header, bounds, unit_factor, args)
    tmin, tmax = compute_time_range(tracks, actual_time_mode)
    frame_times = np.linspace(tmin, tmax, args.n_frames, dtype=np.float32)

    palette_hex, track_color_ids = build_palette_and_track_color_ids(tracks, args.color_mode)
    palette_rgb = [hex_to_rgb01(h) for h in palette_hex]
    color_id_dtype = choose_color_id_dtype(len(palette_hex))

    seed_positions, seed_color_ids, seed_labels = build_seed_buffers(tracks, unit_factor, track_color_ids) if args.show_seeds else (
        np.empty((0,), dtype=np.float32), np.empty((0,), dtype=color_id_dtype), []
    )

    frame_meta, frame_arrays = build_frame_buffers(
        tracks, frame_times, args.mode, args.trail_window, unit_factor, track_color_ids,
        args.show_heads, color_id_dtype, args.verbose
    )

    scene = {
        "metadata": {
            "title": args.title,
            "track_kind": args.track_kind,
            "time_mode": actual_time_mode,
            "mode": args.mode,
            "trail_window": args.trail_window,
            "unit_scale": args.unit_scale,
            "unit_factor_from_cm": unit_factor,
            "n_tracks": len(tracks),
            "n_frames": args.n_frames,
            "fps": args.fps,
            "bounds": bounds,
            "color_mode": args.color_mode,
            "show_seeds": bool(args.show_seeds),
            "show_heads": bool(args.show_heads),
            "focus_wire_label": args.focus_wire_label,
            "focus_radius": args.focus_radius,
            "filters": {
                "event_idx": args.event_idx,
                "seed_start": args.seed_start,
                "seed_stop": args.seed_stop,
                "terminal_wire": list(args.terminal_wire),
                "focus_wire_label": args.focus_wire_label,
                "focus_radius": args.focus_radius,
                "crop_to_focus_radius": bool(args.crop_to_focus_radius),
                "near_terminal_window": args.near_terminal_window,
            },
            "preprocessing": {
                "max_tracks": args.max_tracks,
                "track_stride": args.track_stride,
                "point_stride": args.point_stride,
                "min_points": args.min_points,
            },
            "time_range": {"min": float(tmin), "max": float(tmax)},
            "binary_layout": {
                "positions_dtype": "float32",
                "color_id_dtype": "uint16" if color_id_dtype == np.uint16 else "uint32",
            },
        },
        "palette_hex": palette_hex,
        "palette_rgb": palette_rgb,
        "files": {
            "segments_positions": args.segments_positions_filename,
            "segments_color_ids": args.segments_colorids_filename,
            "heads_positions": args.heads_positions_filename,
            "heads_color_ids": args.heads_colorids_filename,
            "seeds_positions": args.seeds_positions_filename,
            "seeds_color_ids": args.seeds_colorids_filename,
        },
        "seeds": {"count": int(seed_color_ids.shape[0]), "labels": seed_labels},
        "frames": {
            "frame_times": frame_meta["frame_times"],
            "segment_frame_offsets": frame_meta["segment_frame_offsets"],
            "segment_frame_counts": frame_meta["segment_frame_counts"],
            "head_frame_offsets": frame_meta["head_frame_offsets"],
            "head_frame_counts": frame_meta["head_frame_counts"],
            "visible_track_counts": frame_meta["visible_track_counts"],
            "max_segment_count": frame_meta["max_segment_count"],
            "max_head_count": frame_meta["max_head_count"],
        },
        "wire_overlay": wire_overlay,
    }
    arrays = {
        "segments_positions": frame_arrays["segments_positions"],
        "segments_color_ids": frame_arrays["segments_color_ids"],
        "heads_positions": frame_arrays["heads_positions"],
        "heads_color_ids": frame_arrays["heads_color_ids"],
        "seeds_positions": seed_positions,
        "seeds_color_ids": seed_color_ids,
    }
    return scene, arrays


def make_summary(scene: dict[str, Any], arrays: dict[str, np.ndarray], input_path: Path, args: argparse.Namespace) -> dict[str, Any]:
    frames = scene["frames"]
    def basic(vals: list[int]) -> dict[str, float | int]:
        if not vals:
            return {"n": 0, "min": 0, "max": 0, "mean": 0.0}
        return {"n": len(vals), "min": int(min(vals)), "max": int(max(vals)), "mean": float(sum(vals) / len(vals))}
    return {
        "input": str(input_path),
        "output_dir": str(Path(args.outdir).resolve()),
        "track_kind": scene["metadata"]["track_kind"],
        "time_mode": scene["metadata"]["time_mode"],
        "mode": scene["metadata"]["mode"],
        "unit_scale": scene["metadata"]["unit_scale"],
        "n_tracks": scene["metadata"]["n_tracks"],
        "n_frames": scene["metadata"]["n_frames"],
        "fps": scene["metadata"]["fps"],
        "n_seed_markers": scene["seeds"]["count"],
        "segment_count_per_frame": basic(frames["segment_frame_counts"]),
        "head_count_per_frame": basic(frames["head_frame_counts"]),
        "visible_track_count_per_frame": basic(frames["visible_track_counts"]),
        "max_segment_count": frames["max_segment_count"],
        "max_head_count": frames["max_head_count"],
        "binary_sizes_bytes": {k: int(v.nbytes) for k, v in arrays.items()},
        "bounds": scene["metadata"]["bounds"],
        "filters": scene["metadata"]["filters"],
        "preprocessing": scene["metadata"]["preprocessing"],
        "wire_overlay": {
            "enabled": scene.get("wire_overlay", {}).get("enabled", False),
            "n_wires": scene.get("wire_overlay", {}).get("n_wires", 0),
            "render_mode_default": scene.get("wire_overlay", {}).get("render_mode_default", "line"),
            "radius_mode_default": scene.get("wire_overlay", {}).get("radius_mode_default", "visible"),
        },
    }


def viewer_html_template(scene_filename: str) -> str:
    html = r'''<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="utf-8" />
  <title>Garfield WebGL Viewer</title>
  <meta name="viewport" content="width=device-width, initial-scale=1" />
  <style>
    html, body { margin: 0; padding: 0; width: 100%; height: 100%; overflow: hidden; background: #111; color: #eee; font-family: Arial, Helvetica, sans-serif; }
    #app { display: grid; grid-template-columns: 360px 1fr; width: 100%; height: 100%; }
    #sidebar { box-sizing: border-box; padding: 14px; background: #1b1b1b; border-right: 1px solid #333; overflow-y: auto; }
    #viewer { position: relative; width: 100%; height: 100%; overflow: hidden; }
    #canvas-wrap { width: 100%; height: 100%; }
    #status { position: absolute; left: 10px; top: 10px; background: rgba(0,0,0,0.55); color: white; padding: 8px 10px; font-size: 12px; line-height: 1.4; border-radius: 4px; white-space: pre; pointer-events: none; }
    #loading { position: absolute; inset: 0; display: flex; align-items: center; justify-content: center; background: rgba(0,0,0,0.75); color: #fff; font-size: 16px; z-index: 20; }
    h1 { font-size: 18px; margin: 0 0 10px 0; }
    h2 { font-size: 14px; margin: 16px 0 6px 0; color: #d0d0d0; }
    .small { font-size: 12px; color: #bdbdbd; line-height: 1.4; }
    .mono { font-family: Consolas, Menlo, Monaco, monospace; font-size: 12px; line-height: 1.45; white-space: pre-wrap; word-break: break-word; }
    .row { display: flex; gap: 8px; align-items: center; margin: 8px 0; flex-wrap: wrap; }
    button, input, select { font-size: 13px; }
    button { padding: 6px 10px; background: #2c2c2c; color: #eee; border: 1px solid #444; cursor: pointer; }
    button:hover { background: #383838; }
    input[type="range"] { width: 100%; }
    input[type="number"] { width: 88px; background: #222; color: #eee; border: 1px solid #444; padding: 4px; }
    select { max-width: 310px; background: #222; color: #eee; border: 1px solid #444; padding: 4px; }
    label { font-size: 12px; color: #d9d9d9; }
    .legend-row { display: flex; align-items: center; gap: 8px; margin: 4px 0; font-size: 12px; }
    .swatch { width: 14px; height: 14px; border: 1px solid #666; display: inline-block; flex: 0 0 auto; }
    .hint { color: #aaa; font-size: 11px; line-height: 1.35; }
  </style>
</head>
<body>
  <div id="app">
    <div id="sidebar">
      <h1>Garfield WebGL Viewer</h1>
      <div class="small">Binary-buffer viewer with playback, wire-radius controls, and near-wire focusing.</div>

      <h2>Playback</h2>
      <div class="row"><button id="btn-play">Play</button><button id="btn-prev">Prev</button><button id="btn-next">Next</button><button id="btn-reset">Reset</button></div>
      <div class="row"><label for="frame-slider">Frame</label></div>
      <div class="row"><input id="frame-slider" type="range" min="0" max="0" value="0" step="1" /></div>
      <div class="row"><div id="frame-label" class="small">frame 0 / 0</div></div>
      <div class="row"><label for="speed-input">Speed</label><input id="speed-input" type="number" min="0.1" step="0.1" value="1.0" /><span class="small">x</span></div>

      <h2>Display</h2>
      <div class="row"><label><input id="toggle-heads" type="checkbox" /> Show heads</label></div>
      <div class="row"><label><input id="toggle-seeds" type="checkbox" /> Show seeds</label></div>
      <div class="row"><label><input id="toggle-wires" type="checkbox" checked /> Show wires</label></div>
      <div class="row"><label><input id="toggle-grid" type="checkbox" checked /> Show grid</label></div>
      <div class="row"><label><input id="toggle-axes" type="checkbox" checked /> Show axes</label></div>

      <h2>Wire overlay</h2>
      <div class="row"><label for="wire-render-mode">Render</label><select id="wire-render-mode"><option value="cylinder">cylinder</option><option value="line">line</option></select></div>
      <div class="row"><label for="wire-radius-mode">Radius</label><select id="wire-radius-mode"><option value="visible">visible / inflated</option><option value="realistic">realistic / true</option></select></div>
      <div class="hint">Realistic uses geometry_header radius. Visible uses max(true radius × scale, minimum visible radius).</div>

      <h2>Focus</h2>
      <div class="row"><label for="focus-wire-select">Wire</label><select id="focus-wire-select"><option value="">Full scene</option></select></div>
      <div class="row"><label for="focus-radius-input">Radius</label><input id="focus-radius-input" type="number" min="0.000001" step="0.1" value="1.0" /><span id="focus-radius-unit" class="small"></span></div>
      <div class="row"><button id="btn-focus-wire">Focus</button><button id="btn-copy-focus">Copy label</button></div>
      <div class="hint">This camera focus is interactive only. For true close-up data cropping, regenerate with --near-terminal-window or --crop-to-focus-radius.</div>

      <h2>Info</h2>
      <div id="metadata" class="mono"></div>

      <h2>Palette</h2>
      <div id="palette-legend"></div>

      <h2>Usage notes</h2>
      <div class="small">Mouse:<ul><li>Left drag: orbit</li><li>Right drag: pan</li><li>Wheel: zoom</li></ul>Serve the directory with:<div class="mono">python3 -m http.server 8000</div>then open:<div class="mono">http://localhost:8000/viewer.html</div></div>
    </div>

    <div id="viewer"><div id="canvas-wrap"></div><div id="status"></div><div id="loading">Loading scene...</div></div>
  </div>

  <script type="importmap">{"imports":{"three":"https://unpkg.com/three@0.160.0/build/three.module.js"}}</script>
  <script type="module">
    import * as THREE from "three";
    import { OrbitControls } from "https://unpkg.com/three@0.160.0/examples/jsm/controls/OrbitControls.js";

    const DEFAULT_SCENE_FILE = "SCENE_FILENAME_PLACEHOLDER";

    function getScenePath() { const params = new URLSearchParams(window.location.search); return params.get("scene") || DEFAULT_SCENE_FILE; }
    async function fetchJSON(path) { const resp = await fetch(path); if (!resp.ok) throw new Error(`Failed to fetch JSON: ${path} (${resp.status} ${resp.statusText})`); return await resp.json(); }
    async function fetchBinary(path) { const resp = await fetch(path); if (!resp.ok) throw new Error(`Failed to fetch binary: ${path} (${resp.status} ${resp.statusText})`); return await resp.arrayBuffer(); }
    function typedArrayFromBuffer(buffer, dtype) { if (dtype === "float32") return new Float32Array(buffer); if (dtype === "uint16") return new Uint16Array(buffer); if (dtype === "uint32") return new Uint32Array(buffer); throw new Error(`Unsupported dtype: ${dtype}`); }

    function expandSegmentColors(colorIds, palette) {
      const out = new Float32Array(colorIds.length * 2 * 3); let k = 0;
      for (let i = 0; i < colorIds.length; ++i) { const rgb = palette[colorIds[i]] || [1,1,1]; out[k++] = rgb[0]; out[k++] = rgb[1]; out[k++] = rgb[2]; out[k++] = rgb[0]; out[k++] = rgb[1]; out[k++] = rgb[2]; }
      return out;
    }
    function expandPointColors(colorIds, palette) {
      const out = new Float32Array(colorIds.length * 3); let k = 0;
      for (let i = 0; i < colorIds.length; ++i) { const rgb = palette[colorIds[i]] || [1,1,1]; out[k++] = rgb[0]; out[k++] = rgb[1]; out[k++] = rgb[2]; }
      return out;
    }

    function boundsCenter(bounds) { return { x: 0.5*(bounds.x[0]+bounds.x[1]), y: 0.5*(bounds.y[0]+bounds.y[1]), z: 0.5*(bounds.z[0]+bounds.z[1]) }; }
    function boundsSpan(bounds) { return Math.max(bounds.x[1]-bounds.x[0], bounds.y[1]-bounds.y[0], bounds.z[1]-bounds.z[0], 1.0); }
    function fitCameraToBounds(camera, controls, bounds) {
      const c = boundsCenter(bounds); const span = boundsSpan(bounds);
      camera.position.set(c.x + 1.6*span, c.y + 1.2*span, c.z + 1.6*span);
      camera.near = Math.max(0.000001, span/10000.0); camera.far = Math.max(1000.0, span*1000.0); camera.updateProjectionMatrix();
      controls.target.set(c.x, c.y, c.z); controls.update();
    }
    function focusCamera(camera, controls, x, y, z, radius) {
      const r = Math.max(Number(radius) || 1.0, 1.0e-6);
      camera.position.set(x + 2.4*r, y + 1.8*r, z + 2.2*r);
      camera.near = Math.max(1.0e-8, r/10000.0); camera.far = Math.max(10.0, r*10000.0); camera.updateProjectionMatrix();
      controls.target.set(x, y, z); controls.update();
    }

    function disposeObject(obj) {
      if (obj.geometry) obj.geometry.dispose();
      if (obj.material) {
        if (Array.isArray(obj.material)) obj.material.forEach(m => m.dispose());
        else obj.material.dispose();
      }
    }
    function clearGroup(group) { while (group.children.length > 0) { const obj = group.children.pop(); disposeObject(obj); } }

    async function main() {
      const scenePath = getScenePath();
      const data = await fetchJSON(scenePath);

      const loadingEl = document.getElementById("loading");
      const statusEl = document.getElementById("status");
      const metadataEl = document.getElementById("metadata");
      const frameSlider = document.getElementById("frame-slider");
      const frameLabel = document.getElementById("frame-label");
      const btnPlay = document.getElementById("btn-play");
      const btnPrev = document.getElementById("btn-prev");
      const btnNext = document.getElementById("btn-next");
      const btnReset = document.getElementById("btn-reset");
      const speedInput = document.getElementById("speed-input");
      const toggleHeads = document.getElementById("toggle-heads");
      const toggleSeeds = document.getElementById("toggle-seeds");
      const toggleWires = document.getElementById("toggle-wires");
      const toggleGrid = document.getElementById("toggle-grid");
      const toggleAxes = document.getElementById("toggle-axes");
      const wireRenderModeSelect = document.getElementById("wire-render-mode");
      const wireRadiusModeSelect = document.getElementById("wire-radius-mode");
      const focusWireSelect = document.getElementById("focus-wire-select");
      const focusRadiusInput = document.getElementById("focus-radius-input");
      const focusRadiusUnit = document.getElementById("focus-radius-unit");
      const btnFocusWire = document.getElementById("btn-focus-wire");
      const btnCopyFocus = document.getElementById("btn-copy-focus");
      const paletteLegend = document.getElementById("palette-legend");
      const container = document.getElementById("canvas-wrap");

      const meta = data.metadata;
      const files = data.files;
      const framesMeta = data.frames;
      const palette = data.palette_rgb || [];
      const seedsMeta = data.seeds || { count: 0, labels: [] };
      const wireOverlay = data.wire_overlay || { enabled: false, wires: [], line_width: 2.0 };

      const [segPosBuf, segCidBuf, headPosBuf, headCidBuf, seedPosBuf, seedCidBuf] = await Promise.all([
        fetchBinary(files.segments_positions), fetchBinary(files.segments_color_ids),
        fetchBinary(files.heads_positions), fetchBinary(files.heads_color_ids),
        fetchBinary(files.seeds_positions), fetchBinary(files.seeds_color_ids),
      ]);

      const positionsDtype = meta.binary_layout.positions_dtype;
      const colorIdDtype = meta.binary_layout.color_id_dtype;
      const segPositionsAll = typedArrayFromBuffer(segPosBuf, positionsDtype);
      const segColorIdsAll = typedArrayFromBuffer(segCidBuf, colorIdDtype);
      const headPositionsAll = typedArrayFromBuffer(headPosBuf, positionsDtype);
      const headColorIdsAll = typedArrayFromBuffer(headCidBuf, colorIdDtype);
      const seedPositionsAll = typedArrayFromBuffer(seedPosBuf, positionsDtype);
      const seedColorIdsAll = typedArrayFromBuffer(seedCidBuf, colorIdDtype);

      const frameCount = meta.n_frames;
      const segOffsets = framesMeta.segment_frame_offsets;
      const segCounts = framesMeta.segment_frame_counts;
      const headOffsets = framesMeta.head_frame_offsets;
      const headCounts = framesMeta.head_frame_counts;
      const frameTimes = framesMeta.frame_times;
      const visibleTrackCounts = framesMeta.visible_track_counts;
      const maxSegmentCount = framesMeta.max_segment_count;
      const maxHeadCount = framesMeta.max_head_count;

      const frameCache = new Array(frameCount);
      for (let i = 0; i < frameCount; ++i) {
        const segOffset = segOffsets[i]; const segCount = segCounts[i];
        const segPos = segPositionsAll.subarray(segOffset*6, (segOffset+segCount)*6);
        const segCid = segColorIdsAll.subarray(segOffset, segOffset+segCount);
        const segCol = expandSegmentColors(segCid, palette);
        const headOffset = headOffsets[i]; const headCount = headCounts[i];
        const headPos = headPositionsAll.subarray(headOffset*3, (headOffset+headCount)*3);
        const headCid = headColorIdsAll.subarray(headOffset, headOffset+headCount);
        const headCol = expandPointColors(headCid, palette);
        frameCache[i] = { segCount, segPos, segCol, headCount, headPos, headCol, timeValue: frameTimes[i], visibleTrackCount: visibleTrackCounts[i] };
      }

      const renderer = new THREE.WebGLRenderer({ antialias: true });
      renderer.setPixelRatio(window.devicePixelRatio || 1);
      renderer.setSize(container.clientWidth, container.clientHeight);
      container.appendChild(renderer.domElement);

      const scene = new THREE.Scene(); scene.background = new THREE.Color(0x111111);
      const camera = new THREE.PerspectiveCamera(50, container.clientWidth/container.clientHeight, 0.001, 100000.0);
      const controls = new OrbitControls(camera, renderer.domElement); controls.enableDamping = true;
      scene.add(new THREE.AmbientLight(0xffffff, 0.85));
      const directional = new THREE.DirectionalLight(0xffffff, 0.65); directional.position.set(1,2,3); scene.add(directional);

      const span = boundsSpan(meta.bounds);
      const gridSize = Math.max(1.0, Math.ceil(span));
      const grid = new THREE.GridHelper(gridSize, 20, 0x666666, 0x333333); scene.add(grid);
      const axes = new THREE.AxesHelper(Math.max(1.0, 0.25*span)); scene.add(axes);
      const wireGroup = new THREE.Group(); scene.add(wireGroup);

      function wireRadiusForMode(wire, mode) {
        const rTrue = Number(wire.radius_true ?? wire.radius ?? 0.0);
        const rVisible = Number(wire.radius_visible ?? Math.max(rTrue, 0.05));
        if (mode === "realistic") return Math.max(rTrue, 1.0e-9);
        return Math.max(rVisible, 1.0e-9);
      }
      function makeWireLine(wire) {
        const geometry = new THREE.BufferGeometry();
        geometry.setAttribute("position", new THREE.BufferAttribute(new Float32Array([wire.x, wire.y, wire.z_min, wire.x, wire.y, wire.z_max]), 3));
        const material = new THREE.LineBasicMaterial({ color: new THREE.Color(wire.color || "#ffcc00"), linewidth: wireOverlay.line_width || 2.0, transparent: true, opacity: wire.opacity !== undefined ? wire.opacity : 0.8, depthWrite: false });
        const line = new THREE.Line(geometry, material); line.userData = { label: wire.label || "", name: wire.name || "", kind: wire.kind || "", voltage_V: wire.voltage_V || 0.0, is_readout: !!wire.is_readout, is_primary: !!wire.is_primary };
        return line;
      }
      function makeWireCylinder(wire, radiusMode) {
        const radius = wireRadiusForMode(wire, radiusMode);
        const height = Math.max(Math.abs((wire.z_max || 0) - (wire.z_min || 0)), 1.0e-9);
        const segments = Math.max(6, Number(wireOverlay.cylinder_segments || 24));
        const geometry = new THREE.CylinderGeometry(radius, radius, height, segments, 1, false);
        const material = new THREE.MeshStandardMaterial({ color: new THREE.Color(wire.color || "#ffcc00"), transparent: true, opacity: wire.opacity !== undefined ? wire.opacity : 0.8, roughness: 0.55, metalness: 0.25, depthWrite: false });
        const mesh = new THREE.Mesh(geometry, material);
        mesh.rotation.x = Math.PI / 2.0;
        mesh.position.set(wire.x, wire.y, 0.5*((wire.z_min || 0) + (wire.z_max || 0)));
        mesh.userData = { label: wire.label || "", name: wire.name || "", kind: wire.kind || "", voltage_V: wire.voltage_V || 0.0, radius_true: wire.radius_true || 0.0, radius_visible: wire.radius_visible || 0.0, is_readout: !!wire.is_readout, is_primary: !!wire.is_primary };
        return mesh;
      }
      function rebuildWireGroup() {
        clearGroup(wireGroup);
        if (!wireOverlay.enabled) return;
        const renderMode = wireRenderModeSelect.value || wireOverlay.render_mode_default || "line";
        const radiusMode = wireRadiusModeSelect.value || wireOverlay.radius_mode_default || "visible";
        for (const wire of wireOverlay.wires || []) wireGroup.add(renderMode === "cylinder" ? makeWireCylinder(wire, radiusMode) : makeWireLine(wire));
        wireGroup.visible = toggleWires.checked && !!wireOverlay.enabled;
      }
      function wireByLabel(label) { return (wireOverlay.wires || []).find(w => (w.label || "") === label || (w.name || "") === label); }
      function populateFocusWires() {
        const seen = new Set();
        for (const wire of wireOverlay.wires || []) {
          const label = wire.label || wire.name || "";
          if (!label || seen.has(label)) continue;
          seen.add(label);
          const opt = document.createElement("option"); opt.value = label;
          opt.textContent = `${label} (${wire.kind || "wire"}${wire.is_primary ? ", primary" : ""})`;
          focusWireSelect.appendChild(opt);
        }
      }
      function focusOnSelectedWire() {
        const label = focusWireSelect.value;
        const radius = Math.max(1.0e-6, parseFloat(focusRadiusInput.value) || Number(meta.focus_radius || 1.0) || 1.0);
        if (!label) { fitCameraToBounds(camera, controls, meta.bounds); return; }
        const wire = wireByLabel(label);
        if (!wire) { console.warn("Unknown wire label", label); return; }
        const zc = 0.5*(meta.bounds.z[0] + meta.bounds.z[1]);
        focusCamera(camera, controls, wire.x, wire.y, zc, radius);
      }

      wireRenderModeSelect.value = wireOverlay.render_mode_default || "cylinder";
      wireRadiusModeSelect.value = wireOverlay.radius_mode_default || "visible";
      focusRadiusInput.value = String(meta.focus_radius || 1.0);
      focusRadiusUnit.textContent = meta.unit_scale || "";
      populateFocusWires();
      if (meta.focus_wire_label) focusWireSelect.value = meta.focus_wire_label;
      rebuildWireGroup();

      const segPositionRender = new Float32Array(Math.max(1, maxSegmentCount*2*3));
      const segColorRender = new Float32Array(Math.max(1, maxSegmentCount*2*3));
      const segGeometry = new THREE.BufferGeometry();
      const segPosAttr = new THREE.BufferAttribute(segPositionRender, 3); const segColAttr = new THREE.BufferAttribute(segColorRender, 3);
      segPosAttr.setUsage(THREE.DynamicDrawUsage); segColAttr.setUsage(THREE.DynamicDrawUsage);
      segGeometry.setAttribute("position", segPosAttr); segGeometry.setAttribute("color", segColAttr); segGeometry.setDrawRange(0,0);
      const segMaterial = new THREE.LineBasicMaterial({ vertexColors: true, transparent: true, opacity: 0.55, depthWrite: false });
      const segObject = new THREE.LineSegments(segGeometry, segMaterial); scene.add(segObject);

      const headPositionRender = new Float32Array(Math.max(1, maxHeadCount*3));
      const headColorRender = new Float32Array(Math.max(1, maxHeadCount*3));
      const headGeometry = new THREE.BufferGeometry();
      const headPosAttr = new THREE.BufferAttribute(headPositionRender, 3); const headColAttr = new THREE.BufferAttribute(headColorRender, 3);
      headPosAttr.setUsage(THREE.DynamicDrawUsage); headColAttr.setUsage(THREE.DynamicDrawUsage);
      headGeometry.setAttribute("position", headPosAttr); headGeometry.setAttribute("color", headColAttr); headGeometry.setDrawRange(0,0);
      const headMaterial = new THREE.PointsMaterial({ size: 2.0, vertexColors: true, transparent: true, opacity: 0.85, sizeAttenuation: false, depthWrite: false });
      const headObject = new THREE.Points(headGeometry, headMaterial); scene.add(headObject);

      const seedGeometry = new THREE.BufferGeometry();
      seedGeometry.setAttribute("position", new THREE.BufferAttribute(seedPositionsAll, 3));
      seedGeometry.setAttribute("color", new THREE.BufferAttribute(expandPointColors(seedColorIdsAll, palette), 3));
      const seedMaterial = new THREE.PointsMaterial({ size: 2.0, vertexColors: true, transparent: true, opacity: 0.25, sizeAttenuation: false, depthWrite: false });
      const seedObject = new THREE.Points(seedGeometry, seedMaterial); scene.add(seedObject);

      document.title = meta.title || "Garfield WebGL Viewer";
      metadataEl.textContent =
`title        : ${meta.title}
track_kind   : ${meta.track_kind}
time_mode    : ${meta.time_mode}
mode         : ${meta.mode}
unit_scale   : ${meta.unit_scale}
n_tracks     : ${meta.n_tracks}
n_frames     : ${meta.n_frames}
fps          : ${meta.fps}
color_mode   : ${meta.color_mode}
wires        : ${wireOverlay.enabled ? wireOverlay.n_wires : 0}
wire source  : ${wireOverlay.source || "none"}
wire render  : ${wireOverlay.render_mode_default || "line"}
wire radius  : ${wireOverlay.radius_mode_default || "visible"}
visible scale: ${wireOverlay.visible_radius_scale || "n/a"}
min visible  : ${wireOverlay.min_visible_radius || "n/a"} ${meta.unit_scale}
focus wire   : ${meta.focus_wire_label || ""}
focus radius : ${meta.focus_radius || ""} ${meta.unit_scale}

bounds:
  x = [${meta.bounds.x[0]}, ${meta.bounds.x[1]}]
  y = [${meta.bounds.y[0]}, ${meta.bounds.y[1]}]
  z = [${meta.bounds.z[0]}, ${meta.bounds.z[1]}]

binary layout:
  positions = ${meta.binary_layout.positions_dtype}
  color ids = ${meta.binary_layout.color_id_dtype}`;

      for (let i = 0; i < (data.palette_hex || []).length; ++i) {
        const row = document.createElement("div"); row.className = "legend-row";
        const sw = document.createElement("span"); sw.className = "swatch"; sw.style.background = data.palette_hex[i];
        const tx = document.createElement("span"); tx.textContent = `id ${i}: ${data.palette_hex[i]}`;
        row.appendChild(sw); row.appendChild(tx); paletteLegend.appendChild(row);
      }

      fitCameraToBounds(camera, controls, meta.bounds);
      if (meta.focus_wire_label) focusOnSelectedWire();

      let currentFrame = 0; let appliedFrame = -1; let pendingFrame = 0; let playing = false; let speed = 1.0; let lastTick = performance.now(); let accumMs = 0.0; const targetFps = meta.fps || 20.0;
      frameSlider.max = String(Math.max(0, frameCount-1)); frameSlider.value = "0";
      toggleHeads.checked = !!meta.show_heads; toggleSeeds.checked = !!meta.show_seeds; toggleWires.checked = !!wireOverlay.enabled; toggleGrid.checked = true; toggleAxes.checked = true;

      function applyFrame(index) {
        const fr = frameCache[index]; if (!fr) return;
        const segFloatCount = fr.segCount*2*3;
        if (segFloatCount > 0) { segPositionRender.set(fr.segPos.subarray(0, segFloatCount), 0); segColorRender.set(fr.segCol.subarray(0, segFloatCount), 0); }
        segGeometry.setDrawRange(0, fr.segCount*2); segPosAttr.needsUpdate = true; segColAttr.needsUpdate = true; segObject.visible = (meta.mode !== "head") && fr.segCount > 0;
        const headFloatCount = fr.headCount*3;
        if (headFloatCount > 0) { headPositionRender.set(fr.headPos.subarray(0, headFloatCount), 0); headColorRender.set(fr.headCol.subarray(0, headFloatCount), 0); }
        headGeometry.setDrawRange(0, fr.headCount); headPosAttr.needsUpdate = true; headColAttr.needsUpdate = true; headObject.visible = toggleHeads.checked && fr.headCount > 0;
        seedObject.visible = toggleSeeds.checked && seedsMeta.count > 0; wireGroup.visible = toggleWires.checked && !!wireOverlay.enabled; grid.visible = toggleGrid.checked; axes.visible = toggleAxes.checked;
        frameSlider.value = String(index); frameLabel.textContent = `frame ${index+1} / ${frameCount}`;
        statusEl.textContent = `frame: ${index+1} / ${frameCount}\ntime:  ${Number(fr.timeValue).toFixed(4)}${meta.time_mode === "physical" ? " ns" : ""}\nvisible tracks: ${fr.visibleTrackCount}\nsegments: ${fr.segCount}\nheads: ${fr.headCount}\nseeds: ${seedsMeta.count}\nwires: ${wireGroup.children.length}\nwire mode: ${wireRenderModeSelect.value}/${wireRadiusModeSelect.value}\nplayback: ${playing ? "playing" : "paused"}\nspeed: ${speed.toFixed(2)}x`;
        appliedFrame = index;
      }
      function setPlaying(state) { playing = state; btnPlay.textContent = playing ? "Pause" : "Play"; }
      function requestFrame(index) { pendingFrame = Math.max(0, Math.min(frameCount-1, index)); }
      btnPlay.addEventListener("click", () => setPlaying(!playing));
      btnPrev.addEventListener("click", () => { setPlaying(false); requestFrame(currentFrame-1); });
      btnNext.addEventListener("click", () => { setPlaying(false); requestFrame(currentFrame+1); });
      btnReset.addEventListener("click", () => { setPlaying(false); currentFrame = 0; requestFrame(0); fitCameraToBounds(camera, controls, meta.bounds); });
      frameSlider.addEventListener("input", () => { setPlaying(false); currentFrame = parseInt(frameSlider.value, 10); requestFrame(currentFrame); });
      speedInput.addEventListener("change", () => { const v = parseFloat(speedInput.value); speed = Number.isFinite(v) && v > 0 ? v : 1.0; speedInput.value = String(speed); });
      toggleHeads.addEventListener("change", () => { if (appliedFrame >= 0) applyFrame(appliedFrame); });
      toggleSeeds.addEventListener("change", () => { if (appliedFrame >= 0) applyFrame(appliedFrame); });
      toggleGrid.addEventListener("change", () => { if (appliedFrame >= 0) applyFrame(appliedFrame); });
      toggleAxes.addEventListener("change", () => { if (appliedFrame >= 0) applyFrame(appliedFrame); });
      toggleWires.addEventListener("change", () => { wireGroup.visible = toggleWires.checked && !!wireOverlay.enabled; if (appliedFrame >= 0) applyFrame(appliedFrame); });
      wireRenderModeSelect.addEventListener("change", () => { rebuildWireGroup(); if (appliedFrame >= 0) applyFrame(appliedFrame); });
      wireRadiusModeSelect.addEventListener("change", () => { rebuildWireGroup(); if (appliedFrame >= 0) applyFrame(appliedFrame); });
      btnFocusWire.addEventListener("click", focusOnSelectedWire);
      focusWireSelect.addEventListener("change", focusOnSelectedWire);
      btnCopyFocus.addEventListener("click", async () => { try { await navigator.clipboard.writeText(focusWireSelect.value || ""); } catch (e) { console.warn("Could not copy label", e); } });

      window.addEventListener("keydown", (ev) => {
        if (ev.code === "Space") { ev.preventDefault(); setPlaying(!playing); }
        else if (ev.code === "ArrowRight") { ev.preventDefault(); setPlaying(false); currentFrame = Math.min(frameCount-1, currentFrame+1); requestFrame(currentFrame); }
        else if (ev.code === "ArrowLeft") { ev.preventDefault(); setPlaying(false); currentFrame = Math.max(0, currentFrame-1); requestFrame(currentFrame); }
        else if (ev.code === "Home") { ev.preventDefault(); setPlaying(false); currentFrame = 0; requestFrame(0); }
        else if (ev.code === "End") { ev.preventDefault(); setPlaying(false); currentFrame = frameCount-1; requestFrame(frameCount-1); }
      });
      function onResize() { const w = container.clientWidth; const h = container.clientHeight; camera.aspect = w/h; camera.updateProjectionMatrix(); renderer.setSize(w,h); }
      window.addEventListener("resize", onResize);
      function animate(now) {
        requestAnimationFrame(animate); const dtMs = now - lastTick; lastTick = now;
        if (playing && frameCount > 0) { const msPerFrame = 1000.0/Math.max(1.0e-6, targetFps*speed); accumMs += dtMs; while (accumMs >= msPerFrame) { accumMs -= msPerFrame; currentFrame += 1; if (currentFrame >= frameCount) currentFrame = 0; pendingFrame = currentFrame; } }
        if (pendingFrame !== appliedFrame) applyFrame(pendingFrame);
        controls.update(); renderer.render(scene, camera);
      }
      requestFrame(0); loadingEl.style.display = "none"; requestAnimationFrame(animate);
    }

    main().catch(err => { console.error(err); const loadingEl = document.getElementById("loading"); loadingEl.style.display = "flex"; loadingEl.textContent = "Failed to load scene: " + err.message; });
  </script>
</body>
</html>
'''
    return html.replace("SCENE_FILENAME_PLACEHOLDER", scene_filename)


def write_binary(path: Path, arr: np.ndarray) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    arr.tofile(path)


def main() -> int:
    args = parse_args()
    if args.track_stride <= 0:
        raise ValueError("--track-stride must be > 0")
    if args.point_stride <= 0:
        raise ValueError("--point-stride must be > 0")
    if args.min_points <= 0:
        raise ValueError("--min-points must be > 0")
    if args.n_frames <= 1:
        raise ValueError("--n-frames must be > 1")
    if args.fps <= 0:
        raise ValueError("--fps must be > 0")
    if args.wire_visible_radius_scale < 0:
        raise ValueError("--wire-visible-radius-scale must be >= 0")
    if args.wire_min_visible_radius < 0:
        raise ValueError("--wire-min-visible-radius must be >= 0")
    if args.focus_radius <= 0:
        raise ValueError("--focus-radius must be > 0")
    if args.near_terminal_window < 0:
        raise ValueError("--near-terminal-window must be >= 0")

    input_path = Path(args.input).resolve()
    outdir = Path(args.outdir).resolve()
    if not input_path.is_file():
        raise FileNotFoundError(f"Input JSONL not found: {input_path}")
    outdir.mkdir(parents=True, exist_ok=True)

    if args.verbose:
        print(f"[webgl-export] input  : {input_path}")
        print(f"[webgl-export] outdir : {outdir}")

    rows = load_jsonl(input_path)
    geometry_header = find_geometry_header(rows)
    wire_lookup_cm = wire_lookup_cm_from_geometry_header(geometry_header)

    track_kind = args.track_kind
    if track_kind == "auto":
        track_kind = infer_track_kind(rows)
    args.track_kind = track_kind

    tracks, actual_time_mode = build_tracks(
        rows=rows,
        track_kind=track_kind,
        time_mode=args.time_mode,
        min_points=args.min_points,
        point_stride=args.point_stride,
        max_tracks=args.max_tracks,
        track_stride=args.track_stride,
        event_idx_filter=args.event_idx,
        seed_start=args.seed_start,
        seed_stop=args.seed_stop,
        terminal_wire_filters=set(args.terminal_wire),
        verbose=args.verbose,
    )

    unit_factor = UNIT_FACTORS[args.unit_scale]
    tracks = apply_focus_crops(tracks, wire_lookup_cm, unit_factor, args, args.verbose)

    scene, arrays = make_scene(tracks=tracks, rows=rows, args=args, actual_time_mode=actual_time_mode)
    summary = make_summary(scene, arrays, input_path, args)

    scene_path = outdir / args.scene_filename
    html_path = outdir / args.html_filename
    summary_path = outdir / args.summary_filename

    with scene_path.open("w", encoding="utf-8") as f:
        json.dump(scene, f, indent=2)
    with html_path.open("w", encoding="utf-8") as f:
        f.write(viewer_html_template(args.scene_filename))
    with summary_path.open("w", encoding="utf-8") as f:
        json.dump(summary, f, indent=2)

    file_map = {
        args.segments_positions_filename: arrays["segments_positions"],
        args.segments_colorids_filename: arrays["segments_color_ids"],
        args.heads_positions_filename: arrays["heads_positions"],
        args.heads_colorids_filename: arrays["heads_color_ids"],
        args.seeds_positions_filename: arrays["seeds_positions"],
        args.seeds_colorids_filename: arrays["seeds_color_ids"],
    }
    for filename, arr in file_map.items():
        write_binary(outdir / filename, arr)

    if args.verbose:
        print(f"[webgl-export] wrote scene   : {scene_path}")
        print(f"[webgl-export] wrote viewer  : {html_path}")
        print(f"[webgl-export] wrote summary : {summary_path}")
        for filename in file_map:
            print(f"[webgl-export] wrote binary  : {outdir / filename}")
        print("[webgl-export] done")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
