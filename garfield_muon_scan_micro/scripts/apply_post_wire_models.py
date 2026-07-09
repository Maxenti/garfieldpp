# FILE: scripts/apply_post_wire_models.py

#!/usr/bin/env python3

from __future__ import annotations

import argparse
from pathlib import Path
from typing import Any, Dict, Optional, Sequence

from src.post_wire_models import (
    apply_hotspot_derating,
    apply_rc_line_post_model,
    build_hotspot_config,
    build_rc_line_config,
    build_summary_payload,
    build_visibility_config,
    load_post_model_config,
    load_waveform_csv,
    summarise_rc_result,
    write_json,
    write_waveform_csv,
)


def _resolve_path(base_dir: Path, raw_path: str) -> Path:
    path = Path(raw_path)
    if path.is_absolute():
        return path
    return (base_dir / path).resolve()


def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description=(
            "Apply a finite-resistance RC-line post model and hotspot derating "
            "to a Garfield waveform CSV."
        )
    )
    parser.add_argument(
        "--config",
        required=True,
        type=Path,
        help="JSON config path.",
    )
    parser.add_argument(
        "--print-summary",
        action="store_true",
        help="Print the output summary JSON path on success.",
    )
    return parser


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = build_arg_parser()
    args = parser.parse_args(argv)

    config_path = args.config.resolve()
    payload = load_post_model_config(config_path)
    base_dir = config_path.parent

    input_cfg: Dict[str, Any] = payload.get("input", {})
    outputs_cfg: Dict[str, Any] = payload.get("outputs", {})
    metadata_cfg: Dict[str, Any] = payload.get("metadata", {})

    waveform_path = _resolve_path(
        base_dir,
        str(input_cfg.get("waveform_csv")),
    )
    if not waveform_path.exists():
        raise FileNotFoundError(f"Input waveform CSV not found: {waveform_path}")

    waveform = load_waveform_csv(
        csv_path=waveform_path,
        time_column=input_cfg.get("time_column"),
        signal_column=input_cfg.get("signal_column"),
        time_unit=input_cfg.get("time_unit"),
        signal_kind=input_cfg.get("signal_kind"),
    )

    wire_model_cfg = build_rc_line_config(payload.get("wire_model", {}))
    visibility_cfg = build_visibility_config(payload.get("visibility", {}))
    hotspot_cfg = build_hotspot_config(payload.get("hotspot_derating", {}))

    rc_result = apply_rc_line_post_model(
        waveform=waveform,
        rc=wire_model_cfg,
    )
    hotspot_result = apply_hotspot_derating(hotspot_cfg)
    rc_summary = summarise_rc_result(
        waveform=waveform,
        rc_result=rc_result,
        visibility=visibility_cfg,
    )

    summary_payload = build_summary_payload(
        config_path=config_path,
        waveform_path=waveform_path,
        rc=wire_model_cfg,
        visibility=visibility_cfg,
        hotspot_result=hotspot_result,
        rc_summary=rc_summary,
        extra_metadata=metadata_cfg if isinstance(metadata_cfg, dict) else None,
    )

    waveform_output = _resolve_path(
        base_dir,
        str(outputs_cfg.get("corrected_waveform_csv")),
    )
    summary_output = _resolve_path(
        base_dir,
        str(outputs_cfg.get("summary_json")),
    )

    write_waveform_csv(
        output_path=waveform_output,
        time_ns=rc_result["time_ns"],
        injected_current_a=rc_result["injected_current_A"],
        corrected_readout_voltage_v=rc_result["corrected_readout_voltage_V"],
        corrected_injection_node_voltage_v=rc_result["corrected_injection_node_voltage_V"],
    )
    write_json(summary_output, summary_payload)

    if args.print_summary:
        print(summary_output)

    return 0


if __name__ == "__main__":
    raise SystemExit(main())