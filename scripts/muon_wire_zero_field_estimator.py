#!/usr/bin/env python3
# FILE: muon_wire_zero_field_estimator.py

from __future__ import annotations

import argparse
import csv
import json
import math
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Any


E_CHARGE_C = 1.602176634e-19
C_M_PER_S = 299_792_458.0


@dataclass
class Params:
    # Geometry
    wire_diameter_um: float = 25.0
    effective_outer_radius_mm: float = 5.0
    muon_closest_approach_mm: float = 1.0
    muon_path_length_cm: float = 1.0

    # Gas / medium
    gas_name: str = "air"
    gas_density_g_per_cm3: float = 1.20479e-3
    w_eV_per_pair: float = 33.97
    muon_mass_stopping_power_MeV_cm2_per_g: float = 1.72
    primary_cluster_density_per_cm: float = 15.0

    # Electrical
    wire_voltage_V: float = 0.0
    outer_reference_voltage_V: float = 0.0
    termination_ohm: float = 50.0

    # Muon
    muon_beta: float = 0.998

    # Metadata
    tag: str = "air_0V_25um_cf_nonoptimistic"


def um_to_m(x_um: float) -> float:
    return x_um * 1.0e-6


def mm_to_m(x_mm: float) -> float:
    return x_mm * 1.0e-3


def cm_to_m(x_cm: float) -> float:
    return x_cm * 1.0e-2


def safe_log_ratio(b: float, a: float) -> float:
    if a <= 0.0:
        raise ValueError("Wire radius must be > 0.")
    if b <= a:
        raise ValueError("Effective outer radius must be greater than wire radius.")
    return math.log(b / a)


def deposited_energy_MeV(p: Params) -> float:
    # DeltaE = (dE/dx)_mass * rho * L
    return (
        p.muon_mass_stopping_power_MeV_cm2_per_g
        * p.gas_density_g_per_cm3
        * p.muon_path_length_cm
    )


def ion_pairs_created(p: Params) -> float:
    if p.gas_density_g_per_cm3 <= 0.0 or p.muon_path_length_cm <= 0.0:
        return 0.0
    return deposited_energy_MeV(p) * 1.0e6 / p.w_eV_per_pair


def created_charge_C(n_pairs: float) -> float:
    return n_pairs * E_CHARGE_C


def direct_muon_peak_current_A(
    muon_beta: float,
    closest_approach_m: float,
    ln_b_over_a: float,
) -> float:
    # |Imax| = e v / (2 d ln(b/a))
    if closest_approach_m <= 0.0:
        raise ValueError("Muon closest approach must be > 0.")
    v = muon_beta * C_M_PER_S
    return E_CHARGE_C * v / (2.0 * closest_approach_m * ln_b_over_a)


def direct_muon_timescale_s(
    muon_beta: float,
    closest_approach_m: float,
) -> float:
    # tau ~ d / v
    if closest_approach_m <= 0.0:
        raise ValueError("Muon closest approach must be > 0.")
    v = muon_beta * C_M_PER_S
    return closest_approach_m / v


def scope_bandwidth_Hz_from_timescale(timescale_s: float) -> float:
    # BW ~ 0.35 / tr
    if timescale_s <= 0.0:
        return math.inf
    return 0.35 / timescale_s


def surface_field_V_per_m(
    delta_v_V: float,
    wire_radius_m: float,
    ln_b_over_a: float,
) -> float:
    # E(a) = DeltaV / [a ln(b/a)]
    if wire_radius_m <= 0.0:
        raise ValueError("Wire radius must be > 0.")
    return delta_v_V / (wire_radius_m * ln_b_over_a)


def summarize(p: Params) -> dict[str, Any]:
    wire_radius_m = 0.5 * um_to_m(p.wire_diameter_um)
    outer_radius_m = mm_to_m(p.effective_outer_radius_mm)
    closest_approach_m = mm_to_m(p.muon_closest_approach_mm)
    muon_path_length_m = cm_to_m(p.muon_path_length_cm)

    ln_b_over_a = safe_log_ratio(outer_radius_m, wire_radius_m)
    delta_v_V = p.wire_voltage_V - p.outer_reference_voltage_V

    de_MeV = deposited_energy_MeV(p)
    n_pairs = ion_pairs_created(p)
    q_created_C = created_charge_C(n_pairs)
    n_clusters = p.primary_cluster_density_per_cm * max(p.muon_path_length_cm, 0.0)

    e_surface_V_per_m = surface_field_V_per_m(delta_v_V, wire_radius_m, ln_b_over_a)

    i_direct_A = direct_muon_peak_current_A(
        muon_beta=p.muon_beta,
        closest_approach_m=closest_approach_m,
        ln_b_over_a=ln_b_over_a,
    )
    tau_direct_s = direct_muon_timescale_s(
        muon_beta=p.muon_beta,
        closest_approach_m=closest_approach_m,
    )
    v_direct_V = i_direct_A * p.termination_ohm
    bw_direct_Hz = scope_bandwidth_Hz_from_timescale(tau_direct_s)

    # For the strict 0-field case:
    # charges may be created in gas, but there is no coherent drift collection.
    # We therefore treat the ordinary collected gas pulse as effectively zero.
    if abs(delta_v_V) == 0.0:
        collected_gas_charge_C = 0.0
        collected_gas_voltage_V = 0.0
        ordinary_gas_signal_note = (
            "Zero field: ionization is created in gas, but no coherent drift/collection "
            "pulse is expected; ordinary collected gas signal treated as effectively zero."
        )
    else:
        collected_gas_charge_C = None
        collected_gas_voltage_V = None
        ordinary_gas_signal_note = (
            "Nonzero field requested, but this script is a zero/near-zero-field hand estimator "
            "and does not model drift collection or avalanche gain."
        )

    results: dict[str, Any] = {
        "inputs": asdict(p),
        "geometry": {
            "wire_radius_m": wire_radius_m,
            "wire_radius_um": wire_radius_m * 1.0e6,
            "effective_outer_radius_m": outer_radius_m,
            "effective_outer_radius_mm": outer_radius_m * 1.0e3,
            "muon_closest_approach_m": closest_approach_m,
            "muon_closest_approach_mm": closest_approach_m * 1.0e3,
            "muon_path_length_m": muon_path_length_m,
            "muon_path_length_cm": p.muon_path_length_cm,
            "ln_b_over_a": ln_b_over_a,
        },
        "electrostatics": {
            "wire_voltage_V": p.wire_voltage_V,
            "outer_reference_voltage_V": p.outer_reference_voltage_V,
            "delta_v_V": delta_v_V,
            "wire_surface_field_V_per_m": e_surface_V_per_m,
            "wire_surface_field_kV_per_cm": e_surface_V_per_m / 1.0e5,
        },
        "muon_ionization": {
            "deposited_energy_MeV": de_MeV,
            "primary_clusters_mean": n_clusters,
            "ion_pairs_created_mean": n_pairs,
            "electrons_created_mean": n_pairs,
            "created_charge_C": q_created_C,
            "created_charge_fC": q_created_C * 1.0e15,
        },
        "direct_muon_image_pulse": {
            "peak_current_A": i_direct_A,
            "peak_current_nA": i_direct_A * 1.0e9,
            "timescale_s": tau_direct_s,
            "timescale_ps": tau_direct_s * 1.0e12,
            "peak_voltage_into_termination_V": v_direct_V,
            "peak_voltage_into_termination_uV": v_direct_V * 1.0e6,
            "minimum_scope_bandwidth_Hz": bw_direct_Hz,
            "minimum_scope_bandwidth_GHz": bw_direct_Hz / 1.0e9,
        },
        "ordinary_gas_signal_interpretation": {
            "collected_gas_charge_C": collected_gas_charge_C,
            "collected_gas_charge_fC": None if collected_gas_charge_C is None else collected_gas_charge_C * 1.0e15,
            "rough_voltage_into_termination_V": collected_gas_voltage_V,
            "rough_voltage_into_termination_uV": None if collected_gas_voltage_V is None else collected_gas_voltage_V * 1.0e6,
            "note": ordinary_gas_signal_note,
        },
        "practical_interpretation": {
            "single_muon_normal_scope_visible": False if abs(delta_v_V) == 0.0 else None,
            "reason": (
                "At 0 V in air, the only robust fast signal is the direct muon image pulse; "
                "it is both extremely small and extremely fast."
            ),
        },
    }
    return results


def flatten_for_csv(d: dict[str, Any], prefix: str = "") -> dict[str, Any]:
    flat: dict[str, Any] = {}
    for key, value in d.items():
        new_key = f"{prefix}.{key}" if prefix else key
        if isinstance(value, dict):
            flat.update(flatten_for_csv(value, new_key))
        else:
            flat[new_key] = value
    return flat


def print_terminal_summary(results: dict[str, Any]) -> None:
    inputs = results["inputs"]
    geom = results["geometry"]
    field = results["electrostatics"]
    ion = results["muon_ionization"]
    direct = results["direct_muon_image_pulse"]
    gas_sig = results["ordinary_gas_signal_interpretation"]
    interp = results["practical_interpretation"]

    print("=" * 72)
    print("MUON / SINGLE-WIRE HAND ESTIMATOR")
    print("=" * 72)
    print(f"tag: {inputs['tag']}")
    print()
    print("Inputs")
    print(f"  gas: {inputs['gas_name']}")
    print(f"  wire diameter: {inputs['wire_diameter_um']:.6g} um")
    print(f"  effective outer radius: {inputs['effective_outer_radius_mm']:.6g} mm")
    print(f"  muon closest approach: {inputs['muon_closest_approach_mm']:.6g} mm")
    print(f"  muon path length: {inputs['muon_path_length_cm']:.6g} cm")
    print(f"  wire voltage: {inputs['wire_voltage_V']:.6g} V")
    print(f"  outer reference voltage: {inputs['outer_reference_voltage_V']:.6g} V")
    print(f"  gas density: {inputs['gas_density_g_per_cm3']:.8g} g/cm^3")
    print(f"  W-value: {inputs['w_eV_per_pair']:.6g} eV/pair")
    print(f"  muon mass stopping power: {inputs['muon_mass_stopping_power_MeV_cm2_per_g']:.6g} MeV cm^2/g")
    print(f"  termination: {inputs['termination_ohm']:.6g} ohm")
    print()

    print("Geometry / electrostatics")
    print(f"  wire radius: {geom['wire_radius_um']:.6g} um")
    print(f"  ln(b/a): {geom['ln_b_over_a']:.6g}")
    print(f"  delta V: {field['delta_v_V']:.6g} V")
    print(f"  wire surface field: {field['wire_surface_field_V_per_m']:.6g} V/m")
    print(f"  wire surface field: {field['wire_surface_field_kV_per_cm']:.6g} kV/cm")
    print()

    print("Muon ionization in gas")
    print(f"  deposited energy: {ion['deposited_energy_MeV']:.6g} MeV")
    print(f"  primary clusters (mean): {ion['primary_clusters_mean']:.6g}")
    print(f"  ion pairs created (mean): {ion['ion_pairs_created_mean']:.6g}")
    print(f"  electrons created (mean): {ion['electrons_created_mean']:.6g}")
    print(f"  created charge: {ion['created_charge_C']:.6g} C")
    print(f"  created charge: {ion['created_charge_fC']:.6g} fC")
    print()

    print("Direct muon image pulse")
    print(f"  peak current: {direct['peak_current_A']:.6g} A")
    print(f"  peak current: {direct['peak_current_nA']:.6g} nA")
    print(f"  timescale: {direct['timescale_s']:.6g} s")
    print(f"  timescale: {direct['timescale_ps']:.6g} ps")
    print(f"  peak voltage into termination: {direct['peak_voltage_into_termination_V']:.6g} V")
    print(f"  peak voltage into termination: {direct['peak_voltage_into_termination_uV']:.6g} uV")
    print(f"  minimum scope bandwidth: {direct['minimum_scope_bandwidth_Hz']:.6g} Hz")
    print(f"  minimum scope bandwidth: {direct['minimum_scope_bandwidth_GHz']:.6g} GHz")
    print()

    print("Ordinary gas signal interpretation")
    print(f"  note: {gas_sig['note']}")
    if gas_sig["collected_gas_charge_C"] is not None:
        print(f"  collected gas charge: {gas_sig['collected_gas_charge_C']:.6g} C")
    if gas_sig["rough_voltage_into_termination_V"] is not None:
        print(f"  rough gas-signal voltage: {gas_sig['rough_voltage_into_termination_V']:.6g} V")
    print()

    print("Practical interpretation")
    print(f"  normal scope visible: {interp['single_muon_normal_scope_visible']}")
    print(f"  reason: {interp['reason']}")
    print("=" * 72)


def write_json(results: dict[str, Any], path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8") as f:
        json.dump(results, f, indent=2)


def write_csv(results: dict[str, Any], path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    flat = flatten_for_csv(results)
    with path.open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=list(flat.keys()))
        writer.writeheader()
        writer.writerow(flat)


def build_arg_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(
        description=(
            "Hand estimator for a single cosmic muon passing near a single wire. "
            "Designed primarily for 0 V / air-style runs."
        )
    )

    p.add_argument("--tag", type=str, default="air_0V_25um_cf_nonoptimistic")
    p.add_argument("--gas-name", type=str, default="air")

    p.add_argument("--wire-diameter-um", type=float, default=25.0)
    p.add_argument("--effective-outer-radius-mm", type=float, default=5.0)
    p.add_argument("--muon-closest-approach-mm", type=float, default=1.0)
    p.add_argument("--muon-path-length-cm", type=float, default=1.0)

    p.add_argument("--wire-voltage-V", type=float, default=0.0)
    p.add_argument("--outer-reference-voltage-V", type=float, default=0.0)
    p.add_argument("--termination-ohm", type=float, default=50.0)

    p.add_argument("--gas-density-g-per-cm3", type=float, default=1.20479e-3)
    p.add_argument("--w-eV-per-pair", type=float, default=33.97)
    p.add_argument("--muon-mass-stopping-power-MeV-cm2-per-g", type=float, default=1.72)
    p.add_argument("--primary-cluster-density-per-cm", type=float, default=15.0)
    p.add_argument("--muon-beta", type=float, default=0.998)

    p.add_argument("--json-out", type=Path, default=Path("outputs/muon_wire_estimate.json"))
    p.add_argument("--csv-out", type=Path, default=Path("outputs/muon_wire_estimate.csv"))

    return p


def params_from_args(args: argparse.Namespace) -> Params:
    return Params(
        wire_diameter_um=args.wire_diameter_um,
        effective_outer_radius_mm=args.effective_outer_radius_mm,
        muon_closest_approach_mm=args.muon_closest_approach_mm,
        muon_path_length_cm=args.muon_path_length_cm,
        gas_name=args.gas_name,
        gas_density_g_per_cm3=args.gas_density_g_per_cm3,
        w_eV_per_pair=args.w_eV_per_pair,
        muon_mass_stopping_power_MeV_cm2_per_g=args.muon_mass_stopping_power_MeV_cm2_per_g,
        primary_cluster_density_per_cm=args.primary_cluster_density_per_cm,
        wire_voltage_V=args.wire_voltage_V,
        outer_reference_voltage_V=args.outer_reference_voltage_V,
        termination_ohm=args.termination_ohm,
        muon_beta=args.muon_beta,
        tag=args.tag,
    )


def main() -> None:
    parser = build_arg_parser()
    args = parser.parse_args()
    params = params_from_args(args)
    results = summarize(params)

    print_terminal_summary(results)
    write_json(results, args.json_out)
    write_csv(results, args.csv_out)

    print()
    print(f"Wrote JSON: {args.json_out}")
    print(f"Wrote CSV:  {args.csv_out}")


if __name__ == "__main__":
    main()