#include <iostream>
#include <string>
#include <cstdlib>
#include <cmath>

#include "TFile.h"
#include "TTree.h"
#include "TH1D.h"
#include "TDirectory.h"

#include "Garfield/MediumMagboltz.hh"
#include "Garfield/ComponentAnalyticField.hh"
#include "Garfield/Sensor.hh"
#include "Garfield/AvalancheMicroscopic.hh"

#include "common.hh"

using namespace Garfield;

struct Args {
  std::string out = "three_wire_scan.root";
  double vmin = 0.0, vmax = 3000.0, vstep = 100.0;
  int nevents = 200;

  double dt_ns = 0.2;
  int nbins = 5000;

  double inject_offset_um = 50.0; // electron starts at wire radius + this
  std::string field_mode = "sense0_fieldneg";

  double gap_mm = 7.0;
  double sense_d_um = 8.0;
  double field_d_mm = 2.0;
  double chamber_half_cm = 5.0;

  std::string gas = "arco2_75_25";
};

static void Usage() {
  std::cout <<
    "three_wire_scan options:\n"
    "  --out FILE\n"
    "  --vmin V --vmax V --vstep V\n"
    "  --nevents N\n"
    "  --dt_ns X --nbins N\n"
    "  --inject_offset_um X\n"
    "  --field_mode sense0_fieldneg|sensepos_field0|sense0_fieldpos\n"
    "  --gap_mm X\n"
    "  --sense_d_um X\n"
    "  --field_d_mm X\n"
    "  --chamber_half_cm X\n"
    "  --gas arco2_75_25\n";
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
    else if (k == "--inject_offset_um") a.inject_offset_um = std::stod(need(k));
    else if (k == "--field_mode") a.field_mode = need(k);
    else if (k == "--gap_mm") a.gap_mm = std::stod(need(k));
    else if (k == "--sense_d_um") a.sense_d_um = std::stod(need(k));
    else if (k == "--field_d_mm") a.field_d_mm = std::stod(need(k));
    else if (k == "--chamber_half_cm") a.chamber_half_cm = std::stod(need(k));
    else if (k == "--gas") a.gas = need(k);
    else if (k == "--help" || k == "-h") { Usage(); std::exit(0); }
    else { std::cerr << "Unknown arg: " << k << "\n"; Usage(); std::exit(2); }
  }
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

  // Grounded chamber walls as planes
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

  // Wires: x, y, diameter(cm), voltage(V), label
  comp.AddWire(geo.x_fieldL, geo.y_field, geo.field_d_cm, Vfield, "fieldL");
  comp.AddWire(geo.x_sense,  geo.y_sense, geo.sense_d_cm, Vsense, "sense");
  comp.AddWire(geo.x_fieldR, geo.y_field, geo.field_d_cm, Vfield, "fieldR");

  // NOTE: This Garfield++ build does not provide a zero-arg SetGeometry().
  // The analytic component is ready after AddWire/AddPlane*.
}

int main(int argc, char** argv) {
  const Args args = ParseArgs(argc, argv);

  GeometryConfig geo;
  geo.gap_cm      = args.gap_mm * units::mm;
  geo.sense_d_cm  = args.sense_d_um * units::um;
  geo.field_d_cm  = args.field_d_mm * units::mm;
  geo.chamber_half_cm = args.chamber_half_cm * units::cm;
  geo.Finalize();

  GasConfig gasCfg;
  gasCfg.name = args.gas;

  const FieldMode mode = ParseFieldMode(args.field_mode);

  // ROOT output
  TFile fout(args.out.c_str(), "RECREATE");
  TTree summary("summary", "Three-wire single-e- scan summary");

  double V = 0.0;
  int event = 0;
  double Q_induced_C = 0.0;
  double I_peak_A = 0.0;
  int Ne = 0, Ni = 0;

  summary.Branch("V", &V);
  summary.Branch("event", &event);
  summary.Branch("Q_induced_C", &Q_induced_C);
  summary.Branch("I_peak_A", &I_peak_A);
  summary.Branch("Ne", &Ne);
  summary.Branch("Ni", &Ni);

  MediumMagboltz gas;
  ConfigureGas(gas, gasCfg);

  for (V = args.vmin; V <= args.vmax + 0.5 * args.vstep; V += args.vstep) {
    std::cout << "[three_wire_scan] V=" << V << " V\n";

    ComponentAnalyticField comp;
    BuildField(comp, gas, geo, mode, V);

    Sensor sensor;
    sensor.AddComponent(&comp);
    sensor.AddElectrode(&comp, "sense");
    sensor.SetTimeWindow(0.0, args.dt_ns, args.nbins);

    AvalancheMicroscopic aval;
    aval.SetSensor(&sensor);
    aval.EnableSignalCalculation();
    // Some Garfield++ versions don't expose SetDistanceSteps; defaults are OK for now.

    fout.cd();
    TDirectory* dV = fout.mkdir(Form("V_%04d", (int)std::lround(V)));
    dV->cd();
    TH1D hI("Iavg", "Average induced current;time [ns];I [A] (Garfield units)",
            args.nbins, 0.0, args.nbins * args.dt_ns);

    for (event = 0; event < args.nevents; ++event) {
      // IMPORTANT: Clear signals each event so they don't accumulate.
      sensor.ClearSignal();

      Q_induced_C = 0.0;
      I_peak_A = 0.0;
      Ne = 0;
      Ni = 0;

      if (std::abs(V) < 1e-12) {
        summary.Fill();
        continue;
      }

      const double r_wire = 0.5 * geo.sense_d_cm;
      const double r0 = r_wire + args.inject_offset_um * units::um;
      const double x0 = geo.x_sense + r0;
      const double y0 = geo.y_sense;

      // Start a single electron near the sense wire.
      // Arguments: x,y,z,t,e,dx,dy,dz (direction components are ignored by some models).
      aval.AvalancheElectron(x0, y0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0);

      int ne = 0, ni = 0;
      aval.GetAvalancheSize(ne, ni);
      Ne = ne;
      Ni = ni;

      for (int i = 0; i < args.nbins; ++i) {
        const double is = sensor.GetSignal("sense", i);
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
}