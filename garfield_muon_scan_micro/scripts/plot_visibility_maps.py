#!/usr/bin/env python3
"""
Plot deterministic visibility heatmaps from collected visibility scan outputs.

This script reads the normalized merged CSV produced by
scripts/collect_visibility_results.py or
scripts/collect_visibility_results_csv.py and generates 2D maps over:

- x-axis: distance to sense wire [cm]
- y-axis: sense voltage [V]

This updated version treats the maps as *slice plots* in the new multi-geometry,
multi-field-voltage data model. Each figure is produced for a fixed:

- wire_family
- geometry_group / geometry_name
- orientation_name
- field_voltage_V slice

with one panel per gas.

Primary map types
-----------------
1. visible
   Binary visibility map (0/1)

2. peak_voltage
   Peak noisy shaped voltage [V]

3. snr
   Signal-to-noise ratio

4. gain
   Effective gain

5. n_primary
   Number of primary electrons

6. n_avalanche
   Number of avalanche electrons

Usage
-----
python scripts/plot_visibility_maps.py \
  --input-csv OUT/visibility_collected/all_macro/merged_points.csv \
  --output-dir OUT/visibility_plots/all_macro/maps

Optional:
  --wire-families 25um_carbon 20um_tungsten_0p3um_gold
  --geometry-groups three_wire_basic five_wire_basic
  --geometry-names three_wire_basic_25um_carbon_sense
  --field-voltages 0 -500 -1000
  --gases air arco2_70_30 arco2_75_25
  --orientations parallel_to_wire transverse_crossing
  --map-types visible peak_voltage snr gain n_primary n_avalanche
  --title-prefix "Visibility scan"
"""

from __future__ import annotations

import argparse
import csv
import math
import re
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, Iterable, List, Sequence, Tuple

import matplotlib.pyplot as plt
import matplotlib.ticker as mticker


@dataclass(frozen=True)
class Point:
    wire_family: str
    geometry_group: str
    geometry_name: str
    geometry_label: str
    gas_name: str
    orientation_name: str
    sense_voltage_v: float
    field_voltage_v: float | None
    distance_cm: float
    visible: float | None
    peak_voltage_v: float | None
    snr: float | None
    gain: float | None
    n_primary: float | None
    n_avalanche: float | None


MAP_SPECS = {
    "visible": {
        "title": "Visibility",
        "colorbar": "Visible (0/1)",
        "filename": "visible",
        "binary": True,
    },
    "peak_voltage": {
        "title": "Peak noisy shaped voltage",
        "colorbar": "Peak voltage [V]",
        "filename": "peak_voltage",
        "binary": False,
    },
    "snr": {
        "title": "Signal-to-noise ratio",
        "colorbar": "SNR",
        "filename": "snr",
        "binary": False,
    },
    "gain": {
        "title": "Effective gain",
        "colorbar": "Gain",
        "filename": "gain",
        "binary": False,
    },
    "n_primary": {
        "title": "Primary electrons",
        "colorbar": "N primary electrons",
        "filename": "n_primary",
        "binary": False,
    },
    "n_avalanche": {
        "title": "Avalanche electrons",
        "colorbar": "N avalanche electrons",
        "filename": "n_avalanche",
        "binary": False,
    },
}


def _to_float(value: str | None) -> float | None:
    if value is None:
        return None
    text = value.strip()
    if not text:
        return None
    lowered = text.lower()
    if lowered in {"none", "nan", "null"}:
        return None
    if lowered == "true":
        return 1.0
    if lowered == "false":
        return 0.0
    try:
        number = float(text)
    except ValueError:
        return None
    if not math.isfinite(number):
        return None
    return number


def _sanitize_token(text: str) -> str:
    token = text.strip()
    if not token:
        return "unknown"
    token = re.sub(r"[^A-Za-z0-9._-]+", "_", token)
    token = re.sub(r"_+", "_", token)
    return token.strip("_") or "unknown"


def _format_float_token(value: float) -> str:
    if math.isclose(value, round(value), rel_tol=0.0, abs_tol=1.0e-12):
        return str(int(round(value)))
    text = f"{value:.6f}".rstrip("0").rstrip(".")
    return text.replace("-", "m").replace(".", "p")


def _field_voltage_token(field_voltage_v: float | None) -> str:
    if field_voltage_v is None:
        return "none"
    return _format_float_token(field_voltage_v)


def _field_voltage_label(field_voltage_v: float | None) -> str:
    if field_voltage_v is None:
        return "field=unspecified"
    return f"field={field_voltage_v:g} V"


def _float_match(a: float | None, b: float | None, tol: float = 1e-12) -> bool:
    if a is None and b is None:
        return True
    if a is None or b is None:
        return False
    return math.isclose(a, b, rel_tol=0.0, abs_tol=tol)


def _read_points(path: Path) -> List[Point]:
    points: List[Point] = []
    with path.open("r", encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f)
        required = {
            "gas_name",
            "orientation_name",
            "voltage_V",
            "distance_cm",
            "summary_visibility_visible",
            "summary_noisy_shaped_voltage_peak_V",
            "summary_visibility_snr",
            "summary_effective_gain",
            "summary_n_primary_electrons",
            "summary_n_avalanche_electrons",
        }
        missing = required.difference(reader.fieldnames or [])
        if missing:
            raise ValueError(f"Missing required columns in {path}: {sorted(missing)}")

        fieldnames = set(reader.fieldnames or [])
        has_wire_family = "wire_family" in fieldnames
        has_geometry_group = "geometry_group" in fieldnames
        has_geometry_name = "geometry_name" in fieldnames
        has_field_voltage = "field_voltage_V" in fieldnames
        has_sense_voltage = "sense_voltage_V" in fieldnames

        for row in reader:
            wire_family = (
                (row.get("wire_family") or "").strip() if has_wire_family else ""
            ) or "unknown_wire"

            geometry_group = (
                (row.get("geometry_group") or "").strip() if has_geometry_group else ""
            )
            geometry_name = (
                (row.get("geometry_name") or "").strip() if has_geometry_name else ""
            )
            geometry_label = geometry_name or geometry_group or wire_family

            gas_name = (row.get("gas_name") or "").strip()
            orientation_name = (row.get("orientation_name") or "").strip()

            sense_voltage_v = _to_float(
                row.get("sense_voltage_V") if has_sense_voltage else row.get("voltage_V")
            )
            if sense_voltage_v is None:
                sense_voltage_v = _to_float(row.get("voltage_V"))

            field_voltage_v = _to_float(row.get("field_voltage_V")) if has_field_voltage else None
            distance_cm = _to_float(row.get("distance_cm"))

            if not gas_name or not orientation_name:
                continue
            if sense_voltage_v is None or distance_cm is None:
                continue

            points.append(
                Point(
                    wire_family=wire_family,
                    geometry_group=geometry_group or geometry_label,
                    geometry_name=geometry_name,
                    geometry_label=geometry_label,
                    gas_name=gas_name,
                    orientation_name=orientation_name,
                    sense_voltage_v=sense_voltage_v,
                    field_voltage_v=field_voltage_v,
                    distance_cm=distance_cm,
                    visible=_to_float(row.get("summary_visibility_visible")),
                    peak_voltage_v=_to_float(
                        row.get("summary_noisy_shaped_voltage_peak_V")
                    ),
                    snr=_to_float(row.get("summary_visibility_snr")),
                    gain=_to_float(row.get("summary_effective_gain")),
                    n_primary=_to_float(row.get("summary_n_primary_electrons")),
                    n_avalanche=_to_float(row.get("summary_n_avalanche_electrons")),
                )
            )

    if not points:
        raise RuntimeError(f"No usable rows found in {path}")
    return points


def _unique_sorted(values: Iterable[float]) -> List[float]:
    return sorted(set(values))


def _unique_strings(values: Iterable[str]) -> List[str]:
    return sorted(set(values))


def _unique_optional_floats(values: Iterable[float | None]) -> List[float | None]:
    seen_real: List[float] = []
    seen_none = False
    for value in values:
        if value is None:
            seen_none = True
            continue
        if not any(math.isclose(value, x, rel_tol=0.0, abs_tol=1e-12) for x in seen_real):
            seen_real.append(value)
    out: List[float | None] = sorted(seen_real)
    if seen_none:
        out = [None] + out
    return out


def _value_for_map(point: Point, map_type: str) -> float | None:
    if map_type == "visible":
        return point.visible
    if map_type == "peak_voltage":
        return point.peak_voltage_v
    if map_type == "snr":
        return point.snr
    if map_type == "gain":
        return point.gain
    if map_type == "n_primary":
        return point.n_primary
    if map_type == "n_avalanche":
        return point.n_avalanche
    raise KeyError(f"Unsupported map type: {map_type}")


def _filter_points(
    points: Sequence[Point],
    *,
    wire_family: str | None = None,
    geometry_group: str | None = None,
    geometry_name: str | None = None,
    gas_name: str | None = None,
    orientation_name: str | None = None,
    field_voltage_v: float | None | object = ...,
) -> List[Point]:
    result: List[Point] = []
    for point in points:
        if wire_family is not None and point.wire_family != wire_family:
            continue
        if geometry_group is not None and point.geometry_group != geometry_group:
            continue
        if geometry_name is not None and point.geometry_name != geometry_name:
            continue
        if gas_name is not None and point.gas_name != gas_name:
            continue
        if orientation_name is not None and point.orientation_name != orientation_name:
            continue
        if field_voltage_v is not ... and not _float_match(point.field_voltage_v, field_voltage_v):  # type: ignore[arg-type]
            continue
        result.append(point)
    return result


def _build_grid(
    points: Sequence[Point],
    gas_name: str,
    map_type: str,
    voltages: Sequence[float],
    distances: Sequence[float],
) -> List[List[float]]:
    lookup: Dict[Tuple[float, float], float | None] = {}
    duplicate_keys: List[Tuple[float, float]] = []

    for point in points:
        if point.gas_name != gas_name:
            continue

        key = (point.sense_voltage_v, point.distance_cm)
        if key in lookup:
            duplicate_keys.append(key)
        lookup[key] = _value_for_map(point, map_type)

    if duplicate_keys:
        unique_dupes = sorted(set(duplicate_keys))
        preview = unique_dupes[:10]
        print(
            f"[plot-maps] warning: duplicate points encountered for "
            f"gas={gas_name}, map={map_type}; keeping last value for keys like {preview}"
        )

    grid: List[List[float]] = []
    for voltage in voltages:
        row: List[float] = []
        for distance in distances:
            value = lookup.get((voltage, distance))
            row.append(float("nan") if value is None else value)
        grid.append(row)
    return grid


def _figure_size(n_panels: int) -> Tuple[float, float]:
    width = max(5.0, 5.0 * n_panels)
    height = 4.8
    return width, height


def _finite_values(grid: Sequence[Sequence[float]]) -> List[float]:
    return [
        value
        for row in grid
        for value in row
        if math.isfinite(value)
    ]


def _figure_path(
    output_dir: Path,
    stem: str,
    wire_family: str,
    geometry_label: str,
    orientation_name: str,
    field_voltage_v: float | None,
) -> Path:
    output_dir.mkdir(parents=True, exist_ok=True)
    return output_dir / (
        f"{stem}"
        f"__geom_{_sanitize_token(geometry_label)}"
        f"__wire_{_sanitize_token(wire_family)}"
        f"__{_sanitize_token(orientation_name)}"
        f"__field_{_sanitize_token(_field_voltage_token(field_voltage_v))}.png"
    )


def _plot_one_map(
    points: Sequence[Point],
    wire_family: str,
    geometry_label: str,
    gases: Sequence[str],
    orientation_name: str,
    field_voltage_v: float | None,
    map_type: str,
    output_dir: Path,
    title_prefix: str,
) -> Path:
    spec = MAP_SPECS[map_type]
    if not points:
        raise RuntimeError(
            f"No points found for wire={wire_family}, geometry={geometry_label}, "
            f"orientation={orientation_name}, field={field_voltage_v}"
        )

    voltages = _unique_sorted(p.sense_voltage_v for p in points)
    distances = _unique_sorted(p.distance_cm for p in points)
    if not voltages or not distances:
        raise RuntimeError(
            f"Could not determine voltage/distance axes for "
            f"wire={wire_family}, geometry={geometry_label}, "
            f"orientation={orientation_name}, field={field_voltage_v}"
        )

    fig, axes = plt.subplots(
        1,
        len(gases),
        figsize=_figure_size(len(gases)),
        squeeze=False,
        constrained_layout=True,
    )
    axes_row = axes[0]

    global_vmin: float | None = None
    global_vmax: float | None = None
    if spec["binary"]:
        global_vmin, global_vmax = 0.0, 1.0
    else:
        all_finite: List[float] = []
        for gas_name in gases:
            grid = _build_grid(
                points=points,
                gas_name=gas_name,
                map_type=map_type,
                voltages=voltages,
                distances=distances,
            )
            all_finite.extend(_finite_values(grid))
        if all_finite:
            global_vmin = min(all_finite)
            global_vmax = max(all_finite)
            if math.isclose(global_vmin, global_vmax, rel_tol=0.0, abs_tol=1e-15):
                global_vmax = global_vmin + 1.0
        else:
            global_vmin, global_vmax = 0.0, 1.0

    last_im = None
    for ax, gas_name in zip(axes_row, gases):
        grid = _build_grid(
            points=points,
            gas_name=gas_name,
            map_type=map_type,
            voltages=voltages,
            distances=distances,
        )

        finite = _finite_values(grid)
        if not finite:
            print(
                f"[plot-maps] warning: no finite values for "
                f"wire={wire_family}, geometry={geometry_label}, gas={gas_name}, "
                f"orientation={orientation_name}, field={field_voltage_v}, map={map_type}"
            )

        im = ax.imshow(
            grid,
            aspect="auto",
            origin="lower",
            interpolation="nearest",
            extent=[min(distances), max(distances), min(voltages), max(voltages)],
            vmin=global_vmin,
            vmax=global_vmax,
        )
        last_im = im

        ax.set_title(gas_name)
        ax.set_xlabel("Distance to wire [cm]")
        ax.set_ylabel("Sense voltage [V]")
        ax.xaxis.set_major_locator(mticker.MaxNLocator(nbins=6))
        ax.yaxis.set_major_locator(mticker.MaxNLocator(nbins=6))

    if last_im is not None:
        cbar = fig.colorbar(last_im, ax=axes_row, shrink=0.95)
        cbar.set_label(spec["colorbar"])

    full_title = spec["title"]
    if title_prefix:
        full_title = f"{title_prefix} — {full_title}"
    fig.suptitle(
        f"{full_title} — geom={geometry_label} — wire={wire_family} — "
        f"orientation={orientation_name} — {_field_voltage_label(field_voltage_v)}"
    )

    output_path = _figure_path(
        output_dir=output_dir,
        stem=spec["filename"],
        wire_family=wire_family,
        geometry_label=geometry_label,
        orientation_name=orientation_name,
        field_voltage_v=field_voltage_v,
    )
    fig.savefig(output_path, dpi=180)
    plt.close(fig)
    return output_path


def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Plot visibility heatmaps from merged visibility scan CSV."
    )
    parser.add_argument(
        "--input-csv",
        required=True,
        type=Path,
        help="Merged CSV from collect_visibility_results.py or collect_visibility_results_csv.py",
    )
    parser.add_argument(
        "--output-dir",
        required=True,
        type=Path,
        help="Directory where PNG plots will be written.",
    )
    parser.add_argument(
        "--wire-families",
        nargs="*",
        default=None,
        help="Optional subset of wire families to plot.",
    )
    parser.add_argument(
        "--geometry-groups",
        nargs="*",
        default=None,
        help="Optional subset of geometry_group values to plot.",
    )
    parser.add_argument(
        "--geometry-names",
        nargs="*",
        default=None,
        help="Optional subset of geometry_name values to plot.",
    )
    parser.add_argument(
        "--field-voltages",
        nargs="*",
        type=float,
        default=None,
        help="Optional subset of field_voltage_V slices to plot.",
    )
    parser.add_argument(
        "--gases",
        nargs="*",
        default=None,
        help="Optional subset of gases to plot.",
    )
    parser.add_argument(
        "--orientations",
        nargs="*",
        default=None,
        help="Optional subset of orientations to plot.",
    )
    parser.add_argument(
        "--map-types",
        nargs="*",
        default=["visible", "peak_voltage", "snr", "gain"],
        help=("Map types to generate. Choices: " + ", ".join(sorted(MAP_SPECS.keys()))),
    )
    parser.add_argument(
        "--title-prefix",
        default="",
        help="Optional title prefix for all figures.",
    )
    return parser


def main(argv: Sequence[str] | None = None) -> int:
    parser = build_arg_parser()
    args = parser.parse_args(argv)

    input_csv = args.input_csv.resolve()
    output_dir = args.output_dir.resolve()

    if not input_csv.exists():
        raise FileNotFoundError(f"Input CSV not found: {input_csv}")

    map_types: List[str] = []
    for map_type in args.map_types:
        if map_type not in MAP_SPECS:
            raise ValueError(
                f"Unsupported map type '{map_type}'. Valid: {sorted(MAP_SPECS)}"
            )
        map_types.append(map_type)

    points = _read_points(input_csv)

    all_wire_families = _unique_strings(point.wire_family for point in points)
    if args.wire_families:
        wire_families = [
            name for name in args.wire_families if name in all_wire_families
        ]
        missing = sorted(set(args.wire_families).difference(all_wire_families))
        if missing:
            print(f"[plot-maps] warning: requested wire families not found: {missing}")
        if not wire_families:
            raise RuntimeError("No requested wire families were found in the data.")
    else:
        wire_families = all_wire_families

    all_geometry_groups = _unique_strings(point.geometry_group for point in points)
    if args.geometry_groups:
        geometry_groups = [
            name for name in args.geometry_groups if name in all_geometry_groups
        ]
        missing = sorted(set(args.geometry_groups).difference(all_geometry_groups))
        if missing:
            print(f"[plot-maps] warning: requested geometry groups not found: {missing}")
        if not geometry_groups:
            raise RuntimeError("No requested geometry groups were found in the data.")
    else:
        geometry_groups = all_geometry_groups

    all_geometry_names = _unique_strings(
        point.geometry_name for point in points if point.geometry_name
    )
    requested_geometry_names = set(args.geometry_names or [])

    all_gases = _unique_strings(point.gas_name for point in points)
    if args.gases:
        gases_requested = [gas for gas in args.gases if gas in all_gases]
        missing = sorted(set(args.gases).difference(all_gases))
        if missing:
            print(f"[plot-maps] warning: requested gases not found: {missing}")
        if not gases_requested:
            raise RuntimeError("No requested gases were found in the data.")
    else:
        gases_requested = all_gases

    all_orientations = _unique_strings(point.orientation_name for point in points)
    if args.orientations:
        orientations = [name for name in args.orientations if name in all_orientations]
        missing = sorted(set(args.orientations).difference(all_orientations))
        if missing:
            print(f"[plot-maps] warning: requested orientations not found: {missing}")
        if not orientations:
            raise RuntimeError("No requested orientations were found in the data.")
    else:
        orientations = all_orientations

    all_field_slices = _unique_optional_floats(point.field_voltage_v for point in points)
    requested_field_slices: List[float | None] | None = None
    if args.field_voltages is not None:
        matched: List[float | None] = []
        for requested in args.field_voltages:
            found = False
            for existing in all_field_slices:
                if existing is not None and _float_match(existing, requested):
                    matched.append(existing)
                    found = True
                    break
            if not found:
                print(
                    f"[plot-maps] warning: requested field voltage not found in data: {requested}"
                )
        if not matched:
            raise RuntimeError("No requested field-voltage slices were found in the data.")
        requested_field_slices = _unique_optional_floats(matched)

    written_paths: List[Path] = []

    for wire_family in wire_families:
        wire_points = _filter_points(points, wire_family=wire_family)
        if not wire_points:
            continue

        for geometry_group in geometry_groups:
            geometry_group_points = _filter_points(
                wire_points,
                geometry_group=geometry_group,
            )
            if not geometry_group_points:
                continue

            geometry_labels_here = _unique_strings(
                point.geometry_label for point in geometry_group_points
            )

            if requested_geometry_names:
                geometry_labels = [
                    label
                    for label in geometry_labels_here
                    if any(
                        (p.geometry_label == label and p.geometry_name in requested_geometry_names)
                        for p in geometry_group_points
                    )
                ]
            else:
                geometry_labels = geometry_labels_here

            if not geometry_labels:
                continue

            for geometry_label in geometry_labels:
                geometry_points = [
                    p for p in geometry_group_points if p.geometry_label == geometry_label
                ]
                if not geometry_points:
                    continue

                field_slices_here = _unique_optional_floats(
                    point.field_voltage_v for point in geometry_points
                )
                if requested_field_slices is not None:
                    field_slices = [
                        fv for fv in field_slices_here
                        if any(_float_match(fv, req) for req in requested_field_slices)
                    ]
                else:
                    field_slices = field_slices_here

                for orientation_name in orientations:
                    orientation_points = _filter_points(
                        geometry_points,
                        orientation_name=orientation_name,
                    )
                    if not orientation_points:
                        continue

                    for field_voltage_v in field_slices:
                        slice_points = _filter_points(
                            orientation_points,
                            field_voltage_v=field_voltage_v,
                        )
                        if not slice_points:
                            continue

                        gases_for_slice = _unique_strings(
                            point.gas_name for point in slice_points
                        )
                        gases = [g for g in gases_requested if g in gases_for_slice]
                        if not gases:
                            continue

                        for map_type in map_types:
                            output_path = _plot_one_map(
                                points=slice_points,
                                wire_family=wire_family,
                                geometry_label=geometry_label,
                                gases=gases,
                                orientation_name=orientation_name,
                                field_voltage_v=field_voltage_v,
                                map_type=map_type,
                                output_dir=output_dir,
                                title_prefix=args.title_prefix,
                            )
                            written_paths.append(output_path)
                            print(f"[plot-maps] wrote {output_path}")

    print(f"[plot-maps] total_written={len(written_paths)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())