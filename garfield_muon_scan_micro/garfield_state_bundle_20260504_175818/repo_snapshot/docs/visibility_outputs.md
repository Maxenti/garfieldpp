// FILE: docs/visibility_outputs.md

# Visibility Scan Outputs

This document describes the files and directories produced by the visibility-scan workflow in `garfield_muon_scan_micro`.

It is meant to answer:

- what gets written by each stage
- where files are expected to live
- which files are inputs to later stages
- how to interpret the main output artifacts

---

# 1. Workflow stages and their outputs

The current workflow has these stages:

1. deterministic scan execution
2. Condor point-job execution
3. result collection
4. visibility map plotting
5. visibility curve plotting
6. ensemble scan execution
7. summary plotting

Not every stage produces the same file types. Some stages produce many per-point outputs, while others produce merged analysis tables or plots.

---

# 2. Deterministic scan execution outputs

Produced by:

- `scripts/scan_visibility_grid.py`
- or indirectly by `scripts/condor/run_visibility_point_job.sh`

The main executable invoked underneath is:

- `build/garfield_cosmic_scope_scan`

## Per-point outputs

For each scan point, the executable can write:

- JSON summary
- per-run summary CSV
- waveform CSV
- manifest append entry

The exact files depend on the config flags:

- `write_json`
- `write_summary_csv`
- `write_waveform_csv`
- `append_manifest`

## Typical deterministic output root

From the example configs:

- `OUT/visibility/air`
- `OUT/visibility/arco2_70_30`
- `OUT/visibility/arco2_75_25`

Inside those roots, the scan driver builds gas- and orientation-specific directories.

A typical point output root looks like:

```text id="npsnuy"
OUT/visibility/arco2_70_30/arco2_70_30/parallel_to_wire/

Within that directory, per-point outputs are named from the run tag.

Per-point filenames

For a run tag like:

visibility_scan_arco2_70_30__arco2_70_30__parallel_to_wire__V1200__r0p2

the expected output files are:

<run_tag>.json
<run_tag>.summary.csv
<run_tag>.waveform.csv

Examples:

visibility_scan_arco2_70_30__arco2_70_30__parallel_to_wire__V1200__r0p2.json
visibility_scan_arco2_70_30__arco2_70_30__parallel_to_wire__V1200__r0p2.summary.csv
visibility_scan_arco2_70_30__arco2_70_30__parallel_to_wire__V1200__r0p2.waveform.csv

If waveform writing is disabled, the waveform CSV will not be present.

If JSON writing is disabled, the collector will not have the main structured summary it expects.

3. Scan manifest outputs

Produced by:

scripts/scan_visibility_grid.py
scripts/scan_visibility_ensemble.py
Manifest location

Deterministic scan manifest:

<output_root>/_scan_manifests/<scan_name>.jsonl

Example:

OUT/visibility/arco2_70_30/_scan_manifests/visibility_scan_arco2_70_30.jsonl

Ensemble scan manifest:

<output_root>/_scan_manifests/<scan_name>__ensemble.jsonl

Example:

OUT/visibility/arco2_70_30/_scan_manifests/visibility_scan_arco2_70_30__ensemble.jsonl
What a manifest record contains

Each manifest line is one JSON object describing one executed point or event.

Typical fields include:

scan name
point index
gas name
gas-file path
geometry name
orientation name
voltage
distance
event seed (ensemble)
output root
run tag
full command
expected output paths
return code
elapsed runtime
status (ok, failed, dry_run)

The manifest is the main input to the collector.

4. Condor submission outputs

Produced by:

scripts/condor/submit_visibility_grid.sh
Submit-time expansion record

The submit script writes an expanded JSONL of submitted points into the chosen log directory:

<logdir>/expanded_points.jsonl

This is useful for debugging what exact points were submitted.

Condor log files

The submit script also writes one set of Condor files per point:

*.out
*.err
*.log
submit_*.sub

Typical directory:

condor_logs/visibility_grid_<timestamp>/

These files are not used by plotting scripts, but they are important for diagnosing failed jobs.

5. Collected analysis outputs

Produced by:

scripts/collect_visibility_results.py
Output directory

Chosen explicitly via:

--output-dir

Typical example:

OUT/visibility/collected
Files written
1. merged_points.csv

Main flat analysis table for successful points.

Typical path:

OUT/visibility/collected/merged_points.csv

This is the primary input for plotting scripts.

2. merged_points.jsonl

Same successful-point content as JSONL.

Typical path:

OUT/visibility/collected/merged_points.jsonl

Useful for downstream scripted analysis or filtering.

3. missing_or_failed_points.jsonl

One JSON object per point that was:

dry-run only
failed at execution
missing expected JSON output
had invalid JSON output

Typical path:

OUT/visibility/collected/missing_or_failed_points.jsonl
4. collection_report.json

Summary counts for the collection stage.

Typical path:

OUT/visibility/collected/collection_report.json
Important note

The collector treats the summary JSON as the authoritative per-run output.
If the JSON file is missing or invalid, that point will not appear in merged_points.csv.

6. Plot outputs: visibility maps

Produced by:

scripts/plot_visibility_maps.py
Typical output root

Example:

OUT/visibility/plots/maps
Files written

One PNG per map type per orientation.

Examples:

visible__parallel_to_wire.png
peak_voltage__parallel_to_wire.png
snr__parallel_to_wire.png
gain__parallel_to_wire.png

visible__transverse_crossing.png
peak_voltage__transverse_crossing.png
snr__transverse_crossing.png
gain__transverse_crossing.png
What each file means
visible__<orientation>.png

Binary visibility map across:

x-axis = distance to wire
y-axis = voltage
one panel per gas
peak_voltage__<orientation>.png

Heatmap of noisy shaped peak voltage.

snr__<orientation>.png

Heatmap of SNR.

gain__<orientation>.png

Heatmap of effective gain.

Additional map types may be added later if needed.

7. Plot outputs: visibility curves

Produced by:

scripts/plot_visibility_curves.py
Typical output root

Example:

OUT/visibility/plots/curves
Files written

One PNG per curve type per orientation.

Examples:

visible_vs_distance__parallel_to_wire.png
peak_voltage_vs_distance__parallel_to_wire.png
snr_vs_distance__parallel_to_wire.png
gain_vs_distance__parallel_to_wire.png
threshold_distance_vs_voltage__parallel_to_wire.png

and similarly for transverse_crossing.

What each file means
visible_vs_distance__<orientation>.png

Visibility as a function of distance, with separate curves for selected voltages.

peak_voltage_vs_distance__<orientation>.png

Peak noisy shaped voltage as a function of distance.

snr_vs_distance__<orientation>.png

SNR as a function of distance.

gain_vs_distance__<orientation>.png

Effective gain as a function of distance.

threshold_distance_vs_voltage__<orientation>.png

Largest distance at which the point is still visible, plotted vs voltage.

This is one of the most useful summary curves from the deterministic map scan.

8. Plot outputs: summary plots

Produced by:

scripts/plot_visibility_summary.py
Typical output root

Example:

OUT/visibility/plots/summary
Files written

One PNG per summary metric per orientation.

Examples:

visible_fraction_vs_voltage__parallel_to_wire.png
median_peak_voltage_vs_voltage__parallel_to_wire.png
median_snr_vs_voltage__parallel_to_wire.png
median_gain_vs_voltage__parallel_to_wire.png
p10_p50_p90_peak_voltage_vs_voltage__parallel_to_wire.png

and similarly for transverse_crossing.

What these plots mean
visible_fraction_vs_voltage__<orientation>.png

Fraction of rows visible at each voltage for each gas.

Interpretation depends on scan type:

deterministic scan: fraction of scanned points visible
ensemble scan: fraction of sampled events visible
median_peak_voltage_vs_voltage__<orientation>.png

Median peak noisy shaped voltage vs voltage.

median_snr_vs_voltage__<orientation>.png

Median SNR vs voltage.

median_gain_vs_voltage__<orientation>.png

Median effective gain vs voltage.

p10_p50_p90_peak_voltage_vs_voltage__<orientation>.png

Percentile band for peak voltage vs voltage.

Useful for understanding spread, not just central tendency.

9. Ensemble scan outputs

Produced by:

scripts/scan_visibility_ensemble.py
Output layout

The ensemble runner uses output roots of the form:

<config.output.output_root>/<gas_name>/ensemble/<orientation_name>/

Example:

OUT/visibility/arco2_70_30/arco2_70_30/ensemble/parallel_to_wire/

Per-event outputs are named with run tags containing:

scan name
gas
ensemble
orientation
voltage
event index
sampled radius
Ensemble manifest

Written to:

<output_root>/_scan_manifests/<scan_name>__ensemble.jsonl

The collector can ingest these manifests the same way it ingests deterministic manifests.

10. Recommended directory layout

A reasonable top-level structure after running the workflow may look like:

OUT/visibility/
  air/
    _scan_manifests/
    air/
      parallel_to_wire/
      transverse_crossing/
      ensemble/
  arco2_70_30/
    _scan_manifests/
    arco2_70_30/
      parallel_to_wire/
      transverse_crossing/
      ensemble/
  arco2_75_25/
    _scan_manifests/
    arco2_75_25/
      parallel_to_wire/
      transverse_crossing/
      ensemble/
  collected/
    merged_points.csv
    merged_points.jsonl
    missing_or_failed_points.jsonl
    collection_report.json
  plots/
    maps/
    curves/
    summary/

This is not enforced by one central script, but it is the intended structure from the example configs and current drivers.

11. Which files feed which later stage
Inputs to collector
scan manifests (*.jsonl)
per-run summary JSON files written by the executable
Inputs to map plots
merged_points.csv
Inputs to curve plots
merged_points.csv
Inputs to summary plots
merged_points.csv

So for plotting, the collected merged CSV is the main stable interface.

12. Most important files to inspect first

If something goes wrong, inspect in this order:

1. Per-run summary JSON

Best source of physics/output truth for a single point.

2. Scan manifest JSONL

Best source of execution truth:

was the point run?
with what command?
what output paths were expected?
did it fail?
3. missing_or_failed_points.jsonl

Best source of collection-stage diagnosis.

4. Condor .out/.err/.log

Best source of batch execution diagnosis.

5. merged_points.csv

Best source for downstream plotting/analysis.

13. File retention recommendations

For a large scan, waveform CSV files can become bulky. A practical strategy is:

keep JSON summaries
keep manifests
keep collected merged tables
keep plots
disable waveform CSV writing unless waveform-level inspection is needed

The JSON summaries and merged tables are the most valuable long-term artifacts.

14. Minimal useful artifact set

If storage becomes an issue, the minimum set worth preserving is:

.gas files used in the study
scan config JSON files
scan manifests
per-run JSON summaries
merged_points.csv
collection_report.json
final plot PNGs

That is enough to reproduce most downstream interpretation.

15. Quick reference
Deterministic manifest
OUT/visibility/<gas>/_scan_manifests/<scan_name>.jsonl
Ensemble manifest
OUT/visibility/<gas>/_scan_manifests/<scan_name>__ensemble.jsonl
Collected merged CSV
OUT/visibility/collected/merged_points.csv
Collected problems
OUT/visibility/collected/missing_or_failed_points.jsonl
Map plots
OUT/visibility/plots/maps/
Curve plots
OUT/visibility/plots/curves/
Summary plots
OUT/visibility/plots/summary/