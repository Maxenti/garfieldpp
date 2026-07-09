#!/usr/bin/env python3
"""
Deterministic visibility-grid scan driver for garfield_muon_scan_micro.

Supports:
- sense-voltage scans via voltages_V
- optional field-voltage scans via field_voltages_V
- optional readout block for multisense geometries
- unique output/run-tag per (orientation, sense V, field V, distance)
- first-class parallel block for MT / multi-event simulation
"""

from __future__ import annotations

import argparse
import json
import math
import os
import shlex
import subprocess
import sys
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Dict, List, Sequence

_SCRIPT_PATH = Path(__file__).resolve()
_REPO_ROOT_FALLBACK = _SCRIPT_PATH.parent.parent.resolve()


def _load_json(path: Path) -> Dict[str, Any]:
    with path.open("r", encoding="utf-8") as f:
        data = json.load(f)
    if not isinstance(data, dict):
        raise ValueError(f"Top-level JSON in {path} must be an object.")
    return data


def _require(mapping: Dict[str, Any], key: str) -> Any:
    if key not in mapping:
        raise KeyError(f"Missing required key: {key}")
    return mapping[key]


def _as_bool(value: Any, name: str) -> bool:
    if isinstance(value, bool):
        return value
    raise TypeError(f"{name} must be a boolean.")


def _as_number(value: Any, name: str) -> float:
    if isinstance(value, (int, float)) and not isinstance(value, bool):
        return float(value)
    raise TypeError(f"{name} must be a number.")


def _as_int(value: Any, name: str) -> int:
    if isinstance(value, int) and not isinstance(value, bool):
        return int(value)
    if (
        isinstance(value, float)
        and not isinstance(value, bool)
        and math.isclose(value, round(value), rel_tol=0.0, abs_tol=1.0e-12)
    ):
        return int(round(value))
    raise TypeError(f"{name} must be an integer.")


def _as_string(value: Any, name: str) -> str:
    if isinstance(value, str) and value:
        return value
    raise TypeError(f"{name} must be a non-empty string.")


def _sanitize_token(value: str) -> str:
    out = []
    for ch in value:
        if ch.isalnum() or ch in ("_", "-", "."):
            out.append(ch)
        else:
            out.append("_")
    result = "".join(out).strip("_")
    return result or "unnamed"


def _format_float_token(value: float) -> str:
    if math.isclose(value, round(value), rel_tol=0.0, abs_tol=1.0e-12):
        return str(int(round(value)))
    text = f"{value:.6f}".rstrip("0").rstrip(".")
    return text.replace("-", "m").replace(".", "p")


def _format_voltage_filename(voltage_v: float) -> str:
    return f"voltage_{int(round(voltage_v)):04d}V"


def _infer_repo_root(config_path: Path) -> Path:
    config_path = config_path.resolve()
    current = config_path.parent
    while True:
        if current.name == "examples":
            return current.parent.resolve()
        if current.parent == current:
            break
        current = current.parent
    return _REPO_ROOT_FALLBACK


def _resolve_repo_relative(path_text: str, repo_root: Path) -> Path:
    path = Path(path_text)
    if path.is_absolute():
        return path.resolve()
    return (repo_root / path).resolve()


def _build_numeric_axis(spec: Any, name: str) -> List[float]:
    if isinstance(spec, list):
        if not spec:
            raise TypeError(f"{name} must be a non-empty array when given as a list.")
        result = [_as_number(v, f"{name}[]") for v in spec]
        return [round(v, 12) for v in result]

    if not isinstance(spec, dict):
        raise TypeError(f"{name} must be an object or non-empty array.")

    if "values" in spec:
        values = spec["values"]
        if not isinstance(values, list) or not values:
            raise TypeError(f"{name}.values must be a non-empty array.")
        result = [_as_number(v, f"{name}.values[]") for v in values]
        return [round(v, 12) for v in result]

    start = _as_number(_require(spec, "start"), f"{name}.start")
    stop = _as_number(_require(spec, "stop"), f"{name}.stop")
    step = _as_number(_require(spec, "step"), f"{name}.step")
    if math.isclose(step, 0.0, rel_tol=0.0, abs_tol=1.0e-18):
        raise ValueError(f"{name}.step must be non-zero.")

    if step > 0.0 and stop < start:
        raise ValueError(f"{name}.stop must be >= start when step > 0.")
    if step < 0.0 and stop > start:
        raise ValueError(f"{name}.stop must be <= start when step < 0.")

    values: List[float] = []
    current = start
    eps = abs(step) * 1.0e-9 + 1.0e-12

    if step > 0.0:
        while current <= stop + eps:
            values.append(round(current, 12))
            current += step
    else:
        while current >= stop - eps:
            values.append(round(current, 12))
            current += step

    if not values:
        raise ValueError(f"{name} expansion produced no values.")
    return values


def _build_distance_grid(spec: Dict[str, Any]) -> List[float]:
    mode = _as_string(_require(spec, "mode"), "distances_cm.mode")
    if mode == "explicit_list":
        values = _require(spec, "values")
        if not isinstance(values, list) or not values:
            raise TypeError("distances_cm.values must be a non-empty array.")
        result = [_as_number(v, "distances_cm.values[]") for v in values]
    elif mode == "linspace":
        start = _as_number(_require(spec, "start"), "distances_cm.start")
        stop = _as_number(_require(spec, "stop"), "distances_cm.stop")
        count_raw = _require(spec, "count")
        if not isinstance(count_raw, int) or count_raw < 2:
            raise TypeError("distances_cm.count must be an integer >= 2.")
        count = count_raw
        if stop < start:
            raise ValueError("distances_cm.stop must be >= start.")
        step = (stop - start) / float(count - 1)
        result = [round(start + i * step, 12) for i in range(count)]
    else:
        raise ValueError(f"Unsupported distances_cm.mode: {mode}")

    for value in result:
        if value <= 0.0:
            raise ValueError("All distances must be positive.")
    return result


@dataclass(frozen=True)
class OutputConfig:
    output_root: Path
    write_json: bool
    write_summary_csv: bool
    write_waveform_csv: bool
    append_manifest: bool


@dataclass(frozen=True)
class SimulationConfig:
    electron_transport_mode: str
    disable_ion_drift: bool
    disable_electron_signal: bool
    disable_ion_signal: bool
    debug: bool


@dataclass(frozen=True)
class GeometryConfig:
    geometry_name: str
    outer_radius_cm: float
    half_length_cm: float
    sensor_radius_cm: float


@dataclass(frozen=True)
class GasConfig:
    gas_name: str
    gas_file: Path


@dataclass(frozen=True)
class ReadoutConfig:
    mode: str
    primary_readout_wire_label: str


@dataclass(frozen=True)
class ParallelConfig:
    enable_multithreading: bool
    n_threads: int
    n_events: int
    chunk_size: int
    average_events: bool


@dataclass(frozen=True)
class ScopeConfig:
    termination_ohm: float
    bandwidth_hz: float
    noise_rms_v: float
    add_noise: bool


@dataclass(frozen=True)
class VisibilityConfig:
    minimum_visible_peak_v: float
    minimum_visible_snr: float


@dataclass(frozen=True)
class WaveformConfig:
    t_start_ns: float
    t_end_ns: float
    t_step_ns: float


@dataclass(frozen=True)
class OrientationConfig:
    name: str
    dx: float
    dy: float
    dz: float
    track_length_cm: float
    disable_auto_track_length: bool
    x0_reference_cm: float
    y0_reference_cm: float
    z0_reference_cm: float
    distance_axis: str
    distance_sign: float


@dataclass(frozen=True)
class ScanConfig:
    scan_name: str
    description: str
    output: OutputConfig
    simulation: SimulationConfig
    geometry: GeometryConfig
    gas: GasConfig
    readout: ReadoutConfig
    parallel: ParallelConfig
    sense_voltages_v: List[float]
    field_voltages_v: List[float] | None
    distances_cm: List[float]
    orientations: List[OrientationConfig]
    scope: ScopeConfig
    visibility: VisibilityConfig
    waveform: WaveformConfig
    metadata: Dict[str, Any]


@dataclass(frozen=True)
class ScanPoint:
    scan_name: str
    gas_name: str
    gas_file: Path
    geometry_name: str
    readout_mode: str
    primary_readout_wire_label: str
    sense_voltage_v: float
    field_voltage_v: float | None
    distance_cm: float
    orientation: OrientationConfig
    x0_cm: float
    y0_cm: float
    z0_cm: float
    output_root: Path
    run_tag: str


def _parse_output_config(raw: Dict[str, Any], repo_root: Path) -> OutputConfig:
    output_root_raw = _as_string(_require(raw, "output_root"), "output.output_root")
    output_root = _resolve_repo_relative(output_root_raw, repo_root)
    return OutputConfig(
        output_root=output_root,
        write_json=_as_bool(_require(raw, "write_json"), "output.write_json"),
        write_summary_csv=_as_bool(
            _require(raw, "write_summary_csv"), "output.write_summary_csv"
        ),
        write_waveform_csv=_as_bool(
            _require(raw, "write_waveform_csv"), "output.write_waveform_csv"
        ),
        append_manifest=_as_bool(
            _require(raw, "append_manifest"), "output.append_manifest"
        ),
    )


def _parse_simulation_config(raw: Dict[str, Any]) -> SimulationConfig:
    mode = _as_string(
        _require(raw, "electron_transport_mode"),
        "simulation.electron_transport_mode",
    )
    if mode not in {"none", "microscopic", "macroscopic"}:
        raise ValueError(f"Unsupported electron transport mode: {mode}")
    return SimulationConfig(
        electron_transport_mode=mode,
        disable_ion_drift=_as_bool(
            _require(raw, "disable_ion_drift"), "simulation.disable_ion_drift"
        ),
        disable_electron_signal=_as_bool(
            _require(raw, "disable_electron_signal"),
            "simulation.disable_electron_signal",
        ),
        disable_ion_signal=_as_bool(
            _require(raw, "disable_ion_signal"), "simulation.disable_ion_signal"
        ),
        debug=_as_bool(_require(raw, "debug"), "simulation.debug"),
    )


def _parse_geometry_config(raw: Dict[str, Any]) -> GeometryConfig:
    return GeometryConfig(
        geometry_name=_as_string(_require(raw, "geometry_name"), "geometry.geometry_name"),
        outer_radius_cm=_as_number(_require(raw, "outer_radius_cm"), "geometry.outer_radius_cm"),
        half_length_cm=_as_number(_require(raw, "half_length_cm"), "geometry.half_length_cm"),
        sensor_radius_cm=_as_number(_require(raw, "sensor_radius_cm"), "geometry.sensor_radius_cm"),
    )


def _parse_gas_config(raw: Dict[str, Any], repo_root: Path) -> GasConfig:
    gas_file_raw = _as_string(_require(raw, "gas_file"), "gas.gas_file")
    gas_file = _resolve_repo_relative(gas_file_raw, repo_root)
    return GasConfig(
        gas_name=_as_string(_require(raw, "gas_name"), "gas.gas_name"),
        gas_file=gas_file,
    )


def _parse_readout_config(raw: Dict[str, Any] | None) -> ReadoutConfig:
    defaults = {"mode": "primary", "primary_readout_wire_label": ""}
    payload = dict(defaults)
    if raw is not None:
        if not isinstance(raw, dict):
            raise TypeError("readout must be an object when provided.")
        payload.update(raw)

    mode = _as_string(payload["mode"], "readout.mode")
    if mode not in {"primary", "all"}:
        raise ValueError("readout.mode must be 'primary' or 'all'.")

    primary_label = payload.get("primary_readout_wire_label", "")
    if primary_label != "" and not isinstance(primary_label, str):
        raise TypeError("readout.primary_readout_wire_label must be a string when provided.")

    return ReadoutConfig(
        mode=mode,
        primary_readout_wire_label=str(primary_label),
    )


def _parse_parallel_config(raw: Dict[str, Any] | None) -> ParallelConfig:
    defaults = {
        "enable_multithreading": False,
        "n_threads": 1,
        "n_events": 1,
        "chunk_size": 8,
        "average_events": True,
    }
    payload = dict(defaults)
    if raw is not None:
        if not isinstance(raw, dict):
            raise TypeError("parallel must be an object when provided.")
        payload.update(raw)

    n_threads = _as_int(payload["n_threads"], "parallel.n_threads")
    n_events = _as_int(payload["n_events"], "parallel.n_events")
    chunk_size = _as_int(payload["chunk_size"], "parallel.chunk_size")

    if n_threads < 1:
        raise ValueError("parallel.n_threads must be >= 1")
    if n_events < 1:
        raise ValueError("parallel.n_events must be >= 1")
    if chunk_size < 1:
        raise ValueError("parallel.chunk_size must be >= 1")

    return ParallelConfig(
        enable_multithreading=_as_bool(
            payload["enable_multithreading"], "parallel.enable_multithreading"
        ),
        n_threads=n_threads,
        n_events=n_events,
        chunk_size=chunk_size,
        average_events=_as_bool(payload["average_events"], "parallel.average_events"),
    )


def _parse_scope_config(raw: Dict[str, Any]) -> ScopeConfig:
    return ScopeConfig(
        termination_ohm=_as_number(_require(raw, "termination_ohm"), "scope.termination_ohm"),
        bandwidth_hz=_as_number(_require(raw, "bandwidth_Hz"), "scope.bandwidth_Hz"),
        noise_rms_v=_as_number(_require(raw, "noise_rms_V"), "scope.noise_rms_V"),
        add_noise=_as_bool(_require(raw, "add_noise"), "scope.add_noise"),
    )


def _parse_visibility_config(raw: Dict[str, Any]) -> VisibilityConfig:
    return VisibilityConfig(
        minimum_visible_peak_v=_as_number(
            _require(raw, "minimum_visible_peak_V"),
            "visibility.minimum_visible_peak_V",
        ),
        minimum_visible_snr=_as_number(
            _require(raw, "minimum_visible_snr"),
            "visibility.minimum_visible_snr",
        ),
    )


def _parse_waveform_config(raw: Dict[str, Any] | None) -> WaveformConfig:
    defaults = {"t_start_ns": 0.0, "t_end_ns": 200.0, "t_step_ns": 0.5}
    payload = dict(defaults)
    if raw is not None:
        if not isinstance(raw, dict):
            raise TypeError("waveform must be an object when provided.")
        payload.update(raw)
    return WaveformConfig(
        t_start_ns=_as_number(payload["t_start_ns"], "waveform.t_start_ns"),
        t_end_ns=_as_number(payload["t_end_ns"], "waveform.t_end_ns"),
        t_step_ns=_as_number(payload["t_step_ns"], "waveform.t_step_ns"),
    )


def _parse_orientation_configs(raw: Any) -> List[OrientationConfig]:
    if not isinstance(raw, list) or not raw:
        raise TypeError("orientations must be a non-empty array.")
    result: List[OrientationConfig] = []
    for i, item in enumerate(raw):
        if not isinstance(item, dict):
            raise TypeError(f"orientations[{i}] must be an object.")
        name = _as_string(_require(item, "name"), f"orientations[{i}].name")
        distance_axis = item.get("distance_axis", "x")
        if distance_axis not in {"x", "y", "z"}:
            raise ValueError(f"orientations[{i}].distance_axis must be 'x', 'y', or 'z'.")
        distance_sign = item.get("distance_sign", -1)
        if distance_sign not in (-1, 1):
            raise ValueError(f"orientations[{i}].distance_sign must be -1 or 1.")

        result.append(
            OrientationConfig(
                name=name,
                dx=_as_number(_require(item, "dx"), f"orientations[{i}].dx"),
                dy=_as_number(_require(item, "dy"), f"orientations[{i}].dy"),
                dz=_as_number(_require(item, "dz"), f"orientations[{i}].dz"),
                track_length_cm=_as_number(
                    _require(item, "track_length_cm"),
                    f"orientations[{i}].track_length_cm",
                ),
                disable_auto_track_length=_as_bool(
                    _require(item, "disable_auto_track_length"),
                    f"orientations[{i}].disable_auto_track_length",
                ),
                x0_reference_cm=_as_number(item.get("x0_reference_cm", 0.0), f"orientations[{i}].x0_reference_cm"),
                y0_reference_cm=_as_number(item.get("y0_reference_cm", 0.0), f"orientations[{i}].y0_reference_cm"),
                z0_reference_cm=_as_number(item.get("z0_reference_cm", 0.0), f"orientations[{i}].z0_reference_cm"),
                distance_axis=distance_axis,
                distance_sign=float(distance_sign),
            )
        )
    return result


def load_scan_config(config_path: Path) -> ScanConfig:
    config_path = config_path.resolve()
    raw = _load_json(config_path)
    repo_root = _infer_repo_root(config_path)

    metadata_raw = raw.get("metadata", {})
    if not isinstance(metadata_raw, dict):
        raise TypeError("metadata must be an object when provided.")

    field_voltages_v: List[float] | None = None
    if "field_voltages_V" in raw:
        field_voltages_v = _build_numeric_axis(raw["field_voltages_V"], "field_voltages_V")

    return ScanConfig(
        scan_name=_as_string(_require(raw, "scan_name"), "scan_name"),
        description=str(raw.get("description", "")),
        output=_parse_output_config(_require(raw, "output"), repo_root),
        simulation=_parse_simulation_config(_require(raw, "simulation")),
        geometry=_parse_geometry_config(_require(raw, "geometry")),
        gas=_parse_gas_config(_require(raw, "gas"), repo_root),
        readout=_parse_readout_config(raw.get("readout")),
        parallel=_parse_parallel_config(raw.get("parallel")),
        sense_voltages_v=_build_numeric_axis(_require(raw, "voltages_V"), "voltages_V"),
        field_voltages_v=field_voltages_v,
        distances_cm=_build_distance_grid(_require(raw, "distances_cm")),
        orientations=_parse_orientation_configs(_require(raw, "orientations")),
        scope=_parse_scope_config(_require(raw, "scope")),
        visibility=_parse_visibility_config(_require(raw, "visibility")),
        waveform=_parse_waveform_config(raw.get("waveform")),
        metadata=metadata_raw,
    )


def _point_coordinates(distance_cm: float, orientation: OrientationConfig) -> tuple[float, float, float]:
    x0 = orientation.x0_reference_cm
    y0 = orientation.y0_reference_cm
    z0 = orientation.z0_reference_cm

    if orientation.distance_axis == "x":
        x0 += orientation.distance_sign * distance_cm
    elif orientation.distance_axis == "y":
        y0 += orientation.distance_sign * distance_cm
    elif orientation.distance_axis == "z":
        z0 += orientation.distance_sign * distance_cm
    else:
        raise ValueError(f"Unsupported distance axis: {orientation.distance_axis}")

    return x0, y0, z0


def expand_scan_points(config: ScanConfig) -> List[ScanPoint]:
    points: List[ScanPoint] = []
    field_axis = config.field_voltages_v if config.field_voltages_v is not None else [None]

    for orientation in config.orientations:
        for field_voltage_v in field_axis:
            for sense_voltage_v in config.sense_voltages_v:
                for distance_cm in config.distances_cm:
                    x0_cm, y0_cm, z0_cm = _point_coordinates(distance_cm, orientation)

                    parts = [
                        config.scan_name,
                        config.gas.gas_name,
                        orientation.name,
                        f"Vs{_format_float_token(sense_voltage_v)}",
                    ]
                    if field_voltage_v is not None:
                        parts.append(f"Vf{_format_float_token(field_voltage_v)}")
                    parts.append(f"r{_format_float_token(distance_cm)}")
                    run_tag = _sanitize_token("__".join(parts))

                    point_output_root = (
                        config.output.output_root
                        / _sanitize_token(config.gas.gas_name)
                        / _sanitize_token(orientation.name)
                        / run_tag
                    )

                    points.append(
                        ScanPoint(
                            scan_name=config.scan_name,
                            gas_name=config.gas.gas_name,
                            gas_file=config.gas.gas_file,
                            geometry_name=config.geometry.geometry_name,
                            readout_mode=config.readout.mode,
                            primary_readout_wire_label=config.readout.primary_readout_wire_label,
                            sense_voltage_v=sense_voltage_v,
                            field_voltage_v=field_voltage_v,
                            distance_cm=distance_cm,
                            orientation=orientation,
                            x0_cm=x0_cm,
                            y0_cm=y0_cm,
                            z0_cm=z0_cm,
                            output_root=point_output_root,
                            run_tag=run_tag,
                        )
                    )
    return points


def build_command(
    exe_path: Path,
    config: ScanConfig,
    point: ScanPoint,
    force_debug: bool = False,
) -> List[str]:
    cmd = [
        str(exe_path),
        "--geometry-name", point.geometry_name,
        "--gas-name", point.gas_name,
        "--gas-file", str(point.gas_file),
        "--sense-voltage-V", str(point.sense_voltage_v),
        "--readout-mode", point.readout_mode,
        "--x0-cm", str(point.x0_cm),
        "--y0-cm", str(point.y0_cm),
        "--z0-cm", str(point.z0_cm),
        "--dx", str(point.orientation.dx),
        "--dy", str(point.orientation.dy),
        "--dz", str(point.orientation.dz),
        "--track-length-cm", str(point.orientation.track_length_cm),
        "--outer-radius-cm", str(config.geometry.outer_radius_cm),
        "--half-length-cm", str(config.geometry.half_length_cm),
        "--sensor-radius-cm", str(config.geometry.sensor_radius_cm),
        "--electron-transport-mode", config.simulation.electron_transport_mode,
        "--termination-ohm", str(config.scope.termination_ohm),
        "--bandwidth-Hz", str(config.scope.bandwidth_hz),
        "--noise-rms-V", str(config.scope.noise_rms_v),
        "--minimum-visible-peak-V", str(config.visibility.minimum_visible_peak_v),
        "--minimum-visible-snr", str(config.visibility.minimum_visible_snr),
        "--t-start-ns", str(config.waveform.t_start_ns),
        "--t-end-ns", str(config.waveform.t_end_ns),
        "--t-step-ns", str(config.waveform.t_step_ns),
        "--output-root", str(point.output_root),
        "--run-tag", point.run_tag,
    ]

    if point.primary_readout_wire_label:
        cmd.extend(["--primary-readout-wire-label", point.primary_readout_wire_label])

    if point.field_voltage_v is not None:
        cmd.extend(["--field-voltage-V", str(point.field_voltage_v)])

    cmd.extend([
        "--enable-multithreading", str(config.parallel.enable_multithreading).lower(),
        "--n-threads", str(config.parallel.n_threads),
        "--n-events", str(config.parallel.n_events),
        "--mt-chunk-size", str(config.parallel.chunk_size),
        "--average-events", str(config.parallel.average_events).lower(),
    ])

    if point.orientation.disable_auto_track_length:
        cmd.append("--disable-auto-track-length")
    if config.simulation.disable_ion_drift:
        cmd.append("--disable-ion-drift")
    if config.simulation.disable_electron_signal:
        cmd.append("--disable-electron-signal")
    if config.simulation.disable_ion_signal:
        cmd.append("--disable-ion-signal")
    if config.scope.add_noise:
        cmd.append("--add-noise")
    if force_debug or config.simulation.debug:
        cmd.append("--debug")
    if not config.output.write_json:
        cmd.append("--no-json")
    if not config.output.write_summary_csv:
        cmd.append("--no-summary-csv")
    if not config.output.write_waveform_csv:
        cmd.append("--no-waveform-csv")
    if not config.output.append_manifest:
        cmd.append("--no-manifest")

    return cmd


def ensure_parent(path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)


def expected_output_paths(point: ScanPoint) -> Dict[str, str]:
    voltage_stem = _format_voltage_filename(point.sense_voltage_v)
    base = point.output_root / point.geometry_name / point.gas_name / voltage_stem
    return {
        "json": str(base.with_suffix(".json")),
        "summary_csv": str(base.with_suffix(".csv")),
        "waveform_csv": str(base.parent / f"{voltage_stem}_waveform.csv"),
    }


def manifest_path_for_scan(config: ScanConfig) -> Path:
    return config.output.output_root / "_scan_manifests" / f"{_sanitize_token(config.scan_name)}.jsonl"


def write_manifest_record(manifest_path: Path, record: Dict[str, Any]) -> None:
    ensure_parent(manifest_path)
    with manifest_path.open("a", encoding="utf-8") as f:
        f.write(json.dumps(record, sort_keys=True) + "\n")


def command_to_shell(cmd: Sequence[str]) -> str:
    return " ".join(shlex.quote(part) for part in cmd)


def run_point(cmd: Sequence[str], cwd: Path, verbose: bool) -> tuple[int, float]:
    if verbose:
        print(command_to_shell(cmd), flush=True)
    t0 = time.perf_counter()
    completed = subprocess.run(cmd, cwd=str(cwd), check=False)
    elapsed = time.perf_counter() - t0
    return completed.returncode, elapsed


def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Run deterministic visibility scan grid from JSON config.")
    parser.add_argument("--config", required=True, type=Path)
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--limit", type=int, default=None)
    parser.add_argument("--debug", action="store_true")
    parser.add_argument("--verbose", action="store_true")
    parser.add_argument("--fail-fast", action="store_true")
    return parser


def validate_inputs(config_path: Path, exe_path: Path, scan: ScanConfig) -> None:
    if not config_path.exists():
        raise FileNotFoundError(f"Config file not found: {config_path}")
    if not exe_path.exists():
        raise FileNotFoundError(f"Executable not found: {exe_path}")
    if not os.access(exe_path, os.X_OK):
        raise PermissionError(f"Executable is not runnable: {exe_path}")
    if not scan.gas.gas_file.exists():
        raise FileNotFoundError(f"Gas file not found: {scan.gas.gas_file}")


def main(argv: Sequence[str] | None = None) -> int:
    parser = build_arg_parser()
    args = parser.parse_args(argv)

    config_path = args.config.resolve()
    exe_path = args.exe.resolve()

    scan = load_scan_config(config_path)
    validate_inputs(config_path, exe_path, scan)

    points = expand_scan_points(scan)
    if args.limit is not None:
        if args.limit <= 0:
            raise ValueError("--limit must be positive when provided.")
        points = points[: args.limit]

    if not points:
        raise RuntimeError("Expanded scan produced zero points.")

    manifest_path = manifest_path_for_scan(scan)
    scan.output.output_root.mkdir(parents=True, exist_ok=True)

    print(
        f"[scan] scan_name={scan.scan_name} "
        f"gas={scan.gas.gas_name} "
        f"sense_points={len(scan.sense_voltages_v)} "
        f"field_points={0 if scan.field_voltages_v is None else len(scan.field_voltages_v)} "
        f"points={len(points)} "
        f"readout_mode={scan.readout.mode} "
        f"primary_readout_wire_label={scan.readout.primary_readout_wire_label or 'default'} "
        f"mt={scan.parallel.enable_multithreading} "
        f"threads={scan.parallel.n_threads} "
        f"events={scan.parallel.n_events} "
        f"chunk={scan.parallel.chunk_size} "
        f"output_root={scan.output.output_root}"
    )
    print(f"[scan] manifest={manifest_path}")

    failures = 0

    for index, point in enumerate(points, start=1):
        cmd = build_command(exe_path, scan, point, force_debug=args.debug)
        expected = expected_output_paths(point)

        record: Dict[str, Any] = {
            "scan_name": scan.scan_name,
            "point_index": index,
            "n_points_total": len(points),
            "gas_name": point.gas_name,
            "gas_file": str(point.gas_file),
            "geometry_name": point.geometry_name,
            "readout_mode": point.readout_mode,
            "primary_readout_wire_label": point.primary_readout_wire_label,
            "orientation_name": point.orientation.name,
            "sense_voltage_V": point.sense_voltage_v,
            "field_voltage_V": point.field_voltage_v,
            "distance_cm": point.distance_cm,
            "x0_cm": point.x0_cm,
            "y0_cm": point.y0_cm,
            "z0_cm": point.z0_cm,
            "track_length_cm": point.orientation.track_length_cm,
            "disable_auto_track_length": point.orientation.disable_auto_track_length,
            "parallel_enable_multithreading": scan.parallel.enable_multithreading,
            "parallel_n_threads": scan.parallel.n_threads,
            "parallel_n_events": scan.parallel.n_events,
            "parallel_chunk_size": scan.parallel.chunk_size,
            "parallel_average_events": scan.parallel.average_events,
            "output_root": str(point.output_root),
            "run_tag": point.run_tag,
            "command": list(cmd),
            "command_shell": command_to_shell(cmd),
            "expected_outputs": expected,
        }

        if args.dry_run:
            print(f"[dry-run {index}/{len(points)}] {record['command_shell']}")
            record["status"] = "dry_run"
            record["return_code"] = None
            record["elapsed_s"] = 0.0
            write_manifest_record(manifest_path, record)
            continue

        vf = "none" if point.field_voltage_v is None else f"{point.field_voltage_v}"
        print(
            f"[run {index}/{len(points)}] "
            f"gas={point.gas_name} "
            f"orientation={point.orientation.name} "
            f"Vs={point.sense_voltage_v} "
            f"Vf={vf} "
            f"r_cm={point.distance_cm} "
            f"readout_mode={point.readout_mode} "
            f"primary={point.primary_readout_wire_label or 'default'} "
            f"threads={scan.parallel.n_threads} "
            f"events={scan.parallel.n_events}"
        )

        return_code, elapsed = run_point(cmd, cwd=Path.cwd(), verbose=args.verbose)
        record["return_code"] = return_code
        record["elapsed_s"] = elapsed
        record["status"] = "ok" if return_code == 0 else "failed"
        write_manifest_record(manifest_path, record)

        if return_code != 0:
            failures += 1
            print(
                f"[run {index}/{len(points)}] FAILED "
                f"return_code={return_code} elapsed_s={elapsed:.3f}",
                file=sys.stderr,
            )
            if args.fail_fast:
                print("[scan] stopping early due to --fail-fast", file=sys.stderr)
                return 1
        else:
            print(f"[run {index}/{len(points)}] OK elapsed_s={elapsed:.3f}")

    if failures:
        print(f"[scan] completed with failures={failures}", file=sys.stderr)
        return 1

    print("[scan] completed successfully")
    return 0


if __name__ == "__main__":
    sys.exit(main())