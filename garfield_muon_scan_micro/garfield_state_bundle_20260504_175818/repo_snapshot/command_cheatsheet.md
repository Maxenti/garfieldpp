cmake -S . -B build -DGCSS_USE_MT_ENGINE=ON
cmake --build build -j

-------------------------------------

1. Baseline seed catalog command

-------------------------------------


export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export FD_EXE=$REPO/build/field_debug_visualizer

bash "$REPO/scripts/condor/submit_field_debug_seed_catalog_job.sh" \
  --exe "$FD_EXE" \
  --geometry-name idea_cells_3x3 \
  --gas-name arco2_85_15 \
  --gas-file "$REPO/gas_cache/arco2_85_15.gas" \
  --sense-voltage-V 1000 \
  --field-voltage-V -300 \
  --x0-cm -0.35 \
  --y0-cm 0.0 \
  --z0-cm 0.0 \
  --dx 1 \
  --dy 0 \
  --dz 0 \
  --track-length-cm 1.6 \
  --output-dir "$REPO/OUT/field_debug/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_rightshift_rerun1000" \
  --run-tag baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_rightshift_rerun1000 \
  --seed-catalog-filename seed_catalog.jsonl \
  --max-plotted-avalanche-seeds 1000 \
  --threads 1 \
  --no-cell \
  --no-equipotentials \
  --no-field-map \
  --no-potential-map \
  --no-field-lines \
  --no-drift-lines \
  --no-radial-profiles \
  --debug




------------------------------
2. Baseline replay command

This replay submitter now auto-counts seeds in the catalog and submits all jobs needed, with --seed-count interpreted as seeds per job. That is exactly how the updated replay script works
------------------------------
$EOS_BASE/garfield_OUT/
export EOS_BASE=/eos/user/c/cglenn/


export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export FD_EXE=$REPO/build/field_debug_visualizer
export EOS_BASE=/eos/user/c/cglenn/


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
  --output-dir "$EOS_BASE/garfield_OUT/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local_rerun1000/replay" \
  --run-tag baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local_rerun1000 \
  --seed-catalog-input "/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/field_debug/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local_rerun1000/seed_catalog.jsonl" \
  --seed-count 1 \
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



-------------------------------
3. Baseline merge command
-------------------------------

export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro

python3 "$REPO/scripts/plotting/merge_field_debug_seed_batches.py" \
  --input-root "$REPO/OUT/field_debug/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local/replay" \
  --output-dir "$REPO/OUT/field_debug/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local/merged" \
  --verbose


------------------------------
4. Summarize field debug baseline
------------------------------

export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export BASE=$REPO/OUT/field_debug/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local

python3 "$REPO/scripts/analysis/summarize_field_debug_baseline.py" \
  --drift-jsonl "$BASE/merged/merged_avalanche_drift_lines.jsonl" \
  --collisions-jsonl "$BASE/merged/merged_avalanche_collisions.jsonl" \
  --endpoints-csv "$BASE/merged/merged_avalanche_endpoints.csv" \
  --output-dir "$BASE/summary" \
  --verbose


--------------------------------
5. Plot field debug baseline
--------------------------------  

export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export BASE=$REPO/OUT/field_debug/baseline_idea3x3_arco2_85_15_vs1000_vfminus300_transverse_local

python3 "$REPO/scripts/analysis/plot_field_debug_baseline.py" \
  --summary-json "$BASE/summary/baseline_summary.json" \
  --seed-terminal-summary-csv "$BASE/summary/seed_terminal_summary.csv" \
  --terminal-wire-counts-csv "$BASE/summary/terminal_wire_counts.csv" \
  --output-dir "$BASE/summary/plots" \
  --title-prefix "Baseline IDEA-like 3x3 response" \
  --verbose


--------------------------------
















































########################################################################################################
########################################################################################################

########################################################################################################

########################################################################################################

########################################################################################################

########################################################################################################

########################################################################################################

########################################################################################################

########################################################################################################

########################################################################################################


export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export IN=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/Avalanche_vis/field_debug/fd_macro_onepoint_seeded_export_vs1000_vf600/nine_wire_basic_7p7um_carbon_0p3um_nickel_sense/arco2_85_15/transverse_crossing/field_debug__arco2_85_15__nine_wire_basic_7p7um_carbon_0p3um_nickel_sense__transverse_crossing__Vs1000__Vfm600__r0p1/avalanche_collisions.jsonl

export OUTBASE=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/Avalanche_vis/field_debug/fd_macro_onepoint_seeded_export_vs1000_vf600/nine_wire_basic_7p7um_carbon_0p3um_nickel_sense/arco2_85_15/transverse_crossing/field_debug__arco2_85_15__nine_wire_basic_7p7um_carbon_0p3um_nickel_sense__transverse_crossing__Vs1000__Vfm600__r0p1/avalanche


single_wire_centered_25um_carbon_fiber
single_wire_centered_7p7um_carbon_0p3um_nickel

three_wire_basic_25um_carbon_sense 
three_wire_basic_7p7um_carbon_0p3um_nickel_sense 

five_wire_basic_25um_carbon_sense 
five_wire_basic_7p7um_carbon_0p3um_nickel_sense 

seven_wire_basic_25um_carbon_sense 
seven_wire_basic_7p7um_carbon_0p3um_nickel_sense 

nine_wire_basic_25um_carbon_sense 
nine_wire_basic_7p7um_carbon_0p3um_nickel_sense


idea_single_cell_25um_carbon_sense
idea_single_cell_7p7um_carbon_0p3um_nickel_sense





export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export SCAN_EXE=$REPO/build/garfield_cosmic_scope_scan
export OUTROOT=$REPO/OUT/vis_IDEA/readout_mode_all_macro_rowscan

mkdir -p "$OUTROOT"

"$SCAN_EXE" \
  --geometry-name idea_cells_3x3 \
  --gas-name arco2_85_15 \
  --gas-file "$REPO/gas_cache/arco2_85_15.gas" \
  --sense-voltage-V 1000 \
  --field-voltage-V -300 \
  --readout-mode all \
  --primary-readout-wire-label sense_r1_c1 \
  --x0-cm 0.0 \
  --y0-cm -1.3 \
  --z0-cm 0.0 \
  --dx 1.0 \
  --dy 0.0 \
  --dz 0.0 \
  --track-length-cm 2.0 \
  --outer-radius-cm 5.0 \
  --half-length-cm 5.0 \
  --sensor-radius-cm 5.0 \
  --electron-transport-mode macroscopic \
  --termination-ohm 50 \
  --bandwidth-Hz 500000000 \
  --noise-rms-V 0.001 \
  --minimum-visible-peak-V 0.005 \
  --minimum-visible-snr 5.0 \
  --t-start-ns 0.0 \
  --t-end-ns 80.0 \
  --t-step-ns 1.0 \
  --output-root "$OUTROOT" \
  --run-tag "idea3x3_rowscan_y0_neg1.3" \
  --enable-multithreading true \
  --n-threads 8 \
  --n-events 1 \
  --mt-chunk-size 2 \
  --average-events true \
  --disable-ion-drift \
  --add-noise \
  --debug







export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export FD_EXE=$REPO/build/field_debug_visualizer

bash "$REPO/scripts/condor/submit_field_debug_family.sh" \
  --exe "$FD_EXE" \
  --mode micro \
  --geometries idea_cells_3x3 \
  --gases arco2_85_15 \
  --field-voltages -300 \
  --volt-start 1000 \
  --volt-stop 1000 \
  --volt-step 100 \
  --distances 0.5 \
  --batch-prefix idea3x3_mt_micro_actual_track_largerview3_2seed \
  --output-root "$REPO/OUT/field_debug/IDEA" \
  --job-flavour nextweek \
  --request-memory "12 GB" \
  --request-cpus 1 \
  --threads 1 \
  --events 1 \
  --view-radius-cm 2 \
  --n-field-samples 400 \
  --draw-avalanche-lines \
  --max-plotted-avalanche-seeds 2 \
  --export-avalanche-endpoints \
  --export-avalanche-collisions \
  --export-avalanche-drift-lines \
  --avalanche-endpoints-filename avalanche_endpoints_test.csv \
  --avalanche-collisions-filename avalanche_collisions_test.jsonl \
  --avalanche-drift-lines-filename avalanche_drift_lines_test.jsonl \
  --avalanche-export-micro-only \
  --include-transverse \
  --no-radial-profiles \
  --debug









  

export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export FD_EXE=$REPO/build/field_debug_visualizer

bash "$REPO/scripts/condor/submit_field_debug_family.sh" \
  --exe "$FD_EXE" \
  --mode micro \
  --geometries idea_cells_3x3 \
  --gases arco2_85_15 \
  --field-voltages -300 \
  --volt-start 1000 \
  --volt-stop 1000 \
  --volt-step 100 \
  --distances 0.5 \
  --batch-prefix idea3x3_transverse_explicit \
  --output-root "$REPO/OUT/field_debug/IDEA" \
  --include-transverse \
  --threads 1 \
  --events 1 \
  --view-radius-cm 2 \
  --draw-avalanche-lines \
  --max-plotted-avalanche-seeds 2 \
  --export-avalanche-endpoints \
  --export-avalanche-collisions \
  --export-avalanche-drift-lines \
  --avalanche-export-micro-only \
  --no-radial-profiles \
  --debug \
  --transverse-x0-cm 0.0 \
  --transverse-y0-cm 0.0 \
  --transverse-z0-cm 0.0 \
  --transverse-dx 1 \
  --transverse-dy 0 \
  --transverse-dz 0 \
  --transverse-track-length-cm 1.6 \
  --transverse-distance-axis x \
  --transverse-distance-sign -1



################################# CATALOG AND REPLAY #############################################

bash scripts/condor/submit_field_debug_seed_catalog_job.sh \
  --exe "$REPO/build/field_debug_visualizer" \
  --geometry-name idea_cells_3x3 \
  --gas-name arco2_85_15 \
  --gas-file "$REPO/gas_cache/arco2_85_15.gas" \
  --sense-voltage-V 1000 \
  --field-voltage-V -300 \
  --x0-cm -0.8 \
  --y0-cm 0.0 \
  --z0-cm 0.0 \
  --dx 1 --dy 0 --dz 0 \
  --track-length-cm 1.6 \
  --output-dir "$REPO/OUT/field_debug/seed_catalog_test" \
  --run-tag seed_catalog_test \
  --seed-catalog-filename seed_catalog.jsonl \
  --max-plotted-avalanche-seeds 100 \
  --no-cell --no-equipotentials --no-field-map --no-potential-map \
  --no-field-lines --no-drift-lines --no-radial-profiles \
  --debug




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
  --output-dir "$REPO/OUT/field_debug/seed_replay_from_catalog_test" \
  --run-tag seed_replay_from_catalog_test \
  --seed-catalog-input /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/field_debug/seed_catalog_test/seed_catalog.jsonl \
  --seed-count 1 \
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























  ##################################################################################################



















export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export MERGED_DIR=$REPO/OUT/field_debug/seed_replay_from_catalog_test/merged

python3 "$REPO/scripts/plotting/jsonl_to_root_avalanche_view.py" \
  --input "$MERGED_DIR/merged_avalanche_drift_lines.jsonl" \
  --output "$MERGED_DIR/merged_avalanche_drift_lines_first1.root" \
  --track-kind drift_line \
  --max-tracks 1 \
  --title "Merged replay drift lines first 20" \
  --show-endpoints \
  --unit-scale mm \
  --color-mode field








export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export JSONL=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/Avalanche_vis/ninewire/field_debug/fd_micro_nine_wire_basic_25um_carbon_sense_driftlines_vs1000_vf0/nine_wire_basic_25um_carbon_sense/arco2_85_15/transverse_crossing/field_debug__arco2_85_15__nine_wire_basic_25um_carbon_sense__transverse_crossing__Vs1000__Vf0__r0p1/avalanche_drift_lines_test.jsonl

export OUTBASE=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/Avalanche_vis/ninewire/field_debug/fd_micro_nine_wire_basic_25um_carbon_sense_driftlines_vs1000_vf0/nine_wire_basic_25um_carbon_sense/arco2_85_15/transverse_crossing/field_debug__arco2_85_15__nine_wire_basic_25um_carbon_sense__transverse_crossing__Vs1000__Vf0__r0p1/avalanche_drift_lines_test

python3 $REPO/scripts/plotting/render_avalanche_jsonl_plotly.py \
  --input "$JSONL" \
  --output "${OUTBASE}.html" \
  --track-kind drift_line \
  --event-idx 0 \
  --seed-idx 0 \
  --plot-all \
  --color-mode field \
  --show-wire \
  --show-endpoints \
  --wire-radius-cm 0.00125 \
  --wire-length-cm 10.0 \
  --x-wire-cm 0.0 \
  --y-wire-cm 0.0 \
  --unit-scale mm \
  --aspect-mode data \
  --animation-coordinate auto \
  --animation-mode cumulative \
  --animation-nframes 100 \
  --animation-ms-per-frame 100 \
  --title "nine-wire 25 um carbon sense avalanche Plotly view Vs1000 Vf0"







export REPO=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro
export FD_EXE=$REPO/build/field_debug_visualizer

bash "$REPO/scripts/condor/submit_field_debug_family_primary_readout_sweep.sh" \
  --exe "$FD_EXE" \
  --geometry-name idea_cells_3x3 \
  --mode micro \
  --gases arco2_85_15 \
  --field-voltages -300 \
  --volt-start 1000 \
  --volt-stop 1000 \
  --volt-step 100 \
  --distances 0.01 \
  --batch-prefix idea3x3_fd_primary_readout_sweep \
  --output-root /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/field_debug/IDEA \
  --job-flavour nextweek \
  --request-memory "8 GB" \
  --request-cpus 1 \
  --threads 1 \
  --events 1 \
  --view-radius-cm 2.5 \
  --n-field-samples 500 \
  --draw-avalanche-lines \
  --max-plotted-avalanche-seeds 1 \
  --single-electron-avalanche \
  --seed-x-cm 0.01 \
  --seed-y-cm 0.0 \
  --seed-z-cm 0.0 \
  --seed-t-ns 0.0 \
  --seed-energy-eV 0.1 \
  --seed-dx -1.0 \
  --seed-dy 0.0 \
  --seed-dz 0.0 \
  --export-avalanche-endpoints \
  --export-avalanche-drift-lines \
  --avalanche-endpoints-filename avalanche_endpoints_test.csv \
  --avalanche-drift-lines-filename avalanche_drift_lines_test.jsonl \
  --avalanche-export-micro-only \
  --no-cell \
  --no-drift-lines \
  --no-radial-profiles \
  --debug




  python3 $REPO/scripts/plotting/render_avalanche_3d.py \
  --input "$IN" \
  --output "$OUTBASE" \
  --event-idx 0 \
  --seed-idx 0 \
  --plot-3d-animated \
  --plot-xy-animated \
  --plot-xz-animated \
  --plot-yz-animated \
  --show-endpoints \
  --show-wire \
  --wire-radius-cm 0.000385 \
  --wire-length-cm 0.02 \
  --x-wire-cm 0.0 \
  --y-wire-cm 0.0 \
  --unit-scale mm \
  --aspect-mode data \
  --animation-time-mode cumulative \
  --animation-nframes 100 \
  --animation-ms-per-frame 100 \
  --title "Nine-wire 7.7 um avalanche all animated views Vs600 Vf-600"



python3 $REPO/scripts/plotting/render_avalanche_3d.py \
  --input "$IN" \
  --output "$OUTBASE" \
  --event-idx 0 \
  --seed-idx 0 \
  --plot-3d-animated \
  --show-endpoints \
  --show-wire \
  --wire-radius-cm 0.000385 \
  --wire-length-cm 0.02 \
  --x-wire-cm 0.0 \
  --y-wire-cm 0.0 \
  --unit-scale mm \
  --aspect-mode data \
  --animation-time-mode cumulative \
  --animation-nframes 100 \
  --animation-ms-per-frame 100 \
  --title "Nine-wire 7.7 um avalanche animated Vs600 Vf-600"

  python3 $REPO/scripts/plotting/render_avalanche_3d.py \
  --input "$IN" \
  --output "$OUTBASE" \
  --event-idx 0 \
  --seed-idx 0 \
  --plot-3d-time \
  --show-endpoints \
  --show-wire \
  --wire-radius-cm 0.000385 \
  --wire-length-cm 0.02 \
  --x-wire-cm 0.0 \
  --y-wire-cm 0.0 \
  --unit-scale mm \
  --aspect-mode data \
  --title "Nine-wire 7.7 um avalanche Vs600 Vf-600"


  python3 $REPO/scripts/plotting/render_avalanche_3d.py \
    --input "$IN" \
    --output "$OUTBASE" \
    --event-idx 0 \
    --seed-idx 0 \
    --plot-3d \
    --show-endpoints \
    --show-wire \
    --wire-radius-cm 0.000385 \
    --wire-length-cm 0.02 \
    --x-wire-cm 0.0 \
    --y-wire-cm 0.0 \
    --unit-scale mm \
    --aspect-mode data \
    --title "Nine-wire 7.7 um avalanche Vs600 Vf-600"





python3 $REPO/scripts/plotting/render_avalanche_3d.py \
  --input "$IN" \
  --output "$OUTBASE" \
  --event-idx 0 \
  --seed-idx 0 \
  --plot-all \
  --max-electrons 1000 \
  --stride 2 \
  --show-endpoints \
  --show-wire \
  --wire-radius-cm 0.000385 \
  --wire-length-cm 0.02 \
  --x-wire-cm 0.0 \
  --y-wire-cm 0.0 \
  --unit-scale mm \
  --aspect-mode data \
  --animation-time-mode cumulative \
  --animation-nframes 60 \
  --animation-ms-per-frame 120 \
  --title "Nine-wire 7.7 um avalanche full visualization Vs600 Vf-600"

##################################################################



bash scripts/condor/submit_field_debug_family.sh \
  --exe /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/build/field_debug_visualizer \
  --mode macro \
  --geometries five_wire_basic_25um_carbon_sense \
  --gases arco2_85_15 \
  --volt-start 400 \
  --volt-stop 1200 \
  --volt-step 100 \
  --field-voltages -500 \
  --threads 8 \
  --events 1 \
  --n-radial-samples 2000 \
  --radial-rmax-cm 0.30 \
  --field-thresholds-kvcm 10,20,30,40,50,60,80,100,120,150 \
  --batch-prefix fd_fivewire_compare_25um_vs_7p7um__25um



bash scripts/condor/submit_field_debug_family.sh \
  --exe /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/build/field_debug_visualizer \
  --mode macro \
  --geometries five_wire_basic_7p7um_carbon_0p3um_nickel_sense \
  --gases arco2_85_15 \
  --volt-start 400 \
  --volt-stop 1200 \
  --volt-step 100 \
  --field-voltages -500 \
  --threads 8 \
  --events 1 \
  --n-radial-samples 2000 \
  --radial-rmax-cm 0.30 \
  --field-thresholds-kvcm 10,20,30,40,50,60,80,100,120,150 \
  --batch-prefix fd_fivewire_compare_25um_vs_7p7um__7p7um


#####################################################################

bash scripts/condor/submit_field_debug_family.sh \
  --exe /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/build/field_debug_visualizer  \
  --mode macro \
  --geometries single_wire_centered_25um_carbon_fiber \
  --gases arco2_85_15 \
  --volt-start 400 \
  --volt-stop 1200 \
  --volt-step 100 \
  --field-voltages 0 \
  --threads 8 \
  --events 1 \
  --n-radial-samples 2000 \
  --radial-rmax-cm 0.30 \
  --field-thresholds-kvcm 10,20,30,40,50,60,80,100,120,150 \
  --batch-prefix fd_singlewire_compare__25um


bash scripts/condor/submit_field_debug_family.sh \
  --exe /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/build/field_debug_visualizer  \
  --mode macro \
  --geometries single_wire_centered_7p7um_carbon_0p3um_nickel \
  --gases arco2_85_15 \
  --volt-start 400 \
  --volt-stop 1200 \
  --volt-step 100 \
  --field-voltages 0 \
  --threads 8 \
  --events 1 \
  --n-radial-samples 2000 \
  --radial-rmax-cm 0.30 \
  --field-thresholds-kvcm 10,20,30,40,50,60,80,100,120,150 \
  --batch-prefix fd_singlewire_compare__7p7um


################################################################################


bash scripts/condor/submit_field_debug_family.sh \
  --exe /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/build/field_debug_visualizer \
  --mode macro \
  --geometries five_wire_basic_25um_carbon_sense \
  --gases arco2_85_15 \
  --volt-start 900 \
  --volt-stop 900 \
  --volt-step 100 \
  --field-voltages -500 \
  --distances 0.5 \
  --threads 8 \
  --events 1 \
  --request-memory "8 GB" \
  --n-radial-samples 800 \
  --radial-rmax-cm 0.2 \
  --field-thresholds-kvcm 20,30,40,50,60 \
  --batch-prefix fielddebug_directioncheck_25um_dbg


################# CONEXTS ######################################

{
  echo "===== FILE: scripts/condor/submit_visibility_family.sh ====="
  cat scripts/condor/submit_visibility_family.sh
  echo
  echo "===== FILE: scripts/condor/submit_visibility_grid.sh ====="
  cat scripts/condor/submit_visibility_grid.sh
  echo
  echo "===== FILE: scripts/collect_visibility_results_csv.py ====="
  cat scripts/collect_visibility_results_csv.py
  echo
  echo "===== FILE: scripts/plot_visibility_field_sense_curves.py ====="
  cat scripts/plot_visibility_field_sense_curves.py
  echo
  echo "===== FILE: scripts/plot_visibility_field_sense_maps.py ====="
  cat scripts/plot_visibility_field_sense_maps.py
  echo
  echo "===== FILE: scripts/plot_visibility_geometry_comparison.py ====="
  cat scripts/plot_visibility_geometry_comparison.py
  echo
  echo "===== FILE: scripts/plot_visibility_summary.py ====="
  cat scripts/plot_visibility_summary.py
  echo
  echo "===== FILE: scripts/plot_visibility_best_field_vs_sense.py ====="
  cat scripts/plot_visibility_best_field_vs_sense.py
  echo
  echo "===== FILE: src/sim_engine_MT.cc ====="
  cat src/sim_engine_MT.cc
  echo
  echo "===== FILE: src/garfield_cosmic_scope_scan.cc ====="
  cat src/garfield_cosmic_scope_scan.cc
  echo
  echo "===== FILE: src/io.cc ====="
  cat src/io.cc
  echo
  echo "===== FILE: include/io.hh ====="
  cat include/io.hh
  echo
  echo "===== FILE: include/types.hh ====="
  cat include/types.hh
  echo
  echo "===== FILE: src/presets.cc ====="
  cat src/presets.cc
  echo
  echo "===== FILE: include/presets.hh ====="
  cat include/presets.hh
} > context.txt


################################################################



################# Testing new Average ##########################

python scripts/collect_visibility_results_csv.py \
  --manifest-glob '/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/MT_visibility/test_multiwire_85_15_localcurve_r0p5_vf500_e1/**/manifest.csv' \
  --output-dir /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/collected_test_multiwire_point_e1



python scripts/collect_visibility_results_csv.py \
  --manifest-glob '/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/MT_visibility/test_multiwire_85_15_localcurve_r0p5_vf500_e4/**/manifest.csv' \
  --output-dir /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/collected_test_multiwire_point_e4

python scripts/collect_visibility_results_csv.py \
  --manifest-glob '/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/MT_visibility/test_multiwire_85_15_localcurve_r0p5_vf500_e20/**/manifest.csv' \
  --output-dir /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/collected_test_multiwire_point_e20

################################################################




###################### TArball OUT #############################

Yes — here is a clean sequence.

## Tarball it from AFS

```bash
cd /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT

tar -czf /tmp/4_6_2026_fivewire_scan.tar.gz 4_6_2026_fivewire_scan
```

## Make the EOS destination and copy the tarball there

```bash
mkdir -p /eos/user/c/cglenn/garfield_backups/4_6_2026_fivewire_scan

cp -av /tmp/4_6_2026_fivewire_scan.tar.gz \
  /eos/user/c/cglenn/garfield_backups/4_6_2026_fivewire_scan/
```

## Untar it on EOS

```bash
tar -xzf /eos/user/c/cglenn/garfield_backups/4_6_2026_fivewire_scan/4_6_2026_fivewire_scan.tar.gz \
  -C /eos/user/c/cglenn/garfield_backups/4_6_2026_fivewire_scan/
```

## Check it

```bash
ls -lh /eos/user/c/cglenn/garfield_backups/3_30_26_singlewire_fullmacro
```

## Optional cleanup of the tarball copy on EOS after extraction

```bash
rm /eos/user/c/cglenn/garfield_backups/3_30_26_singlewire_fullmacro/3_30_26_fullmacro_singlewire3.tar.gz
```

## Optional cleanup of the local `/tmp` tarball

```bash
rm /tmp/3_30_26_fullmacro_singlewire3.tar.gz
```

If you want the extracted directory to land under a different name on EOS, I can give that version too.


##############################################################



eos cp --async -r -p /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/3_30_26_fullmacro_singlewire3 \
  /eos/user/c/cglenn/garfield_backups/run_2026_04_03/

python scripts/postprocess_wire_response.py \
  --input /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/debug_single/five_wire_basic/arco2_85_15/arco2_85_15/transverse_crossing/visibility_scan_arco2_85_15_five_wire_basic_macro__arco2_85_15__transverse_crossing__Vs900__Vf0__r0p1/five_wire_basic/arco2_85_15/voltage_0900V__field_voltage_0000V_waveform.csv \
  --output-dir /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/postprocess_cf25_7p5cm_c7e14 \
  --wire-type cf25 \
  --c-per-cm 7.0e-14 \
  --distance-cm 7.5 \
  --signal-kind voltage \
  --signal-column raw_voltage_V \
  --termination-ohm 50


python scripts/plot_compare_waveforms.py \
  --orig /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/debug_single/five_wire_basic/arco2_85_15/arco2_85_15/transverse_crossing/visibility_scan_arco2_85_15_five_wire_basic_macro__arco2_85_15__transverse_crossing__Vs900__Vf0__r0p1/five_wire_basic/arco2_85_15/voltage_0900V__field_voltage_0000V_waveform.csv \
  --post /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/postprocess_cf25_7p5cm_c7e14/voltage_0900V__field_voltage_0000V_waveform_wirecorr.csv \
  --orig-col raw_voltage_V \
  --post-col corrected_centered_V \
  --orig-label "Garfield raw voltage" \
  --post-label "25um CF corrected centered" \
  --plot-mode upright \
  --out waveform_cf25_vs_garfield.png





python scripts/postprocess_wire_response.py \
  --input /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/debug_single/five_wire_basic/arco2_85_15/arco2_85_15/transverse_crossing/visibility_scan_arco2_85_15_five_wire_basic_macro__arco2_85_15__transverse_crossing__Vs900__Vf0__r0p1/five_wire_basic/arco2_85_15/voltage_0900V__field_voltage_0000V_waveform.csv\
  --output-dir /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/postprocess_cf25_debug \
  --wire-type cf25 \
  --c-per-cm 7.0e-14 \
  --distance-cm 30.0 \
  --signal-kind voltage \
  --signal-column raw_voltage_V \
  --termination-ohm 50 \
  --broadening-factor 1000









/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/debug_single/five_wire_basic/arco2_85_15/arco2_85_15/transverse_crossing/visibility_scan_arco2_85_15_five_wire_basic_macro__arco2_85_15__transverse_crossing__Vs900__Vf0__r0p1/five_wire_basic/arco2_85_15/voltage_0900V__field_voltage_0000V_waveform.csv



python scripts/plot_visibility_field_sense_maps.py \
  --input-csv /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/collected_multiwire_basic_refine/merged_points.csv \
  --output-dir /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/visibility_plots_multiwire_basic_refine/field_sense_maps \
  --geometry-names three_wire_basic_25um_carbon_sense three_wire_basic_7p7um_carbon_0p3um_nickel_sense five_wire_basic_25um_carbon_sense five_wire_basic_7p7um_carbon_0p3um_nickel_sense seven_wire_basic_25um_carbon_sense seven_wire_basic_7p7um_carbon_0p3um_nickel_sense nine_wire_basic_25um_carbon_sense nine_wire_basic_7p7um_carbon_0p3um_nickel_sense \
  --gases arco2_85_15 \
  --orientations transverse_crossing \
  --distances 0.1 0.5 1.0 \
  --map-types visible peak_voltage snr gain n_primary n_avalanche \
  --title-prefix "Multiwire basic refine bias-space maps"







mkdir -p OUT/local_example_fivewire_800V_transverse

./build/garfield_cosmic_scope_scan \
  --geometry five_wire_basic \
  --gas-name arco2_85_15 \
  --gas-file /eos/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_85_15.gas \
  --sense-voltage-V 800 \
  --field-voltage-V 0 \
  --x0-cm -1.0 \
  --y0-cm 0.1 \
  --z0-cm 0.0 \
  --dx 1 \
  --dy 0 \
  --dz 0 \
  --track-length-cm 2.0 \
  --t-start-ns 0 \
  --t-end-ns 200 \
  --t-step-ns 0.2 \
  --output-root OUT/local_example_fivewire_700V_transverse \
  --enable-multithreading true \
  --n-threads 8 \
  --n-events 1 \
  --mt-chunk-size 2 \
  --debug \
  --run-tag fivewire_800V_field0_transverse_0p1cm





python scripts/plot_mt_benchmark.py \
  --input-root /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/condor_logs \
  --output-dir /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/mt_benchmark_plots \
  --geometry three_wire_basic_20um_tungsten_0p3um_gold_sense \
  --gas arco2_70_30 \
  --sense-voltage 1000 \
  --field-voltage 0




python3 ~/FCCWork/epic/install/bin/g4MaterialScan_to_csv \
  --compact "$DETECTOR_PATH/epic_craterlake_tracking_only.xml" \
  --eta="-4.0:4.0:0.1" \
  --phi="0:360:10" \
  --output material_scan_tracking.csv





bash scripts/condor/submit_visibility_family.sh \
  --exe ./build/garfield_cosmic_scope_scan \
  --mode macro \
  --geometries nine_wire_basic \
  --gases arco2_85_15 \
  --volt-start 0 \
  --volt-stop 1500 \
  --volt-step 100 \
  --field-voltages 0,-500,-1000 \
  --distances 0.1,0.5,1.0 \
  --mt \
  --threads 8 \
  --events 1 \
  --chunk-size 2 \
  --request-memory "24 GB" \
  --batch-prefix vis_macro_85_15_transverse_reduced





bash scripts/condor/submit_visibility_family.sh \
  --exe ./build/garfield_cosmic_scope_scan \
  --mode macro \
  --geometries three_wire_basic_25um_carbon_sense,three_wire_basic_7p7um_carbon_0p3um_nickel_sense,five_wire_basic_25um_carbon_sense,five_wire_basic_7p7um_carbon_0p3um_nickel_sense,seven_wire_basic_25um_carbon_sense,seven_wire_basic_7p7um_carbon_0p3um_nickel_sense,nine_wire_basic_25um_carbon_sense,nine_wire_basic_7p7um_carbon_0p3um_nickel_sense \
  --gases arco2_85_15 \
  --volt-start 600 \
  --volt-stop 1000 \
  --volt-step 20 \
  --field-voltages 0,-100,-200,-300,-400,-500,-600 \
  --distances 0.1,0.5 \
  --mt \
  --threads 8 \
  --events 50 \
  --chunk-size 2 \
  --request-memory "24 GB" \
  --batch-prefix vis_multiwire_85_15_refine3







bash scripts/condor/submit_visibility_family.sh \
  --exe ./build/garfield_cosmic_scope_scan \
  --mode macro \
  --geometries nine_wire_basic \
  --gases arco2_85_15 \
  --volt-start 600 \
  --volt-stop 1200 \
  --volt-step 10 \
  --field-voltages 0,-100,-200,-300,-400,-500,-600,-700,-800,-900,-1000 \
  --distances 0.1,0.5,1.0 \
  --mt \
  --threads 8 \
  --events 4 \
  --chunk-size 2 \
  --request-memory "24 GB" \
  --batch-prefix vis_ninewire_refine_85_15_t8_e4_c2







./build/garfield_cosmic_scope_scan \
  --geometry-name five_wire_basic_7p7um_carbon_0p3um_nickel_sense \
  --gas-name arco2_85_15 \
  --gas-file /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_85_15.gas \
  --sense-voltage-V 100 \
  --field-voltage-V 0 \
  --x0-cm -0.1 \
  --y0-cm 0.0 \
  --z0-cm 0.0 \
  --dx 0.0 \
  --dy 1.0 \
  --dz 0.0 \
  --track-length-cm 0.005 \
  --disable-auto-track-length \
  --outer-radius-cm 5.0 \
  --half-length-cm 5.0 \
  --sensor-radius-cm 5.0 \
  --electron-transport-mode macroscopic \
  --termination-ohm 50.0 \
  --bandwidth-Hz 500000000.0 \
  --noise-rms-V 0.001 \
  --minimum-visible-peak-V 0.005 \
  --minimum-visible-snr 5.0 \
  --t-start-ns 0.0 \
  --t-end-ns 200.0 \
  --t-step-ns 0.5 \
  --output-root /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/OUT/debug_single/five_wire_2000_m2000_r0p02_short \
  --run-tag five_wire_2000_m2000_r0p02_short \
  --enable-multithreading true \
  --n-threads 1 \
  --n-events 1 \
  --mt-chunk-size 1 \
  --average-events true \
  --disable-ion-drift \
  --add-noise \
  --debug \
  --no-waveform-csv



  


bash scripts/condor/submit_debug_compare.sh \
  --exe ./build/garfield_cosmic_scope_scan \
  --wire-key 7p7um_carbon_0p3um_nickel \
  --gas-name arco2_75_25 \
  --sense-voltages 1600,1800,2000 \
  --field-voltage 0 \
  --distance 0.4 \
  --orientation transverse_crossing \
  --job-flavour tomorrow \
  --request-memory "16 GB" \
  --mt \
  --threads 10 \
  --events 1 \
  --chunk-size 8 \
  --output-label MT








./build/garfield_cosmic_scope_scan \
  --geometry-name three_wire_basic_7p7um_carbon_0p3um_nickel_sense \
  --gas-name arco2_70_30 \
  --gas-file ./gas_cache/arco2_70_30.gas \
  --sense-voltage-V 100 \
  --field-voltage-V 0 \
  --x0-cm 0.0 \
  --y0-cm 0.1 \
  --z0-cm 0.0 \
  --dx 1.0 \
  --dy 0.0 \
  --dz 0.0 \
  --track-length-cm 1.0 \
  --outer-radius-cm 5.0 \
  --half-length-cm 5.0 \
  --sensor-radius-cm 5.0 \
  --electron-transport-mode macroscopic \
  --termination-ohm 50 \
  --bandwidth-Hz 500000000 \
  --noise-rms-V 0.001 \
  --minimum-visible-peak-V 0.005 \
  --minimum-visible-snr 5 \
  --t-start-ns 0 \
  --t-end-ns 200 \
  --t-step-ns 0.5 \
  --output-root ./OUT/MT_local_debug \
  --run-tag local_mt_debug_t4 \
  --enable-multithreading true \
  --n-threads 10 \
  --n-events 1 \
  --mt-chunk-size 8 \
  --average-events true \
  --disable-ion-drift \
  --add-noise \
  --debug








for t in 1 2 4 8 16; do
  for e in 1 4; do
    for c in 2 4 8 16 32; do
      bash scripts/condor/submit_visibility_family.sh \
        --exe ./build/garfield_cosmic_scope_scan \
        --mode macro \
        --geometries five_wire_basic \
        --gases arco2_85_15 \
        --volt-start 900 \
        --volt-stop 900 \
        --volt-step 100 \
        --field-voltages -500 \
        --distances 0.5 \
        --mt \
        --threads "$t" \
        --events "$e" \
        --chunk-size "$c" \
        --request-memory "24 GB" \
        --batch-prefix "MT_bench_fivewire_t${t}_e${e}_c${c}"
    done
  done
done





for t in 1 2 4 8 16; do
  for e in 1 4; do
    for c in 2 4 8 16 32; do
      bash scripts/condor/submit_visibility_family.sh \
        --exe ./build/garfield_cosmic_scope_scan \
        --mode macro \
        --geometries seven_wire_basic \
        --gases arco2_85_15 \
        --volt-start 900 \
        --volt-stop 900 \
        --volt-step 100 \
        --field-voltages -500 \
        --distances 0.5 \
        --mt \
        --threads "$t" \
        --events "$e" \
        --chunk-size "$c" \
        --request-memory "24 GB" \
        --batch-prefix "MT_bench_sevenwire_t${t}_e${e}_c${c}"
    done
  done
done







for t in 1 2 4 8 16; do
  for e in 1 4; do
    for c in 2 4 8 16 32; do
      bash scripts/condor/submit_visibility_family.sh \
        --exe ./build/garfield_cosmic_scope_scan \
        --mode macro \
        --geometries nine_wire_basic \
        --gases arco2_85_15 \
        --volt-start 900 \
        --volt-stop 900 \
        --volt-step 100 \
        --field-voltages -500 \
        --distances 0.5 \
        --mt \
        --threads "$t" \
        --events "$e" \
        --chunk-size "$c" \
        --request-memory "24 GB" \
        --batch-prefix "MT_bench_ninewire_t${t}_e${e}_c${c}"
    done
  done
done



mkdir -p OUT/signal_debug/arco2_70_30/transverse_1200V_r0p5

./build/signal_debug_point \
  --gas-file ./gas_cache/arco2_70_30.gas \
  --gas-name arco2_70_30 \
  --output-dir OUT/signal_debug/arco2_70_30/transverse_1200V_r0p5 \
  --run-tag transverse_25umCF_arco2_70_30_1200V_r0p5 \
  --voltage-V 1200 \
  --wire-diameter-um 25 \
  --outer-radius-cm 5.0 \
  --half-length-cm 5.0 \
  --sensor-radius-cm 5.0 \
  --x0-cm 0.0 \
  --y0-cm 0.5 \
  --z0-cm 0.0 \
  --dx 1.0 \
  --dy 0.0 \
  --dz 0.0 \
  --track-length-cm 10.0 \
  --t-start-ns 0.0 \
  --t-end-ns 200.0 \
  --t-step-ns 0.5 \
  --termination-ohm 50.0 \
  --bandwidth-Hz 5.0e8 \
  --noise-rms-V 0.001 \
  --debug \
  --disable-ion-drift



./build/field_debug_visualizer \
  --gas-file /eos/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_70_30.gas \
  --gas-name arco2_70_30 \
  --geometry-name five_wire_basic \
  --sense-voltage-V 2200 \
  --field-voltage-V -1000 \
  --outer-radius-cm 5.0 \
  --sensor-radius-cm 5.0 \
  --view-radius-cm 3.0 \
  --x0-cm 0.0 \
  --y0-cm 1.00 \
  --z0-cm 0.0 \
  --dx 1.0 \
  --dy 0.0 \
  --dz 0.0 \
  --track-length-cm 0.5 \
  --max-plotted-electrons 600 \
  --events 1 \
  --no-drift-background \
  --output-dir OUT/field_debug/five_wire_basic_transverse_Vs2200_Vfm1000_r1p00_evt1 \
  --verbose





  

./build/garfield_cosmic_scope_scan \
  --gas-file /eos/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_70_30.gas
  --geometry-name three_wire_basic \
  --gas-name arco2_70_30 \
  --sense-voltage-V 1200 \
  --field-voltage-V 0 \
  --x0-cm -0.1 \
  --y0-cm 0.0 \
  --z0-cm 0.0 \
  --dx 0 --dy 0 --dz 1 \
  --track-length-cm 0.02 \
  --disable-auto-track-length \
  --disable-ion-drift \
  --electron-transport-mode macroscopic \
  --output-root OUT/debug_three_wire_basic_grounded \
  --run-tag three_wire_basic_grounded





Assumptions
you are in repo root: garfield_muon_scan_micro
executable path: ./build/garfield_cosmic_scope_scan
configs now live under:
examples/25um_carbon/...
examples/20um_tungsten_0p3um_gold/...
examples/7p7um_carbon_0p3um_nickel/...
deterministic outputs now go under:
OUT/visibility/<wire>/<gas>/...
microscopic outputs now go under:
OUT/visibility_micro/<wire>/<gas>/...
generated family-submit configs and Condor logs go under:
condor_logs/<batch-prefix>_<mode>_<timestamp>/...
1. Build / rebuild
Clean rebuild
rm -rf build
cmake -S . -B build
cmake --build build -j
Quick rebuild after code changes
cmake --build build -j
Verify executable exists
ls -l ./build/garfield_cosmic_scope_scan
2. Geometry presets now expected

For the 3-wire-family single-wire scans, these geometry presets should exist:

single_wire_centered
single_wire_centered_20um_tungsten_0p3um_gold
single_wire_centered_7p7um_carbon_0p3um_nickel

Quick check:

grep -n "single_wire_centered" -n src/presets.cc
grep -n "single_wire_centered_20um_tungsten_0p3um_gold" -n src/presets.cc
grep -n "single_wire_centered_7p7um_carbon_0p3um_nickel" -n src/presets.cc
3. Main config locations
25 µm carbon
examples/25um_carbon/visibility_scan_air_macro.json
examples/25um_carbon/visibility_scan_arco2_70_30_macro.json
examples/25um_carbon/visibility_scan_arco2_75_25_macro.json
examples/25um_carbon/visibility_scan_air_micro.json
examples/25um_carbon/visibility_scan_arco2_70_30_micro.json
examples/25um_carbon/visibility_scan_arco2_75_25_micro.json
20 µm tungsten + 0.3 µm gold
examples/20um_tungsten_0p3um_gold/...
7.7 µm carbon + 0.3 µm nickel
examples/7p7um_carbon_0p3um_nickel/...
4. Quick config sanity checks
Count jobs in one config
python - <<'PY'
import json
from pathlib import Path

path = Path("examples/25um_carbon/visibility_scan_air_macro.json")
cfg = json.loads(path.read_text())

v = cfg["voltages_V"]
n_voltages = int(round((v["stop"] - v["start"]) / v["step"])) + 1

d = cfg["distances_cm"]
if d["mode"] == "explicit_list":
    n_distances = len(d["values"])
else:
    n_distances = d["count"]

n_orientations = len(cfg["orientations"])

print("config:", path)
print("n_voltages:", n_voltages)
print("n_distances:", n_distances)
print("n_orientations:", n_orientations)
print("expected_jobs:", n_voltages * n_distances * n_orientations)
print("orientation_names:", [o["name"] for o in cfg["orientations"]])
print("distances:", d)
PY
Count jobs in all configs under one wire family
python - <<'PY'
import json
from pathlib import Path

for path in sorted(Path("examples/25um_carbon").glob("visibility_scan_*.json")):
    cfg = json.loads(path.read_text())
    v = cfg["voltages_V"]
    n_voltages = int(round((v["stop"] - v["start"]) / v["step"])) + 1
    d = cfg["distances_cm"]
    if d["mode"] == "explicit_list":
        n_distances = len(d["values"])
    else:
        n_distances = d["count"]
    n_orientations = len(cfg["orientations"])
    print(path)
    print("  expected_jobs =", n_voltages * n_distances * n_orientations)
PY
5. Cleanup commands
Clean one deterministic output tree
rm -rf OUT/visibility/25um_carbon/air
rm -rf OUT/visibility/25um_carbon/arco2_70_30
rm -rf OUT/visibility/25um_carbon/arco2_75_25
Clean one microscopic output tree
rm -rf OUT/visibility_micro/25um_carbon/air
rm -rf OUT/visibility_micro/25um_carbon/arco2_70_30
rm -rf OUT/visibility_micro/25um_carbon/arco2_75_25
Clean all deterministic visibility outputs
rm -rf OUT/visibility
rm -rf OUT/visibility_collected
rm -rf OUT/visibility_plots
Clean all microscopic visibility outputs
rm -rf OUT/visibility_micro
rm -rf OUT/visibility_micro_collected
rm -rf OUT/visibility_micro_plots
Clean Condor logs
rm -rf condor_logs/visibility_*
rm -rf condor_logs/vis*
6. Deterministic local tests
Dry-run one point
python scripts/scan_visibility_grid.py \
  --config examples/25um_carbon/visibility_scan_arco2_70_30_macro.json \
  --exe ./build/garfield_cosmic_scope_scan \
  --limit 1 \
  --dry-run
Run one real point
python scripts/scan_visibility_grid.py \
  --config examples/25um_carbon/visibility_scan_arco2_70_30_macro.json \
  --exe ./build/garfield_cosmic_scope_scan \
  --limit 1
Run one real point with debug
python scripts/scan_visibility_grid.py \
  --config examples/25um_carbon/visibility_scan_arco2_70_30_macro.json \
  --exe ./build/garfield_cosmic_scope_scan \
  --limit 1 \
  --debug \
  --verbose
Run a small deterministic local batch
python scripts/scan_visibility_grid.py \
  --config examples/25um_carbon/visibility_scan_arco2_70_30_macro.json \
  --exe ./build/garfield_cosmic_scope_scan \
  --limit 10
7. Ensemble local tests
Dry-run one event
python scripts/scan_visibility_ensemble.py \
  --config examples/25um_carbon/visibility_scan_arco2_70_30_macro.json \
  --exe ./build/garfield_cosmic_scope_scan \
  --events-per-setting 1 \
  --limit 1 \
  --dry-run
Run one real event
python scripts/scan_visibility_ensemble.py \
  --config examples/25um_carbon/visibility_scan_arco2_70_30_macro.json \
  --exe ./build/garfield_cosmic_scope_scan \
  --events-per-setting 1 \
  --limit 1
Run one real event with debug
python scripts/scan_visibility_ensemble.py \
  --config examples/25um_carbon/visibility_scan_arco2_70_30_macro.json \
  --exe ./build/garfield_cosmic_scope_scan \
  --events-per-setting 1 \
  --limit 1 \
  --debug \
  --verbose
8. Find outputs on disk
Deterministic outputs
find OUT/visibility -name "*.json"
find OUT/visibility -name "*.csv"
find OUT/visibility -path "*_scan_manifests/*.jsonl"
find OUT/visibility -name "*.png"
Microscopic outputs
find OUT/visibility_micro -name "*.json"
find OUT/visibility_micro -name "*.csv"
find OUT/visibility_micro -path "*_scan_manifests/*.jsonl"
find OUT/visibility_micro -name "*.png"
9. Collect results
Collect one deterministic manifest
python scripts/collect_visibility_results.py \
  --manifest OUT/visibility/25um_carbon/arco2_70_30/_scan_manifests/visibility_scan_arco2_70_30_25um_carbon_macro.jsonl \
  --output-dir OUT/visibility_collected/test_25um_arco2_70_30
Collect one microscopic manifest
python scripts/collect_visibility_results.py \
  --manifest OUT/visibility_micro/25um_carbon/arco2_70_30/_scan_manifests/visibility_scan_arco2_70_30_25um_carbon_micro.jsonl \
  --output-dir OUT/visibility_micro_collected/test_25um_arco2_70_30
Collect all deterministic manifests
python scripts/collect_visibility_results.py \
  --manifest-glob 'OUT/visibility/**/_scan_manifests/*.jsonl' \
  --output-dir OUT/visibility_collected/all_macro
Collect all microscopic manifests
python scripts/collect_visibility_results.py \
  --manifest-glob 'OUT/visibility_micro/**/_scan_manifests/*.jsonl' \
  --output-dir OUT/visibility_micro_collected/all_micro
Strict collection
python scripts/collect_visibility_results.py \
  --manifest-glob 'OUT/visibility/**/_scan_manifests/*.jsonl' \
  --output-dir OUT/visibility_collected/all_macro \
  --strict
10. Verify collection worked
Show collection summary
cat OUT/visibility_collected/all_macro/collection_report.json
cat OUT/visibility_micro_collected/all_micro/collection_report.json
Count merged rows
wc -l OUT/visibility_collected/all_macro/merged_points.csv
wc -l OUT/visibility_micro_collected/all_micro/merged_points.csv
Show missing/failed points
cat OUT/visibility_collected/all_macro/missing_or_failed_points.jsonl
cat OUT/visibility_micro_collected/all_micro/missing_or_failed_points.jsonl
Inspect first merged row
python - <<'PY'
import csv
path = "OUT/visibility_collected/all_macro/merged_points.csv"
with open(path, newline="", encoding="utf-8") as f:
    rows = list(csv.DictReader(f))
print("rows =", len(rows))
if rows:
    print(rows[0])
PY
11. Plotting
Deterministic / macro maps
python scripts/plot_visibility_maps.py \
  --input-csv OUT/visibility_collected/all_macro/merged_points.csv \
  --output-dir OUT/visibility_plots/all_macro/maps
Deterministic / macro curves
python scripts/plot_visibility_curves.py \
  --input-csv OUT/visibility_collected/all_macro/merged_points.csv \
  --output-dir OUT/visibility_plots/all_macro/curves
Deterministic / macro summary
python scripts/plot_visibility_summary.py \
  --input-csv OUT/visibility_collected/all_macro/merged_points.csv \
  --output-dir OUT/visibility_plots/all_macro/summary
Microscopic maps
python scripts/plot_visibility_maps.py \
  --input-csv OUT/visibility_micro_collected/all_micro/merged_points.csv \
  --output-dir OUT/visibility_micro_plots/all_micro/maps
Microscopic curves
python scripts/plot_visibility_curves.py \
  --input-csv OUT/visibility_micro_collected/all_micro/merged_points.csv \
  --output-dir OUT/visibility_micro_plots/all_micro/curves
Microscopic summary
python scripts/plot_visibility_summary.py \
  --input-csv OUT/visibility_micro_collected/all_micro/merged_points.csv \
  --output-dir OUT/visibility_micro_plots/all_micro/summary
Plot one orientation only
python scripts/plot_visibility_maps.py \
  --input-csv OUT/visibility_collected/all_macro/merged_points.csv \
  --output-dir OUT/visibility_plots/all_macro/maps_parallel \
  --orientations parallel_to_wire
Plot selected gases only
python scripts/plot_visibility_summary.py \
  --input-csv OUT/visibility_collected/all_macro/merged_points.csv \
  --output-dir OUT/visibility_plots/all_macro/summary_air_arco2_70_30 \
  --gases air arco2_70_30
Plot selected voltages for curves
python scripts/plot_visibility_curves.py \
  --input-csv OUT/visibility_collected/all_macro/merged_points.csv \
  --output-dir OUT/visibility_plots/all_macro/curves_selected_voltages \
  --voltages 0 500 1000 1500 2000
12. Condor submissions (single config)
One gas / one wire / one mode
bash scripts/condor/submit_visibility_grid.sh \
  --config "$(pwd)/examples/25um_carbon/visibility_scan_air_macro.json" \
  --exe "$(pwd)/build/garfield_cosmic_scope_scan" \
  --job-flavour nextweek \
  --request-memory "8 GB" \
  --batch-name visibility_air_25um_carbon_macro
Reduced Condor test
bash scripts/condor/submit_visibility_grid.sh \
  --config "$(pwd)/examples/25um_carbon/visibility_scan_arco2_70_30_macro.json" \
  --exe "$(pwd)/build/garfield_cosmic_scope_scan" \
  --job-flavour nextweek \
  --request-memory "8 GB" \
  --batch-name visibility_arco2_70_30_25um_test \
  --limit 20
13. Condor submissions (recommended family wrapper)
All gases, all wires, macro
bash scripts/condor/submit_visibility_family.sh \
  --exe ./build/garfield_cosmic_scope_scan \
  --mode macro \
  --batch-prefix visfull
All gases, all wires, micro, with transverse included
bash scripts/condor/submit_visibility_family.sh \
  --exe ./build/garfield_cosmic_scope_scan \
  --mode micro \
  --include-transverse \
  --batch-prefix vismicro
One gas, selected wires
bash scripts/condor/submit_visibility_family.sh \
  --exe ./build/garfield_cosmic_scope_scan \
  --mode macro \
  --gases arco2_75_25 \
  --wires 20um_tungsten_0p3um_gold,7p7um_carbon_0p3um_nickel \
  --batch-prefix vis75
Custom microscopic voltage range
bash scripts/condor/submit_visibility_family.sh \
  --exe ./build/garfield_cosmic_scope_scan \
  --mode micro \
  --gases arco2_70_30 \
  --volt-start 1400 \
  --volt-stop 2200 \
  --volt-step 100 \
  --batch-prefix vismicro_custom
14. Condor monitoring / debugging
Find latest family log directory
ls -td condor_logs/vis* | head
Show generated configs
find condor_logs -path "*/generated_configs/*.json" | sort
Show expanded points file for one submitted batch
cat condor_logs/visfull_macro_*/visfull_air_25um_carbon_macro*/expanded_points.jsonl | head
Show cluster submit file
cat condor_logs/visfull_macro_*/visfull_air_25um_carbon_macro*/submit_cluster.sub
List Condor log files
find condor_logs -name "*.log" -o -name "*.out" -o -name "*.err"
Watch queue
condor_q
condor_q "$USER"
condor_q "$USER" -nobatch
condor_q -hold
condor_q -hold -af ClusterId ProcId HoldReason
Remove / release jobs
condor_rm <clusterid>
condor_rm <clusterid>.<procid>
condor_release <clusterid>
15. Useful direct executable debug commands
Near-wire macroscopic debug run
./build/garfield_cosmic_scope_scan \
  --geometry-name single_wire_centered \
  --gas-name arco2_70_30 \
  --gas-file /eos/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_70_30.gas \
  --voltage-V 1200 \
  --x0-cm -0.2 \
  --y0-cm 0.0 \
  --z0-cm 0.0 \
  --dx 0 \
  --dy 0 \
  --dz 1 \
  --track-length-cm 0.02 \
  --disable-auto-track-length \
  --disable-ion-drift \
  --electron-transport-mode macroscopic \
  --debug \
  --output-root out/debug_near_wire_shorttrack \
  --run-tag debug_near_wire_shorttrack
Near-wire microscopic debug run
./build/garfield_cosmic_scope_scan \
  --geometry-name single_wire_centered \
  --gas-name arco2_70_30 \
  --gas-file /eos/user/c/cglenn/FCCWork/garfieldpp/garfield_muon_scan_micro/gas_cache/arco2_70_30.gas \
  --voltage-V 1200 \
  --x0-cm -0.2 \
  --y0-cm 0.0 \
  --z0-cm 0.0 \
  --dx 0 \
  --dy 0 \
  --dz 1 \
  --track-length-cm 0.02 \
  --disable-auto-track-length \
  --disable-ion-drift \
  --electron-transport-mode microscopic \
  --debug \
  --output-root out/debug_near_wire_shorttrack_micro \
  --run-tag debug_near_wire_shorttrack_micro
16. Quick path inspection helpers
Show actual output tree for one case
find OUT/visibility/25um_carbon/arco2_70_30 -maxdepth 5 | sort
find OUT/visibility_micro/25um_carbon/arco2_70_30 -maxdepth 5 | sort
Show only JSON outputs
find OUT/visibility/25um_carbon/arco2_70_30 -name "*.json" | sort
find OUT/visibility_micro/25um_carbon/arco2_70_30 -name "*.json" | sort
Show only manifests
find OUT/visibility -path "*_scan_manifests/*.jsonl" | sort
find OUT/visibility_micro -path "*_scan_manifests/*.jsonl" | sort
Show generated plots
find OUT/visibility_plots -name "*.png" | sort
find OUT/visibility_micro_plots -name "*.png" | sort
17. Full end-to-end deterministic smoke test
rm -rf OUT/visibility/25um_carbon/arco2_70_30
rm -rf OUT/visibility_collected/test_25um_arco2_70_30
rm -rf OUT/visibility_plots/test_25um_arco2_70_30

python scripts/scan_visibility_grid.py \
  --config examples/25um_carbon/visibility_scan_arco2_70_30_macro.json \
  --exe ./build/garfield_cosmic_scope_scan \
  --limit 1 \
  --debug \
  --verbose

python scripts/collect_visibility_results.py \
  --manifest-glob 'OUT/visibility/25um_carbon/arco2_70_30/_scan_manifests/*.jsonl' \
  --output-dir OUT/visibility_collected/test_25um_arco2_70_30

python scripts/plot_visibility_maps.py \
  --input-csv OUT/visibility_collected/test_25um_arco2_70_30/merged_points.csv \
  --output-dir OUT/visibility_plots/test_25um_arco2_70_30/maps

python scripts/plot_visibility_curves.py \
  --input-csv OUT/visibility_collected/test_25um_arco2_70_30/merged_points.csv \
  --output-dir OUT/visibility_plots/test_25um_arco2_70_30/curves

python scripts/plot_visibility_summary.py \
  --input-csv OUT/visibility_collected/test_25um_arco2_70_30/merged_points.csv \
  --output-dir OUT/visibility_plots/test_25um_arco2_70_30/summary
18. Full end-to-end ensemble smoke test
rm -rf OUT/visibility/25um_carbon/arco2_70_30
rm -rf OUT/visibility_collected/test_ensemble_25um_arco2_70_30
rm -rf OUT/visibility_plots/test_ensemble_25um_arco2_70_30

python scripts/scan_visibility_ensemble.py \
  --config examples/25um_carbon/visibility_scan_arco2_70_30_macro.json \
  --exe ./build/garfield_cosmic_scope_scan \
  --events-per-setting 1 \
  --limit 1 \
  --debug \
  --verbose

python scripts/collect_visibility_results.py \
  --manifest-glob 'OUT/visibility/25um_carbon/arco2_70_30/_scan_manifests/*.jsonl' \
  --output-dir OUT/visibility_collected/test_ensemble_25um_arco2_70_30

python scripts/plot_visibility_summary.py \
  --input-csv OUT/visibility_collected/test_ensemble_25um_arco2_70_30/merged_points.csv \
  --output-dir OUT/visibility_plots/test_ensemble_25um_arco2_70_30/summary
19. Most useful “did it work?” checks
Did the scan expand the right number of points?
python - <<'PY'
from pathlib import Path
import sys
sys.path.insert(0, str(Path("scripts").resolve()))
from scan_visibility_grid import load_scan_config, expand_scan_points
cfg = load_scan_config(Path("examples/25um_carbon/visibility_scan_air_macro.json").resolve())
print("expanded_points =", len(expand_scan_points(cfg)))
PY
Did collection find successful rows?
cat OUT/visibility_collected/all_macro/collection_report.json
Are there usable rows for plotting?
python - <<'PY'
import csv
path = "OUT/visibility_collected/all_macro/merged_points.csv"
with open(path, newline="", encoding="utf-8") as f:
    rows = list(csv.DictReader(f))
print("rows =", len(rows))
PY
Did plots get written?
find OUT/visibility_plots -name "*.png" | wc -l
find OUT/visibility_micro_plots -name "*.png" | wc -l
One-line summary of what changed

The biggest updates are:

configs are now under examples/<wire>/...
scan outputs are now under OUT/..., not examples/OUT/...
the recommended Condor entrypoint is now the family wrapper
collect/plot commands work the same, but the input and output paths changed

That old flat-path assumption is exactly what your original cheat sheet still reflected.