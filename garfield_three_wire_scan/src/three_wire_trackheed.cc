#include <iostream>
#include <string>
#include <cstdlib>
#include <cmath>
#include <stdexcept>
#include <algorithm>

#include "TFile.h"
#include "TTree.h"
#include "TH1D.h"
#include "TDirectory.h"

#include "Garfield/MediumMagboltz.hh"
#include "Garfield/ComponentAnalyticField.hh"
#include "Garfield/Sensor.hh"
#include "Garfield/AvalancheMicroscopic.hh"

#ifdef HAS_GARFIELD_TRACKHEED
  #include "Garfield/TrackHeed.hh"
#endif

#include "common.hh"

using namespace Garfield;

struct Args {
  std::string out = "three_wire_trackheed.root";
  double vmin = 0.0, vmax = 3000.0, vstep = 100.0;
  int nevents = 50;

  double dt_ns = 0.5;
  int nbins = 8000;

  std::string field_mode = "sense0_fieldneg";

  double gap_mm = 7.0;
  double sense_d_um = 8.0;
  double field_d_mm = 2.0;
  double chamber_half_cm = 5.0;

  std::string gas = "arco2_75_25";

  double beta_mev = 1.0;
  double track_margin_cm = 0.2;

  // Hard safety cap on total avalanches attempted (legacy name).
  int max_primaries = 2000;

  // Performance controls
  int max_electrons = 50;      // max electrons to avalanche per event
  int max_clusters = 200;      // max clusters to step through per event
  bool scale_waveform = true;  // rescale waveform by Ntotal/Nused
  bool stop_when_throttled = true; // if true, stop after reaching max_electrons
  int progress_every_clusters = 25; // progress print cadence (0 disables)
};

static void Usage() {
  std::cout <<
    "three_wire_trackheed options:\n"
    "  --out FILE\n"
    "  --vmin V --vmax V --vstep V\n"
    "  --nevents N\n"
    "  --dt_ns X --nbins N\n"
    "  --field_mode sense0_fieldneg|sensepos_field0|sense0_fieldpos\n"
    "  --gap_mm X\n"
    "  --sense_d_um X\n"
    "  --field_d_mm X\n"
    "  --chamber_half_cm X\n"
    "  --gas arco2_75_25\n"
    "  --beta_mev X\n"
    "  --max_primaries N\n"
    "  --max_electrons N          (cap avalanches per event; default 50)\n"
    "  --max_clusters N           (cap clusters per event; default 200)\n"
    "  --scale_waveform 0|1       (rescale by Ntotal/Nused; default 1)\n"
    "  --stop_when_throttled 0|1  (stop after max_electrons; default 1)\n"
    "  --progress_every_clusters N (print progress; default 25; 0 disables)\n";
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
    else if (k == "--beta_mev") a.beta_mev = std::stod(need(k));
    else if (k == "--max_primaries") a.max_primaries = std::stoi(need(k));
    else if (k == "--max_electrons") a.max_electrons = std::stoi(need(k));
    else if (k == "--max_clusters") a.max_clusters = std::stoi(need(k));
    else if (k == "--scale_waveform") a.scale_waveform = (std::stoi(need(k)) != 0);
    else if (k == "--stop_when_throttled") a.stop_when_throttled = (std::stoi(need(k)) != 0);
    else if (k == "--progress_every_clusters") a.progress_every_clusters = std::stoi(need(k));
    else if (k == "--help" || k == "-h") { Usage(); std::exit(0); }
    else { std::cerr << "Unknown arg: " << k << "\n"; Usage(); std::exit(2); }
  }

  // Semantics:
  //   max_electrons < 0 : no limit
  //   max_electrons = 0 : avalanche NONE (diagnostic mode)
  //   max_electrons > 0 : avalanche up to that many electrons
  // So only clamp very negative nonsense if you want; otherwise keep it.
  a.nevents = std::max(0, a.nevents);
  a.max_primaries = std::max(0, a.max_primaries);
  a.max_clusters = std::max(0, a.max_clusters);
  a.progress_every_clusters = std::max(0, a.progress_every_clusters);
  if (a.nbins <= 0) a.nbins = 1;
  if (a.dt_ns <= 0) a.dt_ns = 1.0;
  return a;
}

static void ConfigureGas(MediumMagboltz& gas, const GasConfig& g) {
  if (g.name != "arco2_75_25") {
    throw std::runtime_error("Only gas 'arco2_75_25' implemented right now.");
  }
  gas.SetComposition("ar", 75.0, "co2", 25.0);
  gas.SetTemperature(g.temperature_K);
  gas.SetPressure(g.pressure_Torr);
  gas.Initialise(true);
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
  else if (mode == FieldMode::Sense0_FieldPos) { Vsense = 0.0; Vfield = +Vscan; }

  comp.AddWire(geo.x_fieldL, geo.y_field, geo.field_d_cm, Vfield, "fieldL");
  comp.AddWire(geo.x_sense,  geo.y_sense, geo.sense_d_cm, Vsense, "sense");
  comp.AddWire(geo.x_fieldR, geo.y_field, geo.field_d_cm, Vfield, "fieldR");
}

int main(int argc, char** argv) {
#ifndef HAS_GARFIELD_TRACKHEED
  std::cerr << "This Garfield build does not provide Garfield/TrackHeed.hh.\n";
  return 2;
#else
  const Args args = ParseArgs(argc, argv);

  GeometryConfig geo;
  geo.gap_cm = args.gap_mm * units::mm;
  geo.sense_d_cm = args.sense_d_um * units::um;
  geo.field_d_cm = args.field_d_mm * units::mm;
  geo.chamber_half_cm = args.chamber_half_cm * units::cm;
  geo.Finalize();

  GasConfig gasCfg;
  gasCfg.name = args.gas;

  const FieldMode mode = ParseFieldMode(args.field_mode);

  TFile fout(args.out.c_str(), "RECREATE");
  TTree summary("summary", "Three-wire TrackHeed scan summary");

  double V = 0.0;
  int event = 0;
  double Q_induced_C = 0.0;
  double I_peak_A = 0.0;
  int Ne = 0, Ni = 0;
  int Nprim = 0;

  int Ntotal_e = 0;
  int Nused_e = 0;
  double scale_S = 1.0;
  int Nclusters_seen = 0;

  summary.Branch("V", &V);
  summary.Branch("event", &event);
  summary.Branch("Q_induced_C", &Q_induced_C);
  summary.Branch("I_peak_A", &I_peak_A);
  summary.Branch("Ne", &Ne);
  summary.Branch("Ni", &Ni);
  summary.Branch("Nprim", &Nprim);
  summary.Branch("Ntotal_e", &Ntotal_e);
  summary.Branch("Nused_e", &Nused_e);
  summary.Branch("scale_S", &scale_S);
  summary.Branch("Nclusters_seen", &Nclusters_seen);

  MediumMagboltz gas;
  ConfigureGas(gas, gasCfg);

  for (V = args.vmin; V <= args.vmax + 0.5 * args.vstep; V += args.vstep) {
    std::cout << "[three_wire_trackheed] V=" << V << " V\n";

    ComponentAnalyticField comp;
    BuildField(comp, gas, geo, mode, V);

    Sensor sensor;
    sensor.AddComponent(&comp);
    sensor.AddElectrode(&comp, "sense");
    sensor.SetTimeWindow(0.0, args.dt_ns, args.nbins);

    AvalancheMicroscopic aval;
    aval.SetSensor(&sensor);
    aval.EnableSignalCalculation();

    // IMPORTANT: construct with Sensor* (matches your header / avoids version pitfalls).
    TrackHeed heed(&sensor);
    heed.SetParticle("e-");
    heed.SetEnergy(args.beta_mev * 1e6); // eV

    fout.cd();
    TDirectory* dV = fout.mkdir(Form("V_%04d", (int)std::lround(V)));
    dV->cd();
    TH1D hI("Iavg", "Average induced current (TrackHeed);time [ns];I [A]",
            args.nbins, 0.0, args.nbins * args.dt_ns);

    for (event = 0; event < args.nevents; ++event) {
      sensor.ClearSignal();

      Q_induced_C = 0.0;
      I_peak_A = 0.0;
      Ne = 0;
      Ni = 0;
      Nprim = 0;
      Ntotal_e = 0;
      Nused_e = 0;
      scale_S = 1.0;
      Nclusters_seen = 0;

      if (std::abs(V) < 1e-12) {
        summary.Fill();
        continue;
      }

      const double Htrack = geo.chamber_half_cm - args.track_margin_cm;
      const double x0 = -Htrack;
      const double y0 = 0.0;
      const double z0 = 0.0;
      const double t0 = 0.0;

      // Direction: +x
      heed.NewTrack(x0, y0, z0, t0, 1.0, 0.0, 0.0);

      double xc=0, yc=0, zc=0, tc=0;
      int nc=0;
      double ec=0, extra=0;

      // Loop over clusters
      while (heed.GetCluster(xc, yc, zc, tc, nc, ec, extra)) {
        ++Nclusters_seen;

        if (args.progress_every_clusters > 0 &&
            (Nclusters_seen % args.progress_every_clusters) == 0) {
          std::cout << "  [event " << event << "] clusters=" << Nclusters_seen
                    << " Ntotal_e=" << Ntotal_e
                    << " Nused_e=" << Nused_e
                    << " Nprim=" << Nprim << "\n";
        }

        if (args.max_clusters > 0 && Nclusters_seen > args.max_clusters) break;

        // Count total electrons cheaply using nc (no GetElectron needed for totals)
        Ntotal_e += std::max(0, nc);

        // If we're already throttled and we don't care about a more accurate Ntotal,
        // we can stop early for speed.
        // If max_electrons == 0, we are in "no avalanches" diagnostic mode.
        if (args.max_electrons == 0) {
          // Still allow cluster counting, but don't call GetElectron / AvalancheElectron at all.
          if (args.max_clusters > 0 && Nclusters_seen >= args.max_clusters) break;
          continue;
        }

        // If max_electrons > 0 and we've hit the cap, optionally stop early.
        if (args.max_electrons > 0 && Nused_e >= args.max_electrons && args.stop_when_throttled) {
          break;
        }

        // Decide how many electrons in THIS cluster to avalanche.
        int nDo = nc;
        if (args.max_electrons > 0) {
          nDo = std::min(nc, args.max_electrons - Nused_e);
        }
        // if args.max_electrons < 0 -> unlimited within cluster (nDo = nc)
        nDo = std::max(0, nDo);

        for (int i = 0; i < nDo; ++i) {
          if (args.max_primaries > 0 && Nprim >= args.max_primaries) break;

          double xe=0, ye=0, ze=0, te=0, ee=0;
          double dxe=0, dye=0, dze=0;
          if (!heed.GetElectron((unsigned int)i, xe, ye, ze, te, ee, dxe, dye, dze)) continue;

          // Optional: add a tiny progress print so it never looks frozen:
          // if ((Nused_e % 10) == 0) std::cout << "    avalanches done: " << Nused_e << "\n";

          aval.AvalancheElectron(xe, ye, ze, te, ee, 0.0, 0.0, 0.0);

          int ne = 0, ni = 0;
          aval.GetAvalancheSize(ne, ni);
          Ne += ne;
          Ni += ni;

          ++Nused_e;
          ++Nprim;
        }

        if (args.max_primaries > 0 && Nprim >= args.max_primaries) break;
      }

      if (args.scale_waveform && Nused_e > 0) {
        // If we stopped early, Ntotal_e is approximate (clusters processed only).
        // That’s fine for fast scans; you can disable stop_when_throttled to refine.
        scale_S = (Ntotal_e > Nused_e) ? (double(Ntotal_e) / double(Nused_e)) : 1.0;
      } else {
        scale_S = 1.0;
      }

      for (int i = 0; i < args.nbins; ++i) {
        const double is = sensor.GetSignal("sense", i) * scale_S;
        hI.AddBinContent(i + 1, is);

        const double absis = std::abs(is);
        if (absis > I_peak_A) I_peak_A = absis;

        Q_induced_C += is * (args.dt_ns * 1e-9);
      }

      summary.Fill();
    }

    if (args.nevents > 0) hI.Scale(1.0 / args.nevents);
    hI.Write();
  }

  fout.cd();
  summary.Write();
  fout.Close();

  std::cout << "Wrote: " << args.out << "\n";
  return 0;
#endif
}