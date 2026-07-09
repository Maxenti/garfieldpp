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
        description="Render Garfield avalanche JSONL trajectory export as interactive 3D/2D Plotly HTML, including animated time-slider views."
    )
    parser.add_argument("--input", required=True, help="Path to avalanche_collisions.jsonl")
    parser.add_argument(
        "--output",
        required=True,
        help="Base output path. Suffixes will be added before extension.",
    )
    parser.add_argument("--event-idx", type=int, default=None, help="Optional event_idx filter")
    parser.add_argument("--seed-idx", type=int, default=None, help="Optional seed_idx filter")
    parser.add_argument(
        "--max-electrons",
        type=int,
        default=None,
        help="Optional maximum number of electron trajectories to draw",
    )
    parser.add_argument(
        "--min-points",
        type=int,
        default=2,
        help="Minimum number of points required to plot an electron trajectory",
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
        choices=["electron", "time"],
        default="electron",
        help="Color trajectories by electron index or by mean time",
    )
    parser.add_argument("--title", default="Garfield Avalanche", help="Plot title prefix")
    parser.add_argument(
        "--unit-scale",
        choices=["cm", "mm", "um"],
        default="mm",
        help="Display coordinates in these units",
    )
    parser.add_argument("--show-endpoints", action="store_true", help="Show start/end markers")
    parser.add_argument("--show-wire", action="store_true", help="Overlay sense wire")
    parser.add_argument(
        "--wire-radius-cm",
        type=float,
        default=None,
        help="Sense wire radius in cm for wire overlay; required if --show-wire",
    )
    parser.add_argument(
        "--wire-length-cm",
        type=float,
        default=0.02,
        help="Full z-length in cm of displayed wire overlay",
    )
    parser.add_argument("--x-wire-cm", type=float, default=0.0, help="Sense wire center x in cm")
    parser.add_argument("--y-wire-cm", type=float, default=0.0, help="Sense wire center y in cm")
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

    # Static outputs
    parser.add_argument("--plot-3d", action="store_true", help="Write main 3D trajectory HTML")
    parser.add_argument("--plot-3d-time", action="store_true", help="Write second 3D HTML with time coloring")
    parser.add_argument("--plot-xy", action="store_true", help="Write XY projection HTML")
    parser.add_argument("--plot-xz", action="store_true", help="Write XZ projection HTML")
    parser.add_argument("--plot-yz", action="store_true", help="Write YZ projection HTML")
    parser.add_argument("--plot-xy-time", action="store_true", help="Write XY projection with time coloring")
    parser.add_argument("--plot-xz-time", action="store_true", help="Write XZ projection with time coloring")
    parser.add_argument("--plot-yz-time", action="store_true", help="Write YZ projection with time coloring")

    # Animated outputs
    parser.add_argument("--plot-3d-animated", action="store_true", help="Write animated 3D HTML with slider")
    parser.add_argument("--plot-xy-animated", action="store_true", help="Write animated XY HTML with slider")
    parser.add_argument("--plot-xz-animated", action="store_true", help="Write animated XZ HTML with slider")
    parser.add_argument("--plot-yz-animated", action="store_true", help="Write animated YZ HTML with slider")
    parser.add_argument(
        "--animation-time-mode",
        choices=["cumulative", "snapshot"],
        default="cumulative",
        help="cumulative: show all points up to current time; snapshot: show only recent tail",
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

    parser.add_argument(
        "--plot-all",
        action="store_true",
        help="Enable static 3D, static time 3D, all 2D projections, and all animated views",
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
    out = []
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


def build_tracks(
    rows: list[dict[str, Any]],
    min_points: int,
    stride: int,
    max_electrons: int | None,
) -> list[tuple[int, list[dict[str, Any]]]]:
    grouped: dict[int, list[dict[str, Any]]] = defaultdict(list)
    for row in rows:
        electron_idx = row.get("electron_idx")
        if electron_idx is None:
            continue
        grouped[int(electron_idx)].append(row)

    tracks: list[tuple[int, list[dict[str, Any]]]] = []
    for electron_idx, pts in grouped.items():
        pts_sorted = sorted(pts, key=lambda r: int(r.get("point_idx", 0)))
        if stride > 1:
            pts_sorted = pts_sorted[::stride]
            if len(pts_sorted) == 1 and len(pts) > 1:
                pts_sorted = [pts_sorted[0], pts[-1]]
        if len(pts_sorted) < min_points:
            continue
        tracks.append((electron_idx, pts_sorted))

    tracks.sort(key=lambda item: item[0])
    if max_electrons is not None:
        tracks = tracks[:max_electrons]
    return tracks


def color_for_track(
    color_mode: str,
    seq_idx: int,
    n_tracks: int,
    points: list[dict[str, Any]],
    tmin: float,
    tmax: float,
) -> str:
    if color_mode == "electron":
        frac = 0.5 if n_tracks <= 1 else seq_idx / max(1, n_tracks - 1)
        return sample_colorscale("Turbo", frac)[0]

    mean_t = sum(float(p.get("t_ns", 0.0)) for p in points) / len(points)
    if tmax <= tmin:
        frac = 0.5
    else:
        frac = (mean_t - tmin) / (tmax - tmin)
        frac = max(0.0, min(1.0, frac))
    return sample_colorscale("Plasma", frac)[0]


def point_color_from_time(t_ns: float, tmin: float, tmax: float) -> str:
    if tmax <= tmin:
        frac = 0.5
    else:
        frac = (t_ns - tmin) / (tmax - tmin)
        frac = max(0.0, min(1.0, frac))
    return sample_colorscale("Plasma", frac)[0]


def make_wire_trace_3d(
    x0_cm: float,
    y0_cm: float,
    radius_cm: float,
    length_cm: float,
    factor: float,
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

    return go.Surface(
        x=x_grid,
        y=y_grid,
        z=z_grid,
        opacity=0.35,
        showscale=False,
        hoverinfo="skip",
        colorscale=[[0.0, "gray"], [1.0, "gray"]],
        name="sense wire",
    )


def make_wire_trace_2d(
    plane: str,
    x0_cm: float,
    y0_cm: float,
    radius_cm: float,
    length_cm: float,
    factor: float,
) -> go.Scatter:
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
            line=dict(color="gray", width=2),
            name="sense wire",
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
            line=dict(color="gray", width=2),
            name="sense wire",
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
            line=dict(color="gray", width=2),
            name="sense wire",
            hoverinfo="skip",
        )

    raise ValueError(f"Unknown plane: {plane}")


def make_output_path(base: Path, suffix: str) -> Path:
    if base.suffix:
        return base.with_name(f"{base.stem}_{suffix}{base.suffix}")
    return base.with_name(f"{base.name}_{suffix}.html")


def make_hover_text_3d(
    electron_idx: int,
    pts: list[dict[str, Any]],
    xs: list[float],
    ys: list[float],
    zs: list[float],
    ts: list[float],
    es: list[float],
    ulabel: str,
) -> list[str]:
    return [
        (
            f"electron={electron_idx}<br>"
            f"point={int(p.get('point_idx', i))}<br>"
            f"t_ns={ts[i]:.6g}<br>"
            f"E_eV={es[i]:.6g}<br>"
            f"x={xs[i]:.6g} {ulabel}<br>"
            f"y={ys[i]:.6g} {ulabel}<br>"
            f"z={zs[i]:.6g} {ulabel}"
        )
        for i, p in enumerate(pts)
    ]


def add_3d_tracks(
    fig: go.Figure,
    tracks: list[tuple[int, list[dict[str, Any]]]],
    factor: float,
    ulabel: str,
    line_width: float,
    marker_size: float,
    show_endpoints: bool,
    color_mode: str,
    tmin: float,
    tmax: float,
) -> None:
    n_tracks = len(tracks)
    for seq_idx, (electron_idx, pts) in enumerate(tracks):
        xs = [float(p["x_cm"]) * factor for p in pts]
        ys = [float(p["y_cm"]) * factor for p in pts]
        zs = [float(p["z_cm"]) * factor for p in pts]
        ts = [float(p.get("t_ns", 0.0)) for p in pts]
        es = [float(p.get("energy_eV", 0.0)) for p in pts]
        hover = make_hover_text_3d(electron_idx, pts, xs, ys, zs, ts, es, ulabel)

        if color_mode == "time":
            fig.add_trace(
                go.Scatter3d(
                    x=xs,
                    y=ys,
                    z=zs,
                    mode="lines+markers",
                    line=dict(color=sample_colorscale("Plasma", 0.5)[0], width=line_width),
                    marker=dict(size=2.5, color=ts, colorscale="Plasma", showscale=False),
                    name=f"e{electron_idx}",
                    text=hover,
                    hoverinfo="text",
                )
            )
            endpoint_colors = [
                point_color_from_time(ts[0], tmin, tmax),
                point_color_from_time(ts[-1], tmin, tmax),
            ]
        else:
            line_color = color_for_track(
                color_mode=color_mode,
                seq_idx=seq_idx,
                n_tracks=n_tracks,
                points=pts,
                tmin=tmin,
                tmax=tmax,
            )
            fig.add_trace(
                go.Scatter3d(
                    x=xs,
                    y=ys,
                    z=zs,
                    mode="lines",
                    line=dict(color=line_color, width=line_width),
                    name=f"e{electron_idx}",
                    text=hover,
                    hoverinfo="text",
                )
            )
            endpoint_colors = [line_color, line_color]

        if show_endpoints:
            fig.add_trace(
                go.Scatter3d(
                    x=[xs[0], xs[-1]],
                    y=[ys[0], ys[-1]],
                    z=[zs[0], zs[-1]],
                    mode="markers",
                    marker=dict(
                        size=marker_size,
                        color=endpoint_colors,
                        symbol=["circle", "diamond"],
                    ),
                    name=f"e{electron_idx} endpoints",
                    text=[hover[0] + "<br>START", hover[-1] + "<br>END"],
                    hoverinfo="text",
                    showlegend=False,
                )
            )


def add_2d_tracks(
    fig: go.Figure,
    tracks: list[tuple[int, list[dict[str, Any]]]],
    plane: str,
    factor: float,
    ulabel: str,
    line_width: float,
    marker_size: float,
    show_endpoints: bool,
    color_mode: str,
    tmin: float,
    tmax: float,
) -> None:
    axis_names = {"xy": ("x", "y"), "xz": ("x", "z"), "yz": ("y", "z")}
    a1, a2 = axis_names[plane]
    n_tracks = len(tracks)

    for seq_idx, (electron_idx, pts) in enumerate(tracks):
        xs = [float(p[f"{a1}_cm"]) * factor for p in pts]
        ys = [float(p[f"{a2}_cm"]) * factor for p in pts]
        ts = [float(p.get("t_ns", 0.0)) for p in pts]
        es = [float(p.get("energy_eV", 0.0)) for p in pts]

        hover = [
            (
                f"electron={electron_idx}<br>"
                f"point={int(p.get('point_idx', i))}<br>"
                f"t_ns={ts[i]:.6g}<br>"
                f"E_eV={es[i]:.6g}<br>"
                f"{a1}={xs[i]:.6g} {ulabel}<br>"
                f"{a2}={ys[i]:.6g} {ulabel}"
            )
            for i, p in enumerate(pts)
        ]

        if color_mode == "time":
            fig.add_trace(
                go.Scatter(
                    x=xs,
                    y=ys,
                    mode="lines+markers",
                    line=dict(color=sample_colorscale("Plasma", 0.5)[0], width=line_width),
                    marker=dict(size=3, color=ts, colorscale="Plasma", showscale=False),
                    name=f"e{electron_idx}",
                    text=hover,
                    hoverinfo="text",
                )
            )
            endpoint_colors = [
                point_color_from_time(ts[0], tmin, tmax),
                point_color_from_time(ts[-1], tmin, tmax),
            ]
        else:
            line_color = color_for_track(
                color_mode=color_mode,
                seq_idx=seq_idx,
                n_tracks=n_tracks,
                points=pts,
                tmin=tmin,
                tmax=tmax,
            )
            fig.add_trace(
                go.Scatter(
                    x=xs,
                    y=ys,
                    mode="lines",
                    line=dict(color=line_color, width=line_width),
                    name=f"e{electron_idx}",
                    text=hover,
                    hoverinfo="text",
                )
            )
            endpoint_colors = [line_color, line_color]

        if show_endpoints:
            fig.add_trace(
                go.Scatter(
                    x=[xs[0], xs[-1]],
                    y=[ys[0], ys[-1]],
                    mode="markers",
                    marker=dict(
                        size=marker_size,
                        color=endpoint_colors,
                        symbol=["circle", "diamond"],
                    ),
                    name=f"e{electron_idx} endpoints",
                    text=[hover[0] + "<br>START", hover[-1] + "<br>END"],
                    hoverinfo="text",
                    showlegend=False,
                )
            )


def build_animation_times(rows: list[dict[str, Any]], nframes: int) -> list[float]:
    times = sorted({float(r.get("t_ns", 0.0)) for r in rows})
    if not times:
        return [0.0]
    if len(times) <= nframes:
        return times
    tmin = times[0]
    tmax = times[-1]
    if tmax <= tmin:
        return [tmin]
    return [tmin + (tmax - tmin) * i / (nframes - 1) for i in range(nframes)]


def filter_points_for_frame(
    pts: list[dict[str, Any]],
    tcut: float,
    mode: str,
    tail: int,
) -> list[dict[str, Any]]:
    selected = [p for p in pts if float(p.get("t_ns", 0.0)) <= tcut]
    if mode == "snapshot":
        return selected[-tail:] if tail > 0 else selected
    return selected


def make_animation_controls(frame_names: list[str], frame_labels: list[str], ms_per_frame: int) -> tuple[list[dict[str, Any]], list[dict[str, Any]]]:
    sliders = [
        {
            "active": 0,
            "currentvalue": {"prefix": "time: "},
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
    factor: float,
    ulabel: str,
    line_width: float,
    marker_size: float,
    show_endpoints: bool,
    tmin: float,
    tmax: float,
    frame_times: list[float],
    animation_time_mode: str,
    animation_tail: int,
) -> list[go.Frame]:
    frames: list[go.Frame] = []
    for iframe, tcut in enumerate(frame_times):
        traces: list[go.BaseTraceType] = []
        for electron_idx, pts in tracks:
            selected = filter_points_for_frame(pts, tcut, animation_time_mode, animation_tail)
            if len(selected) < 2:
                continue

            xs = [float(p["x_cm"]) * factor for p in selected]
            ys = [float(p["y_cm"]) * factor for p in selected]
            zs = [float(p["z_cm"]) * factor for p in selected]
            ts = [float(p.get("t_ns", 0.0)) for p in selected]
            es = [float(p.get("energy_eV", 0.0)) for p in selected]
            hover = make_hover_text_3d(electron_idx, selected, xs, ys, zs, ts, es, ulabel)

            traces.append(
                go.Scatter3d(
                    x=xs,
                    y=ys,
                    z=zs,
                    mode="lines+markers",
                    line=dict(color=sample_colorscale("Plasma", 0.5)[0], width=line_width),
                    marker=dict(size=2.5, color=ts, colorscale="Plasma", showscale=False),
                    name=f"e{electron_idx}",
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
                            color=[
                                point_color_from_time(ts[0], tmin, tmax),
                                point_color_from_time(ts[-1], tmin, tmax),
                            ],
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
    plane: str,
    factor: float,
    ulabel: str,
    line_width: float,
    marker_size: float,
    show_endpoints: bool,
    tmin: float,
    tmax: float,
    frame_times: list[float],
    animation_time_mode: str,
    animation_tail: int,
) -> list[go.Frame]:
    frames: list[go.Frame] = []
    axis_names = {"xy": ("x", "y"), "xz": ("x", "z"), "yz": ("y", "z")}
    a1, a2 = axis_names[plane]

    for iframe, tcut in enumerate(frame_times):
        traces: list[go.BaseTraceType] = []
        for electron_idx, pts in tracks:
            selected = filter_points_for_frame(pts, tcut, animation_time_mode, animation_tail)
            if len(selected) < 2:
                continue

            xs = [float(p[f"{a1}_cm"]) * factor for p in selected]
            ys = [float(p[f"{a2}_cm"]) * factor for p in selected]
            ts = [float(p.get("t_ns", 0.0)) for p in selected]
            es = [float(p.get("energy_eV", 0.0)) for p in selected]

            hover = [
                (
                    f"electron={electron_idx}<br>"
                    f"point={int(p.get('point_idx', i))}<br>"
                    f"t_ns={ts[i]:.6g}<br>"
                    f"E_eV={es[i]:.6g}<br>"
                    f"{a1}={xs[i]:.6g} {ulabel}<br>"
                    f"{a2}={ys[i]:.6g} {ulabel}"
                )
                for i, p in enumerate(selected)
            ]

            traces.append(
                go.Scatter(
                    x=xs,
                    y=ys,
                    mode="lines+markers",
                    line=dict(color=sample_colorscale("Plasma", 0.5)[0], width=line_width),
                    marker=dict(size=3, color=ts, colorscale="Plasma", showscale=False),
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
                            color=[
                                point_color_from_time(ts[0], tmin, tmax),
                                point_color_from_time(ts[-1], tmin, tmax),
                            ],
                            symbol=["circle", "diamond"],
                        ),
                        text=[hover[0] + "<br>START", hover[-1] + "<br>END"],
                        hoverinfo="text",
                        showlegend=False,
                    )
                )

        frames.append(go.Frame(data=traces, name=f"frame_{iframe:04d}"))
    return frames


def write_3d_figure(
    output_path: Path,
    title: str,
    tracks: list[tuple[int, list[dict[str, Any]]]],
    factor: float,
    ulabel: str,
    args: argparse.Namespace,
    color_mode: str,
    tmin: float,
    tmax: float,
) -> None:
    fig = go.Figure()
    add_3d_tracks(
        fig=fig,
        tracks=tracks,
        factor=factor,
        ulabel=ulabel,
        line_width=args.line_width,
        marker_size=args.marker_size,
        show_endpoints=args.show_endpoints,
        color_mode=color_mode,
        tmin=tmin,
        tmax=tmax,
    )

    if args.show_wire:
        if args.wire_radius_cm is None:
            raise SystemExit("--show-wire requires --wire-radius-cm")
        fig.add_trace(
            make_wire_trace_3d(
                x0_cm=args.x_wire_cm,
                y0_cm=args.y_wire_cm,
                radius_cm=args.wire_radius_cm,
                length_cm=args.wire_length_cm,
                factor=factor,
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
    plane: str,
    factor: float,
    ulabel: str,
    args: argparse.Namespace,
    color_mode: str,
    tmin: float,
    tmax: float,
) -> None:
    fig = go.Figure()
    add_2d_tracks(
        fig=fig,
        tracks=tracks,
        plane=plane,
        factor=factor,
        ulabel=ulabel,
        line_width=args.line_width,
        marker_size=args.marker_size,
        show_endpoints=args.show_endpoints,
        color_mode=color_mode,
        tmin=tmin,
        tmax=tmax,
    )

    if args.show_wire:
        if args.wire_radius_cm is None:
            raise SystemExit("--show-wire requires --wire-radius-cm")
        fig.add_trace(
            make_wire_trace_2d(
                plane=plane,
                x0_cm=args.x_wire_cm,
                y0_cm=args.y_wire_cm,
                radius_cm=args.wire_radius_cm,
                length_cm=args.wire_length_cm,
                factor=factor,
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
    factor: float,
    ulabel: str,
    args: argparse.Namespace,
    tmin: float,
    tmax: float,
    frame_times: list[float],
) -> None:
    frames = build_3d_frames(
        tracks=tracks,
        factor=factor,
        ulabel=ulabel,
        line_width=args.line_width,
        marker_size=args.marker_size,
        show_endpoints=args.show_endpoints,
        tmin=tmin,
        tmax=tmax,
        frame_times=frame_times,
        animation_time_mode=args.animation_time_mode,
        animation_tail=args.animation_tail,
    )
    if not frames:
        raise SystemExit("No animation frames could be built for 3D view.")

    fig = go.Figure(data=frames[0].data, frames=frames)

    if args.show_wire:
        if args.wire_radius_cm is None:
            raise SystemExit("--show-wire requires --wire-radius-cm")
        fig.add_trace(
            make_wire_trace_3d(
                x0_cm=args.x_wire_cm,
                y0_cm=args.y_wire_cm,
                radius_cm=args.wire_radius_cm,
                length_cm=args.wire_length_cm,
                factor=factor,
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
    frame_labels = [f"{t:.4g} ns" for t in frame_times]
    sliders, updatemenus = make_animation_controls(
        frame_names=frame_names,
        frame_labels=frame_labels,
        ms_per_frame=args.animation_ms_per_frame,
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
    plane: str,
    factor: float,
    ulabel: str,
    args: argparse.Namespace,
    tmin: float,
    tmax: float,
    frame_times: list[float],
) -> None:
    frames = build_2d_frames(
        tracks=tracks,
        plane=plane,
        factor=factor,
        ulabel=ulabel,
        line_width=args.line_width,
        marker_size=args.marker_size,
        show_endpoints=args.show_endpoints,
        tmin=tmin,
        tmax=tmax,
        frame_times=frame_times,
        animation_time_mode=args.animation_time_mode,
        animation_tail=args.animation_tail,
    )
    if not frames:
        raise SystemExit(f"No animation frames could be built for {plane.upper()} view.")

    fig = go.Figure(data=frames[0].data, frames=frames)

    if args.show_wire:
        if args.wire_radius_cm is None:
            raise SystemExit("--show-wire requires --wire-radius-cm")
        fig.add_trace(
            make_wire_trace_2d(
                plane=plane,
                x0_cm=args.x_wire_cm,
                y0_cm=args.y_wire_cm,
                radius_cm=args.wire_radius_cm,
                length_cm=args.wire_length_cm,
                factor=factor,
            )
        )

    axis_titles = {
        "xy": (f"x [{ulabel}]", f"y [{ulabel}]"),
        "xz": (f"x [{ulabel}]", f"z [{ulabel}]"),
        "yz": (f"y [{ulabel}]", f"z [{ulabel}]"),
    }
    x_title, y_title = axis_titles[plane]

    frame_names = [f.name for f in frames]
    frame_labels = [f"{t:.4g} ns" for t in frame_times]
    sliders, updatemenus = make_animation_controls(
        frame_names=frame_names,
        frame_labels=frame_labels,
        ms_per_frame=args.animation_ms_per_frame,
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
        args.plot_3d_time = True
        args.plot_xy = True
        args.plot_xz = True
        args.plot_yz = True
        args.plot_xy_time = True
        args.plot_xz_time = True
        args.plot_yz_time = True
        args.plot_3d_animated = True
        args.plot_xy_animated = True
        args.plot_xz_animated = True
        args.plot_yz_animated = True

    if not any(
        [
            args.plot_3d,
            args.plot_3d_time,
            args.plot_xy,
            args.plot_xz,
            args.plot_yz,
            args.plot_xy_time,
            args.plot_xz_time,
            args.plot_yz_time,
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

    tracks = build_tracks(
        rows=rows,
        min_points=args.min_points,
        stride=max(1, args.stride),
        max_electrons=args.max_electrons,
    )
    if not tracks:
        raise SystemExit("No electron trajectories to plot after grouping/filtering.")

    factor = unit_factor(args.unit_scale)
    ulabel = unit_label(args.unit_scale)
    all_times = [float(r.get("t_ns", 0.0)) for r in rows]
    tmin = min(all_times)
    tmax = max(all_times)
    subtitle = f"<br><sup>{input_path}</sup>"

    if args.plot_3d:
        write_3d_figure(
            output_path=make_output_path(output_base, "3d"),
            title=f"{args.title}: 3D trajectories{subtitle}",
            tracks=tracks,
            factor=factor,
            ulabel=ulabel,
            args=args,
            color_mode="electron",
            tmin=tmin,
            tmax=tmax,
        )

    if args.plot_3d_time:
        write_3d_figure(
            output_path=make_output_path(output_base, "3d_time"),
            title=f"{args.title}: 3D trajectories colored by time{subtitle}",
            tracks=tracks,
            factor=factor,
            ulabel=ulabel,
            args=args,
            color_mode="time",
            tmin=tmin,
            tmax=tmax,
        )

    if args.plot_xy:
        write_2d_figure(
            output_path=make_output_path(output_base, "xy"),
            title=f"{args.title}: XY projection{subtitle}",
            tracks=tracks,
            plane="xy",
            factor=factor,
            ulabel=ulabel,
            args=args,
            color_mode="electron",
            tmin=tmin,
            tmax=tmax,
        )

    if args.plot_xz:
        write_2d_figure(
            output_path=make_output_path(output_base, "xz"),
            title=f"{args.title}: XZ projection{subtitle}",
            tracks=tracks,
            plane="xz",
            factor=factor,
            ulabel=ulabel,
            args=args,
            color_mode="electron",
            tmin=tmin,
            tmax=tmax,
        )

    if args.plot_yz:
        write_2d_figure(
            output_path=make_output_path(output_base, "yz"),
            title=f"{args.title}: YZ projection{subtitle}",
            tracks=tracks,
            plane="yz",
            factor=factor,
            ulabel=ulabel,
            args=args,
            color_mode="electron",
            tmin=tmin,
            tmax=tmax,
        )

    if args.plot_xy_time:
        write_2d_figure(
            output_path=make_output_path(output_base, "xy_time"),
            title=f"{args.title}: XY projection colored by time{subtitle}",
            tracks=tracks,
            plane="xy",
            factor=factor,
            ulabel=ulabel,
            args=args,
            color_mode="time",
            tmin=tmin,
            tmax=tmax,
        )

    if args.plot_xz_time:
        write_2d_figure(
            output_path=make_output_path(output_base, "xz_time"),
            title=f"{args.title}: XZ projection colored by time{subtitle}",
            tracks=tracks,
            plane="xz",
            factor=factor,
            ulabel=ulabel,
            args=args,
            color_mode="time",
            tmin=tmin,
            tmax=tmax,
        )

    if args.plot_yz_time:
        write_2d_figure(
            output_path=make_output_path(output_base, "yz_time"),
            title=f"{args.title}: YZ projection colored by time{subtitle}",
            tracks=tracks,
            plane="yz",
            factor=factor,
            ulabel=ulabel,
            args=args,
            color_mode="time",
            tmin=tmin,
            tmax=tmax,
        )

    frame_times = build_animation_times(rows, args.animation_nframes)

    if args.plot_3d_animated:
        write_3d_animated_figure(
            output_path=make_output_path(output_base, "3d_animated"),
            title=f"{args.title}: animated 3D{subtitle}",
            tracks=tracks,
            factor=factor,
            ulabel=ulabel,
            args=args,
            tmin=tmin,
            tmax=tmax,
            frame_times=frame_times,
        )

    if args.plot_xy_animated:
        write_2d_animated_figure(
            output_path=make_output_path(output_base, "xy_animated"),
            title=f"{args.title}: animated XY{subtitle}",
            tracks=tracks,
            plane="xy",
            factor=factor,
            ulabel=ulabel,
            args=args,
            tmin=tmin,
            tmax=tmax,
            frame_times=frame_times,
        )

    if args.plot_xz_animated:
        write_2d_animated_figure(
            output_path=make_output_path(output_base, "xz_animated"),
            title=f"{args.title}: animated XZ{subtitle}",
            tracks=tracks,
            plane="xz",
            factor=factor,
            ulabel=ulabel,
            args=args,
            tmin=tmin,
            tmax=tmax,
            frame_times=frame_times,
        )

    if args.plot_yz_animated:
        write_2d_animated_figure(
            output_path=make_output_path(output_base, "yz_animated"),
            title=f"{args.title}: animated YZ{subtitle}",
            tracks=tracks,
            plane="yz",
            factor=factor,
            ulabel=ulabel,
            args=args,
            tmin=tmin,
            tmax=tmax,
            frame_times=frame_times,
        )

    print(f"[INFO] Plotted {len(tracks)} electron trajectories")


if __name__ == "__main__":
    main()