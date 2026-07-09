#!/usr/bin/env python3
# FILE: run_voltage_sweeps.py

from __future__ import annotations

import argparse
from dataclasses import replace
from pathlib import Path

from muon_wire_estimator_core import Params, summarize, write_csv, write_json


WIRE_PRESETS = {
    "25um_carbon_fiber": {
        "wire_core_diameter_um": 25.0,
        "coating_thickness_um": 0.0,
    },
    "20um_tungsten_0p3um_gold": {
        "wire_core_diameter_um": 20.0,
        "coating_thickness_um": 0.3,
    },
    "7p7um_carbon_fiber_0p3um_nickel": {
        "wire_core_diameter_um": 7.7,
        "coating_thickness_um": 0.3,
    },
}

GAS_PRESETS = {
    "air": {
        "gas_density_g_per_cm3": 1.20479e-3,
        "w_eV_per_pair": 33.97,
        "muon_mass_stopping_power_MeV_cm2_per_g": 1.72,
        "primary_cluster_density_per_cm": 15.0,
    },
    "75Ar25CO2": {
        "gas_density_g_per_cm3": 1.78e-3,
        "w_eV_per_pair": 27.0,
        "muon_mass_stopping_power_MeV_cm2_per_g": 1.75,
        "primary_cluster_density_per_cm": 25.0,
    },
}


def build_voltage_list(vmin: int, vmax: int, vstep: int) -> list[int]:
    if vstep <= 0:
        raise ValueError("Voltage step must be > 0.")
    if vmax < vmin:
        raise ValueError("Voltage max must be >= voltage min.")
    return list(range(vmin, vmax + 1, vstep))


def make_base_params(args: argparse.Namespace) -> Params:
    return Params(
        tag="baseline",
        gas_name="air",
        wire_name="25um_carbon_fiber",
        wire_core_diameter_um=25.0,
        coating_thickness_um=0.0,
        effective_outer_radius_mm=args.effective_outer_radius_mm,
        muon_closest_approach_mm=args.muon_closest_approach_mm,
        muon_path_length_cm=args.muon_path_length_cm,
        gas_density_g_per_cm3=1.20479e-3,
        w_eV_per_pair=33.97,
        muon_mass_stopping_power_MeV_cm2_per_g=1.72,
        primary_cluster_density_per_cm=15.0,
        wire_voltage_V=0.0,
        outer_reference_voltage_V=args.outer_reference_voltage_V,
        termination_ohm=args.termination_ohm,
        muon_beta=args.muon_beta,
    )


def main() -> None:
    parser = argparse.ArgumentParser(
        description=(
            "Run voltage sweeps for multiple wire types and gases, writing one JSON and one CSV "
            "per voltage under output/<wire>/<gas>/."
        )
    )
    parser.add_argument("--outdir", type=Path, default=Path("sweep_outputs"))
    parser.add_argument("--vmin", type=int, default=0)
    parser.add_argument("--vmax", type=int, default=3000)
    parser.add_argument("--vstep", type=int, default=50)

    parser.add_argument("--effective-outer-radius-mm", type=float, default=5.0)
    parser.add_argument("--muon-closest-approach-mm", type=float, default=1.0)
    parser.add_argument("--muon-path-length-cm", type=float, default=1.0)
    parser.add_argument("--outer-reference-voltage-V", type=float, default=0.0)
    parser.add_argument("--termination-ohm", type=float, default=50.0)
    parser.add_argument("--muon-beta", type=float, default=0.998)

    args = parser.parse_args()

    outdir: Path = args.outdir
    voltages = build_voltage_list(args.vmin, args.vmax, args.vstep)
    base = make_base_params(args)

    total = 0
    for wire_name, wire_cfg in WIRE_PRESETS.items():
        for gas_name, gas_cfg in GAS_PRESETS.items():
            combo_dir = outdir / wire_name / gas_name
            combo_dir.mkdir(parents=True, exist_ok=True)

            for voltage in voltages:
                params = replace(
                    base,
                    tag=f"{wire_name}__{gas_name}__{voltage:04d}V",
                    wire_name=wire_name,
                    gas_name=gas_name,
                    wire_core_diameter_um=wire_cfg["wire_core_diameter_um"],
                    coating_thickness_um=wire_cfg["coating_thickness_um"],
                    gas_density_g_per_cm3=gas_cfg["gas_density_g_per_cm3"],
                    w_eV_per_pair=gas_cfg["w_eV_per_pair"],
                    muon_mass_stopping_power_MeV_cm2_per_g=gas_cfg["muon_mass_stopping_power_MeV_cm2_per_g"],
                    primary_cluster_density_per_cm=gas_cfg["primary_cluster_density_per_cm"],
                    wire_voltage_V=float(voltage),
                )

                results = summarize(params)

                stem = f"voltage_{voltage:04d}V"
                json_path = combo_dir / f"{stem}.json"
                csv_path = combo_dir / f"{stem}.csv"

                write_json(results, json_path)
                write_csv(results, csv_path)
                total += 1

    print(f"Wrote {total} runs under: {outdir}")


if __name__ == "__main__":
    main()