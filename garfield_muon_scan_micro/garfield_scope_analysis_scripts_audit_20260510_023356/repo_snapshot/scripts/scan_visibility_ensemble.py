#!/usr/bin/env python3
"""
Ensemble visibility scan driver for garfield_muon_scan_micro.

Purpose
-------
Run a sampled trajectory ensemble instead of a deterministic radius/voltage grid.

Updated for:
- explicit sense-voltage naming
- optional field-voltage support
- optional readout block for multisense geometries
"""

from __future__ import annotations

import argparse
import json
import os
import random
import shlex
import subprocess
import sys
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Dict, List, Sequence, Tuple

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

from scan_visibility_grid import (  # type: ignore
    OrientationConfig,
    ScanConfig,
    _format_float_token,
    _sanitize_token,
    load_scan_config,
)


@dataclass(frozen=True)
class EnsemblePoint:
    scan_name: str
    gas_name: str
    gas_file: Path
    geometry_name: str
    readout_mode: str
    primary_readout_wire_label: str
    sense_voltage_v: float
    field_voltage_v: float | None
    orientation: OrientationConfig
    event_index: int
    event_seed: int
    sampled_distance_cm: float
    x0_cm: float
    y0_cm: float
    z0_cm: float
    output_root: Path
    run_tag: str


def _distance_bounds(config: ScanConfig) -> Tuple[float, float]:
    distances = config.distances_cm
    if not distances:
        raise RuntimeError("Config produced an empty distance grid.")
    return (min(distances), max(distances))


def _sample_distance(rng: random.Random, config: ScanConfig) -> float:
    rmin, rmax = _distance_bounds(config)
    return rng.uniform(rmin, rmax)


def _sample_point_coordinates(
    distance_cm: float,
    orientation: OrientationConfig,
) -> Tuple[float, float, float]:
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


def expand_ensemble_points(
    config: ScanConfig,
    events_per_setting: int,
    seed: int,
) -> List[EnsemblePoint]:
    if events_per_setting <= 0:
        raise ValueError("events_per_setting must be positive.")

    rng = random.Random(seed)
    points: List[EnsemblePoint] = []
    field_axis = config.field_voltages_v if config.field_voltages_v is not None else [None]

    for orientation in config.orientations:
        for field_voltage_v in field_axis:
            for sense_voltage_v in config.sense_voltages_v:
                for event_index in range(events_per_setting):
                    event_seed = rng.randrange(0, 2**31 - 1)
                    event_rng = random.Random(event_seed)
                    sampled_distance_cm = _sample_distance(event_rng, config)
                    x0_cm, y0_cm, z0_cm = _sample_point_coordinates(sampled_distance_cm, orientation)

                    parts = [
                        config.scan_name,
                        config.gas.gas_name,
                        "ensemble",
                        orientation.name,
                        f"Vs{_format_float_token(sense_voltage_v)}",
                    ]
                    if field_voltage_v is not None:
                        parts.append(f"Vf{_format_float_token(field_voltage_v)}")
                    parts.extend([
                        f"evt{event_index:05d}",
                        f"r{_format_float_token(sampled_distance_cm)}",
                    ])

                    run_tag = _sanitize_token("__".join(parts))

                    point_output_root = (
                        config.output.output_root
                        / _sanitize_token(config.gas.gas_name)
                        / "ensemble"
                        / _sanitize_token(orientation.name)
                        / run_tag
                    )

                    points.append(
                        EnsemblePoint(
                            scan_name=config.scan_name,
                            gas_name=config.gas.gas_name,
                            gas_file=config.gas.gas_file,
                            geometry_name=config.geometry.geometry_name,
                            readout_mode=config.readout.mode,
                            primary_readout_wire_label=config.readout.primary_readout_wire_label,
                            sense_voltage_v=sense_voltage_v,
                            field_voltage_v=field_voltage_v,
                            orientation=orientation,
                            event_index=event_index,
                            event_seed=event_seed,
                            sampled_distance_cm=sampled_distance_cm,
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
    point: EnsemblePoint,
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
        "--seed", str(point.event_seed),
        "--output-root", str(point.output_root),
        "--run-tag", point.run_tag,
    ]

    if point.primary_readout_wire_label:
        cmd += ["--primary-readout-wire-label", point.primary_readout_wire_label]

    if point.field_voltage_v is not None:
        cmd += ["--field-voltage-V", str(point.field_voltage_v)]

    cmd += ["--enable-multithreading", str(config.parallel.enable_multithreading).lower()]
    cmd += ["--n-threads", str(config.parallel.n_threads)]
    cmd += ["--n-events", str(config.parallel.n_events)]
    cmd += ["--mt-chunk-size", str(config.parallel.chunk_size)]
    cmd += ["--average-events", str(config.parallel.average_events).lower()]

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


def expected_output_paths(point: EnsemblePoint) -> Dict[str, str]:
    voltage_stem = f"voltage_{int(round(point.sense_voltage_v)):04d}V"
    base = point.output_root / point.geometry_name / point.gas_name / voltage_stem
    return {
        "json": str(base.with_suffix(".json")),
        "summary_csv": str(base.with_suffix(".csv")),
        "waveform_csv": str((base.parent / f"{voltage_stem}_waveform.csv")),
    }


def ensure_parent(path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)


def write_manifest_record(manifest_path: Path, record: Dict[str, Any]) -> None:
    ensure_parent(manifest_path)
    with manifest_path.open("a", encoding="utf-8") as f:
        f.write(json.dumps(record, sort_keys=True) + "\n")


def manifest_path_for_scan(config: ScanConfig) -> Path:
    return (
        config.output.output_root
        / "_scan_manifests"
        / f"{_sanitize_token(config.scan_name)}__ensemble.jsonl"
    )


def command_to_shell(cmd: Sequence[str]) -> str:
    return " ".join(shlex.quote(part) for part in cmd)


def run_point(cmd: Sequence[str], cwd: Path, verbose: bool) -> Tuple[int, float]:
    if verbose:
        print(command_to_shell(cmd), flush=True)
    t0 = time.perf_counter()
    completed = subprocess.run(cmd, cwd=str(cwd), check=False)
    elapsed = time.perf_counter() - t0
    return completed.returncode, elapsed


def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Run ensemble visibility scan from JSON config."
    )
    parser.add_argument("--config", required=True, type=Path)
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--events-per-setting", required=True, type=int)
    parser.add_argument("--seed", type=int, default=12345)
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

    points = expand_ensemble_points(scan, args.events_per_setting, args.seed)
    if args.limit is not None:
        if args.limit <= 0:
            raise ValueError("--limit must be positive when provided.")
        points = points[: args.limit]

    if not points:
        raise RuntimeError("Expanded ensemble produced zero points.")

    manifest_path = manifest_path_for_scan(scan)
    scan.output.output_root.mkdir(parents=True, exist_ok=True)

    print(
        f"[ensemble] scan_name={scan.scan_name} "
        f"gas={scan.gas.gas_name} "
        f"events_per_setting={args.events_per_setting} "
        f"points={len(points)} "
        f"seed={args.seed} "
        f"readout_mode={scan.readout.mode} "
        f"primary_readout_wire_label={scan.readout.primary_readout_wire_label or 'default'} "
        f"output_root={scan.output.output_root}"
    )
    print(f"[ensemble] manifest={manifest_path}")

    failures = 0

    for index, point in enumerate(points, start=1):
        cmd = build_command(exe_path, scan, point, force_debug=args.debug)
        expected = expected_output_paths(point)

        record: Dict[str, Any] = {
            "scan_name": scan.scan_name,
            "scan_mode": "ensemble",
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
            "sampled_distance_cm": point.sampled_distance_cm,
            "x0_cm": point.x0_cm,
            "y0_cm": point.y0_cm,
            "z0_cm": point.z0_cm,
            "dx": point.orientation.dx,
            "dy": point.orientation.dy,
            "dz": point.orientation.dz,
            "track_length_cm": point.orientation.track_length_cm,
            "disable_auto_track_length": point.orientation.disable_auto_track_length,
            "event_index": point.event_index,
            "event_seed": point.event_seed,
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
            f"event={point.event_index} "
            f"r_cm={point.sampled_distance_cm:.5f} "
            f"readout_mode={point.readout_mode} "
            f"primary={point.primary_readout_wire_label or 'default'}"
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
                print("[ensemble] stopping early due to --fail-fast", file=sys.stderr)
                return 1
        else:
            print(f"[run {index}/{len(points)}] OK elapsed_s={elapsed:.3f}")

    if failures:
        print(f"[ensemble] completed with failures={failures}", file=sys.stderr)
        return 1

    print("[ensemble] completed successfully")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())