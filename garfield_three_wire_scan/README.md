# Garfield++ 3-wire DCH signal scan (Field–Sense–Field)

This mini-project simulates a 3-wire geometry in Garfield++ and produces induced-signal
metrics vs voltage for:
  (A) single-electron injection near the sense wire (fast, clean baseline)
  (B) TrackHeed beta-like track producing primary clusters (more realistic; requires Heed)

Outputs are written to ROOT files only.

## Environment (your setup)
You said you do:

  source /cvmfs/sft.cern.ch/lcg/views/LCG_104c/x86_64-el9-gcc13-opt/setup.sh
  export GARFIELD_HOME=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp
  source $GARFIELD_HOME/install/share/Garfield/setupGarfield.sh

This project uses find_package(Garfield) and find_package(ROOT) from that environment.

## Build
From this project's top directory:

  mkdir -p build
  cd build
  cmake .. -DGarfield_DIR=$GARFIELD_HOME/install/lib/cmake/Garfield
  cmake --build . -j 8

If Garfield_DIR differs, locate it with:
  find $GARFIELD_HOME/install -name "GarfieldConfig.cmake"

## Run (default: 0->3000 V in 100 V steps)
From build/:

  ./three_wire_scan     --out three_wire_scan.root     --vmin 0 --vmax 3000 --vstep 100     --nevents 200     --sense_d_um 8     --field_d_mm 2     --gap_mm 7     --field_mode sense0_fieldneg     --chamber_half_cm 5     --gas arco2_75_25

If Heed is available (TrackHeed.hh present and linked), you can also run:

  ./three_wire_trackheed     --out three_wire_trackheed.root     --vmin 0 --vmax 3000 --vstep 100     --nevents 50     --beta_mev 1.0     --sense_d_um 8     --field_d_mm 2     --gap_mm 7     --field_mode sense0_fieldneg     --chamber_half_cm 5     --gas arco2_75_25     --max_primaries 2000

## Notes
- Units:
  - Positions are in cm internally (Garfield convention).
  - Time bin dt is in ns.
- Boundary:
  - We model grounded chamber walls as planes at x=±chamber_half, y=±chamber_half.
- Geometry:
  - Sense wire at (0,0), field wires at (±gap, 0).
  - Wires are treated as infinite in z (2D model).
- Voltage config:
  - Default "sense0_fieldneg": sense at 0, both field wires at -V.
  - You can switch to "sensepos_field0" etc via --field_mode.
