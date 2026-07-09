#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "Garfield/AvalancheMicroscopic.hh"
#include "Garfield/ComponentAnalyticField.hh"
#include "Garfield/MediumMagboltz.hh"
#include "Garfield/Sensor.hh"

#include "presets.hh"

namespace fs = std::filesystem;

namespace {

using gcss::GasPreset;
using gcss::GeometryPreset;
using gcss::WireInstance;
using gcss::WirePreset;

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;
constexpr double kRadToDeg = 180.0 / kPi;

struct Options {
  std::string geometryName = "idea_single_cell_25um_carbon_sense";
  std::string gasName = "air";
  std::string gasFile;
  std::string outputRoot = "OUT/idea_response_map";
  std::string runTag = "idea_response_map";

  bool listGeometries = false;
  bool listGases = false;
  bool listWires = false;
  bool debug = false;

  double senseVoltageV = 1000.0;
  double fieldVoltageV = 0.0;

  // Magnetic field values [Tesla], typically 0 and nominal detector field.
  std::vector<double> bfieldValuesT{0.0};

  // "Track angle" here is intentionally a first-step local seed-cloud
  // orientation angle in the XY plane, measured relative to the local
  // tangential direction around the sense wire.
  std::vector<double> trackAnglesDeg{0.0};

  // r-phi response-map grid around the sense wire.
  double rMinCm = 0.01;
  double rMaxCm = 0.70;
  int rBins = 20;

  double phiMinDeg = -180.0;
  double phiMaxDeg = +180.0;
  int phiBins = 36;

  int trialsPerBin = 100;
  std::uint64_t randomSeed = 123456789ULL;

  // Local seed-cloud line length in the transverse plane [cm].
  // This is a first-step proxy for local angle dependence.
  double samplingLineLengthCm = 0.0;

  // Seed parameters for one primary electron transport.
  double seedZCm = 0.0;
  double seedTNs = 0.0;
  double seedEnergyEv = 0.1;
  double seedDx = -1.0;
  double seedDy = 0.0;
  double seedDz = 0.0;

  // Runtime gas-table generation controls when not using --gas-file.
  double fieldGridMinVPerCm = 0.1;
  double fieldGridMaxVPerCm = 5.0e5;
  int fieldGridBins = 120;
  int angleGridBins = 3;
  int bfieldGridBins = 3;
  bool useLogFieldGrid = true;
  double maxElectronEnergyEv = 200.0;

  // Dead-region decision threshold at bin-summary level.
  double deadRegionSuccessThreshold = 0.50;

  // If true, also dump one row per trial.
  bool writeTrialJsonl = false;
};

struct TrialResult {
  bool launched = false;
  bool success = false;

  double x0Cm = 0.0;
  double y0Cm = 0.0;
  double z0Cm = 0.0;
  double t0Ns = 0.0;

  double x1Cm = 0.0;
  double y1Cm = 0.0;
  double z1Cm = 0.0;
  double t1Ns = 0.0;

  double endpointDistanceToSenseCm = std::numeric_limits<double>::quiet_NaN();
  int endpointStatus = 0;
  std::string terminalWireLabel;
  std::string terminalWireRole;
};

struct BinSummaryRow {
  int rBin = -1;
  int phiBin = -1;

  double rCenterCm = 0.0;
  double phiCenterDeg = 0.0;
  double xCenterCm = 0.0;
  double yCenterCm = 0.0;

  std::string sideLabel;
  double magneticFieldT = 0.0;
  double trackAngleDeg = 0.0;

  int nTrials = 0;
  int nLaunched = 0;
  int nSuccess = 0;

  double successFraction = 0.0;
  double deadRegionFraction = 0.0;
  bool deadRegionFlag = false;

  double meanDriftTimeNs = std::numeric_limits<double>::quiet_NaN();
  double rmsDriftTimeNs = std::numeric_limits<double>::quiet_NaN();

  double meanEndpointXcm = std::numeric_limits<double>::quiet_NaN();
  double meanEndpointYcm = std::numeric_limits<double>::quiet_NaN();
  double meanEndpointRToSenseCm = std::numeric_limits<double>::quiet_NaN();

  int nStatusNonzero = 0;
};

[[noreturn]] void Die(const std::string& msg) {
  throw std::runtime_error(msg);
}

bool StartsWith(const std::string& s, const std::string& prefix) {
  return s.rfind(prefix, 0) == 0;
}

std::string RequireValue(int argc, char** argv, int& i, const std::string& opt) {
  if (i + 1 >= argc) {
    Die("Missing value after " + opt);
  }
  ++i;
  return argv[i];
}

std::string GetOptionValue(int argc,
                           char** argv,
                           int& i,
                           const std::string& arg,
                           const std::string& opt) {
  if (arg == opt) return RequireValue(argc, argv, i, opt);
  const std::string prefix = opt + "=";
  if (StartsWith(arg, prefix)) {
    const std::string value = arg.substr(prefix.size());
    if (value.empty()) Die("Missing value after " + opt);
    return value;
  }
  Die("Internal option parsing error for " + opt);
}

double ParseDouble(const std::string& name, const std::string& value) {
  try {
    size_t idx = 0;
    const double parsed = std::stod(value, &idx);
    if (idx != value.size()) {
      throw std::runtime_error("");
    }
    return parsed;
  } catch (...) {
    Die("Failed to parse numeric value for " + name + ": '" + value + "'");
  }
}

int ParseInt(const std::string& name, const std::string& value) {
  try {
    size_t idx = 0;
    const int parsed = std::stoi(value, &idx);
    if (idx != value.size()) {
      throw std::runtime_error("");
    }
    return parsed;
  } catch (...) {
    Die("Failed to parse integer value for " + name + ": '" + value + "'");
  }
}

std::uint64_t ParseUInt64(const std::string& name, const std::string& value) {
  try {
    size_t idx = 0;
    const unsigned long long parsed = std::stoull(value, &idx, 10);
    if (idx != value.size()) {
      throw std::runtime_error("");
    }
    return static_cast<std::uint64_t>(parsed);
  } catch (...) {
    Die("Failed to parse integer value for " + name + ": '" + value + "'");
  }
}

std::vector<double> ParseDoubleList(const std::string& text) {
  std::vector<double> out;
  std::stringstream ss(text);
  std::string item;
  while (std::getline(ss, item, ',')) {
    if (item.empty()) continue;
    out.push_back(ParseDouble("list item", item));
  }
  if (out.empty()) {
    Die("Parsed an empty numeric list from: '" + text + "'");
  }
  return out;
}

std::string JsonEscape(const std::string& value) {
  std::ostringstream os;
  for (const char c : value) {
    switch (c) {
      case '\"': os << "\\\""; break;
      case '\\': os << "\\\\"; break;
      case '\b': os << "\\b"; break;
      case '\f': os << "\\f"; break;
      case '\n': os << "\\n"; break;
      case '\r': os << "\\r"; break;
      case '\t': os << "\\t"; break;
      default:
        if (static_cast<unsigned char>(c) < 0x20u) {
          os << "\\u" << std::hex << static_cast<int>(static_cast<unsigned char>(c)) << std::dec;
        } else {
          os << c;
        }
        break;
    }
  }
  return os.str();
}

std::string SanitizeForFilename(std::string value) {
  for (char& c : value) {
    const unsigned char uc = static_cast<unsigned char>(c);
    if (!(std::isalnum(uc) || c == '_' || c == '-' || c == '.')) {
      c = '_';
    }
  }
  if (value.empty()) return "unnamed";
  return value;
}

void PrintUsage(std::ostream& os) {
  os
      << "Usage:\n"
      << "  idea_response_map [options]\n\n"
      << "Required-ish:\n"
      << "  --geometry-name <name>         Geometry preset to use.\n"
      << "  --gas-name <name>              Gas preset name for runtime MediumMagboltz setup.\n"
      << "  --gas-file <path>              Optional explicit .gas override.\n\n"
      << "Voltage / field:\n"
      << "  --sense-voltage-V <V>\n"
      << "  --field-voltage-V <V>\n"
      << "  --bfield-list-T <a,b,...>      Example: 0,2\n\n"
      << "Response-map axes:\n"
      << "  --r-min-cm <x>\n"
      << "  --r-max-cm <x>\n"
      << "  --r-bins <N>\n"
      << "  --phi-min-deg <x>\n"
      << "  --phi-max-deg <x>\n"
      << "  --phi-bins <N>\n"
      << "  --track-angle-deg-list <a,b,...>\n"
      << "  --trials-per-bin <N>\n"
      << "  --sampling-line-length-cm <x>\n\n"
      << "Seed / runtime controls:\n"
      << "  --seed-z-cm <x>\n"
      << "  --seed-energy-eV <x>\n"
      << "  --seed-dx <x> --seed-dy <x> --seed-dz <x>\n"
      << "  --rng-seed <int>\n"
      << "  --dead-region-success-threshold <x>\n\n"
      << "Runtime gas-table controls when not using --gas-file:\n"
      << "  --field-grid-min-V-per-cm <x>\n"
      << "  --field-grid-max-V-per-cm <x>\n"
      << "  --field-grid-bins <N>\n"
      << "  --bfield-grid-bins <N>\n"
      << "  --angle-grid-bins <N>\n"
      << "  --linear-field-grid           Use linear instead of log grid.\n"
      << "  --max-electron-energy-eV <x>\n\n"
      << "Output:\n"
      << "  --output-root <dir>\n"
      << "  --run-tag <tag>\n"
      << "  --write-trial-jsonl\n\n"
      << "Info:\n"
      << "  --list-geometries\n"
      << "  --list-gases\n"
      << "  --list-wires\n"
      << "  --debug\n"
      << "  --help\n";
}

Options ParseArgs(int argc, char** argv) {
  Options opt;

  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];

    if (arg == "--help" || arg == "-h") {
      PrintUsage(std::cout);
      std::exit(0);
    } else if (arg == "--list-geometries") {
      opt.listGeometries = true;
    } else if (arg == "--list-gases") {
      opt.listGases = true;
    } else if (arg == "--list-wires") {
      opt.listWires = true;
    } else if (arg == "--debug") {
      opt.debug = true;
    } else if (arg == "--write-trial-jsonl") {
      opt.writeTrialJsonl = true;
    } else if (arg == "--linear-field-grid") {
      opt.useLogFieldGrid = false;

    } else if (arg == "--geometry-name" || StartsWith(arg, "--geometry-name=")) {
      opt.geometryName = GetOptionValue(argc, argv, i, arg, "--geometry-name");
    } else if (arg == "--gas-name" || StartsWith(arg, "--gas-name=")) {
      opt.gasName = GetOptionValue(argc, argv, i, arg, "--gas-name");
    } else if (arg == "--gas-file" || StartsWith(arg, "--gas-file=")) {
      opt.gasFile = GetOptionValue(argc, argv, i, arg, "--gas-file");
    } else if (arg == "--output-root" || StartsWith(arg, "--output-root=")) {
      opt.outputRoot = GetOptionValue(argc, argv, i, arg, "--output-root");
    } else if (arg == "--run-tag" || StartsWith(arg, "--run-tag=")) {
      opt.runTag = GetOptionValue(argc, argv, i, arg, "--run-tag");

    } else if (arg == "--sense-voltage-V" || StartsWith(arg, "--sense-voltage-V=")) {
      opt.senseVoltageV = ParseDouble("--sense-voltage-V",
                                      GetOptionValue(argc, argv, i, arg, "--sense-voltage-V"));
    } else if (arg == "--field-voltage-V" || StartsWith(arg, "--field-voltage-V=")) {
      opt.fieldVoltageV = ParseDouble("--field-voltage-V",
                                      GetOptionValue(argc, argv, i, arg, "--field-voltage-V"));

    } else if (arg == "--bfield-list-T" || StartsWith(arg, "--bfield-list-T=")) {
      opt.bfieldValuesT =
          ParseDoubleList(GetOptionValue(argc, argv, i, arg, "--bfield-list-T"));
    } else if (arg == "--track-angle-deg-list" || StartsWith(arg, "--track-angle-deg-list=")) {
      opt.trackAnglesDeg =
          ParseDoubleList(GetOptionValue(argc, argv, i, arg, "--track-angle-deg-list"));

    } else if (arg == "--r-min-cm" || StartsWith(arg, "--r-min-cm=")) {
      opt.rMinCm = ParseDouble("--r-min-cm",
                               GetOptionValue(argc, argv, i, arg, "--r-min-cm"));
    } else if (arg == "--r-max-cm" || StartsWith(arg, "--r-max-cm=")) {
      opt.rMaxCm = ParseDouble("--r-max-cm",
                               GetOptionValue(argc, argv, i, arg, "--r-max-cm"));
    } else if (arg == "--r-bins" || StartsWith(arg, "--r-bins=")) {
      opt.rBins = ParseInt("--r-bins", GetOptionValue(argc, argv, i, arg, "--r-bins"));
    } else if (arg == "--phi-min-deg" || StartsWith(arg, "--phi-min-deg=")) {
      opt.phiMinDeg = ParseDouble("--phi-min-deg",
                                  GetOptionValue(argc, argv, i, arg, "--phi-min-deg"));
    } else if (arg == "--phi-max-deg" || StartsWith(arg, "--phi-max-deg=")) {
      opt.phiMaxDeg = ParseDouble("--phi-max-deg",
                                  GetOptionValue(argc, argv, i, arg, "--phi-max-deg"));
    } else if (arg == "--phi-bins" || StartsWith(arg, "--phi-bins=")) {
      opt.phiBins = ParseInt("--phi-bins", GetOptionValue(argc, argv, i, arg, "--phi-bins"));
    } else if (arg == "--trials-per-bin" || StartsWith(arg, "--trials-per-bin=")) {
      opt.trialsPerBin =
          ParseInt("--trials-per-bin", GetOptionValue(argc, argv, i, arg, "--trials-per-bin"));
    } else if (arg == "--sampling-line-length-cm" ||
               StartsWith(arg, "--sampling-line-length-cm=")) {
      opt.samplingLineLengthCm = ParseDouble(
          "--sampling-line-length-cm",
          GetOptionValue(argc, argv, i, arg, "--sampling-line-length-cm"));

    } else if (arg == "--seed-z-cm" || StartsWith(arg, "--seed-z-cm=")) {
      opt.seedZCm = ParseDouble("--seed-z-cm",
                                GetOptionValue(argc, argv, i, arg, "--seed-z-cm"));
    } else if (arg == "--seed-energy-eV" || StartsWith(arg, "--seed-energy-eV=")) {
      opt.seedEnergyEv = ParseDouble("--seed-energy-eV",
                                     GetOptionValue(argc, argv, i, arg, "--seed-energy-eV"));
    } else if (arg == "--seed-dx" || StartsWith(arg, "--seed-dx=")) {
      opt.seedDx = ParseDouble("--seed-dx", GetOptionValue(argc, argv, i, arg, "--seed-dx"));
    } else if (arg == "--seed-dy" || StartsWith(arg, "--seed-dy=")) {
      opt.seedDy = ParseDouble("--seed-dy", GetOptionValue(argc, argv, i, arg, "--seed-dy"));
    } else if (arg == "--seed-dz" || StartsWith(arg, "--seed-dz=")) {
      opt.seedDz = ParseDouble("--seed-dz", GetOptionValue(argc, argv, i, arg, "--seed-dz"));
    } else if (arg == "--rng-seed" || StartsWith(arg, "--rng-seed=")) {
      opt.randomSeed =
          ParseUInt64("--rng-seed", GetOptionValue(argc, argv, i, arg, "--rng-seed"));
    } else if (arg == "--dead-region-success-threshold" ||
               StartsWith(arg, "--dead-region-success-threshold=")) {
      opt.deadRegionSuccessThreshold = ParseDouble(
          "--dead-region-success-threshold",
          GetOptionValue(argc, argv, i, arg, "--dead-region-success-threshold"));

    } else if (arg == "--field-grid-min-V-per-cm" ||
               StartsWith(arg, "--field-grid-min-V-per-cm=")) {
      opt.fieldGridMinVPerCm = ParseDouble(
          "--field-grid-min-V-per-cm",
          GetOptionValue(argc, argv, i, arg, "--field-grid-min-V-per-cm"));
    } else if (arg == "--field-grid-max-V-per-cm" ||
               StartsWith(arg, "--field-grid-max-V-per-cm=")) {
      opt.fieldGridMaxVPerCm = ParseDouble(
          "--field-grid-max-V-per-cm",
          GetOptionValue(argc, argv, i, arg, "--field-grid-max-V-per-cm"));
    } else if (arg == "--field-grid-bins" || StartsWith(arg, "--field-grid-bins=")) {
      opt.fieldGridBins =
          ParseInt("--field-grid-bins", GetOptionValue(argc, argv, i, arg, "--field-grid-bins"));
    } else if (arg == "--bfield-grid-bins" || StartsWith(arg, "--bfield-grid-bins=")) {
      opt.bfieldGridBins = ParseInt("--bfield-grid-bins",
                                    GetOptionValue(argc, argv, i, arg, "--bfield-grid-bins"));
    } else if (arg == "--angle-grid-bins" || StartsWith(arg, "--angle-grid-bins=")) {
      opt.angleGridBins =
          ParseInt("--angle-grid-bins", GetOptionValue(argc, argv, i, arg, "--angle-grid-bins"));
    } else if (arg == "--max-electron-energy-eV" ||
               StartsWith(arg, "--max-electron-energy-eV=")) {
      opt.maxElectronEnergyEv = ParseDouble(
          "--max-electron-energy-eV",
          GetOptionValue(argc, argv, i, arg, "--max-electron-energy-eV"));

    } else {
      Die("Unknown argument: " + arg);
    }
  }

  if (opt.rBins <= 0) Die("--r-bins must be > 0");
  if (opt.phiBins <= 0) Die("--phi-bins must be > 0");
  if (opt.trialsPerBin <= 0) Die("--trials-per-bin must be > 0");
  if (opt.rMaxCm <= opt.rMinCm) Die("--r-max-cm must be > --r-min-cm");
  if (opt.phiMaxDeg <= opt.phiMinDeg) Die("--phi-max-deg must be > --phi-min-deg");
  if (opt.deadRegionSuccessThreshold < 0.0 || opt.deadRegionSuccessThreshold > 1.0) {
    Die("--dead-region-success-threshold must be in [0,1]");
  }

  return opt;
}

void PrintPresetList(const std::string& title, const std::vector<std::string>& names) {
  std::cout << title << ":\n";
  for (const auto& name : names) {
    std::cout << "  " << name << "\n";
  }
}

void ApplyRoleVoltageToGeometry(GeometryPreset* geometry,
                                const std::string& role,
                                const double voltageV) {
  bool found = false;
  for (auto& wire : geometry->wires) {
    if (wire.role == role) {
      wire.voltage_V = voltageV;
      found = true;
    }
  }
  if (!found) {
    throw std::runtime_error("Geometry '" + geometry->name +
                             "' has no wire with role '" + role + "'");
  }
}

double DistanceToWireCenterCm(const WireInstance& wire, const double xCm, const double yCm) {
  const double dx = xCm - wire.x_cm;
  const double dy = yCm - wire.y_cm;
  return std::sqrt(dx * dx + dy * dy);
}

const WireInstance* FindClosestWire(const GeometryPreset& geometry, double xCm, double yCm) {
  const WireInstance* best = nullptr;
  double bestDistance = std::numeric_limits<double>::infinity();
  for (const auto& wire : geometry.wires) {
    const double d = DistanceToWireCenterCm(wire, xCm, yCm);
    if (d < bestDistance) {
      bestDistance = d;
      best = &wire;
    }
  }
  return best;
}

bool IsInsideAnyWire(const GeometryPreset& geometry, const double xCm, const double yCm) {
  for (const auto& wire : geometry.wires) {
    const WirePreset& preset = gcss::GetWirePreset(wire.preset_name);
    const double rWire = gcss::ComputeWireOuterRadiusCm(preset);
    if (DistanceToWireCenterCm(wire, xCm, yCm) <= rWire) return true;
  }
  return false;
}

void ConfigureRuntimeGasFromPreset(Garfield::MediumMagboltz* gas,
                                   const GasPreset& preset,
                                   const Options& opt) {
  gas->SetTemperature(preset.temperature_K);
  gas->SetPressure(preset.pressure_Torr);

  const auto& c = preset.components;
  if (c.empty()) {
    Die("Gas preset '" + preset.name + "' has no components.");
  }
  if (c.size() == 1) {
    gas->SetComposition(c[0].name, 100.0 * c[0].fraction);
  } else if (c.size() == 2) {
    gas->SetComposition(c[0].name, 100.0 * c[0].fraction,
                        c[1].name, 100.0 * c[1].fraction);
  } else if (c.size() == 3) {
    gas->SetComposition(c[0].name, 100.0 * c[0].fraction,
                        c[1].name, 100.0 * c[1].fraction,
                        c[2].name, 100.0 * c[2].fraction);
  } else if (c.size() == 4) {
    gas->SetComposition(c[0].name, 100.0 * c[0].fraction,
                        c[1].name, 100.0 * c[1].fraction,
                        c[2].name, 100.0 * c[2].fraction,
                        c[3].name, 100.0 * c[3].fraction);
  } else {
    Die("Gas preset '" + preset.name + "' has unsupported component count: " +
        std::to_string(c.size()));
  }

  if (preset.enable_penning) {
    gas->EnablePenningTransfer(preset.penning_fraction, preset.penning_lambda_cm, "ar");
  }

  gas->SetMaxElectronEnergy(opt.maxElectronEnergyEv);

  const double bMin = 0.0;
  double bMax = 0.0;
  for (const double b : opt.bfieldValuesT) bMax = std::max(bMax, std::abs(b));
  const int bBins = (bMax > 0.0 ? std::max(opt.bfieldGridBins, 2) : 1);

  gas->SetFieldGrid(opt.fieldGridMinVPerCm,
                    opt.fieldGridMaxVPerCm,
                    opt.fieldGridBins,
                    opt.useLogFieldGrid,
                    bMin,
                    bMax,
                    bBins,
                    0.0,
                    0.5 * kPi,
                    std::max(opt.angleGridBins, 1));

  gas->Initialise(true);
}

std::unique_ptr<Garfield::MediumMagboltz> MakeGas(const Options& opt, const GasPreset& preset) {
  auto gas = std::make_unique<Garfield::MediumMagboltz>();

  if (!opt.gasFile.empty()) {
    if (!gas->LoadGasFile(opt.gasFile)) {
      Die("Failed to load gas file: " + opt.gasFile);
    }
    gas->EnableDrift();
  } else {
    ConfigureRuntimeGasFromPreset(gas.get(), preset, opt);
    gas->EnableDrift();
  }

  return gas;
}

void BuildFieldFromGeometry(const GeometryPreset& geometry,
                            Garfield::MediumMagboltz* gas,
                            const double bFieldT,
                            Garfield::ComponentAnalyticField* field,
                            Garfield::Sensor* sensor) {
  field->SetMedium(gas);

  for (const auto& wire : geometry.wires) {
    const WirePreset& preset = gcss::GetWirePreset(wire.preset_name);
    const double outerRadiusCm = gcss::ComputeWireOuterRadiusCm(preset);
    field->AddWire(wire.x_cm, wire.y_cm, 2.0 * outerRadiusCm, wire.voltage_V, wire.name);
  }

  if (geometry.enable_explicit_drift_tube) {
    field->AddTube(geometry.outer_radius_cm, 0.0, 0, "tube");
  }

  field->SetMagneticField(0.0, 0.0, bFieldT);

  sensor->AddComponent(field);

  const auto readoutLabels = gcss::GetReadoutWireLabels(geometry);
  for (const auto& label : readoutLabels) {
    sensor->AddElectrode(field, label);
  }
}

double WrapPhiDeg(double phiDeg) {
  while (phiDeg <= -180.0) phiDeg += 360.0;
  while (phiDeg > +180.0) phiDeg -= 360.0;
  return phiDeg;
}

std::string SideLabelFromPhiDeg(const double phiDeg) {
  const double wrapped = WrapPhiDeg(phiDeg);
  return (std::cos(wrapped * kDegToRad) >= 0.0) ? "x_positive" : "x_negative";
}

template <typename T>
double MeanOrNaN(const std::vector<T>& values) {
  if (values.empty()) return std::numeric_limits<double>::quiet_NaN();
  long double sum = 0.0;
  for (const auto& v : values) sum += static_cast<long double>(v);
  return static_cast<double>(sum / static_cast<long double>(values.size()));
}

template <typename T>
double RmsOrNaN(const std::vector<T>& values, const double mean) {
  if (values.empty() || !std::isfinite(mean)) {
    return std::numeric_limits<double>::quiet_NaN();
  }
  long double accum = 0.0;
  for (const auto& v : values) {
    const long double d = static_cast<long double>(v) - static_cast<long double>(mean);
    accum += d * d;
  }
  return std::sqrt(static_cast<double>(accum / static_cast<long double>(values.size())));
}

void EnsureDirectoryExists(const fs::path& path) {
  std::error_code ec;
  fs::create_directories(path, ec);
  if (ec) {
    Die("Failed to create directory: " + path.string() + " (" + ec.message() + ")");
  }
}

std::string BuildRunStem(const Options& opt, const GeometryPreset& geometry, const double bFieldT) {
  std::ostringstream os;
  os << SanitizeForFilename(opt.runTag)
     << "__" << SanitizeForFilename(geometry.name)
     << "__" << SanitizeForFilename(!opt.gasFile.empty() ? fs::path(opt.gasFile).stem().string()
                                                         : opt.gasName)
     << "__Vs" << std::llround(opt.senseVoltageV)
     << "__Vf" << std::llround(opt.fieldVoltageV)
     << "__B" << std::fixed << std::setprecision(3) << bFieldT;
  std::string s = os.str();
  std::replace(s.begin(), s.end(), '.', 'p');
  return s;
}

std::string TrialResultToJson(const TrialResult& tr,
                              int rBin,
                              int phiBin,
                              double rCenterCm,
                              double phiCenterDeg,
                              double trackAngleDeg,
                              double bFieldT) {
  std::ostringstream os;
  os << std::setprecision(10);
  os << "{";
  os << "\"record_type\":\"trial\"";
  os << ",\"r_bin\":" << rBin;
  os << ",\"phi_bin\":" << phiBin;
  os << ",\"r_center_cm\":" << rCenterCm;
  os << ",\"phi_center_deg\":" << phiCenterDeg;
  os << ",\"track_angle_deg\":" << trackAngleDeg;
  os << ",\"magnetic_field_T\":" << bFieldT;
  os << ",\"launched\":" << (tr.launched ? "true" : "false");
  os << ",\"success\":" << (tr.success ? "true" : "false");
  os << ",\"x0_cm\":" << tr.x0Cm;
  os << ",\"y0_cm\":" << tr.y0Cm;
  os << ",\"z0_cm\":" << tr.z0Cm;
  os << ",\"t0_ns\":" << tr.t0Ns;
  os << ",\"x1_cm\":" << tr.x1Cm;
  os << ",\"y1_cm\":" << tr.y1Cm;
  os << ",\"z1_cm\":" << tr.z1Cm;
  os << ",\"t1_ns\":" << tr.t1Ns;
  os << ",\"endpoint_distance_to_sense_cm\":" << tr.endpointDistanceToSenseCm;
  os << ",\"endpoint_status\":" << tr.endpointStatus;
  os << ",\"terminal_wire_label\":\"" << JsonEscape(tr.terminalWireLabel) << "\"";
  os << ",\"terminal_wire_role\":\"" << JsonEscape(tr.terminalWireRole) << "\"";
  os << "}";
  return os.str();
}

std::string BinSummaryToJson(const BinSummaryRow& row,
                             const GeometryPreset& geometry,
                             const Options& opt,
                             const std::string& gasSource) {
  std::ostringstream os;
  os << std::setprecision(10);
  os << "{";
  os << "\"record_type\":\"bin_summary\"";
  os << ",\"geometry_name\":\"" << JsonEscape(geometry.name) << "\"";
  os << ",\"gas_source\":\"" << JsonEscape(gasSource) << "\"";
  os << ",\"sense_voltage_V\":" << opt.senseVoltageV;
  os << ",\"field_voltage_V\":" << opt.fieldVoltageV;
  os << ",\"magnetic_field_T\":" << row.magneticFieldT;
  os << ",\"track_angle_deg\":" << row.trackAngleDeg;
  os << ",\"r_bin\":" << row.rBin;
  os << ",\"phi_bin\":" << row.phiBin;
  os << ",\"r_center_cm\":" << row.rCenterCm;
  os << ",\"phi_center_deg\":" << row.phiCenterDeg;
  os << ",\"x_center_cm\":" << row.xCenterCm;
  os << ",\"y_center_cm\":" << row.yCenterCm;
  os << ",\"side_label\":\"" << JsonEscape(row.sideLabel) << "\"";
  os << ",\"n_trials\":" << row.nTrials;
  os << ",\"n_launched\":" << row.nLaunched;
  os << ",\"n_success\":" << row.nSuccess;
  os << ",\"success_fraction\":" << row.successFraction;
  os << ",\"dead_region_fraction\":" << row.deadRegionFraction;
  os << ",\"dead_region_flag\":" << (row.deadRegionFlag ? "true" : "false");
  os << ",\"mean_drift_time_ns\":" << row.meanDriftTimeNs;
  os << ",\"rms_drift_time_ns\":" << row.rmsDriftTimeNs;
  os << ",\"mean_endpoint_x_cm\":" << row.meanEndpointXcm;
  os << ",\"mean_endpoint_y_cm\":" << row.meanEndpointYcm;
  os << ",\"mean_endpoint_r_to_sense_cm\":" << row.meanEndpointRToSenseCm;
  os << ",\"n_status_nonzero\":" << row.nStatusNonzero;
  os << "}";
  return os.str();
}

void WriteBinSummaryCsvHeader(std::ofstream& os) {
  os << "geometry_name,gas_source,sense_voltage_V,field_voltage_V,magnetic_field_T,track_angle_deg,"
     << "r_bin,phi_bin,r_center_cm,phi_center_deg,x_center_cm,y_center_cm,side_label,"
     << "n_trials,n_launched,n_success,success_fraction,dead_region_fraction,dead_region_flag,"
     << "mean_drift_time_ns,rms_drift_time_ns,mean_endpoint_x_cm,mean_endpoint_y_cm,"
     << "mean_endpoint_r_to_sense_cm,n_status_nonzero\n";
}

void WriteBinSummaryCsvRow(std::ofstream& os,
                           const BinSummaryRow& row,
                           const GeometryPreset& geometry,
                           const std::string& gasSource,
                           const Options& opt) {
  os << geometry.name << ","
     << gasSource << ","
     << opt.senseVoltageV << ","
     << opt.fieldVoltageV << ","
     << row.magneticFieldT << ","
     << row.trackAngleDeg << ","
     << row.rBin << ","
     << row.phiBin << ","
     << row.rCenterCm << ","
     << row.phiCenterDeg << ","
     << row.xCenterCm << ","
     << row.yCenterCm << ","
     << row.sideLabel << ","
     << row.nTrials << ","
     << row.nLaunched << ","
     << row.nSuccess << ","
     << row.successFraction << ","
     << row.deadRegionFraction << ","
     << (row.deadRegionFlag ? 1 : 0) << ","
     << row.meanDriftTimeNs << ","
     << row.rmsDriftTimeNs << ","
     << row.meanEndpointXcm << ","
     << row.meanEndpointYcm << ","
     << row.meanEndpointRToSenseCm << ","
     << row.nStatusNonzero << "\n";
}

TrialResult RunSingleTrial(const GeometryPreset& geometry,
                           Garfield::Sensor* sensor,
                           const WireInstance& senseWire,
                           const double xStartCm,
                           const double yStartCm,
                           const Options& opt) {
  TrialResult result;
  result.x0Cm = xStartCm;
  result.y0Cm = yStartCm;
  result.z0Cm = opt.seedZCm;
  result.t0Ns = opt.seedTNs;

  if (IsInsideAnyWire(geometry, xStartCm, yStartCm)) {
    return result;
  }
  if (std::sqrt(xStartCm * xStartCm + yStartCm * yStartCm) >= geometry.outer_radius_cm) {
    return result;
  }

  Garfield::AvalancheMicroscopic avalanche;
  avalanche.SetSensor(sensor);

  result.launched = true;

  avalanche.AvalancheElectron(xStartCm, yStartCm, opt.seedZCm, opt.seedTNs,
                              opt.seedEnergyEv, opt.seedDx, opt.seedDy, opt.seedDz);

  const int nEndpoints = avalanche.GetNumberOfElectronEndpoints();
  if (nEndpoints <= 0) return result;

  bool foundSenseEndpoint = false;
  double bestTimeNs = std::numeric_limits<double>::infinity();
  double bestX = 0.0;
  double bestY = 0.0;
  double bestZ = 0.0;
  double bestDistanceToSense = std::numeric_limits<double>::infinity();
  int bestStatus = 0;
  std::string bestWireLabel;
  std::string bestWireRole;

  for (int i = 0; i < nEndpoints; ++i) {
    double x0 = 0.0, y0 = 0.0, z0 = 0.0, t0 = 0.0, e0 = 0.0;
    double x1 = 0.0, y1 = 0.0, z1 = 0.0, t1 = 0.0, e1 = 0.0;
    int status = 0;

    avalanche.GetElectronEndpoint(i, x0, y0, z0, t0, e0, x1, y1, z1, t1, e1, status);

    const WireInstance* nearest = FindClosestWire(geometry, x1, y1);
    if (nearest == nullptr) continue;
    if (nearest->role != "sense") continue;

    if (t1 < bestTimeNs) {
      foundSenseEndpoint = true;
      bestTimeNs = t1;
      bestX = x1;
      bestY = y1;
      bestZ = z1;
      bestDistanceToSense = DistanceToWireCenterCm(senseWire, x1, y1);
      bestStatus = status;
      bestWireLabel = nearest->name;
      bestWireRole = nearest->role;
    }
  }

  if (!foundSenseEndpoint) return result;

  result.success = true;
  result.x1Cm = bestX;
  result.y1Cm = bestY;
  result.z1Cm = bestZ;
  result.t1Ns = bestTimeNs;
  result.endpointDistanceToSenseCm = bestDistanceToSense;
  result.endpointStatus = bestStatus;
  result.terminalWireLabel = bestWireLabel;
  result.terminalWireRole = bestWireRole;

  return result;
}

BinSummaryRow RunBin(const GeometryPreset& geometry,
                     Garfield::Sensor* sensor,
                     const WireInstance& senseWire,
                     const Options& opt,
                     const int rBin,
                     const int phiBin,
                     const double r0Cm,
                     const double r1Cm,
                     const double phi0Deg,
                     const double phi1Deg,
                     const double bFieldT,
                     const double trackAngleDeg,
                     std::mt19937_64* rng,
                     std::ofstream* trialJsonl) {
  BinSummaryRow row;
  row.rBin = rBin;
  row.phiBin = phiBin;
  row.rCenterCm = 0.5 * (r0Cm + r1Cm);
  row.phiCenterDeg = 0.5 * (phi0Deg + phi1Deg);
  row.magneticFieldT = bFieldT;
  row.trackAngleDeg = trackAngleDeg;
  row.sideLabel = SideLabelFromPhiDeg(row.phiCenterDeg);

  const double phiCenterRad = row.phiCenterDeg * kDegToRad;
  row.xCenterCm = senseWire.x_cm + row.rCenterCm * std::cos(phiCenterRad);
  row.yCenterCm = senseWire.y_cm + row.rCenterCm * std::sin(phiCenterRad);

  std::uniform_real_distribution<double> rDist(r0Cm, r1Cm);
  std::uniform_real_distribution<double> phiDist(phi0Deg, phi1Deg);
  std::uniform_real_distribution<double> sDist(-0.5 * opt.samplingLineLengthCm,
                                               +0.5 * opt.samplingLineLengthCm);

  std::vector<double> driftTimesNs;
  std::vector<double> endpointXs;
  std::vector<double> endpointYs;
  std::vector<double> endpointRs;

  row.nTrials = opt.trialsPerBin;

  for (int it = 0; it < opt.trialsPerBin; ++it) {
    const double rSampleCm = rDist(*rng);
    const double phiSampleDeg = phiDist(*rng);
    const double phiSampleRad = phiSampleDeg * kDegToRad;

    const double erx = std::cos(phiSampleRad);
    const double ery = std::sin(phiSampleRad);
    const double etx = -std::sin(phiSampleRad);
    const double ety = +std::cos(phiSampleRad);

    const double alpha = trackAngleDeg * kDegToRad;
    const double dirx = std::cos(alpha) * etx + std::sin(alpha) * erx;
    const double diry = std::cos(alpha) * ety + std::sin(alpha) * ery;
    const double s = (opt.samplingLineLengthCm > 0.0) ? sDist(*rng) : 0.0;

    const double xStartCm = senseWire.x_cm + rSampleCm * erx + s * dirx;
    const double yStartCm = senseWire.y_cm + rSampleCm * ery + s * diry;

    TrialResult tr = RunSingleTrial(geometry, sensor, senseWire, xStartCm, yStartCm, opt);

    if (tr.launched) ++row.nLaunched;
    if (tr.success) {
      ++row.nSuccess;
      const double driftTimeNs = tr.t1Ns - tr.t0Ns;
      driftTimesNs.push_back(driftTimeNs);
      endpointXs.push_back(tr.x1Cm);
      endpointYs.push_back(tr.y1Cm);
      endpointRs.push_back(tr.endpointDistanceToSenseCm);
      if (tr.endpointStatus != 0) ++row.nStatusNonzero;
    }

    if (trialJsonl != nullptr) {
      *trialJsonl << TrialResultToJson(tr, rBin, phiBin, row.rCenterCm,
                                       row.phiCenterDeg, trackAngleDeg, bFieldT)
                  << "\n";
    }
  }

  row.successFraction =
      (row.nTrials > 0) ? (static_cast<double>(row.nSuccess) / static_cast<double>(row.nTrials))
                        : 0.0;
  row.deadRegionFraction = 1.0 - row.successFraction;
  row.deadRegionFlag = row.successFraction < opt.deadRegionSuccessThreshold;

  row.meanDriftTimeNs = MeanOrNaN(driftTimesNs);
  row.rmsDriftTimeNs = RmsOrNaN(driftTimesNs, row.meanDriftTimeNs);
  row.meanEndpointXcm = MeanOrNaN(endpointXs);
  row.meanEndpointYcm = MeanOrNaN(endpointYs);
  row.meanEndpointRToSenseCm = MeanOrNaN(endpointRs);

  return row;
}

void WriteRunMetaJson(const fs::path& path,
                      const Options& opt,
                      const GeometryPreset& geometry,
                      const std::string& gasSource) {
  std::ofstream os(path);
  if (!os) {
    Die("Failed to open metadata JSON for writing: " + path.string());
  }

  os << std::setprecision(10);
  os << "{\n";
  os << "  \"producer\": \"idea_response_map\",\n";
  os << "  \"run_tag\": \"" << JsonEscape(opt.runTag) << "\",\n";
  os << "  \"geometry_name\": \"" << JsonEscape(geometry.name) << "\",\n";
  os << "  \"gas_source\": \"" << JsonEscape(gasSource) << "\",\n";
  os << "  \"sense_voltage_V\": " << opt.senseVoltageV << ",\n";
  os << "  \"field_voltage_V\": " << opt.fieldVoltageV << ",\n";
  os << "  \"r_min_cm\": " << opt.rMinCm << ",\n";
  os << "  \"r_max_cm\": " << opt.rMaxCm << ",\n";
  os << "  \"r_bins\": " << opt.rBins << ",\n";
  os << "  \"phi_min_deg\": " << opt.phiMinDeg << ",\n";
  os << "  \"phi_max_deg\": " << opt.phiMaxDeg << ",\n";
  os << "  \"phi_bins\": " << opt.phiBins << ",\n";
  os << "  \"trials_per_bin\": " << opt.trialsPerBin << ",\n";
  os << "  \"sampling_line_length_cm\": " << opt.samplingLineLengthCm << ",\n";
  os << "  \"random_seed\": " << opt.randomSeed << "\n";
  os << "}\n";
}

}  // namespace

int main(int argc, char** argv) {
  try {
    const Options opt = ParseArgs(argc, argv);

    if (opt.listGeometries) {
      PrintPresetList("Available geometries", gcss::ListGeometryPresetNames());
      return 0;
    }
    if (opt.listGases) {
      PrintPresetList("Available gases", gcss::ListGasPresetNames());
      return 0;
    }
    if (opt.listWires) {
      PrintPresetList("Available wires", gcss::ListWirePresetNames());
      return 0;
    }

    if (!gcss::HasGeometryPreset(opt.geometryName)) {
      Die("Unknown geometry preset: " + opt.geometryName);
    }
    if (opt.gasFile.empty() && !gcss::HasGasPreset(opt.gasName)) {
      Die("Unknown gas preset: " + opt.gasName);
    }

    GeometryPreset geometry = gcss::GetGeometryPreset(opt.geometryName);
    ApplyRoleVoltageToGeometry(&geometry, "sense", opt.senseVoltageV);
    if (gcss::CountWiresWithRole(geometry, "field") > 0u) {
      ApplyRoleVoltageToGeometry(&geometry, "field", opt.fieldVoltageV);
    }

    const WireInstance& senseWire = gcss::GetSenseWireOrThrow(geometry);
    const GasPreset gasPreset =
        opt.gasFile.empty() ? gcss::GetGasPreset(opt.gasName) : gcss::GetGasPreset(opt.gasName);

    const std::string gasSource =
        !opt.gasFile.empty() ? fs::path(opt.gasFile).filename().string() : gasPreset.name;

    EnsureDirectoryExists(opt.outputRoot);

    for (const double bFieldT : opt.bfieldValuesT) {
      auto gas = MakeGas(opt, gasPreset);

      Garfield::ComponentAnalyticField field;
      Garfield::Sensor sensor;
      BuildFieldFromGeometry(geometry, gas.get(), bFieldT, &field, &sensor);

      const std::string stem = BuildRunStem(opt, geometry, bFieldT);
      const fs::path outDir = fs::path(opt.outputRoot) / stem;
      EnsureDirectoryExists(outDir);

      WriteRunMetaJson(outDir / "run_meta.json", opt, geometry, gasSource);

      std::ofstream summaryJsonl(outDir / "response_map.jsonl");
      if (!summaryJsonl) {
        Die("Failed to open JSONL output: " + (outDir / "response_map.jsonl").string());
      }

      std::ofstream summaryCsv(outDir / "response_map.csv");
      if (!summaryCsv) {
        Die("Failed to open CSV output: " + (outDir / "response_map.csv").string());
      }
      WriteBinSummaryCsvHeader(summaryCsv);

      std::unique_ptr<std::ofstream> trialJsonl;
      if (opt.writeTrialJsonl) {
        trialJsonl = std::make_unique<std::ofstream>(outDir / "response_trials.jsonl");
        if (!(*trialJsonl)) {
          Die("Failed to open trial JSONL output.");
        }
      }

      std::mt19937_64 rng(opt.randomSeed ^
                          static_cast<std::uint64_t>(std::llround(1000.0 * std::abs(bFieldT))));

      const double dr = (opt.rMaxCm - opt.rMinCm) / static_cast<double>(opt.rBins);
      const double dphi = (opt.phiMaxDeg - opt.phiMinDeg) / static_cast<double>(opt.phiBins);

      int totalBins = 0;
      for (const double angleDeg : opt.trackAnglesDeg) {
        for (int ir = 0; ir < opt.rBins; ++ir) {
          const double r0 = opt.rMinCm + static_cast<double>(ir) * dr;
          const double r1 = r0 + dr;

          for (int iphi = 0; iphi < opt.phiBins; ++iphi) {
            const double phi0 = opt.phiMinDeg + static_cast<double>(iphi) * dphi;
            const double phi1 = phi0 + dphi;

            BinSummaryRow row = RunBin(geometry,
                                       &sensor,
                                       senseWire,
                                       opt,
                                       ir,
                                       iphi,
                                       r0,
                                       r1,
                                       phi0,
                                       phi1,
                                       bFieldT,
                                       angleDeg,
                                       &rng,
                                       trialJsonl ? trialJsonl.get() : nullptr);

            summaryJsonl << BinSummaryToJson(row, geometry, opt, gasSource) << "\n";
            WriteBinSummaryCsvRow(summaryCsv, row, geometry, gasSource, opt);
            ++totalBins;
          }
        }
      }

      std::cout << "[idea_response_map] Wrote " << totalBins
                << " bin rows under " << outDir.string() << "\n";
    }

    return 0;
  } catch (const std::exception& ex) {
    std::cerr << "[idea_response_map] ERROR: " << ex.what() << std::endl;
    return 1;
  }
}