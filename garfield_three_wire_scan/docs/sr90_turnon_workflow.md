# FILE: docs/Sr90_scope_workflow.md

## Goal
Estimate what HV is required to see a beta-induced signal on a scope with no external amplification, using:
- beta-like straight track segment model (impact parameter b to sense wire),
- tunable clusters/cm and e/cluster,
- Garfield++ microscopic avalanche and induced current,
- conversion to scope voltage through R and/or C load,
- optional bandwidth limitation.

## Recommended run (local)
From repo root:

```bash
./build/three_wire_synth_scan --out sr90_test.root \
  --vmin 500 --vmax 2500 --vstep 200 --nevents 200 \
  --placement beta --field_mode sensepos_field0 \
  --dt_ns 0.1 --nbins 4000 \
  --track_length_cm 2.0 --mean_clusters_per_cm 20 --e_per_cluster_mode poisson --poisson_mean_e 2 \
  --b_min_mm 0.5 --b_max_mm 5.0 --beta_dir_mode isotropic_2d --track_sigma_t_um 100 \
  --write_scope 1 --scope_R_ohm 50 --scope_C_pF 50 --scope_bw_MHz 500 \
  --save_event_waveforms 5
```










```bash id="9a1s2a"
# Build commands
cd /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_three_wire_scan
cd build
make -j 8
```

```bash id="4nfb2r"
# Minimal run that should produce a clearly non-horizontal pulse (S_evt_0000)
./build/three_wire_scan --out test_shaped_singlee.root \
  --vmin 1500 --vmax 1500 --vstep 1 --nevents 3 \
  --dt_ns 0.1 --nbins 5000 \
  --field_mode sensepos_field0 --inject_offset_um 50 \
  --save_event_waveforms 3 \
  --write_shaped 1 --shape_tau_ns 25 \
  --diag 1 --diag_dir diag_singlee_V1500 \
  --diag_cell 1 --diag_potential 1 --diag_efield 1 --diag_drift 1 \
  --diag_quick_exit 1
```

```bash id="2s7q7z"
# Run analyzer to generate pulse_waveforms.pdf including shaped pulses
python3 scripts/analyze_threewire_root.py test_shaped_singlee.root
```

```bash id="d4zv9e"
# If you want a more “summer-like” look, increase mean_gain and enable polya weights:
./build/three_wire_scan --out test_shaped_polya.root \
  --vmin 1500 --vmax 1500 --vstep 1 --nevents 3 \
  --dt_ns 0.1 --nbins 5000 \
  --field_mode sensepos_field0 --inject_offset_um 50 \
  --save_event_waveforms 3 \
  --write_shaped 1 --shape_tau_ns 25 \
  --shape_use_polya 1 --shape_polya_theta 2.0 --shape_mean_gain 10000 --shape_seed 12345 \
  --diag 1 --diag_dir diag_polya_V1500 \
  --diag_cell 1 --diag_potential 1 --diag_efield 1 --diag_drift 1 \
  --diag_quick_exit 1
```

**What you should see now:**

* In the ROOT file under `V_1500/events/`:

  * `I_evt_0000` may still look small/flat
  * `S_evt_0000` should show a **clear pulse shape** (non-horizontal) because it’s explicitly shaped from arrival times
* Diagnostics PDFs/PNGs in `diag_*`:

  * `*_potential_contour.*`
  * `*_efield_lines.*` (or E-field contour fallback)
  * `*_drift.*`

If you want the shaped pulse to be in physical units (e.g., volts into 50 Ω with a bandwidth), say what scope model you want (50 Ω vs high-Z + capacitance), and I’ll add `V_R` / `V_C` shaped outputs alongside `S*`.



