// FILE: src/synth_scan.cc
#include <iostream>
#include <string>
#include <cstdlib>
#include <cmath>
#include <stdexcept>
#include <algorithm>
#include <random>
#include <vector>

#include "TFile.h"
#include "TTree.h"
#include "TH1D.h"
#include "TDirectory.h"

#include "Garfield/MediumMagboltz.hh"
#include "Garfield/ComponentAnalyticField.hh"
#include "Garfield/Sensor.hh"
#include "Garfield/AvalancheMicroscopic.hh"

#include "common.hh"
#include "threewire_diagnostics.hh"
#include "pulse_shaping.hh"

using namespace Garfield;

static std::string ToLower(std::string s) {
  for (auto& c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}

enum class PlacementMode { NearWire, Drift };
static PlacementMode ParsePlacement(const std::string& s) {
  const auto t = ToLower(s);
  if (t == "nearwire") return PlacementMode::NearWire;
  if (t == "drift") return PlacementMode::Drift;
  throw std::runtime_error("Unknown --placement: " + s + " (use nearwire|drift)");
}

enum class EPerClusterMode { Uniform1to5, Poisson };
static EPerClusterMode ParseEPerClusterMode(const std::string& s) {
  const auto t = ToLower(s);
  if (t == "uniform_1_5" || t == "uniform1_5" || t == "uniform") return EPerClusterMode::Uniform1to5;
  if (t == "poisson") return EPerClusterMode::Poisson;
  throw std::runtime_error("Unknown --e_per_cluster_mode: " + s + " (use uniform_1_5|poisson)");
}

struct Args {
  std::string out = "three_wire_synth_scan.root";
  double vmin = 0.0, vmax = 3000.0, vstep = 100.0;
  int nevents = 50;

  double dt_ns = 0.1;
  int nbins = 4000;

  std::string field_mode = "sensepos_field0";

  double gap_mm = 7.0;
  double sense_d_um = 8.0;
  double field_d_mm = 2.0;
  double chamber_half_cm = 5.0;

  std::string gas = "arco2_75_25";

  // synthetic model
  double track_length_cm = 2.0;
  double mean_clusters_per_cm = 20.0;
  std::string e_per_cluster_mode = "poisson";
  double poisson_mean_e = 2.0;

  double track_center_x_cm = 0.0;
  double track_center_y_cm = 0.0;
  double track_sigma_y_um = 200.0;

  std::string placement = "nearwire";
  double inject_offset_um = 50.0;

  int max_primary_electrons = 4000;
  int max_avalanches = 400;
  bool scale_waveform = true;
  unsigned long seed = 12345;

  // waveform saving
  int save_event_waveforms = 10; // -1 means all
  int write_event_tree = 0;
  int save_event_hists = 0;
  int event_store_stride = 1;
  int event_store_maxbins = 0;

  // diagnostics
  int diag = 0;
  std::string diag_dir = "diag_synth";
  int diag_cell = 1;
  int diag_potential = 1;
  int diag_efield = 1;
  int diag_drift = 1;
  int diag_signal = 0;
  int diag_profile = 0;
  int diag_quick_exit = 1;

  // drift plot controls
  int diag_drift_nseeds = 40;
  std::string diag_drift_seed_mode = "circle"; // circle|line
  double diag_drift_seed_r_um = 500.0;
  double diag_drift_seed_line_x_um = 500.0;
  double diag_drift_seed_line_ymin_mm = -5.0;
  double diag_drift_seed_line_ymax_mm = +5.0;

  // shaped pulse (arrival-time electronics proxy)
  int write_shaped = 1;
  double shape_tau_ns = 25.0;
  int shape_use_polya = 0;
  double shape_polya_theta = 2.0;
  double shape_mean_gain = 1.0;
  unsigned long shape_seed = 12345;
};

static void Usage() {
  std::cout <<
    "three_wire_synth_scan options:\n"
    "  --out FILE\n"
    "  --vmin V --vmax V --vstep V\n"
    "  --nevents N\n"
    "  --dt_ns X --nbins N\n"
    "  --field_mode sense0_fieldneg|sensepos_field0|sense0_fieldpos\n"
    "  --gap_mm X --sense_d_um X --field_d_mm X --chamber_half_cm X\n"
    "  --gas arco2_75_25\n"
    "\n"
    "Synthetic model:\n"
    "  --track_length_cm X --mean_clusters_per_cm X\n"
    "  --e_per_cluster_mode uniform_1_5|poisson --poisson_mean_e X\n"
    "  --placement nearwire|drift --inject_offset_um X\n"
    "  --track_center_x_cm X --track_center_y_cm X --track_sigma_y_um X\n"
    "  --max_primary_electrons N --max_avalanches N --scale_waveform 0|1\n"
    "  --seed N\n"
    "\n"
    "Waveform storage:\n"
    "  --save_event_waveforms N   (N events stored; -1 = all)\n"
    "  --write_event_tree 0|1     (store per-event vectors in TTree)\n"
    "  --save_event_hists 0|1     (store TH1D per event; heavy)\n"
    "  --event_store_stride K     (downsample by K in event tree)\n"
    "  --event_store_maxbins N    (cap bins in event tree; 0=all)\n"
    "\n"
    "Diagnostics:\n"
    "  --diag 0|1 --diag_dir DIR\n"
    "  --diag_cell 0|1 --diag_potential 0|1 --diag_efield 0|1\n"
    "  --diag_drift 0|1 --diag_signal 0|1 --diag_profile 0|1\n"
    "  --diag_quick_exit 0|1\n"
    "  --diag_drift_nseeds N\n"
    "  --diag_drift_seed_mode circle|line\n"
    "  --diag_drift_seed_r_um X\n"
    "  --diag_drift_seed_line_x_um X\n"
    "  --diag_drift_seed_line_ymin_mm X\n"
    "  --diag_drift_seed_line_ymax_mm X\n"
    "\n"
    "Shaped pulse (arrival-time electronics proxy):\n"
    "  --write_shaped 0|1\n"
    "  --shape_tau_ns X\n"
    "  --shape_use_polya 0|1\n"
    "  --shape_polya_theta X\n"
    "  --shape_mean_gain X\n"
    "  --shape_seed N\n";
}

static Args ParseArgs(int argc, char** argv) {
  Args a;
  for (int i = 1; i < argc; ++i) {
    std::string k = argv[i];
    auto need = [&](const std::string& name) {
      if (i + 1 >= argc) { std::cerr << "Missing value after " << name << "\n"; std::exit(2); }
      return std::string(argv[++i]);
    };

    if (k == "--out") a.out = need(k);
    else if (k == "--vmin") a.vmin = std::stod(need(k));
    else if (k == "--vmax") a.vmax = std::stod(need(k));
    else if (k == "--vstep") a.vstep = std::stod(need(k));
    else if (k == "--nevents") a.nevents = std::stoi(need(k));

    else if (k == "--dt_ns") a.dt_ns = std::stod(need(k));
    else if (k == "--nbins") a.nbins = std::stoi(need(k));

    else if (k == "--field_mode") a.field_mode = need(k);

    else if (k == "--gap_mm") a.gap_mm = std::stod(need(k));
    else if (k == "--sense_d_um") a.sense_d_um = std::stod(need(k));
    else if (k == "--field_d_mm") a.field_d_mm = std::stod(need(k));
    else if (k == "--chamber_half_cm") a.chamber_half_cm = std::stod(need(k));
    else if (k == "--gas") a.gas = need(k);

    else if (k == "--track_length_cm") a.track_length_cm = std::stod(need(k));
    else if (k == "--mean_clusters_per_cm") a.mean_clusters_per_cm = std::stod(need(k));
    else if (k == "--e_per_cluster_mode") a.e_per_cluster_mode = need(k);
    else if (k == "--poisson_mean_e") a.poisson_mean_e = std::stod(need(k));

    else if (k == "--placement") a.placement = need(k);
    else if (k == "--inject_offset_um") a.inject_offset_um = std::stod(need(k));
    else if (k == "--track_center_x_cm") a.track_center_x_cm = std::stod(need(k));
    else if (k == "--track_center_y_cm") a.track_center_y_cm = std::stod(need(k));
    else if (k == "--track_sigma_y_um") a.track_sigma_y_um = std::stod(need(k));

    else if (k == "--max_primary_electrons") a.max_primary_electrons = std::stoi(need(k));
    else if (k == "--max_avalanches") a.max_avalanches = std::stoi(need(k));
    else if (k == "--scale_waveform") a.scale_waveform = (std::stoi(need(k)) != 0);
    else if (k == "--seed") a.seed = (unsigned long)std::stoul(need(k));

    else if (k == "--save_event_waveforms") a.save_event_waveforms = std::stoi(need(k));
    else if (k == "--write_event_tree") a.write_event_tree = std::stoi(need(k));
    else if (k == "--save_event_hists") a.save_event_hists = std::stoi(need(k));
    else if (k == "--event_store_stride") a.event_store_stride = std::stoi(need(k));
    else if (k == "--event_store_maxbins") a.event_store_maxbins = std::stoi(need(k));

    else if (k == "--diag") a.diag = std::stoi(need(k));
    else if (k == "--diag_dir") a.diag_dir = need(k);
    else if (k == "--diag_cell") a.diag_cell = std::stoi(need(k));
    else if (k == "--diag_potential") a.diag_potential = std::stoi(need(k));
    else if (k == "--diag_efield") a.diag_efield = std::stoi(need(k));
    else if (k == "--diag_drift") a.diag_drift = std::stoi(need(k));
    else if (k == "--diag_signal") a.diag_signal = std::stoi(need(k));
    else if (k == "--diag_profile") a.diag_profile = std::stoi(need(k));
    else if (k == "--diag_quick_exit") a.diag_quick_exit = std::stoi(need(k));

    else if (k == "--diag_drift_nseeds") a.diag_drift_nseeds = std::stoi(need(k));
    else if (k == "--diag_drift_seed_mode") a.diag_drift_seed_mode = need(k);
    else if (k == "--diag_drift_seed_r_um") a.diag_drift_seed_r_um = std::stod(need(k));
    else if (k == "--diag_drift_seed_line_x_um") a.diag_drift_seed_line_x_um = std::stod(need(k));
    else if (k == "--diag_drift_seed_line_ymin_mm") a.diag_drift_seed_line_ymin_mm = std::stod(need(k));
    else if (k == "--diag_drift_seed_line_ymax_mm") a.diag_drift_seed_line_ymax_mm = std::stod(need(k));

    else if (k == "--write_shaped") a.write_shaped = std::stoi(need(k));
    else if (k == "--shape_tau_ns") a.shape_tau_ns = std::stod(need(k));
    else if (k == "--shape_use_polya") a.shape_use_polya = std::stoi(need(k));
    else if (k == "--shape_polya_theta") a.shape_polya_theta = std::stod(need(k));
    else if (k == "--shape_mean_gain") a.shape_mean_gain = std::stod(need(k));
    else if (k == "--shape_seed") a.shape_seed = (unsigned long)std::stoul(need(k));

    else if (k == "--help" || k == "-h") { Usage(); std::exit(0); }
    else { std::cerr << "Unknown arg: " << k << "\n"; Usage(); std::exit(2); }
  }

  a.nevents = std::max(0, a.nevents);
  if (a.nbins <= 0) a.nbins = 1;
  if (a.dt_ns <= 0) a.dt_ns = 1.0;

  a.track_length_cm = std::max(0.1, a.track_length_cm);
  a.mean_clusters_per_cm = std::max(0.0, a.mean_clusters_per_cm);
  a.poisson_mean_e = std::max(0.0, a.poisson_mean_e);
  a.max_primary_electrons = std::max(0, a.max_primary_electrons);
  a.max_avalanches = std::max(0, a.max_avalanches);

  if (a.save_event_waveforms < -1) a.save_event_waveforms = -1;
  if (a.event_store_stride <= 0) a.event_store_stride = 1;
  if (a.event_store_maxbins < 0) a.event_store_maxbins = 0;

  a.shape_tau_ns = std::max(1e-6, a.shape_tau_ns);
  a.shape_polya_theta = std::max(1e-6, a.shape_polya_theta);
  a.shape_mean_gain = std::max(1e-12, a.shape_mean_gain);

  a.diag_drift_nseeds = std::max(4, a.diag_drift_nseeds);
  a.diag_drift_seed_r_um = std::max(50.0, a.diag_drift_seed_r_um);
  a.diag_drift_seed_line_x_um = std::max(10.0, a.diag_drift_seed_line_x_um);

  return a;
}

static void ConfigureGas(MediumMagboltz& gas, const GasConfig& g) {
  if (g.name != "arco2_75_25") throw std::runtime_error("Only gas 'arco2_75_25' implemented.");
  gas.SetComposition("ar", 75.0, "co2", 25.0);
  gas.SetTemperature(g.temperature_K);
  gas.SetPressure(g.pressure_Torr);
  gas.Initialise(true);

  // IMPORTANT for DriftLineRKF:
  // MediumMagboltz needs a transport table over a field range to return drift velocities.
  // Units: V/cm.
  gas.SetFieldGrid(50.0, 300000.0, 30, true);
  gas.GenerateGasTable();
}

static void BuildField(ComponentAnalyticField& comp,
                       MediumMagboltz& gas,
                       const GeometryConfig& geo,
                       FieldMode mode,
                       double Vscan) {
  comp.SetMedium(&gas);

  const double H = geo.chamber_half_cm;
  comp.AddPlaneX(-H, 0.0, "wall_xmin");
  comp.AddPlaneX(+H, 0.0, "wall_xmax");
  comp.AddPlaneY(-H, 0.0, "wall_ymin");
  comp.AddPlaneY(+H, 0.0, "wall_ymax");

  double Vsense = 0.0;
  double Vfield = 0.0;
  if (mode == FieldMode::Sense0_FieldNeg) { Vsense = 0.0; Vfield = -Vscan; }
  else if (mode == FieldMode::SensePos_Field0) { Vsense = +Vscan; Vfield = 0.0; }
  else { Vsense = 0.0; Vfield = +Vscan; }

  comp.AddWire(geo.x_fieldL, geo.y_field, geo.field_d_cm, Vfield, "fieldL");
  comp.AddWire(geo.x_sense,  geo.y_sense, geo.sense_d_cm, Vsense, "sense");
  comp.AddWire(geo.x_fieldR, geo.y_field, geo.field_d_cm, Vfield, "fieldR");

  comp.AddReadout("sense");
}

int main(int argc, char** argv) {
  const Args args = ParseArgs(argc, argv);

  GeometryConfig geo;
  geo.gap_cm = args.gap_mm * units::mm;
  geo.sense_d_cm = args.sense_d_um * units::um;
  geo.field_d_cm = args.field_d_mm * units::mm;
  geo.chamber_half_cm = args.chamber_half_cm * units::cm;
  geo.Finalize();

  GasConfig gasCfg; gasCfg.name = args.gas;

  const FieldMode mode = ParseFieldMode(args.field_mode);
  const PlacementMode placement = ParsePlacement(args.placement);
  const EPerClusterMode eMode = ParseEPerClusterMode(args.e_per_cluster_mode);

  // diagnostics config
  threewire_diag::DiagConfig dcfg;
  dcfg.enable = (args.diag != 0);
  dcfg.out_dir = args.diag_dir;
  dcfg.dump_cell = (args.diag_cell != 0);
  dcfg.dump_potential_contour = (args.diag_potential != 0);
  dcfg.dump_efield_lines = (args.diag_efield != 0);
  dcfg.dump_drift = (args.diag_drift != 0);
  dcfg.dump_signal = (args.diag_signal != 0);
  dcfg.dump_efield_profile = (args.diag_profile != 0);
  dcfg.xmin_cm = -geo.chamber_half_cm;
  dcfg.xmax_cm = +geo.chamber_half_cm;
  dcfg.ymin_cm = -geo.chamber_half_cm;
  dcfg.ymax_cm = +geo.chamber_half_cm;

  dcfg.drift_nseeds = args.diag_drift_nseeds;
  dcfg.drift_seed_mode = args.diag_drift_seed_mode;
  dcfg.drift_seed_r_cm = args.diag_drift_seed_r_um * units::um;
  dcfg.drift_seed_line_x_cm = args.diag_drift_seed_line_x_um * units::um;
  dcfg.drift_seed_line_ymin_cm = args.diag_drift_seed_line_ymin_mm * units::mm;
  dcfg.drift_seed_line_ymax_cm = args.diag_drift_seed_line_ymax_mm * units::mm;

  // shaping config
  threewire_pulse::ShapeConfig scfg;
  scfg.enable = (args.write_shaped != 0);
  scfg.tau_ns = args.shape_tau_ns;
  scfg.use_polya = (args.shape_use_polya != 0);
  scfg.polya_theta = args.shape_polya_theta;
  scfg.mean_gain = args.shape_mean_gain;
  scfg.seed = args.shape_seed;

  std::mt19937_64 rng(args.seed);

  TFile fout(args.out.c_str(), "RECREATE");
  TTree summary("summary", "Three-wire synthetic scan summary");

  double V = 0.0;
  int event = 0;

  double Q_induced_C = 0.0;
  double I_peak_abs_A = 0.0;
  double I_peak_signed_A = 0.0;
  double S_peak_arb = 0.0;
  double V_peak_50ohm_V = 0.0;

  int Ne = 0, Ni = 0;
  int Nclusters = 0;
  int Nprim = 0;
  int Naval = 0;
  int Narrivals = 0;
  double t_first_arrival_ns = -1.0;
  double scale_S = 1.0;

  summary.Branch("V", &V);
  summary.Branch("event", &event);
  summary.Branch("Q_induced_C", &Q_induced_C);
  summary.Branch("I_peak_abs_A", &I_peak_abs_A);
  summary.Branch("I_peak_signed_A", &I_peak_signed_A);
  summary.Branch("S_peak_arb", &S_peak_arb);
  summary.Branch("V_peak_50ohm_V", &V_peak_50ohm_V);
  summary.Branch("Ne", &Ne);
  summary.Branch("Ni", &Ni);
  summary.Branch("Nclusters", &Nclusters);
  summary.Branch("Nprim", &Nprim);
  summary.Branch("Naval", &Naval);
  summary.Branch("Narrivals", &Narrivals);
  summary.Branch("t_first_arrival_ns", &t_first_arrival_ns);
  summary.Branch("scale_S", &scale_S);

  // Per-event waveform tree (optional)
  TTree* events = nullptr;
  double evt_V = 0.0;
  int evt_event = 0;
  float evt_S_peak_arb = 0.0f;
  double evt_I_peak_abs_A = 0.0;
  double evt_V_peak_50ohm_V = 0.0;
  std::vector<float> evt_t_ns;
  std::vector<float> evt_I_A;
  std::vector<float> evt_S_arb;

  if (args.write_event_tree) {
    events = new TTree("events", "Per-event waveforms (downsampled)");
    events->Branch("V", &evt_V, "V/D");
    events->Branch("event", &evt_event, "event/I");
    events->Branch("S_peak_arb", &evt_S_peak_arb);
    events->Branch("I_peak_abs_A", &evt_I_peak_abs_A, "I_peak_abs_A/D");
    events->Branch("V_peak_50ohm_V", &evt_V_peak_50ohm_V, "V_peak_50ohm_V/D");
    events->Branch("t_ns", &evt_t_ns);
    events->Branch("I_A", &evt_I_A);
    events->Branch("S_arb", &evt_S_arb);
  }

  auto want_store_event = [&](int ev) -> bool {
    if (!args.write_event_tree && !args.save_event_hists) return false;
    if (args.save_event_waveforms < 0) return true; // all
    return ev < args.save_event_waveforms;
  };

  MediumMagboltz gas;
  ConfigureGas(gas, gasCfg);

  const double dt_s = args.dt_ns * 1e-9;

  for (V = args.vmin; V <= args.vmax + 0.5 * args.vstep; V += args.vstep) {
    std::cout << "[three_wire_synth_scan] V=" << V << " V\n";

    ComponentAnalyticField comp;
    BuildField(comp, gas, geo, mode, V);

    Sensor sensor;
    sensor.AddComponent(&comp);
    sensor.AddElectrode(&comp, "sense");
    sensor.SetTimeWindow(0.0, args.dt_ns, args.nbins);
    sensor.SetArea(-geo.chamber_half_cm, -geo.chamber_half_cm, -geo.chamber_half_cm,
                   +geo.chamber_half_cm, +geo.chamber_half_cm, +geo.chamber_half_cm);

    if (dcfg.enable) {
      const std::string pref = "V_" + std::to_string((int)std::lround(V));
      threewire_diag::dump_cell_view(comp, dcfg, pref);
      threewire_diag::dump_potential_contour(comp, dcfg, pref);
      threewire_diag::dump_efield_lines(comp, dcfg, pref);
      threewire_diag::dump_efield_profile(comp, dcfg, pref);
    }

    if (dcfg.enable && dcfg.dump_drift) {
      const std::string pref = "V_" + std::to_string((int)std::lround(V));
      const double r_wire = 0.5 * geo.sense_d_cm;
      threewire_diag::dump_drift_lines_clean(comp, sensor, dcfg, pref, geo.x_sense, geo.y_sense, r_wire);
    }

    AvalancheMicroscopic aval;
    aval.SetSensor(&sensor);
    aval.EnableSignalCalculation();

    fout.cd();
    TDirectory* dV = fout.mkdir(Form("V_%04d", (int)std::lround(V)));
    dV->cd();

    TH1D hI("Iavg", "Average induced current;time [ns];I [A]",
            args.nbins, 0.0, args.nbins * args.dt_ns);
    TH1D hS("Savg", "Average shaped pulse (arb);time [ns];arb",
            args.nbins, 0.0, args.nbins * args.dt_ns);

    TDirectory* dEvents = dV->mkdir("events");

    const double meanClusters = args.mean_clusters_per_cm * args.track_length_cm;
    std::poisson_distribution<int> poisClusters(std::max(0.0, meanClusters));
    std::poisson_distribution<int> poisE(std::max(0.0, args.poisson_mean_e));
    std::uniform_real_distribution<double> uni01(0.0, 1.0);
    std::uniform_int_distribution<int> uniE15(1, 5);
    std::uniform_real_distribution<double> uniPhi(0.0, 2.0 * M_PI);
    std::normal_distribution<double> gausY(0.0, args.track_sigma_y_um * units::um);

    const double r_wire = 0.5 * geo.sense_d_cm;
    const double r0 = r_wire + std::max(10.0, args.inject_offset_um) * units::um;

    std::vector<double> arrivals;
    std::vector<double> shaped;

    for (event = 0; event < args.nevents; ++event) {
      sensor.ClearSignal();
      sensor.NewSignal();

      Q_induced_C = 0.0;
      I_peak_abs_A = 0.0;
      I_peak_signed_A = 0.0;
      S_peak_arb = 0.0;
      V_peak_50ohm_V = 0.0;

      Ne = Ni = 0;
      Nclusters = Nprim = Naval = 0;
      scale_S = 1.0;

      arrivals.clear();
      Narrivals = 0;
      t_first_arrival_ns = -1.0;

      if (std::abs(V) < 1e-12) { summary.Fill(); continue; }

      Nclusters = std::max(0, poisClusters(rng));

      const double halfL = 0.5 * args.track_length_cm;
      const double xMin = args.track_center_x_cm - halfL;
      const double xMax = args.track_center_x_cm + halfL;
      const double H = geo.chamber_half_cm - 0.05;
      const double xMinClip = std::max(xMin, -H);
      const double xMaxClip = std::min(xMax, +H);

      for (int ic = 0; ic < Nclusters; ++ic) {
        const double u = uni01(rng);
        const double xc = xMinClip + u * (xMaxClip - xMinClip);
        const double yc = args.track_center_y_cm + gausY(rng);

        int nel = 0;
        if (eMode == EPerClusterMode::Uniform1to5) nel = uniE15(rng);
        else nel = std::max(0, poisE(rng));

        for (int ie = 0; ie < nel; ++ie) {
          if (args.max_primary_electrons > 0 && Nprim >= args.max_primary_electrons) break;

          double xe = 0.0, ye = 0.0;
          if (placement == PlacementMode::NearWire) {
            const double phi = uniPhi(rng);
            xe = geo.x_sense + r0 * std::cos(phi);
            ye = geo.y_sense + r0 * std::sin(phi);
          } else {
            xe = xc;
            ye = yc;
          }

          ++Nprim;
          if (args.max_avalanches > 0 && Naval >= args.max_avalanches) continue;

          const int n_before = aval.GetNumberOfElectronEndpoints();
          aval.AvalancheElectron(xe, ye, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
          const int n_after = aval.GetNumberOfElectronEndpoints();

          int ne = 0, ni = 0;
          aval.GetAvalancheSize(ne, ni);
          Ne += ne;
          Ni += ni;
          ++Naval;

          for (size_t iend = (size_t)n_before; iend < (size_t)n_after; ++iend) {
            double x_start=0, y_start=0, z_start=0, t_start=0, e_start=0;
            double x_end=0,   y_end=0,   z_end=0,   t_end=0,   e_end=0;
            int status=0;
            aval.GetElectronEndpoint(iend,
                                     x_start, y_start, z_start, t_start, e_start,
                                     x_end,   y_end,   z_end,   t_end,   e_end,
                                     status);
            if (t_end >= 0.0) arrivals.push_back(t_end);
          }
        }
        if (args.max_primary_electrons > 0 && Nprim >= args.max_primary_electrons) break;
      }

      if (args.scale_waveform && Naval > 0 && Nprim > Naval) scale_S = double(Nprim) / double(Naval);

      Narrivals = (int)arrivals.size();
      if (!arrivals.empty()) t_first_arrival_ns = *std::min_element(arrivals.begin(), arrivals.end());

      if (scfg.enable) {
        threewire_pulse::shape_from_arrivals(arrivals, args.nbins, args.dt_ns, 0.0, shaped, scfg, nullptr);
      } else {
        shaped.assign(args.nbins, 0.0);
      }

      const bool doSave = want_store_event(event);

      TH1D* hEvtI = nullptr;
      TH1D* hEvtS = nullptr;
      TH1D* hEvtV50 = nullptr;

      if (doSave && args.save_event_hists) {
        dEvents->cd();
        hEvtI = new TH1D(Form("I_evt_%04d", event), "Event induced current;time [ns];I [A]",
                         args.nbins, 0.0, args.nbins * args.dt_ns);
        hEvtS = new TH1D(Form("S_evt_%04d", event), "Event shaped pulse (arb);time [ns];arb",
                         args.nbins, 0.0, args.nbins * args.dt_ns);
        hEvtV50 = new TH1D(Form("V50_evt_%04d", event), "Event voltage into 50#Omega;time [ns];V [V]",
                           args.nbins, 0.0, args.nbins * args.dt_ns);
        dV->cd();
      }

      if (doSave && args.write_event_tree && events) {
        evt_V = V;
        evt_event = event;
        evt_t_ns.clear();
        evt_I_A.clear();
        evt_S_arb.clear();
      }

      const int stride = std::max(1, args.event_store_stride);
      const int maxbins = args.event_store_maxbins;
      int kept = 0;

      for (int i = 0; i < args.nbins; ++i) {
        const double is = sensor.GetSignal("sense", i) * scale_S;
        hI.AddBinContent(i + 1, is);

        if (std::abs(is) > I_peak_abs_A) I_peak_abs_A = std::abs(is);
        if (std::abs(is) > std::abs(I_peak_signed_A)) I_peak_signed_A = is;

        Q_induced_C += is * dt_s;

        const double ss = shaped[i];
        hS.AddBinContent(i + 1, ss);

        const double absS = std::abs(ss);
        if (absS > S_peak_arb) S_peak_arb = absS;

        if (hEvtI) hEvtI->SetBinContent(i + 1, is);
        if (hEvtS) hEvtS->SetBinContent(i + 1, ss);
        if (hEvtV50) hEvtV50->SetBinContent(i + 1, 50.0 * is);

        if (doSave && args.write_event_tree && events) {
          if ((i % stride) == 0) {
            if (maxbins > 0 && kept >= maxbins) continue;
            evt_t_ns.push_back((float)((i + 0.5) * args.dt_ns));
            evt_I_A.push_back((float)is);
            evt_S_arb.push_back((float)ss);
            kept++;
          }
        }
      }

      V_peak_50ohm_V = 50.0 * I_peak_abs_A;

      if (doSave && args.write_event_tree && events) {
        evt_S_peak_arb = (float)S_peak_arb;
        evt_I_peak_abs_A = I_peak_abs_A;
        evt_V_peak_50ohm_V = V_peak_50ohm_V;
        events->Fill();
      }

      if (hEvtI || hEvtS || hEvtV50) {
        dEvents->cd();
        if (hEvtI) { hEvtI->Write(); delete hEvtI; }
        if (hEvtS) { hEvtS->Write(); delete hEvtS; }
        if (hEvtV50) { hEvtV50->Write(); delete hEvtV50; }
        dV->cd();
      }

      summary.Fill();

      if (dcfg.enable && dcfg.dump_signal && event == 0) {
        const std::string pref = "V_" + std::to_string((int)std::lround(V));
        threewire_diag::dump_signal_plot(sensor, dcfg, pref, "sense");
      }
    }

    if (args.nevents > 0) {
      hI.Scale(1.0 / args.nevents);
      hS.Scale(1.0 / args.nevents);
    }
    hI.Write();
    hS.Write();
  }

  fout.cd();
  if (events) events->Write();
  summary.Write();
  fout.Close();

  std::cout << "Wrote: " << args.out << "\n";

  if (args.diag && args.diag_quick_exit) {
    std::quick_exit(0);
  }
  return 0;
}