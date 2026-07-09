#!/usr/bin/env python3
# FILE: muon_wire_estimator_core.py

from __future__ import annotations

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
    # Labels / metadata
    tag: str = "run"
    gas_name: str = "air"
    wire_name: str = "25um_carbon_fiber"

    # Geometry
    wire_core_diameter_um: float = 25.0
    coating_thickness_um: float = 0.0
    effective_outer_radius_mm: float = 5.0
    muon_closest_approach_mm: float = 1.0
    muon_path_length_cm: float = 1.0

    # Gas / medium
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


def um_to_m(x_um: float) -> float:
    return x_um * 1.0e-6


def mm_to_m(x_mm: float) -> float:
    return x_mm * 1.0e-3


def cm_to_m(x_cm: float) -> float:
    return x_cm * 1.0e-2


def safe_log_ratio(b: float, a: float) -> float:
    if a <= 0.0:
        raise ValueError("Effective wire radius must be > 0.")
    if b <= a:
        raise ValueError("Effective outer radius must be greater than wire radius.")
    return math.log(b / a)


def effective_wire_diameter_um(p: Params) -> float:
    return p.wire_core_diameter_um + 2.0 * p.coating_thickness_um


def effective_wire_radius_m(p: Params) -> float:
    return 0.5 * um_to_m(effective_wire_diameter_um(p))


def deposited_energy_MeV(p: Params) -> float:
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
    if closest_approach_m <= 0.0:
        raise ValueError("Muon closest approach must be > 0.")
    v = muon_beta * C_M_PER_S
    return E_CHARGE_C * v / (2.0 * closest_approach_m * ln_b_over_a)


def direct_muon_timescale_s(
    muon_beta: float,
    closest_approach_m: float,
) -> float:
    if closest_approach_m <= 0.0:
        raise ValueError("Muon closest approach must be > 0.")
    v = muon_beta * C_M_PER_S
    return closest_approach_m / v


def scope_bandwidth_Hz_from_timescale(timescale_s: float) -> float:
    if timescale_s <= 0.0:
        return math.inf
    return 0.35 / timescale_s


def surface_field_V_per_m(
    delta_v_V: float,
    wire_radius_m: float,
    ln_b_over_a: float,
) -> float:
    if wire_radius_m <= 0.0:
        raise ValueError("Wire radius must be > 0.")
    return delta_v_V / (wire_radius_m * ln_b_over_a)


def summarize(p: Params) -> dict[str, Any]:
    wire_radius_m = effective_wire_radius_m(p)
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
            "Nonzero field requested, but this estimator still only reports created gas charge "
            "and direct muon image-pulse quantities. It does not model drift collection or avalanche gain."
        )

    results: dict[str, Any] = {
        "inputs": asdict(p),
        "geometry": {
            "wire_core_diameter_um": p.wire_core_diameter_um,
            "coating_thickness_um": p.coating_thickness_um,
            "effective_wire_diameter_um": effective_wire_diameter_um(p),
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
                "At 0 V, the only robust fast signal here is the direct muon image pulse; "
                "it is extremely small and extremely fast."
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