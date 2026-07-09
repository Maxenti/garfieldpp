# Baseline Reference-Cell Garfield Response Study

## Purpose

This note defines and records the **baseline Garfield reference-cell response study** for the CFDCH / IDEA-like drift-cell R&D workflow.

The purpose of this baseline is to provide one clean, reproducible reference case that can be used to:

- validate the current Garfield seed-catalog → replay → merge workflow,
- extract first response observables for one IDEA-like local cell environment,
- establish a comparison point for later response-map campaigns,
- inform future Garfield-aware digitizer design,
- and connect local transport behavior to both prototype CFDCH questions and future IDEA DCH simulation work. :contentReference[oaicite:1]{index=1}

This baseline is **not** intended to answer all geometry/gas/B-field questions. It is the first locked reference point.

---

## Baseline configuration

### Geometry choice

The baseline uses:

- `geometry = idea_cells_3x3`

rather than an isolated single-cell toy.

This is intentional. The 3x3 patch preserves a more realistic local neighbor environment for the central/reference cell than an isolated one-cell setup. It therefore gives more meaningful local catchment boundaries and field shaping for a future IDEA-like response map, while still being small enough to analyze cleanly. :contentReference[oaicite:2]{index=2}

### Locked baseline parameters

- **Geometry:** `idea_cells_3x3`
- **Gas:** `arco2_85_15`
- **Sense voltage:** `1000 V`
- **Field voltage:** `-300 V`
- **Track type:** local transverse crossing
- **Track start:** `x0 = -0.8 cm`, `y0 = 0.0 cm`, `z0 = 0.0 cm`
- **Track direction:** `(dx, dy, dz) = (1, 0, 0)`
- **Track length:** `1.6 cm`

This case is treated as a **reference-cell baseline** using the local central/near-central region of the IDEA-like 3x3 patch.

---

## Workflow

The baseline workflow is:

1. generate a seed catalog from the locked Garfield track configuration,
2. replay the seeds in Condor batches,
3. merge batch outputs into merged drift/collision products,
4. summarize the merged outputs into detector-response metrics.

This follows the working chain already established for the project:

- seed catalog generation,
- replay in seed batches,
- merged drift JSONL,
- merged collision JSONL,
- first transport summaries. :contentReference[oaicite:3]{index=3}

---

## Reproduction commands

### 1. Seed catalog generation

```bash
export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export FD_EXE=$REPO/build/field_debug_visualizer

bash "$REPO/scripts/condor/submit_field_debug_seed_catalog_job.sh" \
  --exe "$FD_EXE" \
  --geometry-name idea_cells_3x3 \
  --gas-name arco2_85_15 \
  --gas-file "$REPO/gas_cache/arco2_85_15.gas" \
  --sense-voltage-V 1000 \
  --field-voltage-V -300 \
  --x0-cm -0.8 \
  --y0-cm 0.0 \
  --z0-cm 0.0 \
  --dx 1 \
  --dy 0 \
  --dz 0 \
  --track-length-cm 1.6 \
  --output-dir "$REPO/OUT/field_debug/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local" \
  --run-tag baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local \
  --seed-catalog-filename seed_catalog.jsonl \
  --max-plotted-avalanche-seeds 100 \
  --threads 1 \
  --no-cell \
  --no-equipotentials \
  --no-field-map \
  --no-potential-map \
  --no-field-lines \
  --no-drift-lines \
  --no-radial-profiles \
  --debug
2. Seed replay campaign
export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export FD_EXE=$REPO/build/field_debug_visualizer

bash "$REPO/scripts/condor/submit_field_debug_seed_replay_job.sh" \
  --exe "$FD_EXE" \
  --geometry-name idea_cells_3x3 \
  --gas-name arco2_85_15 \
  --gas-file "$REPO/gas_cache/arco2_85_15.gas" \
  --sense-voltage-V 1000 \
  --field-voltage-V -300 \
  --x0-cm -0.8 \
  --y0-cm 0.0 \
  --z0-cm 0.0 \
  --dx 1 \
  --dy 0 \
  --dz 0 \
  --track-length-cm 1.6 \
  --output-dir "$REPO/OUT/field_debug/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local/replay" \
  --run-tag baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local \
  --seed-catalog-input "$REPO/OUT/field_debug/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local/seed_catalog.jsonl" \
  --seed-count 10 \
  --threads 1 \
  --draw-avalanche-lines \
  --export-avalanche-endpoints \
  --export-avalanche-collisions \
  --export-avalanche-drift-lines \
  --avalanche-endpoints-filename avalanche_endpoints.csv \
  --avalanche-collisions-filename avalanche_collisions.jsonl \
  --avalanche-drift-lines-filename avalanche_drift_lines.jsonl \
  --avalanche-export-micro-only \
  --no-radial-profiles \
  --debug
3. Merge replay batches
export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro

python3 "$REPO/scripts/plotting/merge_field_debug_seed_batches.py" \
  --input-root "$REPO/OUT/field_debug/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local/replay" \
  --output-dir "$REPO/OUT/field_debug/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local/merged" \
  --verbose
4. Baseline summary extraction
export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export BASE=$REPO/OUT/field_debug/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local

python3 "$REPO/scripts/analysis/summarize_field_debug_baseline.py" \
  --drift-jsonl "$BASE/merged/merged_avalanche_drift_lines.jsonl" \
  --collisions-jsonl "$BASE/merged/merged_avalanche_collisions.jsonl" \
  --endpoints-csv "$BASE/merged/merged_avalanche_endpoints.csv" \
  --output-dir "$BASE/summary" \
  --verbose
5. Baseline plotting
export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export BASE=$REPO/OUT/field_debug/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local

python3 "$REPO/scripts/analysis/plot_field_debug_baseline.py" \
  --summary-json "$BASE/summary/baseline_summary.json" \
  --seed-terminal-summary-csv "$BASE/summary/seed_terminal_summary.csv" \
  --terminal-wire-counts-csv "$BASE/summary/terminal_wire_counts.csv" \
  --output-dir "$BASE/summary/plots" \
  --title-prefix "Baseline IDEA-like 3x3 response" \
  --verbose
Output layout

The baseline output tree is expected to look like:

OUT/field_debug/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local/
  seed_catalog.jsonl
  replay/
    seed_batches/
      batch_00000_00009/
      batch_00010_00019/
      ...
  merged/
    merged_avalanche_drift_lines.jsonl
    merged_avalanche_collisions.jsonl
    merged_avalanche_endpoints.csv
  summary/
    baseline_summary.json
    baseline_summary.csv
    terminal_wire_counts.csv
    seed_terminal_summary.csv
    collisions_summary.csv
    plots/
      delta_z_hist.png
      abs_delta_z_hist.png
      path_length_hist.png
      abs_delta_z_vs_path_length.png
      seed_xy_by_terminal_wire.png
      seed_xy_by_abs_delta_z.png
      terminal_wire_counts.png
      terminal_wire_fractions.png
      baseline_summary_panel.png
Baseline observables

The baseline summary package should report, at minimum:

Catchment / collection
total matched seeds,
terminal-wire counts,
terminal-wire fractions.
Transport
drift path length mean / RMS / p90 / p95,
delta_z mean / RMS,
|delta_z| median / p90 / p95.
Optional microscopic summary
electrons per seed,
points per seed,
points per electron,

if the merged collisions JSONL is available and clean enough to summarize.

These match the intended “baseline Garfield cell-response study” deliverable for one reference cell.

Current baseline interpretation
Status of the workflow

The following are considered established for this baseline:

seed catalog generation works,
replay in seed batches works,
merged drift JSONL works,
merged collisions JSONL works,
baseline summary metrics can be extracted.

So the basic Garfield reference-cell workflow is now functional at the level needed for deliverable 1.

Catchment interpretation

For the current baseline, terminal-wire assignment is dominated by a single sense wire, with only a very small minority of seeds ending on a neighboring wire.

This means the baseline case is best interpreted as:

a reference-cell / local catchment-domain study,
not yet a broad multi-cell response-map case.

That is acceptable and useful for deliverable 1.

Longitudinal wandering (delta_z)

The baseline merged drift study indicates non-negligible longitudinal wandering along the wire direction.

The important interpretation is:

this looks physically plausible as a transport / diffusion-like effect,
it is worth characterizing,
but for an axial-cell timing hit, Garfield terminal z should not automatically be promoted to a directly measured hit z coordinate in the digitizer.

Instead, the delta_z behavior should be treated as:

a hidden transport effect,
a nuisance summary,
or later an uncertainty source in a Garfield-informed digitizer.

This is one of the main conclusions of the baseline study.

Why this baseline matters

This baseline is the first formal bridge from:

Garfield debugging / trajectory export development

to:

usable detector-response products.

It supports the next planned steps:

local response-map campaigns versus seed position / side / angle / B / gas,
digitizer-facing lookup products for a Garfield-informed IDEA DCH digitizer,
prototype CFDCH-specific analysis outputs such as catchment/dead-zone and transport-nuisance studies,
later comparison of old vs Garfield-informed digitization/reconstruction.
Limitations of the baseline

This baseline should not be overinterpreted.

It is one local case

The baseline uses one geometry / gas / voltage / trajectory configuration only.

It is mostly one-cell catchment

The current reference trajectory mostly probes one local drift basin.

It is not yet a response map

No systematic scan over local seed position / angle / B / gas is included here.

It is not yet a digitizer product

The outputs are summary observables, not yet finalized lookup tables.