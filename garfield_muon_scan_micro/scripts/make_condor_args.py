#!/usr/bin/env python3
# FILE: scripts/make_condor_args.py

from __future__ import annotations

import argparse
from pathlib import Path


GEOMETRY_PRESETS = [
    "single_wire_centered",
    "three_wire_basic",
]

GAS_PRESETS = [
    "air",
    "arco2_75_25",
]


def build_voltages(vmin: int, vmax: int, vstep: int) -> list[int]:
    if vstep <= 0:
        raise ValueError("vstep must be > 0")
    if vmax < vmin:
        raise ValueError("vmax must be >= vmin")
    return list(range(vmin, vmax + 1, vstep))


def parse_name_list(values: list[str] | None, defaults: list[str]) -> list[str]:
    if not values:
        return list(defaults)

    parsed: list[str] = []
    for value in values:
        for token in value.split(","):
            name = token.strip()
            if name:
                parsed.append(name)

    if not parsed:
        return list(defaults)

    seen: set[str] = set()
    unique: list[str] = []
    for name in parsed:
        if name not in seen:
            seen.add(name)
            unique.append(name)
    return unique


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Generate one Condor job argument line per (geometry, gas, voltage) point."
    )
    parser.add_argument(
        "--out",
        type=Path,
        default=Path("condor/scan_args.txt"),
        help="Output text file of job arguments.",
    )
    parser.add_argument(
        "--vmin",
        type=int,
        default=0,
        help="Minimum voltage in volts.",
    )
    parser.add_argument(
        "--vmax",
        type=int,
        default=3000,
        help="Maximum voltage in volts.",
    )
    parser.add_argument(
        "--vstep",
        type=int,
        default=50,
        help="Voltage step in volts.",
    )
    parser.add_argument(
        "--geometry",
        action="append",
        default=None,
        help=(
            "Geometry preset to include. May be repeated and/or given as a comma-separated list. "
            f"Defaults to all: {', '.join(GEOMETRY_PRESETS)}"
        ),
    )
    parser.add_argument(
        "--gas",
        action="append",
        default=None,
        help=(
            "Gas preset to include. May be repeated and/or given as a comma-separated list. "
            f"Defaults to all: {', '.join(GAS_PRESETS)}"
        ),
    )
    parser.add_argument(
        "--list-geometries",
        action="store_true",
        help="Print available geometry presets and exit.",
    )
    parser.add_argument(
        "--list-gases",
        action="store_true",
        help="Print available gas presets and exit.",
    )
    args = parser.parse_args()

    if args.list_geometries:
        print("Available geometries:")
        for name in GEOMETRY_PRESETS:
            print(f"  {name}")
        return

    if args.list_gases:
        print("Available gases:")
        for name in GAS_PRESETS:
            print(f"  {name}")
        return

    geometries = parse_name_list(args.geometry, GEOMETRY_PRESETS)
    gases = parse_name_list(args.gas, GAS_PRESETS)

    unknown_geometries = [name for name in geometries if name not in GEOMETRY_PRESETS]
    if unknown_geometries:
        raise ValueError(
            "Unknown geometry preset(s): "
            + ", ".join(unknown_geometries)
            + ". Available: "
            + ", ".join(GEOMETRY_PRESETS)
        )

    unknown_gases = [name for name in gases if name not in GAS_PRESETS]
    if unknown_gases:
        raise ValueError(
            "Unknown gas preset(s): "
            + ", ".join(unknown_gases)
            + ". Available: "
            + ", ".join(GAS_PRESETS)
        )

    voltages = build_voltages(args.vmin, args.vmax, args.vstep)

    args.out.parent.mkdir(parents=True, exist_ok=True)
    with args.out.open("w", encoding="utf-8") as f:
        for geometry in geometries:
            for gas in gases:
                for voltage in voltages:
                    f.write(f"{geometry} {gas} {voltage}\n")

    total = len(geometries) * len(gases) * len(voltages)
    print(f"Wrote {total} job lines to {args.out}")
    print(f"Geometries: {', '.join(geometries)}")
    print(f"Gases: {', '.join(gases)}")
    print(f"Voltages: {args.vmin} -> {args.vmax} step {args.vstep}")


if __name__ == "__main__":
    main()