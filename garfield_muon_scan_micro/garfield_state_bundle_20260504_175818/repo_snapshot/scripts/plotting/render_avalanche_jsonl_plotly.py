#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import math
from collections import defaultdict
from pathlib import Path
from typing import Any

import plotly.graph_objects as go
from plotly.colors import sample_colorscale


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Render Garfield JSONL trajectory exports as interactive 3D/2D Plotly HTML. "
            "Supports both sparse electron_point exports and dense drift_line_point exports."
        )
    )
    parser.add_argument(
        "--input",
        required=True,
        help="Path to Garfield JSONL export (electron_point or drift_line_point based).",
    )
    parser.add_argument(
        "--output",
        required=True,
        help="Base output path. Suffixes will be added before extension.",
    )

    parser.add_argument("--event-idx", type=int, default=None, help="Optional event_idx filter")
    parser.add_argument("--seed-idx", type=int, default=None, help="Optional seed_idx filter")

    parser.add_argument(
        "--track-kind",
        choices=["auto", "electron", "drift_line"],
        default="auto",
        help="Choose which trajectory record type to use.",
    )
    parser.add_argument(
        "--max-tracks",
        type=int,
        default=None,
        help="Optional maximum number of trajectories to draw",
    )
    parser.add_argument(
        "--min-points",
        type=int,
        default=2,
        help="Minimum number of points required to plot a trajectory",
    )
    parser.add_argument(
        "--stride",
        type=int,
        default=1,
        help="Keep every Nth point along each trajectory to reduce file size",
    )

    parser.add_argument("--line-width", type=float, default=3.0, help="Line width")
    parser.add_argument("--marker-size", type=float, default=3.5, help="Marker size for start/end points")

    parser.add_argument(
        "--color-mode",
        choices=["electron", "time", "path_length", "field", "potential", "radius"],
        default="electron",
        help=(
            "Color trajectories by track index, time, path length, field magnitude, "
            "potential, or radius. Modes that require missing fields will fall back safely."
        ),
    )
    parser.add_argument("--title", default="Garfield Trajectories", help="Plot title prefix")

    parser.add_argument(
        "--unit-scale",
        choices=["cm", "mm", "um"],
        default="mm",
        help="Display coordinates in these units",
    )

    parser.add_argument("--show-endpoints", action="store_true", help="Show start/end markers")
    parser.add_argument("--show-wire", action="store_true", help="Overlay wires from geometry_header")
    parser.add_argument(
        "--show-only-readout-wires",
        action="store_true",
        help="If set, draw only readout-capable wires from geometry_header.",
    )

    parser.add_argument(
        "--wire-radius-cm",
        type=float,
        default=None,
        help="Primary readout wire radius in cm for fallback overlay; optional if geometry_header is present",
    )
    parser.add_argument(
        "--wire-length-cm",
        type=float,
        default=None,
        help="Full z-length in cm of displayed wire overlay; optional if geometry_header is present",
    )
    parser.add_argument("--x-wire-cm", type=float, default=None, help="Primary readout wire center x in cm")
    parser.add_argument("--y-wire-cm", type=float, default=None, help="Primary readout wire center y in cm")

    parser.add_argument(
        "--aspect-mode",
        choices=["data", "cube", "manual"],
        default="data",
        help="3D scene aspect mode",
    )
    parser.add_argument(
        "--aspect-z-scale",
        type=float,
        default=1.0,
        help="Only used for --aspect-mode manual; z scale relative to x/y",
    )

    parser.add_argument(
        "--animation-coordinate",
        choices=["auto", "time", "path_length", "point_idx"],
        default="auto",
        help="Coordinate used for animation slider progression.",
    )
    parser.add_argument(
        "--animation-mode",
        choices=["cumulative", "snapshot"],
        default="cumulative",
        help="cumulative: show all points up to current slider value; snapshot: show only recent tail",
    )
    parser.add_argument(
        "--animation-nframes",
        type=int,
        default=80,
        help="Number of animation frames to generate",
    )
    parser.add_argument(
        "--animation-ms-per-frame",
        type=int,
        default=120,
        help="Frame duration in ms for play button",
    )
    parser.add_argument(
        "--animation-tail",
        type=int,
        default=15,
        help="For snapshot mode, number of points to keep per trajectory in each frame",
    )

    parser.add_argument("--plot-3d", action="store_true", help="Write main 3D trajectory HTML")
    parser.add_argument("--plot-xy", action="store_true", help="Write XY projection HTML")
    parser.add_argument("--plot-xz", action="store_true", help="Write XZ projection HTML")
    parser.add_argument("--plot-yz", action="store_true", help="Write YZ projection HTML")

    parser.add_argument("--plot-3d-animated", action="store_true", help="Write animated 3D HTML")
    parser.add_argument("--plot-xy-animated", action="store_true", help="Write animated XY HTML")
    parser.add_argument("--plot-xz-animated", action="store_true", help="Write animated XZ HTML")
    parser.add_argument("--plot-yz-animated", action="store_true", help="Write animated YZ HTML")

    parser.add_argument(
        "--plot-all",
        action="store_true",
        help="Enable static 3D, all 2D projections, and all animated views",
    )

    return parser.parse_args()


def load_rows(path: Path) -> list[dict[str, Any]]:
    rows: list[dict[str, Any]] = []
    with path.open("r", encoding="utf-8") as f:
        for line_num, line in enumerate(f, start=1):
            line = line.strip()
            if not line:
                continue
            try:
                rows.append(json.loads(line))
            except json.JSONDecodeError as exc:
                raise ValueError(f"Failed to parse JSON on line {line_num}: {exc}") from exc
    return rows


def filter_rows(
    rows: list[dict[str, Any]],
    event_idx: int | None,
    seed_idx: int | None,
) -> list[dict[str, Any]]:
    out: list[dict[str, Any]] = []
    for row in rows:
        if event_idx is not None and row.get("event_idx") != event_idx:
            continue
        if seed_idx is not None and row.get("seed_idx") != seed_idx:
            continue
        out.append(row)
    return out


def unit_factor(unit: str) -> float:
    if unit == "cm":
        return 1.0
    if unit == "mm":
        return 10.0
    if unit == "um":
        return 10000.0
    raise ValueError(f"Unknown unit: {unit}")


def unit_label(unit: str) -> str:
    if unit == "cm":
        return "cm"
    if unit == "mm":
        return "mm"
    if unit == "um":
        return "μm"
    return unit


def safe_float(row: dict[str, Any], key: str, default: float = 0.0) -> float:
    value = row.get(key, default)
    try:
        return float(value)
    except Exception:
        return default


def safe_bool(row: dict[str, Any], key: str, default: bool = False) -> bool:
    value = row.get(key, default)
    if isinstance(value, bool):
        return value
    if isinstance(value, str):
        return value.lower() in {"1", "true", "yes", "on"}
    return bool(value)


def infer_track_kind(rows: list[dict[str, Any]], requested: str) -> str:
    if requested in {"electron", "drift_line"}:
        return requested

    n_electron = sum(1 for r in rows if r.get("record_type") == "electron_point")
    n_drift = sum(1 for r in rows if r.get("record_type") == "drift_line_point")

    if n_drift > 0:
        return "drift_line"
    if n_electron > 0:
        return "electron"
    raise SystemExit("Could not find electron_point or drift_line_point rows in the input JSONL.")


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
            for w in wires:
                if not isinstance(w, dict):
                    continue
                parsed = {
                    "name": str(w.get("name", "")),
                    "readout_label": str(w.get("readout_label", w.get("name", ""))),
                    "role": str(w.get("role", "")),
                    "x_cm": float(w.get("x_cm", 0.0)),
                    "y_cm": float(w.get("y_cm", 0.0)),
                    "radius_cm": float(w.get("radius_cm", 0.0)),
                    "voltage_V": float(w.get("voltage_V", 0.0)),
                    "is_readout": safe_bool(w, "is_readout", False),
                }
                parsed["effective_readout_label"] = parsed["readout_label"] or parsed["name"]
                parsed["is_primary_readout"] = (
                    bool(out["primary_readout_wire_label"])
                    and parsed["effective_readout_label"] == out["primary_readout_wire_label"]
                )
                parsed_wires.append(parsed)
                if parsed["is_primary_readout"]:
                    out["sense_x_cm"] = parsed["x_cm"]
                    out["sense_y_cm"] = parsed["y_cm"]
                    out["sense_radius_cm"] = parsed["radius_cm"]

        if "sense_x_cm" not in out:
            for parsed in parsed_wires:
                if parsed["role"] == "sense":
                    out["sense_x_cm"] = parsed["x_cm"]
                    out["sense_y_cm"] = parsed["y_cm"]
                    out["sense_radius_cm"] = parsed["radius_cm"]
                    break

        out["wires"] = parsed_wires
        return out
    return out


def build_tracks(
    rows: list[dict[str, Any]],
    track_kind: str,
    min_points: int,
    stride: int,
    max_tracks: int | None,
) -> list[tuple[int, list[dict[str, Any]]]]:
    grouped: dict[int, list[dict[str, Any]]] = defaultdict(list)

    if track_kind == "electron":
        target_record_type = "electron_point"
        key_name = "electron_idx"
    elif track_kind == "drift_line":
        target_record_type = "drift_line_point"
        key_name = "drift_line_idx"
    else:
        raise ValueError(f"Unknown track kind: {track_kind}")

    for row in rows:
        if row.get("record_type") != target_record_type:
            continue
        key = row.get(key_name)
        if key is None:
            continue
        grouped[int(key)].append(row)

    tracks: list[tuple[int, list[dict[str, Any]]]] = []
    for track_idx, pts in grouped.items():
        pts_sorted = sorted(pts, key=lambda r: int(r.get("point_idx", 0)))
        if stride > 1:
            pts_sorted = pts_sorted[::stride]
            if len(pts_sorted) == 1 and len(pts) > 1:
                pts_sorted = [pts_sorted[0], pts[-1]]
        if len(pts_sorted) < min_points:
            continue
        tracks.append((track_idx, pts_sorted))

    tracks.sort(key=lambda item: item[0])
    if max_tracks is not None:
        tracks = tracks[:max_tracks]
    return tracks


def get_animation_value(row: dict[str, Any], animation_coordinate: str) -> float:
    if animation_coordinate == "time":
        return safe_float(row, "t_ns", 0.0)
    if animation_coordinate == "path_length":
        return safe_float(row, "path_length_cm", 0.0)
    if animation_coordinate == "point_idx":
        return float(int(row.get("point_idx", 0)))
    raise ValueError(f"Unknown animation coordinate: {animation_coordinate}")


def infer_animation_coordinate(rows: list[dict[str, Any]], requested: str) -> str:
    if requested != "auto":
        return requested

    any_time = any("t_ns" in r for r in rows)
    any_path = any("path_length_cm" in r for r in rows)

    if any_time:
        return "time"
    if any_path:
        return "path_length"
    return "point_idx"


def compute_global_range(tracks: list[tuple[int, list[dict[str, Any]]]], key: str) -> tuple[float, float]:
    values: list[float] = []
    for _, pts in tracks:
        for p in pts:
            if key in p:
                try:
                    values.append(float(p[key]))
                except Exception:
                    pass
    if not values:
        return (0.0, 1.0)
    return (min(values), max(values))


def color_for_track(
    color_mode: str,
    seq_idx: int,
    n_tracks: int,
    points: list[dict[str, Any]],
    global_min: float,
    global_max: float,
) -> str:
    if color_mode == "electron":
        frac = 0.5 if n_tracks <= 1 else seq_idx / max(1, n_tracks - 1)
        return sample_colorscale("Turbo", frac)[0]

    if color_mode == "time":
        key = "t_ns"
    elif color_mode == "path_length":
        key = "path_length_cm"
    elif color_mode == "field":
        key = "emag_V_per_cm"
    elif color_mode == "potential":
        key = "potential_V"
    elif color_mode == "radius":
        key = "r_cm"
    else:
        frac = 0.5 if n_tracks <= 1 else seq_idx / max(1, n_tracks - 1)
        return sample_colorscale("Turbo", frac)[0]

    vals = [safe_float(p, key, 0.0) for p in points if key in p]
    if not vals:
        frac = 0.5 if n_tracks <= 1 else seq_idx / max(1, n_tracks - 1)
        return sample_colorscale("Turbo", frac)[0]

    mean_val = sum(vals) / len(vals)
    if global_max <= global_min:
        frac = 0.5
    else:
        frac = (mean_val - global_min) / (global_max - global_min)
        frac = max(0.0, min(1.0, frac))
    return sample_colorscale("Plasma", frac)[0]


def wire_color_for_role(role: str, is_readout: bool = False, is_primary_readout: bool = False) -> str:
    if role == "field":
        return "red"
    if is_primary_readout:
        return "dimgray"
    if is_readout:
        return "royalblue"
    if role == "sense":
        return "gray"
    return "black"


def make_wire_trace_3d(
    x0_cm: float,
    y0_cm: float,
    radius_cm: float,
    length_cm: float,
    factor: float,
    role: str = "sense",
    name: str = "wire",
    is_readout: bool = False,
    is_primary_readout: bool = False,
) -> go.Surface:
    n_theta = 60
    n_z = 20
    thetas = [2.0 * math.pi * i / (n_theta - 1) for i in range(n_theta)]
    zmin = -0.5 * length_cm
    zmax = 0.5 * length_cm
    zs = [zmin + (zmax - zmin) * j / (n_z - 1) for j in range(n_z)]

    x_grid = []
    y_grid = []
    z_grid = []
    for z in zs:
        x_row = []
        y_row = []
        z_row = []
        for th in thetas:
            x_row.append((x0_cm + radius_cm * math.cos(th)) * factor)
            y_row.append((y0_cm + radius_cm * math.sin(th)) * factor)
            z_row.append(z * factor)
        x_grid.append(x_row)
        y_grid.append(y_row)
        z_grid.append(z_row)

    color = wire_color_for_role(role, is_readout=is_readout, is_primary_readout=is_primary_readout)
    opacity = 0.55 if role == "field" else 0.35

    return go.Surface(
        x=x_grid,
        y=y_grid,
        z=z_grid,
        opacity=opacity,
        showscale=False,
        hoverinfo="skip",
        colorscale=[[0.0, color], [1.0, color]],
        name=name,
    )


def make_wire_trace_2d(
    plane: str,
    x0_cm: float,
    y0_cm: float,
    radius_cm: float,
    length_cm: float,
    factor: float,
    role: str = "sense",
    name: str = "wire",
    is_readout: bool = False,
    is_primary_readout: bool = False,
) -> go.Scatter:
    color = wire_color_for_role(role, is_readout=is_readout, is_primary_readout=is_primary_readout)
    width = 3 if role == "field" else (4 if is_primary_readout else 3)

    if plane == "xy":
        nseg = 100
        xs = []
        ys = []
        for i in range(nseg + 1):
            th = 2.0 * math.pi * i / nseg
            xs.append((x0_cm + radius_cm * math.cos(th)) * factor)
            ys.append((y0_cm + radius_cm * math.sin(th)) * factor)
        return go.Scatter(
            x=xs,
            y=ys,
            mode="lines",
            line=dict(color=color, width=width),
            name=name,
            hoverinfo="skip",
        )

    if plane == "xz":
        x_left = (x0_cm - radius_cm) * factor
        x_right = (x0_cm + radius_cm) * factor
        zmin = -0.5 * length_cm * factor
        zmax = 0.5 * length_cm * factor
        xs = [x_left, x_right, x_right, x_left, x_left]
        ys = [zmin, zmin, zmax, zmax, zmin]
        return go.Scatter(
            x=xs,
            y=ys,
            mode="lines",
            line=dict(color=color, width=width),
            name=name,
            hoverinfo="skip",
        )

    if plane == "yz":
        y_left = (y0_cm - radius_cm) * factor
        y_right = (y0_cm + radius_cm) * factor
        zmin = -0.5 * length_cm * factor
        zmax = 0.5 * length_cm * factor
        xs = [y_left, y_right, y_right, y_left, y_left]
        ys = [zmin, zmin, zmax, zmax, zmin]
        return go.Scatter(
            x=xs,
            y=ys,
            mode="lines",
            line=dict(color=color, width=width),
            name=name,
            hoverinfo="skip",
        )

    raise ValueError(f"Unknown plane: {plane}")


def make_output_path(base: Path, suffix: str) -> Path:
    if base.suffix:
        return base.with_name(f"{base.stem}_{suffix}{base.suffix}")
    return base.with_name(f"{base.name}_{suffix}.html")


def make_hover_text_3d(
    track_label: str,
    pts: list[dict[str, Any]],
    xs: list[float],
    ys: list[float],
    zs: list[float],
    ulabel: str,
) -> list[str]:
    hover: list[str] = []
    for i, p in enumerate(pts):
        lines = [
            f"{track_label}",
            f"point={int(p.get('point_idx', i))}",
            f"x={xs[i]:.6g} {ulabel}",
            f"y={ys[i]:.6g} {ulabel}",
            f"z={zs[i]:.6g} {ulabel}",
        ]
        if "t_ns" in p:
            lines.append(f"t_ns={safe_float(p, 't_ns'):.6g}")
        if "energy_eV" in p:
            lines.append(f"E_eV={safe_float(p, 'energy_eV'):.6g}")
        if "path_length_cm" in p:
            lines.append(f"path_length_cm={safe_float(p, 'path_length_cm'):.6g}")
        if "r_cm" in p:
            lines.append(f"r_cm={safe_float(p, 'r_cm'):.6g}")
        if "emag_V_per_cm" in p:
            lines.append(f"|E|={safe_float(p, 'emag_V_per_cm'):.6g} V/cm")
        if "potential_V" in p:
            lines.append(f"V={safe_float(p, 'potential_V'):.6g} V")
        if "nearest_sense_wire_label" in p:
            lines.append(f"nearest_sense={p.get('nearest_sense_wire_label', '')}")
        if "nearest_sense_wire_readout_label" in p:
            lines.append(f"nearest_readout_label={p.get('nearest_sense_wire_readout_label', '')}")
        hover.append("<br>".join(lines))
    return hover


def add_3d_tracks(
    fig: go.Figure,
    tracks: list[tuple[int, list[dict[str, Any]]]],
    track_kind: str,
    factor: float,
    ulabel: str,
    line_width: float,
    marker_size: float,
    show_endpoints: bool,
    color_mode: str,
    global_min: float,
    global_max: float,
) -> None:
    n_tracks = len(tracks)
    for seq_idx, (track_idx, pts) in enumerate(tracks):
        xs = [safe_float(p, "x_cm") * factor for p in pts]
        ys = [safe_float(p, "y_cm") * factor for p in pts]
        zs = [safe_float(p, "z_cm") * factor for p in pts]

        if track_kind == "electron":
            label = f"electron={track_idx}"
        else:
            label = f"drift_line={track_idx}"

        hover = make_hover_text_3d(label, pts, xs, ys, zs, ulabel)

        line_color = color_for_track(
            color_mode=color_mode,
            seq_idx=seq_idx,
            n_tracks=n_tracks,
            points=pts,
            global_min=global_min,
            global_max=global_max,
        )

        fig.add_trace(
            go.Scatter3d(
                x=xs,
                y=ys,
                z=zs,
                mode="lines",
                line=dict(color=line_color, width=line_width),
                name=f"{track_idx}",
                text=hover,
                hoverinfo="text",
            )
        )

        if show_endpoints:
            fig.add_trace(
                go.Scatter3d(
                    x=[xs[0], xs[-1]],
                    y=[ys[0], ys[-1]],
                    z=[zs[0], zs[-1]],
                    mode="markers",
                    marker=dict(
                        size=marker_size,
                        color=[line_color, line_color],
                        symbol=["circle", "diamond"],
                    ),
                    name=f"{track_idx} endpoints",
                    text=[hover[0] + "<br>START", hover[-1] + "<br>END"],
                    hoverinfo="text",
                    showlegend=False,
                )
            )


def add_2d_tracks(
    fig: go.Figure,
    tracks: list[tuple[int, list[dict[str, Any]]]],
    track_kind: str,
    plane: str,
    factor: float,
    ulabel: str,
    line_width: float,
    marker_size: float,
    show_endpoints: bool,
    color_mode: str,
    global_min: float,
    global_max: float,
) -> None:
    axis_names = {"xy": ("x", "y"), "xz": ("x", "z"), "yz": ("y", "z")}
    a1, a2 = axis_names[plane]
    n_tracks = len(tracks)

    for seq_idx, (track_idx, pts) in enumerate(tracks):
        xs = [safe_float(p, f"{a1}_cm") * factor for p in pts]
        ys = [safe_float(p, f"{a2}_cm") * factor for p in pts]

        if track_kind == "electron":
            label = f"electron={track_idx}"
        else:
            label = f"drift_line={track_idx}"

        hover = []
        for i, p in enumerate(pts):
            lines = [
                label,
                f"point={int(p.get('point_idx', i))}",
                f"{a1}={xs[i]:.6g} {ulabel}",
                f"{a2}={ys[i]:.6g} {ulabel}",
            ]
            if "t_ns" in p:
                lines.append(f"t_ns={safe_float(p, 't_ns'):.6g}")
            if "energy_eV" in p:
                lines.append(f"E_eV={safe_float(p, 'energy_eV'):.6g}")
            if "path_length_cm" in p:
                lines.append(f"path_length_cm={safe_float(p, 'path_length_cm'):.6g}")
            if "r_cm" in p:
                lines.append(f"r_cm={safe_float(p, 'r_cm'):.6g}")
            if "emag_V_per_cm" in p:
                lines.append(f"|E|={safe_float(p, 'emag_V_per_cm'):.6g} V/cm")
            if "potential_V" in p:
                lines.append(f"V={safe_float(p, 'potential_V'):.6g} V")
            if "nearest_sense_wire_label" in p:
                lines.append(f"nearest_sense={p.get('nearest_sense_wire_label', '')}")
            if "nearest_sense_wire_readout_label" in p:
                lines.append(f"nearest_readout_label={p.get('nearest_sense_wire_readout_label', '')}")
            hover.append("<br>".join(lines))

        line_color = color_for_track(
            color_mode=color_mode,
            seq_idx=seq_idx,
            n_tracks=n_tracks,
            points=pts,
            global_min=global_min,
            global_max=global_max,
        )

        fig.add_trace(
            go.Scatter(
                x=xs,
                y=ys,
                mode="lines",
                line=dict(color=line_color, width=line_width),
                name=f"{track_idx}",
                text=hover,
                hoverinfo="text",
            )
        )

        if show_endpoints:
            fig.add_trace(
                go.Scatter(
                    x=[xs[0], xs[-1]],
                    y=[ys[0], ys[-1]],
                    mode="markers",
                    marker=dict(
                        size=marker_size,
                        color=[line_color, line_color],
                        symbol=["circle", "diamond"],
                    ),
                    name=f"{track_idx} endpoints",
                    text=[hover[0] + "<br>START", hover[-1] + "<br>END"],
                    hoverinfo="text",
                    showlegend=False,
                )
            )


def build_animation_values(
    tracks: list[tuple[int, list[dict[str, Any]]]],
    animation_coordinate: str,
    nframes: int,
) -> list[float]:
    vals: list[float] = []
    for _, pts in tracks:
        for p in pts:
            vals.append(get_animation_value(p, animation_coordinate))

    if not vals:
        return [0.0]

    vals = sorted(set(vals))
    if len(vals) <= nframes:
        return vals

    vmin = vals[0]
    vmax = vals[-1]
    if vmax <= vmin:
        return [vmin]

    return [vmin + (vmax - vmin) * i / (nframes - 1) for i in range(nframes)]


def filter_points_for_frame(
    pts: list[dict[str, Any]],
    vcut: float,
    animation_coordinate: str,
    mode: str,
    tail: int,
) -> list[dict[str, Any]]:
    selected = [p for p in pts if get_animation_value(p, animation_coordinate) <= vcut]
    if mode == "snapshot":
        return selected[-tail:] if tail > 0 else selected
    return selected


def make_animation_controls(
    frame_names: list[str],
    frame_labels: list[str],
    ms_per_frame: int,
    slider_prefix: str,
) -> tuple[list[dict[str, Any]], list[dict[str, Any]]]:
    sliders = [
        {
            "active": 0,
            "currentvalue": {"prefix": slider_prefix},
            "pad": {"t": 40},
            "steps": [
                {
                    "label": label,
                    "method": "animate",
                    "args": [
                        [name],
                        {
                            "mode": "immediate",
                            "frame": {"duration": 0, "redraw": True},
                            "transition": {"duration": 0},
                        },
                    ],
                }
                for name, label in zip(frame_names, frame_labels)
            ],
        }
    ]

    updatemenus = [
        {
            "type": "buttons",
            "direction": "left",
            "x": 0.0,
            "y": 1.15,
            "showactive": False,
            "buttons": [
                {
                    "label": "Play",
                    "method": "animate",
                    "args": [
                        None,
                        {
                            "fromcurrent": True,
                            "frame": {"duration": ms_per_frame, "redraw": True},
                            "transition": {"duration": 0},
                        },
                    ],
                },
                {
                    "label": "Pause",
                    "method": "animate",
                    "args": [
                        [None],
                        {
                            "mode": "immediate",
                            "frame": {"duration": 0, "redraw": False},
                            "transition": {"duration": 0},
                        },
                    ],
                },
            ],
        }
    ]
    return sliders, updatemenus


def build_3d_frames(
    tracks: list[tuple[int, list[dict[str, Any]]]],
    track_kind: str,
    factor: float,
    ulabel: str,
    line_width: float,
    marker_size: float,
    show_endpoints: bool,
    frame_values: list[float],
    animation_coordinate: str,
    animation_mode: str,
    animation_tail: int,
    color_mode: str,
    global_min: float,
    global_max: float,
) -> list[go.Frame]:
    frames: list[go.Frame] = []
    n_tracks = len(tracks)

    for iframe, vcut in enumerate(frame_values):
        traces: list[go.BaseTraceType] = []

        for seq_idx, (track_idx, pts) in enumerate(tracks):
            selected = filter_points_for_frame(
                pts=pts,
                vcut=vcut,
                animation_coordinate=animation_coordinate,
                mode=animation_mode,
                tail=animation_tail,
            )
            if len(selected) < 2:
                continue

            xs = [safe_float(p, "x_cm") * factor for p in selected]
            ys = [safe_float(p, "y_cm") * factor for p in selected]
            zs = [safe_float(p, "z_cm") * factor for p in selected]

            label = f"electron={track_idx}" if track_kind == "electron" else f"drift_line={track_idx}"
            hover = make_hover_text_3d(label, selected, xs, ys, zs, ulabel)

            line_color = color_for_track(
                color_mode=color_mode,
                seq_idx=seq_idx,
                n_tracks=n_tracks,
                points=selected,
                global_min=global_min,
                global_max=global_max,
            )

            traces.append(
                go.Scatter3d(
                    x=xs,
                    y=ys,
                    z=zs,
                    mode="lines",
                    line=dict(color=line_color, width=line_width),
                    text=hover,
                    hoverinfo="text",
                    showlegend=False,
                )
            )

            if show_endpoints:
                traces.append(
                    go.Scatter3d(
                        x=[xs[0], xs[-1]],
                        y=[ys[0], ys[-1]],
                        z=[zs[0], zs[-1]],
                        mode="markers",
                        marker=dict(
                            size=marker_size,
                            color=[line_color, line_color],
                            symbol=["circle", "diamond"],
                        ),
                        text=[hover[0] + "<br>START", hover[-1] + "<br>END"],
                        hoverinfo="text",
                        showlegend=False,
                    )
                )

        frames.append(go.Frame(data=traces, name=f"frame_{iframe:04d}"))

    return frames


def build_2d_frames(
    tracks: list[tuple[int, list[dict[str, Any]]]],
    track_kind: str,
    plane: str,
    factor: float,
    ulabel: str,
    line_width: float,
    marker_size: float,
    show_endpoints: bool,
    frame_values: list[float],
    animation_coordinate: str,
    animation_mode: str,
    animation_tail: int,
    color_mode: str,
    global_min: float,
    global_max: float,
) -> list[go.Frame]:
    frames: list[go.Frame] = []
    axis_names = {"xy": ("x", "y"), "xz": ("x", "z"), "yz": ("y", "z")}
    a1, a2 = axis_names[plane]
    n_tracks = len(tracks)

    for iframe, vcut in enumerate(frame_values):
        traces: list[go.BaseTraceType] = []

        for seq_idx, (track_idx, pts) in enumerate(tracks):
            selected = filter_points_for_frame(
                pts=pts,
                vcut=vcut,
                animation_coordinate=animation_coordinate,
                mode=animation_mode,
                tail=animation_tail,
            )
            if len(selected) < 2:
                continue

            xs = [safe_float(p, f"{a1}_cm") * factor for p in selected]
            ys = [safe_float(p, f"{a2}_cm") * factor for p in selected]

            label = f"electron={track_idx}" if track_kind == "electron" else f"drift_line={track_idx}"
            hover = []
            for i, p in enumerate(selected):
                lines = [
                    label,
                    f"point={int(p.get('point_idx', i))}",
                    f"{a1}={xs[i]:.6g} {ulabel}",
                    f"{a2}={ys[i]:.6g} {ulabel}",
                ]
                if "t_ns" in p:
                    lines.append(f"t_ns={safe_float(p, 't_ns'):.6g}")
                if "energy_eV" in p:
                    lines.append(f"E_eV={safe_float(p, 'energy_eV'):.6g}")
                if "path_length_cm" in p:
                    lines.append(f"path_length_cm={safe_float(p, 'path_length_cm'):.6g}")
                if "r_cm" in p:
                    lines.append(f"r_cm={safe_float(p, 'r_cm'):.6g}")
                if "emag_V_per_cm" in p:
                    lines.append(f"|E|={safe_float(p, 'emag_V_per_cm'):.6g} V/cm")
                if "potential_V" in p:
                    lines.append(f"V={safe_float(p, 'potential_V'):.6g} V")
                if "nearest_sense_wire_label" in p:
                    lines.append(f"nearest_sense={p.get('nearest_sense_wire_label', '')}")
                if "nearest_sense_wire_readout_label" in p:
                    lines.append(f"nearest_readout_label={p.get('nearest_sense_wire_readout_label', '')}")
                hover.append("<br>".join(lines))

            line_color = color_for_track(
                color_mode=color_mode,
                seq_idx=seq_idx,
                n_tracks=n_tracks,
                points=selected,
                global_min=global_min,
                global_max=global_max,
            )

            traces.append(
                go.Scatter(
                    x=xs,
                    y=ys,
                    mode="lines",
                    line=dict(color=line_color, width=line_width),
                    text=hover,
                    hoverinfo="text",
                    showlegend=False,
                )
            )

            if show_endpoints:
                traces.append(
                    go.Scatter(
                        x=[xs[0], xs[-1]],
                        y=[ys[0], ys[-1]],
                        mode="markers",
                        marker=dict(
                            size=marker_size,
                            color=[line_color, line_color],
                            symbol=["circle", "diamond"],
                        ),
                        text=[hover[0] + "<br>START", hover[-1] + "<br>END"],
                        hoverinfo="text",
                        showlegend=False,
                    )
                )

        frames.append(go.Frame(data=traces, name=f"frame_{iframe:04d}"))

    return frames


def resolve_wire_overlay(args: argparse.Namespace, geom: dict[str, Any]) -> dict[str, Any]:
    x_wire_cm = args.x_wire_cm if args.x_wire_cm is not None else float(geom.get("sense_x_cm", 0.0))
    y_wire_cm = args.y_wire_cm if args.y_wire_cm is not None else float(geom.get("sense_y_cm", 0.0))

    wire_radius_cm = args.wire_radius_cm
    if wire_radius_cm is None and "sense_radius_cm" in geom:
        wire_radius_cm = float(geom["sense_radius_cm"])

    wire_length_cm = args.wire_length_cm
    if wire_length_cm is None:
        if "half_length_cm" in geom:
            wire_length_cm = 2.0 * float(geom["half_length_cm"])
        else:
            wire_length_cm = 0.02

    resolved_wires: list[dict[str, Any]] = []
    wires = geom.get("wires", [])
    if isinstance(wires, list) and len(wires) > 0:
        for w in wires:
            if not isinstance(w, dict):
                continue
            if args.show_only_readout_wires and not bool(w.get("is_readout", False)):
                continue
            resolved_wires.append(
                {
                    "name": str(w.get("name", "")),
                    "readout_label": str(w.get("readout_label", w.get("name", ""))),
                    "effective_readout_label": str(w.get("effective_readout_label", w.get("name", ""))),
                    "role": str(w.get("role", "")),
                    "x_cm": float(w.get("x_cm", 0.0)),
                    "y_cm": float(w.get("y_cm", 0.0)),
                    "radius_cm": float(w.get("radius_cm", 0.0)),
                    "length_cm": wire_length_cm,
                    "is_readout": bool(w.get("is_readout", False)),
                    "is_primary_readout": bool(w.get("is_primary_readout", False)),
                }
            )
    else:
        resolved_wires.append(
            {
                "name": "sense",
                "readout_label": "sense",
                "effective_readout_label": "sense",
                "role": "sense",
                "x_cm": x_wire_cm,
                "y_cm": y_wire_cm,
                "radius_cm": wire_radius_cm,
                "length_cm": wire_length_cm,
                "is_readout": True,
                "is_primary_readout": True,
            }
        )

    return {
        "x_wire_cm": x_wire_cm,
        "y_wire_cm": y_wire_cm,
        "wire_radius_cm": wire_radius_cm,
        "wire_length_cm": wire_length_cm,
        "wires": resolved_wires,
        "primary_readout_wire_label": str(geom.get("primary_readout_wire_label", "")),
    }


def write_3d_figure(
    output_path: Path,
    title: str,
    tracks: list[tuple[int, list[dict[str, Any]]]],
    track_kind: str,
    factor: float,
    ulabel: str,
    args: argparse.Namespace,
    color_mode: str,
    global_min: float,
    global_max: float,
    wire_overlay: dict[str, float],
) -> None:
    fig = go.Figure()

    add_3d_tracks(
        fig=fig,
        tracks=tracks,
        track_kind=track_kind,
        factor=factor,
        ulabel=ulabel,
        line_width=args.line_width,
        marker_size=args.marker_size,
        show_endpoints=args.show_endpoints,
        color_mode=color_mode,
        global_min=global_min,
        global_max=global_max,
    )

    if args.show_wire:
        wires = wire_overlay.get("wires", [])
        if len(wires) == 0 and wire_overlay["wire_radius_cm"] is None:
            raise SystemExit("--show-wire requested, but no wire radius is available from args or geometry_header.")

        for w in wires:
            fig.add_trace(
                make_wire_trace_3d(
                    x0_cm=float(w["x_cm"]),
                    y0_cm=float(w["y_cm"]),
                    radius_cm=float(w["radius_cm"]),
                    length_cm=float(w["length_cm"]),
                    factor=factor,
                    role=str(w.get("role", "sense")),
                    name=str(w.get("effective_readout_label", w.get("name", "wire"))),
                    is_readout=bool(w.get("is_readout", False)),
                    is_primary_readout=bool(w.get("is_primary_readout", False)),
                )
            )

    scene = {
        "xaxis_title": f"x [{ulabel}]",
        "yaxis_title": f"y [{ulabel}]",
        "zaxis_title": f"z [{ulabel}]",
    }
    if args.aspect_mode == "manual":
        scene["aspectmode"] = "manual"
        scene["aspectratio"] = {"x": 1.0, "y": 1.0, "z": args.aspect_z_scale}
    else:
        scene["aspectmode"] = args.aspect_mode

    fig.update_layout(
        title=title,
        scene=scene,
        template="plotly_white",
        legend={"itemsizing": "constant"},
        margin={"l": 0, "r": 0, "t": 70, "b": 0},
    )

    output_path.parent.mkdir(parents=True, exist_ok=True)
    fig.write_html(str(output_path), include_plotlyjs="cdn")
    print(f"[INFO] Wrote 3D HTML to {output_path}")


def write_2d_figure(
    output_path: Path,
    title: str,
    tracks: list[tuple[int, list[dict[str, Any]]]],
    track_kind: str,
    plane: str,
    factor: float,
    ulabel: str,
    args: argparse.Namespace,
    color_mode: str,
    global_min: float,
    global_max: float,
    wire_overlay: dict[str, float],
) -> None:
    fig = go.Figure()

    add_2d_tracks(
        fig=fig,
        tracks=tracks,
        track_kind=track_kind,
        plane=plane,
        factor=factor,
        ulabel=ulabel,
        line_width=args.line_width,
        marker_size=args.marker_size,
        show_endpoints=args.show_endpoints,
        color_mode=color_mode,
        global_min=global_min,
        global_max=global_max,
    )

    if args.show_wire:
        wires = wire_overlay.get("wires", [])
        if len(wires) == 0 and wire_overlay["wire_radius_cm"] is None:
            raise SystemExit("--show-wire requested, but no wire radius is available from args or geometry_header.")

        for w in wires:
            fig.add_trace(
                make_wire_trace_2d(
                    plane=plane,
                    x0_cm=float(w["x_cm"]),
                    y0_cm=float(w["y_cm"]),
                    radius_cm=float(w["radius_cm"]),
                    length_cm=float(w["length_cm"]),
                    factor=factor,
                    role=str(w.get("role", "sense")),
                    name=str(w.get("effective_readout_label", w.get("name", "wire"))),
                    is_readout=bool(w.get("is_readout", False)),
                    is_primary_readout=bool(w.get("is_primary_readout", False)),
                )
            )

    axis_titles = {
        "xy": (f"x [{ulabel}]", f"y [{ulabel}]"),
        "xz": (f"x [{ulabel}]", f"z [{ulabel}]"),
        "yz": (f"y [{ulabel}]", f"z [{ulabel}]"),
    }
    x_title, y_title = axis_titles[plane]

    fig.update_layout(
        title=title,
        xaxis_title=x_title,
        yaxis_title=y_title,
        template="plotly_white",
        legend={"itemsizing": "constant"},
        margin={"l": 60, "r": 20, "t": 70, "b": 60},
        yaxis={"scaleanchor": "x", "scaleratio": 1},
    )

    output_path.parent.mkdir(parents=True, exist_ok=True)
    fig.write_html(str(output_path), include_plotlyjs="cdn")
    print(f"[INFO] Wrote 2D HTML to {output_path}")


def write_3d_animated_figure(
    output_path: Path,
    title: str,
    tracks: list[tuple[int, list[dict[str, Any]]]],
    track_kind: str,
    factor: float,
    ulabel: str,
    args: argparse.Namespace,
    animation_coordinate: str,
    frame_values: list[float],
    color_mode: str,
    global_min: float,
    global_max: float,
    wire_overlay: dict[str, float],
) -> None:
    frames = build_3d_frames(
        tracks=tracks,
        track_kind=track_kind,
        factor=factor,
        ulabel=ulabel,
        line_width=args.line_width,
        marker_size=args.marker_size,
        show_endpoints=args.show_endpoints,
        frame_values=frame_values,
        animation_coordinate=animation_coordinate,
        animation_mode=args.animation_mode,
        animation_tail=args.animation_tail,
        color_mode=color_mode,
        global_min=global_min,
        global_max=global_max,
    )
    if not frames:
        raise SystemExit("No animation frames could be built for 3D view.")

    fig = go.Figure(data=frames[0].data, frames=frames)

    if args.show_wire:
        wires = wire_overlay.get("wires", [])
        if len(wires) == 0 and wire_overlay["wire_radius_cm"] is None:
            raise SystemExit("--show-wire requested, but no wire radius is available from args or geometry_header.")

        for w in wires:
            fig.add_trace(
                make_wire_trace_3d(
                    x0_cm=float(w["x_cm"]),
                    y0_cm=float(w["y_cm"]),
                    radius_cm=float(w["radius_cm"]),
                    length_cm=float(w["length_cm"]),
                    factor=factor,
                    role=str(w.get("role", "sense")),
                    name=str(w.get("effective_readout_label", w.get("name", "wire"))),
                    is_readout=bool(w.get("is_readout", False)),
                    is_primary_readout=bool(w.get("is_primary_readout", False)),
                )
            )

    scene = {
        "xaxis_title": f"x [{ulabel}]",
        "yaxis_title": f"y [{ulabel}]",
        "zaxis_title": f"z [{ulabel}]",
    }
    if args.aspect_mode == "manual":
        scene["aspectmode"] = "manual"
        scene["aspectratio"] = {"x": 1.0, "y": 1.0, "z": args.aspect_z_scale}
    else:
        scene["aspectmode"] = args.aspect_mode

    frame_names = [f.name for f in frames]
    if animation_coordinate == "time":
        slider_prefix = "time: "
        frame_labels = [f"{v:.4g} ns" for v in frame_values]
    elif animation_coordinate == "path_length":
        slider_prefix = "path: "
        frame_labels = [f"{v:.4g} cm" for v in frame_values]
    else:
        slider_prefix = "point: "
        frame_labels = [f"{v:.0f}" for v in frame_values]

    sliders, updatemenus = make_animation_controls(
        frame_names=frame_names,
        frame_labels=frame_labels,
        ms_per_frame=args.animation_ms_per_frame,
        slider_prefix=slider_prefix,
    )

    fig.update_layout(
        title=title,
        scene=scene,
        template="plotly_white",
        margin={"l": 0, "r": 0, "t": 90, "b": 0},
        sliders=sliders,
        updatemenus=updatemenus,
        showlegend=False,
    )

    output_path.parent.mkdir(parents=True, exist_ok=True)
    fig.write_html(str(output_path), include_plotlyjs="cdn")
    print(f"[INFO] Wrote animated 3D HTML to {output_path}")


def write_2d_animated_figure(
    output_path: Path,
    title: str,
    tracks: list[tuple[int, list[dict[str, Any]]]],
    track_kind: str,
    plane: str,
    factor: float,
    ulabel: str,
    args: argparse.Namespace,
    animation_coordinate: str,
    frame_values: list[float],
    color_mode: str,
    global_min: float,
    global_max: float,
    wire_overlay: dict[str, float],
) -> None:
    frames = build_2d_frames(
        tracks=tracks,
        track_kind=track_kind,
        plane=plane,
        factor=factor,
        ulabel=ulabel,
        line_width=args.line_width,
        marker_size=args.marker_size,
        show_endpoints=args.show_endpoints,
        frame_values=frame_values,
        animation_coordinate=animation_coordinate,
        animation_mode=args.animation_mode,
        animation_tail=args.animation_tail,
        color_mode=color_mode,
        global_min=global_min,
        global_max=global_max,
    )
    if not frames:
        raise SystemExit(f"No animation frames could be built for {plane.upper()} view.")

    fig = go.Figure(data=frames[0].data, frames=frames)

    if args.show_wire:
        wires = wire_overlay.get("wires", [])
        if len(wires) == 0 and wire_overlay["wire_radius_cm"] is None:
            raise SystemExit("--show-wire requested, but no wire radius is available from args or geometry_header.")

        for w in wires:
            fig.add_trace(
                make_wire_trace_2d(
                    plane=plane,
                    x0_cm=float(w["x_cm"]),
                    y0_cm=float(w["y_cm"]),
                    radius_cm=float(w["radius_cm"]),
                    length_cm=float(w["length_cm"]),
                    factor=factor,
                    role=str(w.get("role", "sense")),
                    name=str(w.get("effective_readout_label", w.get("name", "wire"))),
                    is_readout=bool(w.get("is_readout", False)),
                    is_primary_readout=bool(w.get("is_primary_readout", False)),
                )
            )

    axis_titles = {
        "xy": (f"x [{ulabel}]", f"y [{ulabel}]"),
        "xz": (f"x [{ulabel}]", f"z [{ulabel}]"),
        "yz": (f"y [{ulabel}]", f"z [{ulabel}]"),
    }
    x_title, y_title = axis_titles[plane]

    frame_names = [f.name for f in frames]
    if animation_coordinate == "time":
        slider_prefix = "time: "
        frame_labels = [f"{v:.4g} ns" for v in frame_values]
    elif animation_coordinate == "path_length":
        slider_prefix = "path: "
        frame_labels = [f"{v:.4g} cm" for v in frame_values]
    else:
        slider_prefix = "point: "
        frame_labels = [f"{v:.0f}" for v in frame_values]

    sliders, updatemenus = make_animation_controls(
        frame_names=frame_names,
        frame_labels=frame_labels,
        ms_per_frame=args.animation_ms_per_frame,
        slider_prefix=slider_prefix,
    )

    fig.update_layout(
        title=title,
        xaxis_title=x_title,
        yaxis_title=y_title,
        template="plotly_white",
        margin={"l": 60, "r": 20, "t": 90, "b": 60},
        yaxis={"scaleanchor": "x", "scaleratio": 1},
        sliders=sliders,
        updatemenus=updatemenus,
        showlegend=False,
    )

    output_path.parent.mkdir(parents=True, exist_ok=True)
    fig.write_html(str(output_path), include_plotlyjs="cdn")
    print(f"[INFO] Wrote animated {plane.upper()} HTML to {output_path}")


def main() -> None:
    args = parse_args()

    if args.plot_all:
        args.plot_3d = True
        args.plot_xy = True
        args.plot_xz = True
        args.plot_yz = True
        args.plot_3d_animated = True
        args.plot_xy_animated = True
        args.plot_xz_animated = True
        args.plot_yz_animated = True

    if not any(
        [
            args.plot_3d,
            args.plot_xy,
            args.plot_xz,
            args.plot_yz,
            args.plot_3d_animated,
            args.plot_xy_animated,
            args.plot_xz_animated,
            args.plot_yz_animated,
        ]
    ):
        args.plot_3d = True

    input_path = Path(args.input)
    output_base = Path(args.output)

    rows = load_rows(input_path)
    rows = filter_rows(rows, args.event_idx, args.seed_idx)
    if not rows:
        raise SystemExit("No rows remain after filtering.")

    track_kind = infer_track_kind(rows, args.track_kind)

    tracks = build_tracks(
        rows=rows,
        track_kind=track_kind,
        min_points=args.min_points,
        stride=max(1, args.stride),
        max_tracks=args.max_tracks,
    )
    if not tracks:
        raise SystemExit("No trajectories to plot after grouping/filtering.")

    factor = unit_factor(args.unit-scale if False else args.unit_scale)
    ulabel = unit_label(args.unit_scale)
    geom = geometry_from_rows(rows)
    wire_overlay = resolve_wire_overlay(args, geom)

    if args.color_mode == "time":
        global_min, global_max = compute_global_range(tracks, "t_ns")
    elif args.color_mode == "path_length":
        global_min, global_max = compute_global_range(tracks, "path_length_cm")
    elif args.color_mode == "field":
        global_min, global_max = compute_global_range(tracks, "emag_V_per_cm")
    elif args.color_mode == "potential":
        global_min, global_max = compute_global_range(tracks, "potential_V")
    elif args.color_mode == "radius":
        global_min, global_max = compute_global_range(tracks, "r_cm")
    else:
        global_min, global_max = (0.0, 1.0)

    animation_coordinate = infer_animation_coordinate(rows, args.animation_coordinate)
    frame_values = build_animation_values(tracks, animation_coordinate, args.animation_nframes)

    subtitle = f"<br><sup>{input_path} | track_kind={track_kind}</sup>"

    if args.plot_3d:
        write_3d_figure(
            output_path=make_output_path(output_base, "3d"),
            title=f"{args.title}: 3D trajectories{subtitle}",
            tracks=tracks,
            track_kind=track_kind,
            factor=factor,
            ulabel=ulabel,
            args=args,
            color_mode=args.color_mode,
            global_min=global_min,
            global_max=global_max,
            wire_overlay=wire_overlay,
        )

    if args.plot_xy:
        write_2d_figure(
            output_path=make_output_path(output_base, "xy"),
            title=f"{args.title}: XY projection{subtitle}",
            tracks=tracks,
            track_kind=track_kind,
            plane="xy",
            factor=factor,
            ulabel=ulabel,
            args=args,
            color_mode=args.color_mode,
            global_min=global_min,
            global_max=global_max,
            wire_overlay=wire_overlay,
        )

    if args.plot_xz:
        write_2d_figure(
            output_path=make_output_path(output_base, "xz"),
            title=f"{args.title}: XZ projection{subtitle}",
            tracks=tracks,
            track_kind=track_kind,
            plane="xz",
            factor=factor,
            ulabel=ulabel,
            args=args,
            color_mode=args.color_mode,
            global_min=global_min,
            global_max=global_max,
            wire_overlay=wire_overlay,
        )

    if args.plot_yz:
        write_2d_figure(
            output_path=make_output_path(output_base, "yz"),
            title=f"{args.title}: YZ projection{subtitle}",
            tracks=tracks,
            track_kind=track_kind,
            plane="yz",
            factor=factor,
            ulabel=ulabel,
            args=args,
            color_mode=args.color_mode,
            global_min=global_min,
            global_max=global_max,
            wire_overlay=wire_overlay,
        )

    if args.plot_3d_animated:
        write_3d_animated_figure(
            output_path=make_output_path(output_base, "3d_animated"),
            title=f"{args.title}: animated 3D{subtitle}",
            tracks=tracks,
            track_kind=track_kind,
            factor=factor,
            ulabel=ulabel,
            args=args,
            animation_coordinate=animation_coordinate,
            frame_values=frame_values,
            color_mode=args.color_mode,
            global_min=global_min,
            global_max=global_max,
            wire_overlay=wire_overlay,
        )

    if args.plot_xy_animated:
        write_2d_animated_figure(
            output_path=make_output_path(output_base, "xy_animated"),
            title=f"{args.title}: animated XY{subtitle}",
            tracks=tracks,
            track_kind=track_kind,
            plane="xy",
            factor=factor,
            ulabel=ulabel,
            args=args,
            animation_coordinate=animation_coordinate,
            frame_values=frame_values,
            color_mode=args.color_mode,
            global_min=global_min,
            global_max=global_max,
            wire_overlay=wire_overlay,
        )

    if args.plot_xz_animated:
        write_2d_animated_figure(
            output_path=make_output_path(output_base, "xz_animated"),
            title=f"{args.title}: animated XZ{subtitle}",
            tracks=tracks,
            track_kind=track_kind,
            plane="xz",
            factor=factor,
            ulabel=ulabel,
            args=args,
            animation_coordinate=animation_coordinate,
            frame_values=frame_values,
            color_mode=args.color_mode,
            global_min=global_min,
            global_max=global_max,
            wire_overlay=wire_overlay,
        )

    if args.plot_yz_animated:
        write_2d_animated_figure(
            output_path=make_output_path(output_base, "yz_animated"),
            title=f"{args.title}: animated YZ{subtitle}",
            tracks=tracks,
            track_kind=track_kind,
            plane="yz",
            factor=factor,
            ulabel=ulabel,
            args=args,
            animation_coordinate=animation_coordinate,
            frame_values=frame_values,
            color_mode=args.color_mode,
            global_min=global_min,
            global_max=global_max,
            wire_overlay=wire_overlay,
        )

    print(f"[INFO] Plotted {len(tracks)} trajectories using track_kind={track_kind}")
    print(f"[INFO] Animation coordinate: {animation_coordinate}")
    print(f"[INFO] Overlaid wires: {len(wire_overlay.get('wires', []))}")
    if wire_overlay.get("primary_readout_wire_label"):
        print(f"[INFO] Primary readout wire: {wire_overlay['primary_readout_wire_label']}")


if __name__ == "__main__":
    main()