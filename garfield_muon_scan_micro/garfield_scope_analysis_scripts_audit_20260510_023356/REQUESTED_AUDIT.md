# Garfield scope/geometry comparison audit bundle

Purpose:
- Review existing analysis/plotting scripts.
- Identify what can be reused for visualizing grounded-field-wire vs single-wire scope comparisons.
- Current target observables:
  - shaped_peak_V
  - scope_snr
  - visible
  - effective_gain
  - wire_surface_field_kV_per_cm
  - collected_charge_C
  - event-by-event ground/single ratios

Important context:
- Use macroscopic mode for garfield_cosmic_scope_scan scope/SNR production.
- Use field_debug_visualizer for microscopic transport/path diagnostics.
- Raw seed catalogs currently need finite-track filtering before replay.
- Preferred comparison unit is event_idx-split replay, not raw multi-event summed replay.

Bundle created:
2026-05-10T02:34:12+02:00
