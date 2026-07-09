ROOT-native Garfield avalanche 3D viewer
======================================

Files
-----
1. jsonl_to_root_avalanche_view.py
   Converts Garfield JSONL (electron_point or drift_line_point) into a ROOT file
   with TPolyLine3D trajectories, optional endpoint markers, a wire cage, and a
   point TTree.

2. view_avalanche_root.C
   ROOT macro that opens the produced ROOT file and draws the 3D objects in an
   interactive ROOT OpenGL canvas.

Typical workflow
----------------
1. Convert JSONL to a ROOT view file
2. Open the ROOT view file in an interactive ROOT session with the macro

Example conversion
------------------
python3 jsonl_to_root_avalanche_view.py \
  --input avalanche_drift_lines_test.jsonl \
  --output avalanche_drift_lines_view.root \
  --track-kind drift_line \
  --event-idx 0 \
  --seed-idx 0 \
  --color-mode field \
  --show-endpoints \
  --wire-radius-cm 0.000415 \
  --wire-length-cm 10.0 \
  --x-wire-cm 0.0 \
  --y-wire-cm 0.0 \
  --unit-scale mm

Example viewing
---------------
root -l 'view_avalanche_root.C("avalanche_drift_lines_view.root", true, true, -1, 1600, 1100)'

Notes
-----
- This is meant for an interactive ROOT session with GUI / OpenGL support.
- The produced ROOT file is not animated, but it should allow smooth rotate/zoom
  comparable to standard ROOT 3D viewing.
- If your JSONL lacks geometry_header (as the drift-line-only export does), pass
  the wire geometry explicitly to the converter.
