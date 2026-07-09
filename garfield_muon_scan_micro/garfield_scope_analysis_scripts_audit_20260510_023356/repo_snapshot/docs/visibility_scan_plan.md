// FILE: docs/visibility_scan_plan.md

# Visibility Scan Plan

This document defines the intended workflow for the visibility study in `garfield_muon_scan_micro`.

It covers:

- what is being scanned
- what each script does
- recommended execution order
- what outputs to expect
- what plots answer which physics / engineering questions

---

# 1. Study goal

The visibility study is meant to answer:

- for a given gas, voltage, and muon trajectory geometry, does the detector produce a visible signal?
- how does visibility change with distance from the sense wire?
- how does visibility change with voltage?
- how do `air`, `arco2_70_30`, and `arco2_75_25` compare?
- for sampled trajectories, what fraction of events are visible?

The study is split into two levels:

1. **deterministic map scan**
   - controlled scan over voltage, distance-to-wire, and orientation
   - produces visibility maps and threshold curves

2. **ensemble scan**
   - sampled trajectories
   - produces visibility fractions and summary statistics

---

# 2. Inputs and scan axes

## Gases
Current supported gases for the visibility study:

- `air`
- `arco2_70_30`
- `arco2_75_25`

Each scan config uses an explicit `.gas` file path and passes it through `--gas-file`.

## Voltage
Recommended first-pass voltage range:

- `0 V` to `2000 V`
- `100 V` step size

Later, finer studies can use smaller steps near threshold regions.

## Distance to sense wire
The deterministic scan uses a list of closest-approach distances to the sense wire.

Default example list:

- `0.02`
- `0.05`
- `0.1`
- `0.2`
- `0.5`
- `1.0`
- `1.5`
- `2.0`
- `2.5`
- `3.0`
- `3.5`
- `4.0`
- `4.5`

These should remain physically inside the active region and away from the exact wire surface.

## Orientation families
The example configs include two trajectory families:

### `parallel_to_wire`
- controlled, near-wire radial study
- short track length
- uses `--disable-auto-track-length`

This is the cleanest mode for understanding visibility as a function of distance.

### `transverse_crossing`
- more realistic crossing-like study
- longer path through the gas
- leaves automatic geometry-limited behavior enabled

This is more representative of a full-cell traversal but is usually slower.

---

# 3. Config files

## Schema
- `examples/schemas/visibility_scan_config.schema.json`

Defines the expected structure for all scan configs.

## Example configs
- `examples/visibility_scan_air.json`
- `examples/visibility_scan_arco2_70_30.json`
- `examples/visibility_scan_arco2_75_25.json`

Each config specifies:

- scan metadata
- gas name and gas-file path
- geometry
- voltage grid
- distance grid
- orientations
- scope parameters
- visibility thresholds
- waveform window

---

# 4. Scripts and roles

## Deterministic scan driver
- `scripts/scan_visibility_grid.py`

Reads one config and expands:

- gas
- voltage
- distance
- orientation

into one executable command per point.

Writes a manifest JSONL describing what was run.

## Condor wrappers
- `scripts/condor/run_visibility_point_job.sh`
- `scripts/condor/submit_visibility_grid.sh`

Used to submit deterministic scan points as one Condor job per point.

## Collector
- `scripts/collect_visibility_results.py`

Reads one or more scan manifests, locates produced JSON outputs, and writes merged analysis tables:

- merged CSV
- merged JSONL
- missing / failed records
- collection summary report

## Deterministic map plotting
- `scripts/plot_visibility_maps.py`
- `scripts/plot_visibility_curves.py`

These operate on the merged CSV.

## Ensemble scan driver
- `scripts/scan_visibility_ensemble.py`

Samples trajectories instead of scanning a fixed distance grid.

## Summary plotting
- `scripts/plot_visibility_summary.py`

Produces summary-level plots such as:

- visible fraction vs voltage
- median peak voltage vs voltage
- median SNR vs voltage
- median gain vs voltage

---

# 5. Recommended execution order

## Step 1: run deterministic scan(s)
Run one gas first to validate the workflow, then all three.

Example local dry run:

```bash
python scripts/scan_visibility_grid.py \
  --config examples/visibility_scan_arco2_70_30.json \
  --exe ./build/garfield_cosmic_scope_scan \
  --dry-run

Example actual run:

python scripts/scan_visibility_grid.py \
  --config examples/visibility_scan_arco2_70_30.json \
  --exe ./build/garfield_cosmic_scope_scan
Step 2: submit large deterministic scans on Condor

Use the submit script when the point count becomes large.

Example:

bash scripts/condor/submit_visibility_grid.sh \
  --config /abs/path/to/examples/visibility_scan_arco2_70_30.json \
  --exe /abs/path/to/build/garfield_cosmic_scope_scan \
  --job-flavour nextweek \
  --request-memory "8 GB"
Step 3: collect results

Merge outputs into one normalized table.

Example:

python scripts/collect_visibility_results.py \
  --manifest-glob 'OUT/visibility/**/_scan_manifests/*.jsonl' \
  --output-dir OUT/visibility/collected
Step 4: make deterministic plots

Heatmaps:

python scripts/plot_visibility_maps.py \
  --input-csv OUT/visibility/collected/merged_points.csv \
  --output-dir OUT/visibility/plots/maps

Curves:

python scripts/plot_visibility_curves.py \
  --input-csv OUT/visibility/collected/merged_points.csv \
  --output-dir OUT/visibility/plots/curves
Step 5: run ensemble scan

Example:

python scripts/scan_visibility_ensemble.py \
  --config examples/visibility_scan_arco2_70_30.json \
  --exe ./build/garfield_cosmic_scope_scan \
  --events-per-setting 50 \
  --seed 12345
Step 6: re-collect and make summary plots

After ensemble outputs are collected into the merged table:

python scripts/plot_visibility_summary.py \
  --input-csv OUT/visibility/collected/merged_points.csv \
  --output-dir OUT/visibility/plots/summary
6. What each plot means
Visibility maps

Produced by plot_visibility_maps.py.

Axes:

x = distance to wire
y = voltage

Useful for seeing:

visible / invisible regions
gas comparison across the full voltage-distance plane
approximate threshold boundaries
Visibility curves

Produced by plot_visibility_curves.py.

Useful for seeing:

visibility vs distance at fixed voltages
peak voltage vs distance
SNR vs distance
gain vs distance
threshold distance vs voltage
Summary plots

Produced by plot_visibility_summary.py.

Useful for seeing:

visible fraction vs voltage
central tendency of signal size vs voltage
compact comparison across gases
7. Recommended first-pass study

For the first full pass:

use all 3 gases
use 0–2000 V in 100 V steps
use the default distance list
use both example orientations
run deterministic scans first
produce merged tables
inspect heatmaps and threshold curves
only then start ensemble sampling

This gives a solid baseline before investing in large sampled studies.

8. Important interpretation notes
Controlled scan vs realistic scan

The parallel_to_wire scan is a controlled diagnostic study. It is excellent for understanding trends with distance and voltage, but it is not by itself a full cosmic-ray realism study.

The transverse_crossing and later ensemble scans are closer to “what fraction of random trajectories are visible?”

Visibility is electronics-dependent

The visible / not visible classification depends on:

termination
bandwidth
noise
chosen peak threshold
chosen SNR threshold

Changing those settings changes the answer.

Gas-file override is intentional

The current workflow uses --gas-file explicitly so that scan behavior is controlled by known .gas files rather than preset cache-name lookup.

9. Recommended next improvements after the current workflow

These are not required for the current version, but they are sensible future enhancements:

Condor submitter for ensemble runs
collector support for tagging deterministic vs ensemble rows explicitly
optional runtime plots / profiling summaries
angle-distribution sampling closer to a cosmic model
more physically motivated distance sampling near threshold regions
automatic safe radial grid generation from geometry
combined comparison figures across orientations
10. Minimal command checklist
Deterministic local scan
python scripts/scan_visibility_grid.py \
  --config examples/visibility_scan_air.json \
  --exe ./build/garfield_cosmic_scope_scan
Deterministic Condor submission
bash scripts/condor/submit_visibility_grid.sh \
  --config /abs/path/to/examples/visibility_scan_air.json \
  --exe /abs/path/to/build/garfield_cosmic_scope_scan
Collect
python scripts/collect_visibility_results.py \
  --manifest-glob 'OUT/visibility/**/_scan_manifests/*.jsonl' \
  --output-dir OUT/visibility/collected
Heatmaps
python scripts/plot_visibility_maps.py \
  --input-csv OUT/visibility/collected/merged_points.csv \
  --output-dir OUT/visibility/plots/maps
Curves
python scripts/plot_visibility_curves.py \
  --input-csv OUT/visibility/collected/merged_points.csv \
  --output-dir OUT/visibility/plots/curves
Ensemble
python scripts/scan_visibility_ensemble.py \
  --config examples/visibility_scan_air.json \
  --exe ./build/garfield_cosmic_scope_scan \
  --events-per-setting 50
Summary
python scripts/plot_visibility_summary.py \
  --input-csv OUT/visibility/collected/merged_points.csv \
  --output-dir OUT/visibility/plots/summary