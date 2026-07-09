#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <TApplication.h>
#include <TAxis.h>
#include <TCanvas.h>
#include <TGraph.h>
#include <TLegend.h>
#include <TROOT.h>
#include <TStyle.h>

#include "Garfield/AvalancheMicroscopic.hh"
#include "Garfield/ComponentAnalyticField.hh"
#include "Garfield/MediumMagboltz.hh"
#include "Garfield/Sensor.hh"
#include "Garfield/TrackHeed.hh"

namespace fs = std::filesystem;

namespace {

struct Options {
  std::string gasFile;
  std::string gasName = "gas";
  std::string outputDir = "OUT/signal_debug";
  std::string runTag = "signal_debug";

  double voltageV = 1000.0;
  double wireDiameterUm = 25.0;
  double outerRadiusCm = 5.0;
  double halfLengthCm = 5.0;
  double sensorRadiusCm = 5.0;

  double x0Cm = -0.5;
  double y0Cm = 0.0;
  double z0Cm = 0.0;
  double dx = 0.0;
  double dy = 0.0;
  double dz = 1.0;
  double trackLengthCm = 0.02;

  double tStartNs = 0.0;
  double tEndNs = 200.0;
  double tStepNs = 0.5;

  double terminationOhm = 50.0;
  double bandwidthHz = 5.0e8;
  double noiseRmsV = 0.001;
  bool addNoise = true;

  bool batch = true;
  bool debug = false;
  bool disableIonDrift = true;
  bool disableElectronSignal = false;
  bool disableIonSignal = false;

  bool writeWaveformCsv = true;
  bool makePlots = true;
};

struct Waveform {
  std::vector<double> tNs;
  std::vector<double> rawCurrentA;
  std::vector<double> rawVoltageV;
  std::vector<double> shapedVoltageV;
  std::vector<double> noisyVoltageV;
};

[[noreturn]] void Die(const std::string& msg) {
  throw std::runtime_error(msg);
}

bool HasFlag(const std::vector<std::string>& args, const std::string& key) {
  for (const auto& a : args) {
    if (a == key) return true;
  }
  return false;
}

std::string GetValue(const std::vector<std::string>& args, const std::string& key,
                     const std::string& fallback = "") {
  for (size_t i = 0; i + 1 < args.size(); ++i) {
    if (args[i] == key) return args[i + 1];
  }
  return fallback;
}

double GetDouble(const std::vector<std::string>& args, const std::string& key,
                 const double fallback) {
  const auto value = GetValue(args, key, "");
  if (value.empty()) return fallback;
  try {
    return std::stod(value);
  } catch (...) {
    Die("Invalid numeric value for " + key + ": " + value);
  }
}

void PrintHelp() {
  std::cout << R"(signal_debug_point

Single-point Garfield++ signal debugger for the single-wire-centered setup.

Required:
  --gas-file PATH

Optional:
  --gas-name NAME
  --output-dir DIR
  --run-tag TAG
  --voltage-V FLOAT
  --wire-diameter-um FLOAT
  --outer-radius-cm FLOAT
  --half-length-cm FLOAT
  --sensor-radius-cm FLOAT

  --x0-cm FLOAT
  --y0-cm FLOAT
  --z0-cm FLOAT
  --dx FLOAT
  --dy FLOAT
  --dz FLOAT
  --track-length-cm FLOAT

  --t-start-ns FLOAT
  --t-end-ns FLOAT
  --t-step-ns FLOAT
  --termination-ohm FLOAT
  --bandwidth-Hz FLOAT
  --noise-rms-V FLOAT
  --no-noise
  --interactive
  --debug
  --no-waveform-csv
  --no-plots
  --disable-ion-drift
  --disable-electron-signal
  --disable-ion-signal
  --help
)";
}

Options ParseArgs(int argc, char* argv[]) {
  std::vector<std::string> args;
  args.reserve(static_cast<size_t>(argc > 0 ? argc - 1 : 0));
  for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);

  if (HasFlag(args, "--help") || HasFlag(args, "-h")) {
    PrintHelp();
    std::exit(0);
  }

  Options opt;
  opt.gasFile = GetValue(args, "--gas-file", "");
  if (opt.gasFile.empty()) Die("Missing required argument: --gas-file");

  opt.gasName = GetValue(args, "--gas-name", opt.gasName);
  opt.outputDir = GetValue(args, "--output-dir", opt.outputDir);
  opt.runTag = GetValue(args, "--run-tag", opt.runTag);

  opt.voltageV = GetDouble(args, "--voltage-V", opt.voltageV);
  opt.wireDiameterUm = GetDouble(args, "--wire-diameter-um", opt.wireDiameterUm);
  opt.outerRadiusCm = GetDouble(args, "--outer-radius-cm", opt.outerRadiusCm);
  opt.halfLengthCm = GetDouble(args, "--half-length-cm", opt.halfLengthCm);
  opt.sensorRadiusCm = GetDouble(args, "--sensor-radius-cm", opt.sensorRadiusCm);

  opt.x0Cm = GetDouble(args, "--x0-cm", opt.x0Cm);
  opt.y0Cm = GetDouble(args, "--y0-cm", opt.y0Cm);
  opt.z0Cm = GetDouble(args, "--z0-cm", opt.z0Cm);
  opt.dx = GetDouble(args, "--dx", opt.dx);
  opt.dy = GetDouble(args, "--dy", opt.dy);
  opt.dz = GetDouble(args, "--dz", opt.dz);
  opt.trackLengthCm = GetDouble(args, "--track-length-cm", opt.trackLengthCm);

  opt.tStartNs = GetDouble(args, "--t-start-ns", opt.tStartNs);
  opt.tEndNs = GetDouble(args, "--t-end-ns", opt.tEndNs);
  opt.tStepNs = GetDouble(args, "--t-step-ns", opt.tStepNs);

  opt.terminationOhm = GetDouble(args, "--termination-ohm", opt.terminationOhm);
  opt.bandwidthHz = GetDouble(args, "--bandwidth-Hz", opt.bandwidthHz);
  opt.noiseRmsV = GetDouble(args, "--noise-rms-V", opt.noiseRmsV);

  opt.addNoise = !HasFlag(args, "--no-noise");
  opt.batch = !HasFlag(args, "--interactive");
  opt.debug = HasFlag(args, "--debug");
  opt.writeWaveformCsv = !HasFlag(args, "--no-waveform-csv");
  opt.makePlots = !HasFlag(args, "--no-plots");

  opt.disableIonDrift = HasFlag(args, "--disable-ion-drift");
  opt.disableElectronSignal = HasFlag(args, "--disable-electron-signal");
  opt.disableIonSignal = HasFlag(args, "--disable-ion-signal");

  return opt;
}

void EnsureDir(const fs::path& dir) {
  std::error_code ec;
  fs::create_directories(dir, ec);
  if (ec) {
    Die("Failed to create output directory: " + dir.string() + " (" + ec.message() +
        ")");
  }
}

double MicronToCm(const double um) { return um * 1.e-4; }

void ConfigureStyle() {
  gStyle->SetOptStat(0);
  gStyle->SetTitleBorderSize(0);
  gStyle->SetCanvasDefW(1400);
  gStyle->SetCanvasDefH(900);
  gStyle->SetPadLeftMargin(0.12f);
  gStyle->SetPadRightMargin(0.05f);
  gStyle->SetPadBottomMargin(0.12f);
  gStyle->SetPadTopMargin(0.08f);
}

std::unique_ptr<Garfield::MediumMagboltz> MakeGas(const Options& opt) {
  auto gas = std::make_unique<Garfield::MediumMagboltz>();
  if (!gas->LoadGasFile(opt.gasFile)) {
    Die("Failed to load gas file: " + opt.gasFile);
  }
  gas->EnableDrift();
  return gas;
}

void ConfigureField(const Options& opt, Garfield::MediumMagboltz* gas,
                    Garfield::ComponentAnalyticField& field) {
  const double wireRadiusCm = 0.5 * MicronToCm(opt.wireDiameterUm);
  field.SetMedium(gas);
  field.AddWire(0.0, 0.0, 2.0 * wireRadiusCm, opt.voltageV, "sense");
  field.AddTube(opt.outerRadiusCm, 0.0, 0, "tube");
}

double PeakAbs(const std::vector<double>& v) {
  double best = 0.0;
  for (const double x : v) best = std::max(best, std::abs(x));
  return best;
}

double LowPassAlpha(const double bandwidthHz, const double dtNs) {
  const double dt = dtNs * 1.e-9;
  const double tau = 1.0 / (2.0 * M_PI * bandwidthHz);
  return dt / (tau + dt);
}

double DeterministicPseudoNoise(const size_t i) {
  const double x = static_cast<double>(i);
  return std::sin(0.173 * x + 0.4) + 0.5 * std::sin(0.081 * x + 1.1) +
         0.25 * std::sin(0.037 * x + 2.2);
}

Waveform BuildWaveformFromSensor(const Options& opt, Garfield::Sensor& sensor) {
  if (opt.tEndNs <= opt.tStartNs) Die("t_end_ns must be > t_start_ns");
  if (opt.tStepNs <= 0.0) Die("t_step_ns must be > 0");
  if (opt.trackLengthCm <= 0.0) Die("track_length_cm must be > 0");

  const unsigned int nBins = static_cast<unsigned int>(
      std::ceil((opt.tEndNs - opt.tStartNs) / opt.tStepNs));
  sensor.SetTimeWindow(opt.tStartNs, opt.tStepNs, nBins);

  Garfield::TrackHeed track;
  track.SetSensor(&sensor);

  const double dnorm = std::sqrt(opt.dx * opt.dx + opt.dy * opt.dy + opt.dz * opt.dz);
  if (dnorm <= 0.0) Die("Track direction vector must be non-zero.");

  const double ux = opt.dx / dnorm;
  const double uy = opt.dy / dnorm;
  const double uz = opt.dz / dnorm;

  // Interpret (x0,y0,z0) as the track center, matching field_debug_visualizer.
  const double xStart = opt.x0Cm - 0.5 * opt.trackLengthCm * ux;
  const double yStart = opt.y0Cm - 0.5 * opt.trackLengthCm * uy;
  const double zStart = opt.z0Cm - 0.5 * opt.trackLengthCm * uz;

  track.SetParticle("mu-");
  track.SetBetaGamma(100.0);
  track.NewTrack(xStart, yStart, zStart, 0.0, ux, uy, uz);

  Garfield::AvalancheMicroscopic avalanche;
  avalanche.SetSensor(&sensor);

  double xc = 0.0, yc = 0.0, zc = 0.0, tc = 0.0, ec = 0.0, extra = 0.0;
  int ne = 0;
  while (track.GetCluster(xc, yc, zc, tc, ne, ec, extra)) {
    const double sCluster =
        (xc - xStart) * ux + (yc - yStart) * uy + (zc - zStart) * uz;
    if (sCluster < 0.0 || sCluster > opt.trackLengthCm) {
      continue;
    }

    for (unsigned int i = 0; i < static_cast<unsigned int>(ne); ++i) {
      double xe = 0.0, ye = 0.0, ze = 0.0, te = 0.0, ee = 0.0;
      double dxe = 0.0, dye = 0.0, dze = 0.0;
      if (!track.GetElectron(i, xe, ye, ze, te, ee, dxe, dye, dze)) continue;

      const double sElectron =
          (xe - xStart) * ux + (ye - yStart) * uy + (ze - zStart) * uz;
      if (sElectron < 0.0 || sElectron > opt.trackLengthCm) {
        continue;
      }

      avalanche.AvalancheElectron(xe, ye, ze, te, ee, dxe, dye, dze);
    }
  }

  Waveform wf;
  wf.tNs.reserve(nBins);
  wf.rawCurrentA.reserve(nBins);
  wf.rawVoltageV.reserve(nBins);
  wf.shapedVoltageV.reserve(nBins);
  wf.noisyVoltageV.reserve(nBins);

  const double alpha = LowPassAlpha(opt.bandwidthHz, opt.tStepNs);
  double shaped = 0.0;

  for (unsigned int i = 0; i < nBins; ++i) {
    const double tNs = opt.tStartNs + static_cast<double>(i) * opt.tStepNs;

    double currentA = 0.0;
    if (!opt.disableElectronSignal) {
      currentA += sensor.GetSignal("sense", i);
    }
    if (!opt.disableIonSignal) {
      currentA += sensor.GetIonSignal("sense", i);
    }

    const double rawV = currentA * opt.terminationOhm;
    shaped = shaped + alpha * (rawV - shaped);

    double noisy = shaped;
    if (opt.addNoise && opt.noiseRmsV > 0.0) {
      noisy += opt.noiseRmsV * DeterministicPseudoNoise(static_cast<size_t>(i));
    }

    wf.tNs.push_back(tNs);
    wf.rawCurrentA.push_back(currentA);
    wf.rawVoltageV.push_back(rawV);
    wf.shapedVoltageV.push_back(shaped);
    wf.noisyVoltageV.push_back(noisy);
  }

  return wf;
}

void WriteWaveformCsv(const Waveform& wf, const fs::path& outPath) {
  std::ofstream out(outPath);
  if (!out) {
    Die("Failed to open waveform CSV for writing: " + outPath.string());
  }

  out << "t_ns,raw_current_A,raw_voltage_V,shaped_voltage_V,noisy_shaped_voltage_V\n";
  out << std::setprecision(16);
  for (size_t i = 0; i < wf.tNs.size(); ++i) {
    out << wf.tNs[i] << "," << wf.rawCurrentA[i] << "," << wf.rawVoltageV[i] << ","
        << wf.shapedVoltageV[i] << "," << wf.noisyVoltageV[i] << "\n";
  }
}

void SaveCanvas(TCanvas& canvas, const fs::path& outdir, const std::string& stem) {
  canvas.SaveAs((outdir / (stem + ".png")).string().c_str());
  canvas.SaveAs((outdir / (stem + ".pdf")).string().c_str());
}

TGraph* MakeGraph(const std::vector<double>& x, const std::vector<double>& y,
                  const std::string& title, const std::string& xTitle,
                  const std::string& yTitle) {
  auto* g = new TGraph(static_cast<int>(x.size()), x.data(), y.data());
  g->SetTitle(title.c_str());
  g->GetXaxis()->SetTitle(xTitle.c_str());
  g->GetYaxis()->SetTitle(yTitle.c_str());
  g->SetLineWidth(2);
  return g;
}

void MakePlots(const Waveform& wf, const fs::path& outdir) {
  {
    TCanvas canvas("signal_voltage_canvas", "Signal voltage", 1400, 900);

    auto* gRaw = MakeGraph(wf.tNs, wf.rawVoltageV, "Voltage waveforms", "t [ns]", "V");
    auto* gShaped =
        MakeGraph(wf.tNs, wf.shapedVoltageV, "Voltage waveforms", "t [ns]", "V");
    auto* gNoisy =
        MakeGraph(wf.tNs, wf.noisyVoltageV, "Voltage waveforms", "t [ns]", "V");

    gRaw->SetLineColor(kBlue + 1);
    gShaped->SetLineColor(kRed + 1);
    gNoisy->SetLineColor(kGreen + 2);

    gRaw->Draw("AL");
    gShaped->Draw("L SAME");
    gNoisy->Draw("L SAME");

    TLegend leg(0.62, 0.72, 0.92, 0.90);
    leg.AddEntry(gRaw, "raw V = I#timesR", "l");
    leg.AddEntry(gShaped, "1-pole low-pass shaped", "l");
    leg.AddEntry(gNoisy, "shaped + deterministic pseudo-noise", "l");
    leg.Draw();

    SaveCanvas(canvas, outdir, "signal_voltage_waveforms");
    delete gRaw;
    delete gShaped;
    delete gNoisy;
  }

  {
    TCanvas canvas("signal_current_canvas", "Signal current", 1400, 900);
    auto* gCurrent =
        MakeGraph(wf.tNs, wf.rawCurrentA, "Induced current", "t [ns]", "I [A]");
    gCurrent->SetLineColor(kBlue + 1);
    gCurrent->Draw("AL");
    SaveCanvas(canvas, outdir, "signal_current_waveform");
    delete gCurrent;
  }
}

void WriteSummary(const Options& opt, const Waveform& wf, const fs::path& outdir) {
  const fs::path path = outdir / "signal_debug_summary.txt";
  std::ofstream out(path);
  if (!out) Die("Failed to open summary file: " + path.string());

  out << std::setprecision(10);
  out << "run_tag: " << opt.runTag << "\n";
  out << "gas_name: " << opt.gasName << "\n";
  out << "gas_file: " << opt.gasFile << "\n";
  out << "voltage_V: " << opt.voltageV << "\n";
  out << "wire_diameter_um: " << opt.wireDiameterUm << "\n";
  out << "outer_radius_cm: " << opt.outerRadiusCm << "\n";
  out << "sensor_radius_cm: " << opt.sensorRadiusCm << "\n";
  out << "track_center_cm: (" << opt.x0Cm << ", " << opt.y0Cm << ", " << opt.z0Cm
      << ")\n";
  out << "track_dir: (" << opt.dx << ", " << opt.dy << ", " << opt.dz << ")\n";
  out << "track_length_cm: " << opt.trackLengthCm << "\n";
  out << "t_start_ns: " << opt.tStartNs << "\n";
  out << "t_end_ns: " << opt.tEndNs << "\n";
  out << "t_step_ns: " << opt.tStepNs << "\n";
  out << "termination_ohm: " << opt.terminationOhm << "\n";
  out << "bandwidth_Hz: " << opt.bandwidthHz << "\n";
  out << "noise_rms_V: " << opt.noiseRmsV << "\n";
  out << "add_noise: " << (opt.addNoise ? "true" : "false") << "\n";
  out << "disable_ion_drift_flag: " << (opt.disableIonDrift ? "true" : "false") << "\n";
  out << "peak_raw_current_A: " << PeakAbs(wf.rawCurrentA) << "\n";
  out << "peak_raw_voltage_V: " << PeakAbs(wf.rawVoltageV) << "\n";
  out << "peak_shaped_voltage_V: " << PeakAbs(wf.shapedVoltageV) << "\n";
  out << "peak_noisy_shaped_voltage_V: " << PeakAbs(wf.noisyVoltageV) << "\n";
  out << "n_samples: " << wf.tNs.size() << "\n";
}

}  // namespace

int main(int argc, char* argv[]) {
  try {
    const auto opt = ParseArgs(argc, argv);
    const fs::path outdir(opt.outputDir);
    EnsureDir(outdir);

    if (opt.batch) gROOT->SetBatch(kTRUE);
    ConfigureStyle();

    int fakeArgc = 1;
    char appName[] = "signal_debug_point";
    char* fakeArgv[] = {appName, nullptr};
    TApplication app("signal_debug_point", &fakeArgc, fakeArgv);

    auto gas = MakeGas(opt);
    Garfield::ComponentAnalyticField field;
    ConfigureField(opt, gas.get(), field);

    Garfield::Sensor sensor;
    sensor.AddComponent(&field);
    sensor.AddElectrode(&field, "sense");

    auto wf = BuildWaveformFromSensor(opt, sensor);

    if (opt.writeWaveformCsv) {
      WriteWaveformCsv(wf, outdir / "waveform_debug.csv");
    }
    WriteSummary(opt, wf, outdir);

    if (opt.makePlots) {
      MakePlots(wf, outdir);
    }

    if (opt.debug) {
      std::cout << "signal_debug_point\n"
                << "  output_dir              : " << outdir.string() << "\n"
                << "  peak raw current [A]    : " << PeakAbs(wf.rawCurrentA) << "\n"
                << "  peak raw voltage [V]    : " << PeakAbs(wf.rawVoltageV) << "\n"
                << "  peak shaped voltage [V] : " << PeakAbs(wf.shapedVoltageV) << "\n"
                << "  peak noisy voltage [V]  : " << PeakAbs(wf.noisyVoltageV) << "\n";
    }

    if (opt.batch) {
      std::cout.flush();
      std::cerr.flush();
      std::_Exit(0);
    }

    app.Run(kTRUE);
    return 0;
  } catch (const std::exception& ex) {
    std::cerr << "signal_debug_point error: " << ex.what() << "\n";
    return 1;
  }
}