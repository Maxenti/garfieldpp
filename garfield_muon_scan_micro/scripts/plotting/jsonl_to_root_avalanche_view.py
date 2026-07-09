#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import math
from collections import defaultdict
from pathlib import Path
from typing import Any

import ROOT

ROOT.gROOT.SetBatch(True)


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(
        description=(
            "Convert Garfield JSONL trajectory exports into a ROOT file containing "
            "a canvas-first 3D ROOT view, raw 3D ROOT objects, saved 2D projection "
            "canvases, and a point TTree."
        )
    )
    p.add_argument("--input", required=True, help="Input Garfield JSONL file.")
    p.add_argument("--output", required=True, help="Output ROOT file.")
    p.add_argument(
        "--track-kind",
        choices=["auto", "electron", "drift_line"],
        default="auto",
        help="Which trajectory schema to use.",
    )
    p.add_argument("--event-idx", type=int, default=None, help="Optional event filter.")
    p.add_argument("--seed-idx", type=int, default=None, help="Optional seed filter.")
    p.add_argument("--max-tracks", type=int, default=None, help="Optional maximum number of tracks.")
    p.add_argument("--min-points", type=int, default=2, help="Minimum points required per track.")
    p.add_argument("--stride", type=int, default=1, help="Keep every Nth point per trajectory.")
    p.add_argument(
        "--unit-scale",
        choices=["cm", "mm", "um"],
        default="mm",
        help="Coordinate units stored in the drawn ROOT objects.",
    )
    p.add_argument(
        "--color-mode",
        choices=["track", "time", "field", "potential", "radius", "path_length"],
        default="field",
        help="How to color each trajectory or trajectory segment.",
    )
    p.add_argument("--title", default="Garfield Avalanche ROOT View", help="Stored title for the view.")
    p.add_argument("--show-endpoints", action="store_true", help="Store and draw start/end markers.")
    p.add_argument("--wire-radius-cm", type=float, default=None, help="Primary sense-wire radius in cm.")
    p.add_argument("--wire-length-cm", type=float, default=None, help="Displayed full wire length in cm.")
    p.add_argument("--x-wire-cm", type=float, default=None, help="Primary sense-wire center x in cm.")
    p.add_argument("--y-wire-cm", type=float, default=None, help="Primary sense-wire center y in cm.")
    p.add_argument("--wire-ribs", type=int, default=0, help="Number of longitudinal wire ribs.")
    p.add_argument("--wire-circle-segments", type=int, default=72, help="Segments in each wire end circle.")
    p.add_argument("--palette", default="kBird", help="ROOT palette name or integer constant.")
    p.add_argument("--canvas-width", type=int, default=1200, help="Saved canvas width.")
    p.add_argument("--canvas-height", type=int, default=1000, help="Saved canvas height.")
    p.add_argument(
        "--skip-projection-canvases",
        action="store_true",
        help="Do not save XY/XZ/YZ projection canvases into the ROOT file.",
    )
    p.add_argument(
        "--skip-3d-canvas",
        action="store_true",
        help="Do not save the canvas-first 3D canvas into the ROOT file.",
    )
    p.add_argument(
        "--show-only-readout-wires",
        action="store_true",
        help="If set, draw only readout-capable wires from geometry_header.",
    )
    return p.parse_args()


def load_rows(path: Path) -> list[dict[str, Any]]:
    rows: list[dict[str, Any]] = []
    with path.open("r", encoding="utf-8") as f:
        for line_num, line in enumerate(f, start=1):
            s = line.strip()
            if not s:
                continue
            try:
                rows.append(json.loads(s))
            except json.JSONDecodeError as exc:
                raise RuntimeError(f"Failed to parse JSON on line {line_num}: {exc}") from exc
    return rows


def filter_rows(rows: list[dict[str, Any]], event_idx: int | None, seed_idx: int | None) -> list[dict[str, Any]]:
    out: list[dict[str, Any]] = []
    for row in rows:
        if event_idx is not None and row.get("event_idx") != event_idx:
            continue
        if seed_idx is not None and row.get("seed_idx") != seed_idx:
            continue
        out.append(row)
    return out


def infer_track_kind(rows: list[dict[str, Any]], requested: str) -> str:
    if requested in {"electron", "drift_line"}:
        return requested
    n_e = sum(1 for r in rows if r.get("record_type") == "electron_point")
    n_d = sum(1 for r in rows if r.get("record_type") == "drift_line_point")
    if n_d > 0:
        return "drift_line"
    if n_e > 0:
        return "electron"
    raise RuntimeError("Could not find electron_point or drift_line_point records in input JSONL.")


def unit_factor(unit: str) -> float:
    if unit == "cm":
        return 1.0
    if unit == "mm":
        return 10.0
    if unit == "um":
        return 10000.0
    raise ValueError(f"Unknown unit {unit}")


def safe_float(row: dict[str, Any], key: str, default: float = 0.0) -> float:
    try:
        return float(row.get(key, default))
    except Exception:
        return default


def safe_bool(row: dict[str, Any], key: str, default: bool = False) -> bool:
    value = row.get(key, default)
    if isinstance(value, bool):
        return value
    if isinstance(value, str):
        return value.lower() in {"1", "true", "yes", "on"}
    return bool(value)


def geometry_from_rows(rows: list[dict[str, Any]]) -> dict[str, Any]:
    out: dict[str, Any] = {}
    for row in rows:
        if row.get("record_type") != "geometry_header":
            continue

        out["outer_radius_cm"] = row.get("outer_radius_cm")
        out["half_length_cm"] = row.get("half_length_cm")
        out["sensor_radius_cm"] = row.get("sensor_radius_cm")
        out["primary_readout_wire_label"] = str(row.get("primary_readout_wire_label", "") or "")

        raw_readout_labels = row.get("readout_wire_labels", [])
        if isinstance(raw_readout_labels, list):
            out["readout_wire_labels"] = [str(x) for x in raw_readout_labels]
        else:
            out["readout_wire_labels"] = []

        wires = row.get("wires", [])
        parsed_wires: list[dict[str, Any]] = []

        if isinstance(wires, list):
            for wire in wires:
                if not isinstance(wire, dict):
                    continue

                parsed = {
                    "name": str(wire.get("name", "")),
                    "readout_label": str(wire.get("readout_label", wire.get("name", ""))),
                    "role": str(wire.get("role", "")),
                    "x_cm": float(wire.get("x_cm", 0.0)),
                    "y_cm": float(wire.get("y_cm", 0.0)),
                    "radius_cm": float(wire.get("radius_cm", 0.0)),
                    "voltage_V": float(wire.get("voltage_V", 0.0)),
                    "is_readout": safe_bool(wire, "is_readout", False),
                }
                parsed["effective_readout_label"] = parsed["readout_label"] or parsed["name"]
                parsed["is_primary_readout"] = (
                    bool(out["primary_readout_wire_label"])
                    and parsed["effective_readout_label"] == out["primary_readout_wire_label"]
                )
                parsed_wires.append(parsed)

        out["wires"] = parsed_wires

        # Choose the primary readout wire if available, else first sense, else origin.
        primary = None
        if out["primary_readout_wire_label"]:
            for wire in parsed_wires:
                if wire["effective_readout_label"] == out["primary_readout_wire_label"]:
                    primary = wire
                    break
        if primary is None:
            for wire in parsed_wires:
                if wire["role"] == "sense":
                    primary = wire
                    break

        if primary is not None:
            out["sense_x_cm"] = primary["x_cm"]
            out["sense_y_cm"] = primary["y_cm"]
            out["sense_radius_cm"] = primary["radius_cm"]

        return out

    return out


def build_tracks(
    rows: list[dict[str, Any]],
    track_kind: str,
    min_points: int,
    stride: int,
    max_tracks: int | None,
) -> list[tuple[tuple[int, int, int], list[dict[str, Any]]]]:
    if track_kind == "electron":
        rec = "electron_point"
        idx_name = "electron_idx"
    else:
        rec = "drift_line_point"
        idx_name = "drift_line_idx"

    grouped: dict[tuple[int, int, int], list[dict[str, Any]]] = defaultdict(list)
    for row in rows:
        if row.get("record_type") != rec:
            continue

        event_idx = row.get("event_idx")
        seed_idx = row.get("seed_idx")
        local_idx = row.get(idx_name)

        if event_idx is None or seed_idx is None or local_idx is None:
            continue

        key = (int(event_idx), int(seed_idx), int(local_idx))
        grouped[key].append(row)

    tracks: list[tuple[tuple[int, int, int], list[dict[str, Any]]]] = []
    for key, pts in grouped.items():
        pts_sorted = sorted(pts, key=lambda r: int(r.get("point_idx", 0)))
        if stride > 1:
            pts_sorted = pts_sorted[::stride]
            if len(pts_sorted) == 1 and len(pts) > 1:
                pts_sorted = [pts_sorted[0], pts[-1]]
        if len(pts_sorted) < min_points:
            continue
        tracks.append((key, pts_sorted))

    tracks.sort(key=lambda x: x[0])
    if max_tracks is not None:
        tracks = tracks[:max_tracks]
    return tracks


def resolve_primary_wire(args: argparse.Namespace, geom: dict[str, Any]) -> dict[str, float]:
    x = args.x_wire_cm if args.x_wire_cm is not None else float(geom.get("sense_x_cm", 0.0))
    y = args.y_wire_cm if args.y_wire_cm is not None else float(geom.get("sense_y_cm", 0.0))

    r = args.wire_radius_cm
    if r is None:
        sense_radius = _coerce_optional_float(geom.get("sense_radius_cm"))
        if sense_radius is not None:
            r = sense_radius

    L = args.wire_length_cm
    if L is None:
        if "half_length_cm" in geom:
            L = 2.0 * float(geom["half_length_cm"])
        else:
            L = 10.0

    return {"x_cm": x, "y_cm": y, "radius_cm": r, "length_cm": L}




def _coerce_optional_float(value):
    if value is None:
        return None
    try:
        return float(value)
    except (TypeError, ValueError):
        return None


def resolve_wire_radius_cm(wire: dict[str, Any], args: argparse.Namespace) -> float:
    """
    Resolve a wire radius in cm using:
      1. wire["radius_cm"] if present and valid
      2. global --wire-radius-cm fallback if provided
      3. hard failure otherwise
    """
    radius_cm = _coerce_optional_float(wire.get("radius_cm"))
    if radius_cm is not None:
        return radius_cm

    if getattr(args, "wire_radius_cm", None) is not None:
        return float(args.wire_radius_cm)

    label = wire.get("readout_label") or wire.get("name") or "<unknown>"
    raise ValueError(
        f"Wire '{label}' is missing radius_cm in geometry_header and no "
        f"--wire-radius-cm fallback was provided."
    )




def resolve_all_wires(args: argparse.Namespace, geom: dict[str, Any]) -> list[dict[str, float]]:
    wires = geom.get("wires", [])
    resolved: list[dict[str, float]] = []

    if isinstance(wires, list) and len(wires) > 0:
        for wire in wires:
            if not isinstance(wire, dict):
                continue
            if args.show_only_readout_wires and not bool(wire.get("is_readout", False)):
                continue
            resolved.append(
                {
                    "name": str(wire.get("name", "")),
                    "readout_label": str(wire.get("readout_label", wire.get("name", ""))),
                    "effective_readout_label": str(wire.get("effective_readout_label", wire.get("name", ""))),
                    "role": str(wire.get("role", "")),
                    "x_cm": float(wire.get("x_cm", 0.0)),
                    "y_cm": float(wire.get("y_cm", 0.0)),
                    "radius_cm": resolve_wire_radius_cm(wire, args),
                    "length_cm": (
                        args.wire_length_cm
                        if args.wire_length_cm is not None
                        else (2.0 * float(geom["half_length_cm"]) if "half_length_cm" in geom else 10.0)
                    ),
                    "is_readout": bool(wire.get("is_readout", False)),
                    "is_primary_readout": bool(wire.get("is_primary_readout", False)),
                }
            )
        return resolved

    primary = resolve_primary_wire(args, geom)
    if primary["radius_cm"] is None:
        return []

    return [
        {
            "name": "sense",
            "readout_label": "sense",
            "effective_readout_label": "sense",
            "role": "sense",
            "x_cm": float(primary["x_cm"]),
            "y_cm": float(primary["y_cm"]),
            "radius_cm": float(primary["radius_cm"]),
            "length_cm": float(primary["length_cm"]),
            "is_readout": True,
            "is_primary_readout": True,
        }
    ]


def configure_palette(name: str) -> None:
    val = getattr(ROOT, name, None)
    if val is None:
        try:
            val = int(name)
        except Exception:
            val = ROOT.kBird
    ROOT.gStyle.SetPalette(val)


def compute_range(tracks: list[tuple[int, list[dict[str, Any]]]], key: str) -> tuple[float, float]:
    vals: list[float] = []
    for _, pts in tracks:
        for p in pts:
            if key in p:
                vals.append(safe_float(p, key))
    if not vals:
        return (0.0, 1.0)
    return (min(vals), max(vals))


def color_key_for_mode(mode: str) -> str | None:
    return {
        "time": "t_ns",
        "field": "emag_V_per_cm",
        "potential": "potential_V",
        "radius": "r_cm",
        "path_length": "path_length_cm",
        "track": None,
    }.get(mode, None)


def scalar_from_point(point: dict[str, Any], color_mode: str, fallback: float = 0.0) -> float:
    key = color_key_for_mode(color_mode)
    if key is None:
        return fallback
    return safe_float(point, key, fallback)


def color_from_scalar(value: float, vmin: float, vmax: float) -> int:
    if vmax <= vmin:
        frac = 0.5
    else:
        frac = max(0.0, min(1.0, (value - vmin) / (vmax - vmin)))

    bins = [
        ROOT.kBlue + 2,
        ROOT.kAzure + 7,
        ROOT.kTeal + 3,
        ROOT.kGreen + 3,
        ROOT.kSpring + 9,
        ROOT.kOrange + 7,
        ROOT.kRed + 1,
        ROOT.kMagenta + 2,
    ]

    idx = int(frac * len(bins))
    if idx >= len(bins):
        idx = len(bins) - 1
    if idx < 0:
        idx = 0

    color = bins[idx]
    if color <= 0:
        color = ROOT.kBlue + 2
    return color


def compute_bounds(tracks: list[tuple[int, list[dict[str, Any]]]], factor: float) -> tuple[float, float, float, float, float, float]:
    xs: list[float] = []
    ys: list[float] = []
    zs: list[float] = []
    for _, pts in tracks:
        for p in pts:
            xs.append(safe_float(p, "x_cm") * factor)
            ys.append(safe_float(p, "y_cm") * factor)
            zs.append(safe_float(p, "z_cm") * factor)

    if not xs:
        return (-1.0, 1.0, -1.0, 1.0, -1.0, 1.0)

    xmin, xmax = min(xs), max(xs)
    ymin, ymax = min(ys), max(ys)
    zmin, zmax = min(zs), max(zs)

    dx = max(1.0e-3, 0.05 * max(abs(xmax - xmin), 1.0e-3))
    dy = max(1.0e-3, 0.05 * max(abs(ymax - ymin), 1.0e-3))
    dz = max(1.0e-3, 0.05 * max(abs(zmax - zmin), 1.0e-3))

    return (xmin - dx, xmax + dx, ymin - dy, ymax + dy, zmin - dz, zmax + dz)


def expand_bounds_with_wires(
    bounds: tuple[float, float, float, float, float, float],
    wires: list[dict[str, float]],
    factor: float,
) -> tuple[float, float, float, float, float, float]:
    xmin, xmax, ymin, ymax, zmin, zmax = bounds

    # Expand only in x/y so nonlocal field wires are visible if requested.
    # Keep z controlled by the actual trajectory spread.
    for w in wires:
        x0 = float(w["x_cm"]) * factor
        y0 = float(w["y_cm"]) * factor
        r = float(w["radius_cm"]) * factor

        xmin = min(xmin, x0 - r)
        xmax = max(xmax, x0 + r)
        ymin = min(ymin, y0 - r)
        ymax = max(ymax, y0 + r)

    dx = max(1.0e-3, 0.03 * max(abs(xmax - xmin), 1.0e-3))
    dy = max(1.0e-3, 0.03 * max(abs(ymax - ymin), 1.0e-3))
    dz = max(1.0e-3, 0.03 * max(abs(zmax - zmin), 1.0e-3))

    return (xmin - dx, xmax + dx, ymin - dy, ymax + dy, zmin - dz, zmax + dz)


def color_for_track(mode: str, seq_idx: int, n_tracks: int, points: list[dict[str, Any]], vmin: float, vmax: float) -> int:
    if mode == "track":
        frac = 0.5 if n_tracks <= 1 else seq_idx / max(1, n_tracks - 1)
    else:
        key = {
            "field": "emag_V_per_cm",
            "potential": "potential_V",
            "radius": "r_cm",
            "path_length": "path_length_cm",
        }.get(mode, None)
        if key is None:
            frac = 0.5 if n_tracks <= 1 else seq_idx / max(1, n_tracks - 1)
        else:
            vals = [safe_float(p, key) for p in points if key in p]
            if not vals or vmax <= vmin:
                frac = 0.5
            else:
                mean_val = sum(vals) / len(vals)
                frac = max(0.0, min(1.0, (mean_val - vmin) / (vmax - vmin)))
    ncol = ROOT.gStyle.GetNumberOfColors()
    idx = int(round(frac * max(0, ncol - 1)))
    return ROOT.TColor.GetColorPalette(idx)


def wire_color_for_role(role: str, is_readout: bool = False, is_primary_readout: bool = False) -> int:
    if role == "field":
        return ROOT.kRed + 1
    if is_primary_readout:
        return ROOT.kGray + 3
    if is_readout:
        return ROOT.kBlue + 1
    if role == "sense":
        return ROOT.kGray + 2
    return ROOT.kBlack


def wire_line_width(role: str, is_readout: bool = False, is_primary_readout: bool = False) -> int:
    if role == "field":
        return 2
    if is_primary_readout:
        return 4
    if is_readout:
        return 3
    if role == "sense":
        return 3
    return 2


def make_wire_parts(
    x_cm: float,
    y_cm: float,
    radius_cm: float,
    factor: float,
    zmin_display: float,
    zmax_display: float,
    n_ribs: int,
    n_circle_segments: int,
    role: str = "sense",
    is_readout: bool = False,
    is_primary_readout: bool = False,
) -> ROOT.TObjArray:
    arr = ROOT.TObjArray()
    arr.SetName("wire_parts")
    arr.SetOwner(False)

    zmin = zmin_display
    zmax = zmax_display
    x0 = x_cm * factor
    y0 = y_cm * factor
    r = radius_cm * factor

    line_color = wire_color_for_role(role, is_readout=is_readout, is_primary_readout=is_primary_readout)
    rib_color = line_color

    for z in [zmin, zmax]:
        circ = ROOT.TPolyLine3D(n_circle_segments + 1)
        for i in range(n_circle_segments + 1):
            th = 2.0 * math.pi * i / n_circle_segments
            circ.SetPoint(i, x0 + r * math.cos(th), y0 + r * math.sin(th), z)
        circ.SetLineColor(line_color)
        circ.SetLineWidth(wire_line_width(role, is_readout=is_readout, is_primary_readout=is_primary_readout))
        ROOT.SetOwnership(circ, False)
        arr.Add(circ)

    if n_ribs > 0:
        for ir in range(n_ribs):
            th = 2.0 * math.pi * ir / n_ribs
            rib = ROOT.TPolyLine3D(2)
            rib.SetPoint(0, x0 + r * math.cos(th), y0 + r * math.sin(th), zmin)
            rib.SetPoint(1, x0 + r * math.cos(th), y0 + r * math.sin(th), zmax)
            rib.SetLineColor(rib_color)
            rib.SetLineWidth(1)
            ROOT.SetOwnership(rib, False)
            arr.Add(rib)

    return arr


def write_point_tree(fout: ROOT.TFile, tracks: list[tuple[Any, list[dict[str, Any]]]], track_kind: str, factor: float) -> None:
    import array

    tree = ROOT.TTree("points", "Trajectory points")
    track_idx = array.array("i", [0])
    event_idx = array.array("i", [-1])
    seed_idx = array.array("i", [-1])
    local_track_idx = array.array("i", [-1])
    point_idx = array.array("i", [0])
    x = array.array("d", [0.0])
    y = array.array("d", [0.0])
    z = array.array("d", [0.0])
    r = array.array("d", [0.0])
    path = array.array("d", [0.0])
    field = array.array("d", [0.0])
    potential = array.array("d", [0.0])

    tree.Branch("track_idx", track_idx, "track_idx/I")
    tree.Branch("event_idx", event_idx, "event_idx/I")
    tree.Branch("seed_idx", seed_idx, "seed_idx/I")
    tree.Branch("local_track_idx", local_track_idx, "local_track_idx/I")
    tree.Branch("point_idx", point_idx, "point_idx/I")
    tree.Branch("x", x, "x/D")
    tree.Branch("y", y, "y/D")
    tree.Branch("z", z, "z/D")
    tree.Branch("r", r, "r/D")
    tree.Branch("path_length_cm", path, "path_length_cm/D")
    tree.Branch("emag_V_per_cm", field, "emag_V_per_cm/D")
    tree.Branch("potential_V", potential, "potential_V/D")

    for global_track_idx, (idx, pts) in enumerate(tracks):
        if isinstance(idx, tuple):
            if len(idx) == 3:
                this_event_idx, this_seed_idx, this_local_track_idx = idx
            elif len(idx) == 2:
                this_event_idx, this_seed_idx = idx
                this_local_track_idx = -1
            else:
                this_event_idx = -1
                this_seed_idx = -1
                this_local_track_idx = -1
        else:
            this_event_idx = -1
            this_seed_idx = -1
            this_local_track_idx = int(idx)

        for p in pts:
            track_idx[0] = global_track_idx
            event_idx[0] = int(this_event_idx)
            seed_idx[0] = int(this_seed_idx)
            local_track_idx[0] = int(this_local_track_idx)
            point_idx[0] = int(p.get("point_idx", 0))
            x[0] = safe_float(p, "x_cm") * factor
            y[0] = safe_float(p, "y_cm") * factor
            z[0] = safe_float(p, "z_cm") * factor
            r[0] = safe_float(p, "r_cm")
            path[0] = safe_float(p, "path_length_cm")
            field[0] = safe_float(p, "emag_V_per_cm")
            potential[0] = safe_float(p, "potential_V")
            tree.Fill()

    fout.WriteObject(tree, "points")
    fout.WriteObject(ROOT.TNamed("track_kind", track_kind), "track_kind")


def axis_pair_for_plane(plane: str) -> tuple[str, str]:
    if plane == "xy":
        return ("x_cm", "y_cm")
    if plane == "xz":
        return ("x_cm", "z_cm")
    if plane == "yz":
        return ("y_cm", "z_cm")
    raise ValueError(f"Unknown plane {plane}")


def make_wire_projection(
    plane: str,
    x_cm: float,
    y_cm: float,
    radius_cm: float,
    length_cm: float,
    factor: float,
    role: str = "sense",
    is_readout: bool = False,
    is_primary_readout: bool = False,
) -> ROOT.TPolyLine:
    line_color = wire_color_for_role(role, is_readout=is_readout, is_primary_readout=is_primary_readout)
    line_width = wire_line_width(role, is_readout=is_readout, is_primary_readout=is_primary_readout)

    if plane == "xy":
        nseg = 100
        poly = ROOT.TPolyLine(nseg + 1)
        for i in range(nseg + 1):
            th = 2.0 * math.pi * i / nseg
            poly.SetPoint(
                i,
                (x_cm + radius_cm * math.cos(th)) * factor,
                (y_cm + radius_cm * math.sin(th)) * factor,
            )
        poly.SetLineColor(line_color)
        poly.SetLineWidth(line_width)
        return poly

    if plane == "xz":
        x_left = (x_cm - radius_cm) * factor
        x_right = (x_cm + radius_cm) * factor
        zmin = -0.5 * length_cm * factor
        zmax = 0.5 * length_cm * factor
        poly = ROOT.TPolyLine(5)
        poly.SetPoint(0, x_left, zmin)
        poly.SetPoint(1, x_right, zmin)
        poly.SetPoint(2, x_right, zmax)
        poly.SetPoint(3, x_left, zmax)
        poly.SetPoint(4, x_left, zmin)
        poly.SetLineColor(line_color)
        poly.SetLineWidth(line_width)
        return poly

    if plane == "yz":
        y_left = (y_cm - radius_cm) * factor
        y_right = (y_cm + radius_cm) * factor
        zmin = -0.5 * length_cm * factor
        zmax = 0.5 * length_cm * factor
        poly = ROOT.TPolyLine(5)
        poly.SetPoint(0, y_left, zmin)
        poly.SetPoint(1, y_right, zmin)
        poly.SetPoint(2, y_right, zmax)
        poly.SetPoint(3, y_left, zmax)
        poly.SetPoint(4, y_left, zmin)
        poly.SetLineColor(line_color)
        poly.SetLineWidth(line_width)
        return poly

    raise ValueError(f"Unknown plane {plane}")


def draw_colored_track_segments_2d(
    pts: list[dict[str, Any]],
    a1: str,
    a2: str,
    factor: float,
    color_mode: str,
    vmin: float,
    vmax: float,
    mg: ROOT.TMultiGraph,
    keepalive: list[ROOT.TObject],
    line_width: int = 2,
) -> None:
    if len(pts) < 2:
        return

    if color_mode == "track":
        gr = ROOT.TGraph(len(pts))
        ROOT.SetOwnership(gr, False)
        for ip, p in enumerate(pts):
            gr.SetPoint(
                ip,
                safe_float(p, a1) * factor,
                safe_float(p, a2) * factor,
            )
        gr.SetLineColor(ROOT.kBlue + 1)
        gr.SetLineWidth(line_width)
        mg.Add(gr, "L")
        keepalive.append(gr)
        return

    for i in range(len(pts) - 1):
        p0 = pts[i]
        p1 = pts[i + 1]

        gr = ROOT.TGraph(2)
        ROOT.SetOwnership(gr, False)
        gr.SetPoint(0, safe_float(p0, a1) * factor, safe_float(p0, a2) * factor)
        gr.SetPoint(1, safe_float(p1, a1) * factor, safe_float(p1, a2) * factor)

        sval = 0.5 * (
            scalar_from_point(p0, color_mode, 0.0) +
            scalar_from_point(p1, color_mode, 0.0)
        )
        seg_color = color_from_scalar(sval, vmin, vmax)
        if seg_color <= 0:
            seg_color = ROOT.kBlue + 2
        gr.SetLineColor(seg_color)
        gr.SetLineWidth(line_width)
        mg.Add(gr, "L")
        keepalive.append(gr)


def draw_all_wire_projections(
    plane: str,
    wires: list[dict[str, float]],
    factor: float,
    keepalive: list[ROOT.TObject],
) -> None:
    for wire in wires:
        poly = make_wire_projection(
            plane=plane,
            x_cm=float(wire["x_cm"]),
            y_cm=float(wire["y_cm"]),
            radius_cm=float(wire["radius_cm"]),
            length_cm=float(wire["length_cm"]),
            factor=factor,
            role=str(wire.get("role", "sense")),
            is_readout=bool(wire.get("is_readout", False)),
            is_primary_readout=bool(wire.get("is_primary_readout", False)),
        )
        ROOT.SetOwnership(poly, False)
        poly.Draw("L SAME")
        keepalive.append(poly)


def save_projection_canvas(
    fout: ROOT.TFile,
    canvas_name: str,
    canvas_title: str,
    plane: str,
    tracks: list[tuple[int, list[dict[str, Any]]]],
    factor: float,
    wire: dict[str, float],
    color_mode: str,
    vmin: float,
    vmax: float,
    canvas_width: int,
    canvas_height: int,
    draw_endpoints: bool,
    unit_label: str,
) -> None:
    a1, a2 = axis_pair_for_plane(plane)

    c = ROOT.TCanvas(canvas_name, canvas_title, canvas_width, canvas_height)
    c.SetFillColor(0)
    c.SetGrid(0, 0)
    ROOT.SetOwnership(c, False)

    mg = ROOT.TMultiGraph()
    mg.SetTitle(canvas_title)
    ROOT.SetOwnership(mg, False)

    keepalive: list[ROOT.TObject] = []

    for _, pts in tracks:
        draw_colored_track_segments_2d(
            pts=pts,
            a1=a1,
            a2=a2,
            factor=factor,
            color_mode=color_mode,
            vmin=vmin,
            vmax=vmax,
            mg=mg,
            keepalive=keepalive,
            line_width=3,
        )

        if draw_endpoints and len(pts) >= 1:
            p0 = pts[0]
            p1 = pts[-1]

            g0 = ROOT.TGraph(1)
            ROOT.SetOwnership(g0, False)
            g0.SetPoint(0, safe_float(p0, a1) * factor, safe_float(p0, a2) * factor)
            g0.SetMarkerColor(ROOT.kGreen + 2)
            g0.SetMarkerStyle(20)
            g0.SetMarkerSize(0.45)
            mg.Add(g0, "P")
            keepalive.append(g0)

            g1 = ROOT.TGraph(1)
            ROOT.SetOwnership(g1, False)
            g1.SetPoint(0, safe_float(p1, a1) * factor, safe_float(p1, a2) * factor)
            g1.SetMarkerColor(ROOT.kRed + 1)
            g1.SetMarkerStyle(29)
            g1.SetMarkerSize(0.55)
            mg.Add(g1, "P")
            keepalive.append(g1)

    mg.Draw("A")
    keepalive.append(mg)

    x_title = {"xy": "x", "xz": "x", "yz": "y"}[plane]
    y_title = {"xy": "y", "xz": "z", "yz": "z"}[plane]

    mg.GetXaxis().SetTitle(f"{x_title} [{unit_label}]")
    mg.GetYaxis().SetTitle(f"{y_title} [{unit_label}]")

    wires = wire.get("all_wires", [])

    xmin = min(safe_float(p, a1) * factor for _, pts in tracks for p in pts)
    xmax = max(safe_float(p, a1) * factor for _, pts in tracks for p in pts)
    ymin = min(safe_float(p, a2) * factor for _, pts in tracks for p in pts)
    ymax = max(safe_float(p, a2) * factor for _, pts in tracks for p in pts)

    for w in wires:
        x0 = float(w["x_cm"]) * factor
        y0 = float(w["y_cm"]) * factor
        r = float(w["radius_cm"]) * factor

        if plane == "xy":
            xmin = min(xmin, x0 - r)
            xmax = max(xmax, x0 + r)
            ymin = min(ymin, y0 - r)
            ymax = max(ymax, y0 + r)
        elif plane == "xz":
            xmin = min(xmin, x0 - r)
            xmax = max(xmax, x0 + r)
        elif plane == "yz":
            xmin = min(xmin, y0 - r)
            xmax = max(xmax, y0 + r)

    dx = max(1.0e-3, 0.03 * max(abs(xmax - xmin), 1.0e-3))
    dy = max(1.0e-3, 0.03 * max(abs(ymax - ymin), 1.0e-3))

    mg.GetXaxis().SetLimits(xmin - dx, xmax + dx)
    mg.SetMinimum(ymin - dy)
    mg.SetMaximum(ymax + dy)

    draw_all_wire_projections(
        plane=plane,
        wires=wires,
        factor=factor,
        keepalive=keepalive,
    )

    if plane == "xy":
        ROOT.gPad.SetFixedAspectRatio()

    c.Modified()
    c.Update()
    fout.WriteObject(c, canvas_name)


def draw_colored_track_segments_3d(
    pts: list[dict[str, Any]],
    factor: float,
    color_mode: str,
    vmin: float,
    vmax: float,
    keepalive: list[ROOT.TObject],
    line_width: int = 2,
) -> None:
    if len(pts) < 2:
        return

    if color_mode == "track":
        pl = ROOT.TPolyLine3D(len(pts))
        ROOT.SetOwnership(pl, False)
        pl.SetLineColor(ROOT.kBlue + 1)
        pl.SetLineWidth(line_width)
        for ip, p in enumerate(pts):
            pl.SetPoint(
                ip,
                safe_float(p, "x_cm") * factor,
                safe_float(p, "y_cm") * factor,
                safe_float(p, "z_cm") * factor,
            )
        pl.Draw("SAME")
        keepalive.append(pl)
        return

    for i in range(len(pts) - 1):
        p0 = pts[i]
        p1 = pts[i + 1]

        seg = ROOT.TPolyLine3D(2)
        ROOT.SetOwnership(seg, False)

        seg.SetPoint(
            0,
            safe_float(p0, "x_cm") * factor,
            safe_float(p0, "y_cm") * factor,
            safe_float(p0, "z_cm") * factor,
        )
        seg.SetPoint(
            1,
            safe_float(p1, "x_cm") * factor,
            safe_float(p1, "y_cm") * factor,
            safe_float(p1, "z_cm") * factor,
        )

        sval = 0.5 * (
            scalar_from_point(p0, color_mode, 0.0) +
            scalar_from_point(p1, color_mode, 0.0)
        )
        seg_color = color_from_scalar(sval, vmin, vmax)
        if seg_color <= 0:
            seg_color = ROOT.kBlue + 2
        seg.SetLineColor(seg_color)
        seg.SetLineWidth(line_width)
        seg.Draw("SAME")
        keepalive.append(seg)


def save_3d_canvas(
    fout: ROOT.TFile,
    canvas_name: str,
    canvas_title: str,
    tracks: list[tuple[int, list[dict[str, Any]]]],
    factor: float,
    wire: dict[str, float],
    color_mode: str,
    vmin: float,
    vmax: float,
    canvas_width: int,
    canvas_height: int,
    draw_endpoints: bool,
    wire_ribs: int,
    wire_circle_segments: int,
    unit_label: str,
) -> None:
    xmin, xmax, ymin, ymax, zmin, zmax = compute_bounds(tracks, factor)
    wires = wire.get("all_wires", [])
    xmin, xmax, ymin, ymax, zmin, zmax = expand_bounds_with_wires(
        (xmin, xmax, ymin, ymax, zmin, zmax),
        wires,
        factor,
    )

    c = ROOT.TCanvas(canvas_name, canvas_title, canvas_width, canvas_height)
    c.SetFillColor(0)
    c.SetGrid(0, 0)
    ROOT.SetOwnership(c, False)

    c.cd()
    frame = ROOT.TH3F(
        "frame3d",
        f"{canvas_title};x [{unit_label}];y [{unit_label}];z [{unit_label}]",
        10, xmin, xmax,
        10, ymin, ymax,
        10, zmin, zmax,
    )
    ROOT.SetOwnership(frame, False)
    frame.SetStats(False)
    frame.SetLineColor(ROOT.kGray)
    frame.Draw()

    keepalive: list[ROOT.TObject] = [frame]

    for _, pts in tracks:
        draw_colored_track_segments_3d(
            pts=pts,
            factor=factor,
            color_mode=color_mode,
            vmin=vmin,
            vmax=vmax,
            keepalive=keepalive,
            line_width=4,
        )

        if draw_endpoints and len(pts) >= 1:
            p0 = pts[0]
            p1 = pts[-1]

            pm0 = ROOT.TPolyMarker3D(1)
            ROOT.SetOwnership(pm0, False)
            pm0.SetPoint(0, safe_float(p0, "x_cm") * factor, safe_float(p0, "y_cm") * factor, safe_float(p0, "z_cm") * factor)
            pm0.SetMarkerColor(ROOT.kGreen + 2)
            pm0.SetMarkerStyle(20)
            pm0.SetMarkerSize(0.35)
            pm0.Draw("P SAME")
            keepalive.append(pm0)

            pm1 = ROOT.TPolyMarker3D(1)
            ROOT.SetOwnership(pm1, False)
            pm1.SetPoint(0, safe_float(p1, "x_cm") * factor, safe_float(p1, "y_cm") * factor, safe_float(p1, "z_cm") * factor)
            pm1.SetMarkerColor(ROOT.kRed + 1)
            pm1.SetMarkerStyle(29)
            pm1.SetMarkerSize(0.45)
            pm1.Draw("P SAME")
            keepalive.append(pm1)

    for w in wires:
        wire_parts = make_wire_parts(
            x_cm=float(w["x_cm"]),
            y_cm=float(w["y_cm"]),
            radius_cm=float(w["radius_cm"]),
            factor=factor,
            zmin_display=zmin,
            zmax_display=zmax,
            n_ribs=max(0, wire_ribs),
            n_circle_segments=max(48, wire_circle_segments),
            role=str(w.get("role", "sense")),
            is_readout=bool(w.get("is_readout", False)),
            is_primary_readout=bool(w.get("is_primary_readout", False)),
        )
        ROOT.SetOwnership(wire_parts, False)
        keepalive.append(wire_parts)

        for i in range(wire_parts.GetEntriesFast()):
            obj = wire_parts.At(i)
            if obj:
                obj.Draw("SAME")

    c.Modified()
    c.Update()
    fout.WriteObject(frame, "frame3d")
    fout.WriteObject(c, canvas_name)


def main() -> None:
    args = parse_args()
    configure_palette(args.palette)

    input_path = Path(args.input)
    output_path = Path(args.output)
    output_path.parent.mkdir(parents=True, exist_ok=True)

    rows = load_rows(input_path)
    rows = filter_rows(rows, args.event_idx, args.seed_idx)
    if not rows:
        raise SystemExit("No rows remain after filtering.")

    track_kind = infer_track_kind(rows, args.track_kind)
    tracks = build_tracks(rows, track_kind, args.min_points, max(1, args.stride), args.max_tracks)
    if not tracks:
        raise SystemExit("No trajectories remain after grouping/filtering.")

    geom = geometry_from_rows(rows)

    wire = {
        "x_cm": 0.0,
        "y_cm": 0.0,
        "radius_cm": None,
        "length_cm": 10.0,
        "all_wires": [],
    }

    all_wires: list[dict[str, float]] = []

    need_wire_overlay = False
    if not args.skip_3d_canvas:
        need_wire_overlay = True
    if not args.skip_projection_canvases:
        need_wire_overlay = True

    if need_wire_overlay:
        wire = resolve_primary_wire(args, geom)
        all_wires = resolve_all_wires(args, geom)
        wire["all_wires"] = all_wires

    factor = unit_factor(args.unit_scale)

    if args.color_mode == "time":
        vmin, vmax = compute_range(tracks, "t_ns")
    elif args.color_mode == "field":
        vmin, vmax = compute_range(tracks, "emag_V_per_cm")
    elif args.color_mode == "potential":
        vmin, vmax = compute_range(tracks, "potential_V")
    elif args.color_mode == "radius":
        vmin, vmax = compute_range(tracks, "r_cm")
    elif args.color_mode == "path_length":
        vmin, vmax = compute_range(tracks, "path_length_cm")
    else:
        vmin, vmax = (0.0, 1.0)

    fout = ROOT.TFile(str(output_path), "RECREATE")
    fout.WriteObject(ROOT.TNamed("title", args.title), "title")
    fout.WriteObject(ROOT.TNamed("input_jsonl", str(input_path)), "input_jsonl")
    fout.WriteObject(ROOT.TNamed("unit_scale", args.unit_scale), "unit_scale")
    fout.WriteObject(ROOT.TParameter(float)("unit_factor", factor), "unit_factor")
    wire_radius_cm = wire["radius_cm"]
    if wire_radius_cm is None:
        if args.wire_radius_cm is not None:
            wire_radius_cm = float(args.wire_radius_cm)
        else:
            wire_radius_cm = 0.0

    fout.WriteObject(
        ROOT.TParameter(float)("wire_radius_cm", float(wire_radius_cm)),
        "wire_radius_cm",
    )
    fout.WriteObject(ROOT.TParameter(float)("wire_length_cm", float(wire["length_cm"])), "wire_length_cm")
    fout.WriteObject(ROOT.TParameter(float)("x_wire_cm", float(wire["x_cm"])), "x_wire_cm")
    fout.WriteObject(ROOT.TParameter(float)("y_wire_cm", float(wire["y_cm"])), "y_wire_cm")
    fout.WriteObject(ROOT.TNamed("color_mode", args.color_mode), "color_mode")

    if "primary_readout_wire_label" in geom:
        fout.WriteObject(
            ROOT.TNamed("primary_readout_wire_label", str(geom.get("primary_readout_wire_label", ""))),
            "primary_readout_wire_label",
        )
    fout.WriteObject(
        ROOT.TNamed("n_wires_overlay", str(len(all_wires))),
        "n_wires_overlay",
    )

    tracks_arr = ROOT.TObjArray()
    tracks_arr.SetName("tracks")
    tracks_arr.SetOwner(False)

    start_arr = ROOT.TObjArray()
    start_arr.SetName("start_markers")
    start_arr.SetOwner(False)

    end_arr = ROOT.TObjArray()
    end_arr.SetName("end_markers")
    end_arr.SetOwner(False)

    n_tracks = len(tracks)
    for seq_idx, (_, pts) in enumerate(tracks):
        line = ROOT.TPolyLine3D(len(pts))
        color = color_for_track(args.color_mode, seq_idx, n_tracks, pts, vmin, vmax)
        for ip, p in enumerate(pts):
            line.SetPoint(
                ip,
                safe_float(p, "x_cm") * factor,
                safe_float(p, "y_cm") * factor,
                safe_float(p, "z_cm") * factor,
            )
        line.SetLineColor(color)
        line.SetLineWidth(2)
        ROOT.SetOwnership(line, False)
        tracks_arr.Add(line)

        if args.show_endpoints:
            p0 = pts[0]
            p1 = pts[-1]

            start = ROOT.TPolyMarker3D(1)
            start.SetPoint(
                0,
                safe_float(p0, "x_cm") * factor,
                safe_float(p0, "y_cm") * factor,
                safe_float(p0, "z_cm") * factor,
            )
            start.SetMarkerColor(ROOT.kGreen + 2)
            start.SetMarkerStyle(20)
            start.SetMarkerSize(0.7)
            ROOT.SetOwnership(start, False)
            start_arr.Add(start)

            end = ROOT.TPolyMarker3D(1)
            end.SetPoint(
                0,
                safe_float(p1, "x_cm") * factor,
                safe_float(p1, "y_cm") * factor,
                safe_float(p1, "z_cm") * factor,
            )
            end.SetMarkerColor(ROOT.kRed + 1)
            end.SetMarkerStyle(29)
            end.SetMarkerSize(1.0)
            ROOT.SetOwnership(end, False)
            end_arr.Add(end)

    wire_arr = ROOT.TObjArray()
    wire_arr.SetName("wire_parts")
    wire_arr.SetOwner(False)

    for w in all_wires:
        parts = make_wire_parts(
            x_cm=float(w["x_cm"]),
            y_cm=float(w["y_cm"]),
            radius_cm=resolve_wire_radius_cm(w, args),
            factor=factor,
            zmin_display=-5.0,
            zmax_display=5.0,
            n_ribs=max(0, args.wire_ribs),
            n_circle_segments=max(48, args.wire_circle_segments),
            role=str(w.get("role", "sense")),
            is_readout=bool(w.get("is_readout", False)),
            is_primary_readout=bool(w.get("is_primary_readout", False)),
        )
        ROOT.SetOwnership(parts, False)
        for i in range(parts.GetEntriesFast()):
            obj = parts.At(i)
            if obj:
                wire_arr.Add(obj)

    ROOT.SetOwnership(wire_arr, False)

    fout.WriteObject(tracks_arr, "tracks")
    fout.WriteObject(wire_arr, "wire_parts")
    if args.show_endpoints:
        fout.WriteObject(start_arr, "start_markers")
        fout.WriteObject(end_arr, "end_markers")

    write_point_tree(fout, tracks, track_kind, factor)

    if not args.skip_3d_canvas:
        save_3d_canvas(
            fout=fout,
            canvas_name="c_3d",
            canvas_title=f"{args.title} 3D",
            tracks=tracks,
            factor=factor,
            wire=wire,
            color_mode=args.color_mode,
            vmin=vmin,
            vmax=vmax,
            canvas_width=args.canvas_width,
            canvas_height=args.canvas_height,
            draw_endpoints=args.show_endpoints,
            wire_ribs=args.wire_ribs,
            wire_circle_segments=args.wire_circle_segments,
            unit_label=args.unit_scale,
        )

    if not args.skip_projection_canvases:
        save_projection_canvas(
            fout=fout,
            canvas_name="c_xy",
            canvas_title=f"{args.title} XY",
            plane="xy",
            tracks=tracks,
            factor=factor,
            wire=wire,
            color_mode=args.color_mode,
            vmin=vmin,
            vmax=vmax,
            canvas_width=args.canvas_width,
            canvas_height=args.canvas_height,
            draw_endpoints=args.show_endpoints,
            unit_label=args.unit_scale,
        )
        save_projection_canvas(
            fout=fout,
            canvas_name="c_xz",
            canvas_title=f"{args.title} XZ",
            plane="xz",
            tracks=tracks,
            factor=factor,
            wire=wire,
            color_mode=args.color_mode,
            vmin=vmin,
            vmax=vmax,
            canvas_width=args.canvas_width,
            canvas_height=args.canvas_height,
            draw_endpoints=args.show_endpoints,
            unit_label=args.unit_scale,
        )
        save_projection_canvas(
            fout=fout,
            canvas_name="c_yz",
            canvas_title=f"{args.title} YZ",
            plane="yz",
            tracks=tracks,
            factor=factor,
            wire=wire,
            color_mode=args.color_mode,
            vmin=vmin,
            vmax=vmax,
            canvas_width=args.canvas_width,
            canvas_height=args.canvas_height,
            draw_endpoints=args.show_endpoints,
            unit_label=args.unit_scale,
        )

    fout.Close()
    print(f"[INFO] Wrote ROOT view file: {output_path}")
    print(f"[INFO] Track kind: {track_kind}")
    print(f"[INFO] Number of trajectories: {len(tracks)}")
    print(f"[INFO] Number of overlaid wires: {len(all_wires)}")
    print("[INFO] Stored raw 3D objects: tracks, wire_parts, start_markers/end_markers, points")
    if not args.skip_3d_canvas:
        print("[INFO] Saved 3D canvas: c_3d and frame3d")
    if not args.skip_projection_canvases:
        print("[INFO] Saved projection canvases: c_xy, c_xz, c_yz")


if __name__ == "__main__":
    main()