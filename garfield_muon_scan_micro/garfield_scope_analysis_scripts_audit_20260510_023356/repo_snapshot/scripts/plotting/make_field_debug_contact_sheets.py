#!/usr/bin/env python3

from __future__ import annotations

import argparse
import difflib
import json
import math
import os
import re
import sys
import textwrap
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Dict, Iterable, List, Optional, Sequence, Tuple

try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    print(
        "[ERROR] This script requires Pillow. Install with:\n"
        "  python3 -m pip install --user Pillow",
        file=sys.stderr,
    )
    raise


# -----------------------------------------------------------------------------
# Data model
# -----------------------------------------------------------------------------

@dataclass
class PlotRecord:
    png_path: Path
    metadata_path: Optional[Path]
    metadata: Dict[str, Any]


# -----------------------------------------------------------------------------
# Utilities
# -----------------------------------------------------------------------------

CANONICAL_KEY_ALIASES: Dict[str, List[str]] = {
    "batch": [
        "batch",
        "batch_name",
        "run_batch",
    ],
    "geometry": [
        "geometry",
        "geometry_name",
        "preset",
        "preset_name",
    ],
    "gas": [
        "gas",
        "gas_name",
        "gas_type",
    ],
    "orientation": [
        "orientation",
        "track_orientation",
        "crossing_orientation",
    ],
    "plot_name": [
        "plot_name",
        "name",
        "plot",
        "figure_name",
    ],
    "sense_voltage": [
        "sense_voltage",
        "sense_voltage_V",
        "high_voltage_V",
        "voltage",
        "voltage_V",
    ],
    "field_voltage": [
        "field_voltage",
        "field_voltage_V",
    ],
    "png_path": [
        "png_path",
        "image_path",
        "path",
        "file_path",
        "output_png",
    ],
}


def info(msg: str) -> None:
    print(f"[INFO] {msg}")


def warn(msg: str) -> None:
    print(f"[WARN] {msg}")


def error(msg: str) -> None:
    print(f"[ERROR] {msg}", file=sys.stderr)


def parse_csv_arg(value: Optional[str]) -> Optional[List[str]]:
    if value is None:
        return None
    parts = [x.strip() for x in value.split(",")]
    parts = [x for x in parts if x]
    return parts if parts else None


def normalize_string(value: Any) -> str:
    s = str(value).strip()
    s = s.replace("\\", "/")
    return s


def normalize_token(value: Any) -> str:
    s = normalize_string(value).lower()
    s = re.sub(r"\s+", "_", s)
    return s


def normalize_numberish(value: Any) -> str:
    """
    Normalize number-like values so 900, 900.0, "900V", "0900V" can be compared more robustly.
    """
    s = normalize_string(value)
    s = s.lower().replace("volts", "").replace("volt", "").replace("v", "")
    s = s.strip("_- ")
    try:
        f = float(s)
        if abs(f - round(f)) < 1e-9:
            return str(int(round(f)))
        return f"{f:.6g}"
    except Exception:
        return normalize_token(value)


def maybe_number(value: Any) -> Any:
    if isinstance(value, (int, float)):
        return value
    s = normalize_string(value)
    try:
        f = float(s)
        if abs(f - round(f)) < 1e-9:
            return int(round(f))
        return f
    except Exception:
        return value


def get_first_present(d: Dict[str, Any], keys: Sequence[str]) -> Any:
    for k in keys:
        if k in d and d[k] is not None:
            return d[k]
    return None


def canonicalize_metadata(raw: Dict[str, Any]) -> Dict[str, Any]:
    out: Dict[str, Any] = dict(raw)

    for canon_key, aliases in CANONICAL_KEY_ALIASES.items():
        value = get_first_present(raw, aliases)
        if value is not None:
            out[canon_key] = value

    out["sense_voltage"] = maybe_number(out.get("sense_voltage")) if out.get("sense_voltage") is not None else None
    out["field_voltage"] = maybe_number(out.get("field_voltage")) if out.get("field_voltage") is not None else None

    return out


def extract_candidate_dicts(obj: Any) -> Iterable[Dict[str, Any]]:
    if isinstance(obj, dict):
        yield obj
        for v in obj.values():
            yield from extract_candidate_dicts(v)
    elif isinstance(obj, list):
        for item in obj:
            yield from extract_candidate_dicts(item)


def load_json(path: Path) -> Optional[Any]:
    try:
        with path.open("r", encoding="utf-8") as f:
            return json.load(f)
    except Exception:
        return None


def make_path_metadata(png_path: Path, input_root: Path) -> Dict[str, Any]:
    """
    Fallback metadata inference from a Garfield-ish directory tree / filename.
    """
    rel = png_path.relative_to(input_root)
    parts = rel.parts

    md: Dict[str, Any] = {
        "png_path": str(png_path),
    }

    stem = png_path.stem

    # Conservative path-based guesses.
    if len(parts) >= 2:
        md.setdefault("batch", parts[0])

    # Common field-debug tree shape:
    # batch / geometry / gas / orientation / run_tag / plot.png
    if len(parts) >= 5:
        md.setdefault("geometry", parts[1])
        md.setdefault("gas", parts[2])
        md.setdefault("orientation", parts[3])

    # Plot name from stem by default.
    md.setdefault("plot_name", stem)

    # Try extracting voltages from directory names.
    joined = "/".join(parts)
    m_sense = re.search(r"Vs(?P<v>-?\d+)", joined)
    if m_sense:
        md.setdefault("sense_voltage", int(m_sense.group("v")))

    m_field = re.search(r"Vf(?P<v>-?\d+)", joined)
    if m_field:
        md.setdefault("field_voltage", int(m_field.group("v")))

    # Also support patterns like voltage_0900V__field_voltage_0000V
    m_sense2 = re.search(r"voltage_(?P<v>-?\d+)V", joined)
    if m_sense2:
        md.setdefault("sense_voltage", int(m_sense2.group("v")))

    m_field2 = re.search(r"field_voltage_(?P<v>-?\d+)V", joined)
    if m_field2:
        md.setdefault("field_voltage", int(m_field2.group("v")))

    return canonicalize_metadata(md)


def find_nearest_jsons(png_path: Path) -> List[Path]:
    candidates: List[Path] = []

    same_dir = list(png_path.parent.glob("*.json"))
    candidates.extend(same_dir)

    stem_match = png_path.with_suffix(".json")
    if stem_match.exists():
        candidates.insert(0, stem_match)

    parent_manifest = png_path.parent / "manifest.json"
    if parent_manifest.exists():
        candidates.insert(0, parent_manifest)

    return list(dict.fromkeys(candidates))


def score_metadata_match(md: Dict[str, Any], png_path: Path) -> int:
    score = 0
    png_str = normalize_string(png_path)
    meta_png = md.get("png_path")
    if meta_png:
        meta_png_str = normalize_string(meta_png)
        if meta_png_str == png_str:
            score += 100
        elif os.path.basename(meta_png_str) == png_path.name:
            score += 50

    plot_name = md.get("plot_name")
    if plot_name and normalize_token(plot_name) == normalize_token(png_path.stem):
        score += 10

    return score


def load_best_metadata_for_png(png_path: Path, input_root: Path) -> Tuple[Optional[Path], Dict[str, Any]]:
    best_md: Dict[str, Any] = {}
    best_score = -1
    best_json: Optional[Path] = None

    for json_path in find_nearest_jsons(png_path):
        obj = load_json(json_path)
        if obj is None:
            continue

        for d in extract_candidate_dicts(obj):
            canon = canonicalize_metadata(d)

            # Must at least smell like plot metadata.
            if (
                canon.get("plot_name") is None
                and canon.get("geometry") is None
                and canon.get("gas") is None
                and canon.get("png_path") is None
            ):
                continue

            score = score_metadata_match(canon, png_path)
            if score > best_score:
                best_score = score
                best_md = canon
                best_json = json_path

    if best_score < 0:
        best_md = make_path_metadata(png_path, input_root)
        best_json = None
    else:
        # Merge in path-inferred fallbacks for missing fields.
        fallback = make_path_metadata(png_path, input_root)
        merged = dict(fallback)
        merged.update(best_md)
        best_md = canonicalize_metadata(merged)
        best_md["png_path"] = str(png_path)

    return best_json, best_md


def collect_plot_records(input_root: Path, debug: bool = False) -> List[PlotRecord]:
    png_paths = sorted(input_root.rglob("*.png"))
    records: List[PlotRecord] = []

    for png_path in png_paths:
        meta_path, md = load_best_metadata_for_png(png_path, input_root)
        md["png_path"] = str(png_path)
        record = PlotRecord(
            png_path=png_path,
            metadata_path=meta_path,
            metadata=md,
        )
        records.append(record)

    if debug:
        info(f"Scanned {len(png_paths)} PNG files under {input_root}")

    return records


def unique_values(records: Sequence[PlotRecord], key: str) -> List[str]:
    vals = []
    for r in records:
        value = r.metadata.get(key)
        if value is not None:
            vals.append(str(value))
    return sorted(set(vals))


def print_unique_values(records: Sequence[PlotRecord], keys: Sequence[str]) -> None:
    for key in keys:
        vals = unique_values(records, key)
        info(f"Unique values for '{key}' ({len(vals)}):")
        for v in vals[:200]:
            print(f"  {v}")
        if len(vals) > 200:
            print("  ...")


def values_match(record_value: Any, requested_value: str, match_mode: str, key: str) -> bool:
    if record_value is None:
        return False

    if key in {"sense_voltage", "field_voltage"}:
        lhs = normalize_numberish(record_value)
        rhs = normalize_numberish(requested_value)
    else:
        lhs = normalize_token(record_value)
        rhs = normalize_token(requested_value)

    if match_mode == "exact":
        return lhs == rhs
    if match_mode == "contains":
        return rhs in lhs
    raise ValueError(f"Unsupported match_mode: {match_mode}")


def nearest_matches(records: Sequence[PlotRecord], key: str, requested_value: str, limit: int = 8) -> List[str]:
    candidates = unique_values(records, key)
    return difflib.get_close_matches(requested_value, candidates, n=limit, cutoff=0.0)


def apply_filter(
    records: Sequence[PlotRecord],
    key: str,
    requested_values: Optional[Sequence[str]],
    match_mode: str,
) -> List[PlotRecord]:
    if not requested_values:
        return list(records)

    out = []
    for r in records:
        rv = r.metadata.get(key)
        if any(values_match(rv, req, match_mode, key) for req in requested_values):
            out.append(r)
    return out


def print_filter_diagnostics(
    before: Sequence[PlotRecord],
    after: Sequence[PlotRecord],
    key: str,
    requested_values: Optional[Sequence[str]],
) -> None:
    if not requested_values:
        return

    info(f"After {key} filter ({','.join(requested_values)}): {len(after)} kept out of {len(before)}")

    if len(after) == 0:
        warn(f"No records survived the '{key}' filter.")
        existing = unique_values(before, key)
        if not existing:
            warn(f"No existing values for key '{key}' were found in the scanned metadata.")
            return

        for req in requested_values:
            suggestions = nearest_matches(before, key, req)
            if suggestions:
                warn(f"Nearest matches for {key}='{req}': {', '.join(suggestions)}")
            else:
                warn(f"No near matches found for {key}='{req}'.")


def build_group_key(record: PlotRecord, group_by: Sequence[str]) -> Tuple[str, ...]:
    vals: List[str] = []
    for key in group_by:
        v = record.metadata.get(key)
        vals.append(str(v) if v is not None else "None")
    return tuple(vals)


def sort_records_for_group(records: Sequence[PlotRecord], vary_key: Optional[str]) -> List[PlotRecord]:
    def keyfunc(r: PlotRecord) -> Tuple[Any, ...]:
        if vary_key:
            primary = r.metadata.get(vary_key)
        else:
            primary = r.metadata.get("plot_name")
        return (
            str(primary),
            str(r.metadata.get("geometry")),
            str(r.metadata.get("gas")),
            str(r.metadata.get("orientation")),
            str(r.metadata.get("sense_voltage")),
            str(r.metadata.get("field_voltage")),
            r.png_path.name,
        )
    return sorted(records, key=keyfunc)


def safe_filename_piece(s: str) -> str:
    s = s.strip()
    s = re.sub(r"[^\w\-.]+", "_", s)
    s = re.sub(r"_+", "_", s)
    return s[:200]


def load_font(size: int) -> ImageFont.ImageFont:
    try:
        return ImageFont.truetype("DejaVuSans.ttf", size=size)
    except Exception:
        return ImageFont.load_default()


def fit_image(im: Image.Image, box_w: int, box_h: int) -> Image.Image:
    src = im.convert("RGB")
    scale = min(box_w / src.width, box_h / src.height)
    new_w = max(1, int(src.width * scale))
    new_h = max(1, int(src.height * scale))
    resized = src.resize((new_w, new_h), Image.Resampling.LANCZOS)

    canvas = Image.new("RGB", (box_w, box_h), color=(255, 255, 255))
    off_x = (box_w - new_w) // 2
    off_y = (box_h - new_h) // 2
    canvas.paste(resized, (off_x, off_y))
    return canvas


def wrap_text(draw: ImageDraw.ImageDraw, text: str, font: ImageFont.ImageFont, width_px: int) -> List[str]:
    words = text.split()
    if not words:
        return [""]

    lines: List[str] = []
    current = words[0]
    for word in words[1:]:
        trial = f"{current} {word}"
        bbox = draw.textbbox((0, 0), trial, font=font)
        if (bbox[2] - bbox[0]) <= width_px:
            current = trial
        else:
            lines.append(current)
            current = word
    lines.append(current)
    return lines


def make_tile_label(record: PlotRecord, vary_key: Optional[str]) -> str:
    pieces: List[str] = []
    if vary_key:
        pieces.append(f"{vary_key}={record.metadata.get(vary_key)}")
    for key in ["plot_name", "geometry", "gas", "orientation", "sense_voltage", "field_voltage"]:
        if vary_key and key == vary_key:
            continue
        val = record.metadata.get(key)
        if val is not None:
            pieces.append(f"{key}={val}")
    return " | ".join(pieces)


def create_contact_sheet(
    records: Sequence[PlotRecord],
    output_path: Path,
    title: str,
    ncols: int,
    tile_width: int,
    tile_height: int,
    vary_key: Optional[str],
) -> None:
    assert ncols >= 1

    records = list(records)
    n = len(records)
    nrows = math.ceil(n / ncols)

    margin = 24
    gap_x = 20
    gap_y = 28
    header_h = 90
    label_h = 90

    page_w = margin * 2 + ncols * tile_width + (ncols - 1) * gap_x
    page_h = margin * 2 + header_h + nrows * (tile_height + label_h) + (nrows - 1) * gap_y

    canvas = Image.new("RGB", (page_w, page_h), color=(245, 245, 245))
    draw = ImageDraw.Draw(canvas)

    title_font = load_font(28)
    label_font = load_font(16)
    small_font = load_font(13)

    draw.text((margin, margin), title, fill=(0, 0, 0), font=title_font)

    sub = f"{n} panel(s)"
    draw.text((margin, margin + 40), sub, fill=(80, 80, 80), font=small_font)

    y0 = margin + header_h

    for idx, record in enumerate(records):
        row = idx // ncols
        col = idx % ncols

        x = margin + col * (tile_width + gap_x)
        y = y0 + row * (tile_height + label_h + gap_y)

        # Tile background
        draw.rectangle(
            [x - 2, y - 2, x + tile_width + 2, y + tile_height + label_h + 2],
            fill=(255, 255, 255),
            outline=(180, 180, 180),
            width=1,
        )

        try:
            with Image.open(record.png_path) as im:
                tile = fit_image(im, tile_width, tile_height)
        except Exception as exc:
            tile = Image.new("RGB", (tile_width, tile_height), color=(255, 230, 230))
            td = ImageDraw.Draw(tile)
            td.text((10, 10), f"Failed to open:\n{record.png_path.name}\n{exc}", fill=(128, 0, 0), font=small_font)

        canvas.paste(tile, (x, y))

        label = make_tile_label(record, vary_key=vary_key)
        lines = wrap_text(draw, label, font=label_font, width_px=tile_width - 12)
        ty = y + tile_height + 8
        for line in lines[:5]:
            draw.text((x + 6, ty), line, fill=(20, 20, 20), font=label_font)
            ty += 18

        draw.text(
            (x + 6, y + tile_height - 18),
            record.png_path.name,
            fill=(70, 70, 70),
            font=small_font,
        )

    output_path.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(output_path)
    info(f"Wrote contact sheet: {output_path}")


def format_group_title(group_by: Sequence[str], group_key: Tuple[str, ...], vary_key: Optional[str]) -> str:
    parts = [f"{k}={v}" for k, v in zip(group_by, group_key)]
    if vary_key:
        parts.append(f"vary={vary_key}")
    return " | ".join(parts)


def format_group_filename(group_by: Sequence[str], group_key: Tuple[str, ...], vary_key: Optional[str]) -> str:
    pieces = []
    for k, v in zip(group_by, group_key):
        pieces.append(f"{safe_filename_piece(k)}__{safe_filename_piece(v)}")
    if vary_key:
        pieces.append(f"vary__{safe_filename_piece(vary_key)}")
    return "__".join(pieces) + ".png"


# -----------------------------------------------------------------------------
# Main
# -----------------------------------------------------------------------------

def main() -> int:
    parser = argparse.ArgumentParser(
        description="Build contact sheets from Garfield field-debug PNG outputs with hardened metadata diagnostics."
    )
    parser.add_argument("--input-root", required=True, type=Path)
    parser.add_argument("--output-dir", required=True, type=Path)

    parser.add_argument("--batches", type=str, default=None)
    parser.add_argument("--geometries", type=str, default=None)
    parser.add_argument("--gases", type=str, default=None)
    parser.add_argument("--orientations", type=str, default=None)
    parser.add_argument("--plot-names", type=str, default=None)

    parser.add_argument("--mode", type=str, default="custom", choices=["custom", "all"])
    parser.add_argument("--group-by", type=str, default="gas,orientation,sense_voltage,field_voltage,plot_name")
    parser.add_argument("--vary-key", type=str, default=None)
    parser.add_argument("--ncols", type=int, default=2)

    parser.add_argument("--match-mode", type=str, default="exact", choices=["exact", "contains"])
    parser.add_argument("--tile-width", type=int, default=700)
    parser.add_argument("--tile-height", type=int, default=500)
    parser.add_argument("--max-groups", type=int, default=None)

    parser.add_argument("--dump-values-only", action="store_true")
    parser.add_argument("--debug", action="store_true")

    args = parser.parse_args()

    input_root: Path = args.input_root
    output_dir: Path = args.output_dir

    if not input_root.exists():
        error(f"Input root does not exist: {input_root}")
        return 2

    batches = parse_csv_arg(args.batches)
    geometries = parse_csv_arg(args.geometries)
    gases = parse_csv_arg(args.gases)
    orientations = parse_csv_arg(args.orientations)
    plot_names = parse_csv_arg(args.plot_names)

    group_by = parse_csv_arg(args.group_by)
    if not group_by:
        error("--group-by must contain at least one key")
        return 2

    info(f"Scanning input root: {input_root}")
    records = collect_plot_records(input_root=input_root, debug=args.debug)
    info(f"Found {len(records)} PNG plot records before filtering")

    diagnostic_keys = [
        "batch",
        "geometry",
        "gas",
        "orientation",
        "plot_name",
        "sense_voltage",
        "field_voltage",
    ]
    print_unique_values(records, diagnostic_keys)

    if args.dump_values_only:
        return 0

    filtered = list(records)

    before = filtered
    filtered = apply_filter(filtered, "batch", batches, args.match_mode)
    print_filter_diagnostics(before, filtered, "batch", batches)

    before = filtered
    filtered = apply_filter(filtered, "geometry", geometries, args.match_mode)
    print_filter_diagnostics(before, filtered, "geometry", geometries)

    before = filtered
    filtered = apply_filter(filtered, "gas", gases, args.match_mode)
    print_filter_diagnostics(before, filtered, "gas", gases)

    before = filtered
    filtered = apply_filter(filtered, "orientation", orientations, args.match_mode)
    print_filter_diagnostics(before, filtered, "orientation", orientations)

    before = filtered
    filtered = apply_filter(filtered, "plot_name", plot_names, args.match_mode)
    print_filter_diagnostics(before, filtered, "plot_name", plot_names)

    info(f"Kept {len(filtered)} PNG plot record(s) after all filters")

    if len(filtered) == 0:
        error("No PNG plot records survived filtering.")
        error("Use --dump-values-only or inspect the unique values printed above.")
        return 1

    if args.mode == "all":
        title = f"{input_root.name} | all records"
        output_path = output_dir / "all_contact_sheet.png"
        create_contact_sheet(
            records=sort_records_for_group(filtered, args.vary_key),
            output_path=output_path,
            title=title,
            ncols=args.ncols,
            tile_width=args.tile_width,
            tile_height=args.tile_height,
            vary_key=args.vary_key,
        )
        return 0

    grouped: Dict[Tuple[str, ...], List[PlotRecord]] = defaultdict(list)
    for r in filtered:
        grouped[build_group_key(r, group_by)].append(r)

    items = sorted(grouped.items(), key=lambda kv: kv[0])

    if args.max_groups is not None:
        items = items[: args.max_groups]

    info(f"Building {len(items)} contact sheet group(s)")

    for group_key, group_records in items:
        group_records_sorted = sort_records_for_group(group_records, args.vary_key)
        title = format_group_title(group_by, group_key, args.vary_key)
        filename = format_group_filename(group_by, group_key, args.vary_key)
        output_path = output_dir / filename

        if args.debug:
            info(f"Group title: {title}")
            info(f"Group size: {len(group_records_sorted)}")

        create_contact_sheet(
            records=group_records_sorted,
            output_path=output_path,
            title=title,
            ncols=args.ncols,
            tile_width=args.tile_width,
            tile_height=args.tile_height,
            vary_key=args.vary_key,
        )

    return 0


if __name__ == "__main__":
    raise SystemExit(main())