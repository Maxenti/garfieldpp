# FILE: src/post_wire_models.py

from __future__ import annotations

import csv
import json
import math
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Dict, Iterable, List, Optional, Sequence, Tuple

import numpy as np


WIRE_PROXY_LIBRARY: Dict[str, Dict[str, Any]] = {
    "conventional_bare_cf": {
        "description": (
            "Conventional bare carbon-fiber proxy. Use this as the default for an "
            "uncoated, non-metalized CF sense wire when you do not have a direct 4-wire measurement."
        ),
        "r_per_m_default_ohm": 28000.0,
        "r_per_m_bounds_ohm": [19000.0, 37000.0],
    },
    "galvorn_like": {
        "description": (
            "Low-resistance CNT-fiber proxy similar to published DexMat Galvorn numbers. "
            "This is a lower-loss bound, not a good default for ordinary bare CF."
        ),
        "r_per_m_default_ohm": 200.0,
        "r_per_m_bounds_ohm": [200.0, 200.0],
    },
}

HOTSPOT_SCENARIOS: Dict[str, Dict[str, Any]] = {
    "optimistic": {
        "beta_hotspot": 1.10,
        "description": "Mild field enhancement from imperfect bare CF surface.",
    },
    "moderate": {
        "beta_hotspot": 1.25,
        "description": "Moderate field enhancement from bare CF roughness / local defects.",
    },
    "pessimistic": {
        "beta_hotspot": 1.40,
        "description": "Strong field enhancement from roughness / local hotspots.",
    },
}


TIME_COLUMN_CANDIDATES: Tuple[str, ...] = (
    "time_s",
    "time_ns",
    "t_s",
    "t_ns",
    "time",
    "t",
)

SIGNAL_COLUMN_CANDIDATES: Tuple[str, ...] = (
    "current_A",
    "induced_current_A",
    "signal_current_A",
    "i_A",
    "current",
    "scope_voltage_V",
    "voltage_V",
    "signal_voltage_V",
    "v_V",
    "voltage",
)


@dataclass(frozen=True)
class Waveform:
    time_s: np.ndarray
    signal: np.ndarray
    signal_kind: str
    time_column_used: str
    signal_column_used: str


@dataclass(frozen=True)
class FrontEndConfig:
    load_resistance_ohm: float
    input_capacitance_f: float
    far_end_resistance_ohm: Optional[float]
    nominal_output_impedance_ohm: float


@dataclass(frozen=True)
class RCLineConfig:
    wire_length_m: float
    injection_position_m: float
    n_segments: int
    r_per_m_ohm: float
    c_per_m_f: float
    front_end: FrontEndConfig


@dataclass(frozen=True)
class VisibilityConfig:
    noise_rms_v: float
    min_peak_v: float
    min_snr: float


@dataclass(frozen=True)
class HotspotConfig:
    enabled: bool
    scenario: str
    beta_hotspot: float
    ideal_safe_voltage_v: Optional[float]
    ideal_surface_field_ceiling_kv_per_cm: Optional[float]
    wire_diameter_um: Optional[float]
    effective_cathode_radius_mm: Optional[float]
    report_surface_fields_for_voltages_v: Tuple[float, ...]


def _require(mapping: Dict[str, Any], key: str) -> Any:
    if key not in mapping:
        raise KeyError(f"Missing required key: {key}")
    return mapping[key]


def _as_float(value: Any, name: str) -> float:
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise TypeError(f"{name} must be a number.")
    return float(value)


def _as_int(value: Any, name: str) -> int:
    if isinstance(value, bool) or not isinstance(value, int):
        raise TypeError(f"{name} must be an integer.")
    return int(value)


def _as_str(value: Any, name: str) -> str:
    if not isinstance(value, str) or not value:
        raise TypeError(f"{name} must be a non-empty string.")
    return value


def _as_optional_float(value: Any, name: str) -> Optional[float]:
    if value is None:
        return None
    return _as_float(value, name)


def _as_optional_tuple_of_floats(value: Any, name: str) -> Tuple[float, ...]:
    if value is None:
        return tuple()
    if not isinstance(value, list):
        raise TypeError(f"{name} must be an array of numbers or null.")
    return tuple(_as_float(v, f"{name}[]") for v in value)


def _closest_candidate(candidates: Sequence[str], fieldnames: Sequence[str]) -> Optional[str]:
    lowered = {name.lower(): name for name in fieldnames}
    for candidate in candidates:
        if candidate.lower() in lowered:
            return lowered[candidate.lower()]
    return None


def _infer_time_scale_to_seconds(time_values: np.ndarray, explicit_time_unit: Optional[str]) -> float:
    if explicit_time_unit is not None:
        unit = explicit_time_unit.strip().lower()
        if unit == "s":
            return 1.0
        if unit == "ns":
            return 1.0e-9
        raise ValueError("time_unit must be 's' or 'ns'.")

    # Heuristic only when no explicit time unit is given.
    max_abs = float(np.max(np.abs(time_values))) if len(time_values) else 0.0
    if max_abs > 1.0e-3:
        # For Garfield-style waveforms, ns-scale values are common.
        return 1.0e-9
    return 1.0


def _infer_signal_kind(column_name: str, explicit_kind: Optional[str]) -> str:
    if explicit_kind is not None:
        kind = explicit_kind.strip()
        if kind not in {"current_A", "voltage_V"}:
            raise ValueError("signal_kind must be 'current_A' or 'voltage_V'.")
        return kind

    name = column_name.lower()
    if "current" in name or name.startswith("i_"):
        return "current_A"
    return "voltage_V"


def load_waveform_csv(
    csv_path: Path,
    time_column: Optional[str] = None,
    signal_column: Optional[str] = None,
    time_unit: Optional[str] = None,
    signal_kind: Optional[str] = None,
) -> Waveform:
    with csv_path.open("r", encoding="utf-8", newline="") as handle:
        reader = csv.DictReader(handle)
        if reader.fieldnames is None:
            raise ValueError(f"{csv_path} has no CSV header row.")

        time_name = time_column or _closest_candidate(TIME_COLUMN_CANDIDATES, reader.fieldnames)
        signal_name = signal_column or _closest_candidate(SIGNAL_COLUMN_CANDIDATES, reader.fieldnames)

        if time_name is None:
            raise ValueError(
                f"Could not identify a time column in {csv_path}. "
                "Set input.time_column explicitly."
            )
        if signal_name is None:
            raise ValueError(
                f"Could not identify a signal column in {csv_path}. "
                "Set input.signal_column explicitly."
            )

        time_values: List[float] = []
        signal_values: List[float] = []
        for row in reader:
            if row[time_name] is None or row[signal_name] is None:
                continue
            time_values.append(float(row[time_name]))
            signal_values.append(float(row[signal_name]))

    if len(time_values) < 2:
        raise ValueError(f"{csv_path} must contain at least two waveform samples.")

    time_array = np.asarray(time_values, dtype=float)
    signal_array = np.asarray(signal_values, dtype=float)
    scale = _infer_time_scale_to_seconds(time_array, explicit_time_unit=time_unit)
    time_s = time_array * scale

    order = np.argsort(time_s)
    time_s = time_s[order]
    signal_array = signal_array[order]

    if np.any(np.diff(time_s) <= 0.0):
        raise ValueError("Waveform time values must be strictly increasing after sorting.")

    kind = _infer_signal_kind(signal_name, explicit_kind=signal_kind)

    return Waveform(
        time_s=time_s,
        signal=signal_array,
        signal_kind=kind,
        time_column_used=time_name,
        signal_column_used=signal_name,
    )


def build_front_end_config(payload: Dict[str, Any]) -> FrontEndConfig:
    return FrontEndConfig(
        load_resistance_ohm=_as_float(
            _require(payload, "load_resistance_ohm"),
            "wire_model.front_end.load_resistance_ohm",
        ),
        input_capacitance_f=_as_float(
            payload.get("input_capacitance_f", 0.0),
            "wire_model.front_end.input_capacitance_f",
        ),
        far_end_resistance_ohm=_as_optional_float(
            payload.get("far_end_resistance_ohm"),
            "wire_model.front_end.far_end_resistance_ohm",
        ),
        nominal_output_impedance_ohm=_as_float(
            payload.get("nominal_output_impedance_ohm", 50.0),
            "wire_model.front_end.nominal_output_impedance_ohm",
        ),
    )


def build_rc_line_config(payload: Dict[str, Any]) -> RCLineConfig:
    preset_name = payload.get("proxy_mode")
    r_per_m_ohm = payload.get("r_per_m_ohm")

    if r_per_m_ohm is None:
        if preset_name is None:
            raise ValueError(
                "wire_model.r_per_m_ohm is required unless wire_model.proxy_mode is set."
            )
        if preset_name not in WIRE_PROXY_LIBRARY:
            raise ValueError(
                f"Unknown wire_model.proxy_mode '{preset_name}'. "
                f"Known presets: {sorted(WIRE_PROXY_LIBRARY)}"
            )
        r_per_m_ohm = WIRE_PROXY_LIBRARY[preset_name]["r_per_m_default_ohm"]

    front_end = build_front_end_config(_require(payload, "front_end"))

    return RCLineConfig(
        wire_length_m=_as_float(_require(payload, "wire_length_m"), "wire_model.wire_length_m"),
        injection_position_m=_as_float(
            _require(payload, "injection_position_m"),
            "wire_model.injection_position_m",
        ),
        n_segments=_as_int(payload.get("n_segments", 40), "wire_model.n_segments"),
        r_per_m_ohm=_as_float(r_per_m_ohm, "wire_model.r_per_m_ohm"),
        c_per_m_f=_as_float(_require(payload, "c_per_m_f"), "wire_model.c_per_m_f"),
        front_end=front_end,
    )


def build_visibility_config(payload: Dict[str, Any]) -> VisibilityConfig:
    return VisibilityConfig(
        noise_rms_v=_as_float(payload.get("noise_rms_v", 0.0), "visibility.noise_rms_v"),
        min_peak_v=_as_float(payload.get("min_peak_v", 0.0), "visibility.min_peak_v"),
        min_snr=_as_float(payload.get("min_snr", 0.0), "visibility.min_snr"),
    )


def build_hotspot_config(payload: Dict[str, Any]) -> HotspotConfig:
    enabled = bool(payload.get("enabled", False))
    scenario = str(payload.get("scenario", "moderate"))
    beta_hotspot = payload.get("beta_hotspot")

    if beta_hotspot is None:
        if scenario not in HOTSPOT_SCENARIOS:
            raise ValueError(
                f"Unknown hotspot_derating.scenario '{scenario}'. "
                f"Known scenarios: {sorted(HOTSPOT_SCENARIOS)}"
            )
        beta_hotspot = HOTSPOT_SCENARIOS[scenario]["beta_hotspot"]

    return HotspotConfig(
        enabled=enabled,
        scenario=scenario,
        beta_hotspot=_as_float(beta_hotspot, "hotspot_derating.beta_hotspot"),
        ideal_safe_voltage_v=_as_optional_float(
            payload.get("ideal_safe_voltage_v"),
            "hotspot_derating.ideal_safe_voltage_v",
        ),
        ideal_surface_field_ceiling_kv_per_cm=_as_optional_float(
            payload.get("ideal_surface_field_ceiling_kv_per_cm"),
            "hotspot_derating.ideal_surface_field_ceiling_kv_per_cm",
        ),
        wire_diameter_um=_as_optional_float(
            payload.get("wire_diameter_um"),
            "hotspot_derating.wire_diameter_um",
        ),
        effective_cathode_radius_mm=_as_optional_float(
            payload.get("effective_cathode_radius_mm"),
            "hotspot_derating.effective_cathode_radius_mm",
        ),
        report_surface_fields_for_voltages_v=_as_optional_tuple_of_floats(
            payload.get("report_surface_fields_for_voltages_v"),
            "hotspot_derating.report_surface_fields_for_voltages_v",
        ),
    )


def load_post_model_config(config_path: Path) -> Dict[str, Any]:
    with config_path.open("r", encoding="utf-8") as handle:
        payload = json.load(handle)
    if not isinstance(payload, dict):
        raise TypeError("Top-level config must be a JSON object.")
    return payload


def _build_rc_matrices(rc: RCLineConfig) -> Tuple[np.ndarray, np.ndarray]:
    if rc.wire_length_m <= 0.0:
        raise ValueError("wire_length_m must be positive.")
    if not (0.0 <= rc.injection_position_m <= rc.wire_length_m):
        raise ValueError("injection_position_m must lie within [0, wire_length_m].")
    if rc.n_segments < 1:
        raise ValueError("n_segments must be >= 1.")
    if rc.r_per_m_ohm <= 0.0:
        raise ValueError("r_per_m_ohm must be positive.")
    if rc.c_per_m_f < 0.0:
        raise ValueError("c_per_m_f must be >= 0.")
    if rc.front_end.load_resistance_ohm <= 0.0:
        raise ValueError("front_end.load_resistance_ohm must be positive.")
    if rc.front_end.nominal_output_impedance_ohm <= 0.0:
        raise ValueError("front_end.nominal_output_impedance_ohm must be positive.")

    n_nodes = rc.n_segments + 1
    dx = rc.wire_length_m / float(rc.n_segments)
    r_seg = rc.r_per_m_ohm * dx
    if r_seg <= 0.0:
        raise ValueError("Segment resistance must be positive.")
    g_seg = 1.0 / r_seg

    c_seg_total = rc.c_per_m_f * dx
    c_diag = np.full(n_nodes, c_seg_total, dtype=float)
    c_diag[0] = 0.5 * c_seg_total
    c_diag[-1] = 0.5 * c_seg_total
    c_diag[0] += rc.front_end.input_capacitance_f

    c_matrix = np.diag(c_diag)

    g_matrix = np.zeros((n_nodes, n_nodes), dtype=float)

    for i in range(rc.n_segments):
        g_matrix[i, i] += g_seg
        g_matrix[i + 1, i + 1] += g_seg
        g_matrix[i, i + 1] -= g_seg
        g_matrix[i + 1, i] -= g_seg

    # Readout load to ground at node 0.
    g_matrix[0, 0] += 1.0 / rc.front_end.load_resistance_ohm

    # Optional far-end termination to ground.
    if rc.front_end.far_end_resistance_ohm is not None:
        if rc.front_end.far_end_resistance_ohm <= 0.0:
            raise ValueError("far_end_resistance_ohm must be positive when provided.")
        g_matrix[-1, -1] += 1.0 / rc.front_end.far_end_resistance_ohm

    return c_matrix, g_matrix


def _signal_to_injected_current(
    waveform: Waveform,
    nominal_output_impedance_ohm: float,
) -> np.ndarray:
    if waveform.signal_kind == "current_A":
        return waveform.signal.copy()

    # Approximation: treat the input perfect-wire voltage waveform as originating from
    # a Norton-equivalent current source through a nominal output impedance.
    return waveform.signal / nominal_output_impedance_ohm


def apply_rc_line_post_model(
    waveform: Waveform,
    rc: RCLineConfig,
) -> Dict[str, Any]:
    c_matrix, g_matrix = _build_rc_matrices(rc)
    n_nodes = rc.n_segments + 1
    times = waveform.time_s
    dt_values = np.diff(times)
    if np.any(dt_values <= 0.0):
        raise ValueError("Waveform times must be strictly increasing.")

    injected_current = _signal_to_injected_current(
        waveform=waveform,
        nominal_output_impedance_ohm=rc.front_end.nominal_output_impedance_ohm,
    )

    dx = rc.wire_length_m / float(rc.n_segments)
    injection_index = int(round(rc.injection_position_m / dx))
    injection_index = max(0, min(rc.n_segments, injection_index))

    voltages = np.zeros((len(times), n_nodes), dtype=float)
    v_prev = np.zeros(n_nodes, dtype=float)

    unit_injection = np.zeros(n_nodes, dtype=float)
    unit_injection[injection_index] = 1.0

    for i, dt in enumerate(dt_values, start=1):
        a_matrix = (c_matrix / dt) + g_matrix
        rhs = (c_matrix @ (v_prev / dt)) + (unit_injection * injected_current[i])
        v_now = np.linalg.solve(a_matrix, rhs)
        voltages[i] = v_now
        v_prev = v_now

    readout_voltage = voltages[:, 0]
    injection_voltage = voltages[:, injection_index]

    return {
        "time_s": times,
        "time_ns": times * 1.0e9,
        "injected_current_A": injected_current,
        "corrected_readout_voltage_V": readout_voltage,
        "corrected_injection_node_voltage_V": injection_voltage,
        "injection_index": injection_index,
        "segment_length_m": dx,
    }


def compute_peak_voltage(signal_v: np.ndarray) -> float:
    if len(signal_v) == 0:
        return 0.0
    return float(np.max(np.abs(signal_v)))


def compute_integral(signal: np.ndarray, time_s: np.ndarray) -> float:
    if len(signal) < 2:
        return 0.0
    return float(np.trapz(signal, time_s))


def compute_snr(peak_v: float, noise_rms_v: float) -> Optional[float]:
    if noise_rms_v <= 0.0:
        return None
    return float(peak_v / noise_rms_v)


def evaluate_visibility(
    raw_peak_v: float,
    corrected_peak_v: float,
    visibility: VisibilityConfig,
) -> Dict[str, Any]:
    raw_snr = compute_snr(raw_peak_v, visibility.noise_rms_v)
    corrected_snr = compute_snr(corrected_peak_v, visibility.noise_rms_v)

    raw_visible = (
        (raw_peak_v >= visibility.min_peak_v)
        and (raw_snr is None or raw_snr >= visibility.min_snr)
    )
    corrected_visible = (
        (corrected_peak_v >= visibility.min_peak_v)
        and (corrected_snr is None or corrected_snr >= visibility.min_snr)
    )

    return {
        "noise_rms_v": visibility.noise_rms_v,
        "min_peak_v": visibility.min_peak_v,
        "min_snr": visibility.min_snr,
        "raw_peak_v": raw_peak_v,
        "raw_snr": raw_snr,
        "raw_visible": raw_visible,
        "corrected_peak_v": corrected_peak_v,
        "corrected_snr": corrected_snr,
        "corrected_visible": corrected_visible,
    }


def surface_field_kv_per_cm(
    voltage_v: float,
    wire_diameter_um: float,
    effective_cathode_radius_mm: float,
) -> float:
    if wire_diameter_um <= 0.0:
        raise ValueError("wire_diameter_um must be positive.")
    if effective_cathode_radius_mm <= 0.0:
        raise ValueError("effective_cathode_radius_mm must be positive.")

    a_cm = 0.5 * wire_diameter_um * 1.0e-4
    b_cm = effective_cathode_radius_mm * 0.1
    if b_cm <= a_cm:
        raise ValueError("effective_cathode_radius_mm must exceed wire radius.")
    field_v_per_cm = voltage_v / (a_cm * math.log(b_cm / a_cm))
    return field_v_per_cm / 1000.0


def ideal_safe_voltage_from_surface_field_limit(
    surface_field_ceiling_kv_per_cm: float,
    wire_diameter_um: float,
    effective_cathode_radius_mm: float,
) -> float:
    if surface_field_ceiling_kv_per_cm <= 0.0:
        raise ValueError("ideal_surface_field_ceiling_kv_per_cm must be positive.")

    a_cm = 0.5 * wire_diameter_um * 1.0e-4
    b_cm = effective_cathode_radius_mm * 0.1
    if b_cm <= a_cm:
        raise ValueError("effective_cathode_radius_mm must exceed wire radius.")
    return (
        surface_field_ceiling_kv_per_cm
        * 1000.0
        * a_cm
        * math.log(b_cm / a_cm)
    )


def apply_hotspot_derating(hotspot: HotspotConfig) -> Dict[str, Any]:
    if not hotspot.enabled:
        return {
            "enabled": False,
            "scenario": hotspot.scenario,
            "beta_hotspot": hotspot.beta_hotspot,
        }

    ideal_safe_voltage_v = hotspot.ideal_safe_voltage_v

    if ideal_safe_voltage_v is None:
        if (
            hotspot.ideal_surface_field_ceiling_kv_per_cm is None
            or hotspot.wire_diameter_um is None
            or hotspot.effective_cathode_radius_mm is None
        ):
            raise ValueError(
                "hotspot_derating requires either ideal_safe_voltage_v or the full "
                "(ideal_surface_field_ceiling_kv_per_cm, wire_diameter_um, "
                "effective_cathode_radius_mm) triple."
            )
        ideal_safe_voltage_v = ideal_safe_voltage_from_surface_field_limit(
            surface_field_ceiling_kv_per_cm=hotspot.ideal_surface_field_ceiling_kv_per_cm,
            wire_diameter_um=hotspot.wire_diameter_um,
            effective_cathode_radius_mm=hotspot.effective_cathode_radius_mm,
        )

    derated_safe_voltage_v = ideal_safe_voltage_v / hotspot.beta_hotspot

    result: Dict[str, Any] = {
        "enabled": True,
        "scenario": hotspot.scenario,
        "beta_hotspot": hotspot.beta_hotspot,
        "ideal_safe_voltage_v": ideal_safe_voltage_v,
        "derated_safe_voltage_v": derated_safe_voltage_v,
        "safe_voltage_scale_factor": 1.0 / hotspot.beta_hotspot,
    }

    if (
        hotspot.wire_diameter_um is not None
        and hotspot.effective_cathode_radius_mm is not None
        and hotspot.report_surface_fields_for_voltages_v
    ):
        samples: List[Dict[str, float]] = []
        for voltage_v in hotspot.report_surface_fields_for_voltages_v:
            ideal_field = surface_field_kv_per_cm(
                voltage_v=voltage_v,
                wire_diameter_um=hotspot.wire_diameter_um,
                effective_cathode_radius_mm=hotspot.effective_cathode_radius_mm,
            )
            samples.append(
                {
                    "voltage_v": float(voltage_v),
                    "ideal_surface_field_kv_per_cm": ideal_field,
                    "hotspot_local_field_kv_per_cm": hotspot.beta_hotspot * ideal_field,
                }
            )
        result["surface_field_samples"] = samples

    return result


def summarise_rc_result(
    waveform: Waveform,
    rc_result: Dict[str, Any],
    visibility: VisibilityConfig,
) -> Dict[str, Any]:
    if waveform.signal_kind == "voltage_V":
        raw_voltage = waveform.signal
    else:
        raw_voltage = waveform.signal * 0.0

    corrected_voltage = np.asarray(rc_result["corrected_readout_voltage_V"], dtype=float)

    raw_peak_v = compute_peak_voltage(raw_voltage)
    corrected_peak_v = compute_peak_voltage(corrected_voltage)

    raw_area = compute_integral(raw_voltage, waveform.time_s)
    corrected_area = compute_integral(corrected_voltage, waveform.time_s)

    attenuation_ratio = None
    if abs(raw_peak_v) > 0.0:
        attenuation_ratio = corrected_peak_v / raw_peak_v

    return {
        "waveform_metadata": {
            "input_signal_kind": waveform.signal_kind,
            "time_column_used": waveform.time_column_used,
            "signal_column_used": waveform.signal_column_used,
            "n_samples": int(len(waveform.time_s)),
            "t_start_ns": float(waveform.time_s[0] * 1.0e9),
            "t_end_ns": float(waveform.time_s[-1] * 1.0e9),
        },
        "rc_line_metrics": {
            "raw_peak_v": raw_peak_v,
            "corrected_peak_v": corrected_peak_v,
            "peak_attenuation_ratio": attenuation_ratio,
            "raw_voltage_time_integral_v_s": raw_area,
            "corrected_voltage_time_integral_v_s": corrected_area,
            "injection_index": int(rc_result["injection_index"]),
            "segment_length_m": float(rc_result["segment_length_m"]),
        },
        "visibility": evaluate_visibility(
            raw_peak_v=raw_peak_v,
            corrected_peak_v=corrected_peak_v,
            visibility=visibility,
        ),
    }


def write_waveform_csv(
    output_path: Path,
    time_ns: np.ndarray,
    injected_current_a: np.ndarray,
    corrected_readout_voltage_v: np.ndarray,
    corrected_injection_node_voltage_v: np.ndarray,
) -> None:
    output_path.parent.mkdir(parents=True, exist_ok=True)
    with output_path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(
            [
                "time_ns",
                "injected_current_A",
                "corrected_readout_voltage_V",
                "corrected_injection_node_voltage_V",
            ]
        )
        for row in zip(
            time_ns,
            injected_current_a,
            corrected_readout_voltage_v,
            corrected_injection_node_voltage_v,
        ):
            writer.writerow(row)


def write_json(output_path: Path, payload: Dict[str, Any]) -> None:
    output_path.parent.mkdir(parents=True, exist_ok=True)
    with output_path.open("w", encoding="utf-8") as handle:
        json.dump(payload, handle, indent=2, sort_keys=True)


def build_summary_payload(
    config_path: Path,
    waveform_path: Path,
    rc: RCLineConfig,
    visibility: VisibilityConfig,
    hotspot_result: Dict[str, Any],
    rc_summary: Dict[str, Any],
    extra_metadata: Optional[Dict[str, Any]] = None,
) -> Dict[str, Any]:
    payload: Dict[str, Any] = {
        "config_path": str(config_path),
        "waveform_path": str(waveform_path),
        "wire_proxy_library": WIRE_PROXY_LIBRARY,
        "hotspot_scenarios_library": HOTSPOT_SCENARIOS,
        "wire_model": {
            "wire_length_m": rc.wire_length_m,
            "injection_position_m": rc.injection_position_m,
            "n_segments": rc.n_segments,
            "r_per_m_ohm": rc.r_per_m_ohm,
            "c_per_m_f": rc.c_per_m_f,
            "front_end": {
                "load_resistance_ohm": rc.front_end.load_resistance_ohm,
                "input_capacitance_f": rc.front_end.input_capacitance_f,
                "far_end_resistance_ohm": rc.front_end.far_end_resistance_ohm,
                "nominal_output_impedance_ohm": rc.front_end.nominal_output_impedance_ohm,
            },
        },
        "visibility_thresholds": {
            "noise_rms_v": visibility.noise_rms_v,
            "min_peak_v": visibility.min_peak_v,
            "min_snr": visibility.min_snr,
        },
        "hotspot_derating": hotspot_result,
    }
    payload.update(rc_summary)
    if extra_metadata:
        payload["metadata"] = extra_metadata
    return payload