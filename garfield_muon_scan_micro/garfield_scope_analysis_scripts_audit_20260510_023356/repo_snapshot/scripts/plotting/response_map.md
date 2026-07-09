This plotting script is a good **v0 companion** for the current `idea_response_map` output. It expects the existing bin-level CSV columns, makes core `r × phi` heatmaps, writes summary tables, and can produce comparison curves when multiple values of B field / angle / voltage remain after filtering. The required inputs match the current C++ response-map CSV schema. 

The main thing I would do before using it heavily is add one small safety improvement: **only make heatmaps for a single unique scan point**. Right now, if you pass an unfiltered CSV containing multiple `track_angle_deg` or `magnetic_field_T` values, the pivot averages them together. That is not necessarily wrong, but it can hide real scan-axis dependence.

## Recommended usage for one baseline response-map output

First find your CSV:

```bash
export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export OUT=/eos/user/c/cglenn/garfield_OUT/idea_response_map_v0

find "$OUT" -name "response_map.csv" | sort
```

Then plot one specific operating point:

```bash
export CSV=/path/to/response_map.csv
export PLOT_OUT="$(dirname "$CSV")/plots"

python3 "$REPO/scripts/analysis/plot_idea_response_map.py" \
  --input-csv "$CSV" \
  --output-dir "$PLOT_OUT" \
  --geometry idea_single_cell_25um_carbon_sense \
  --gas arco2_85_15 \
  --sense-voltage 1000 \
  --field-voltage -300 \
  --bfield 0 \
  --track-angle 0
```

Expected products:

```text
geom_idea_single_cell_25um_carbon_sense__gas_arco2_85_15__Vs_1000.0__Vf_-300.0__B_0.0__ang_0.0__success_fraction.png
...__dead_region_fraction.png
...__dead_region_flag.png
...__mean_drift_time_ns.png
...__rms_drift_time_ns.png
...__summary_table.csv
...__summary_table.json
```

## If you want comparison curves

Do **not** filter on the axis you want to compare. For example, compare track angles while holding voltage and B fixed:

```bash
python3 "$REPO/scripts/analysis/plot_idea_response_map.py" \
  --input-csv "$CSV" \
  --output-dir "$PLOT_OUT/compare_angles" \
  --geometry idea_single_cell_25um_carbon_sense \
  --gas arco2_85_15 \
  --sense-voltage 1000 \
  --field-voltage -300 \
  --bfield 0
```

Compare B fields while holding angle fixed:

```bash
python3 "$REPO/scripts/analysis/plot_idea_response_map.py" \
  --input-csv "$CSV" \
  --output-dir "$PLOT_OUT/compare_bfield" \
  --geometry idea_single_cell_25um_carbon_sense \
  --gas arco2_85_15 \
  --sense-voltage 1000 \
  --field-voltage -300 \
  --track-angle 0
```

## Minimal patch I recommend

Add this helper:

```python
def warn_if_heatmap_averages_scan_axes(df: pd.DataFrame) -> None:
    axes = [
        "geometry_name",
        "gas_source",
        "sense_voltage_V",
        "field_voltage_V",
        "magnetic_field_T",
        "track_angle_deg",
    ]
    varying = []
    for c in axes:
        if c in df.columns:
            n = df[c].dropna().nunique()
            if n > 1:
                varying.append((c, n))
    if varying:
        msg = ", ".join(f"{c}={n}" for c, n in varying)
        print(
            "[warning] heatmaps will average over remaining scan axes: "
            f"{msg}. For single-condition heatmaps, pass filters such as "
            "--bfield and --track-angle."
        )
```

Then call it just before:

```python
plot_all_core_heatmaps(sub, out_dir, stem)
```

like this:

```python
warn_if_heatmap_averages_scan_axes(sub)
plot_all_core_heatmaps(sub, out_dir, stem)
```

This keeps the script flexible while preventing accidental “averaged-over-angle” plots from being mistaken as a single physical response map.

## My recommendation

Use this script now as the **v0 plotting path**, then the next C++ upgrade should add terminal-wire/catchment fractions. Once those columns exist, this plotter can be extended with:

```text
terminal_wire_entropy / ambiguity map
wrong_sense_fraction map
lost_fraction map
field_wire_fraction map
delta_z RMS map
path_length mean/RMS map
avalanche electron count / gain-proxy map
```

That is the point where the response map becomes a strong CFDCH design product rather than just a basic dead-region/drift-time map.
