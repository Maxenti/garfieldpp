#!/usr/bin/env bash
set -euo pipefail

# Usage:
#   ./scripts/scan_voltage_turnon.sh [OUTDIR]
#
# Assumes you run from: $GARFIELD_HOME/garfield_three_wire_scan
# and binary exists at: build/three_wire_trackheed

OUTDIR="${1:-outputs/turnon_$(date +%Y%m%d_%H%M%S)}"
mkdir -p "$OUTDIR"

BIN="./build/three_wire_trackheed"

if [[ ! -x "$BIN" ]]; then
  echo "ERROR: binary not found/executable: $BIN"
  echo "Build it with: (cd build && make -j)"
  exit 2
fi

# ---- Common settings (tune here) ----
# Fast waveform settings: keep bins moderate for speed but enough to see shape.
DT_NS=0.5
NBINS=4000   # 4000*0.5ns = 2000 ns window

# TrackHeed controls: keep expensive avalanches low and scale.
NEVENTS=2
MAX_CLUSTERS=50
MAX_ELECTRONS=5
STOP_WHEN_THROTTLED=1
SCALE_WAVEFORM=1

# Geometry/gas defaults are in the program; override here if you want:
FIELD_MODE="sense0_fieldneg"
GAS="arco2_75_25"
BETA_MEV=1.0

echo "Output dir: $OUTDIR"
echo "Running coarse scan..."

#COARSE_OUT="$OUTDIR/trackheed_turnon_coarse.root"
#"$BIN" \
#  --out "$COARSE_OUT" \
#  --vmin 200 --vmax 3000 --vstep 200 \
#  --nevents "$NEVENTS" \
#  --dt_ns "$DT_NS" --nbins "$NBINS" \
#  --field_mode "$FIELD_MODE" \
#  --gas "$GAS" \
#  --beta_mev "$BETA_MEV" \
#  --max_clusters "$MAX_CLUSTERS" \
#  --max_electrons "$MAX_ELECTRONS" \
#  --stop_when_throttled "$STOP_WHEN_THROTTLED" \
#  --scale_waveform "$SCALE_WAVEFORM" \
#  --progress_every_clusters 0

FINE_OUT="$OUTDIR/trackheed_turnon_fine_1400_1800.root"
"$BIN" \
  --out "$FINE_OUT" \
  --vmin 1400 --vmax 1800 --vstep 50 \
  --nevents 5 \
  --dt_ns 0.5 --nbins 4000 \
  --field_mode sense0_fieldneg \
  --gas arco2_75_25 \
  --beta_mev 1.0 \
  --max_clusters 80 \
  --max_electrons 8 \
  --stop_when_throttled 1 \
  --scale_waveform 1 \
  --progress_every_clusters 0

echo "Coarse scan done: $FINE_OUT"

# Quick summary print (avg Q and avg peak I per V)
root -l -q -b <<'EOF' "$FINE_OUT"
{
  const char* fn = gSystem->Getenv("1"); // (not used; we pass via argv below)
}
EOF

root -l -q -b "$FINE_OUT" -e '
TTree* t = (TTree*)gFile->Get("summary");
if (!t) { std::cerr << "No summary tree\n"; gSystem->Exit(2); }

t->Draw("V>>hV(100,0,4000)","","goff"); // just to force load
std::cout << "V   <Q_induced_C>     <I_peak_A>\n";

std::vector<double> vs;
std::vector<double> q;
std::vector<double> ip;

double V=0, Q=0, I=0;
t->SetBranchAddress("V",&V);
t->SetBranchAddress("Q_induced_C",&Q);
t->SetBranchAddress("I_peak_A",&I);

std::map<int, std::pair<std::pair<double,int>, std::pair<double,int>>> acc;
Long64_t n = t->GetEntries();
for (Long64_t i=0;i<n;++i){
  t->GetEntry(i);
  int k = (int)lround(V);
  acc[k].first.first += Q;  acc[k].first.second += 1;
  acc[k].second.first += I; acc[k].second.second += 1;
}
for (auto& kv : acc){
  double v = kv.first;
  double mq = kv.second.first.first  / std::max(1, kv.second.first.second);
  double mi = kv.second.second.first / std::max(1, kv.second.second.second);
  std::cout << (int)v << "  " << mq << "  " << mi << "\n";
}
'

echo
echo "If you want a fine scan, edit the script below and uncomment it."
echo "Done."
