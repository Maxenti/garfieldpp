#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#include <cctype>

#include <TCanvas.h>
#include <TColor.h>
#include <TGraph.h>
#include <TLegend.h>
#include <TLine.h>
#include <TMultiGraph.h>
#include <TPolyLine.h>
#include <TROOT.h>
#include <TStyle.h>
#include <TH1D.h>
#include <TH2D.h>

#include "Garfield/AvalancheMicroscopic.hh"
#include "Garfield/AvalancheMC.hh"
#include "Garfield/ComponentAnalyticField.hh"
#include "Garfield/Medium.hh"
#include "Garfield/MediumMagboltz.hh"
#include "Garfield/Sensor.hh"
#include "Garfield/TrackHeed.hh"
#include "Garfield/ViewCell.hh"
#include "Garfield/ViewDrift.hh"
#include "Garfield/ViewField.hh"

#include "presets.hh"

#ifdef _OPENMP
#include <omp.h>
#endif

namespace fs = std::filesystem;

namespace {

using gcss::GeometryPreset;
using gcss::WireInstance;
using gcss::WirePreset;

struct Options {
  std::string gasFile;
  std::string gasName = "gas";
  std::string outputDir = "OUT/field_debug";
  std::string runTag = "field_debug";

  bool drawAvalancheLines = false;
  int maxPlottedAvalancheSeeds = 8;

  bool singleElectronAvalanche = false;
  double seedXcm = 0.005;
  double seedYcm = 0.0;
  double seedZcm = 0.0;
  double seedTns = 0.0;
  double seedEnergyEv = 0.1;
  double seedDx = -1.0;
  double seedDy = 0.0;
  double seedDz = 0.0;

  bool exportAvalancheEndpoints = false;
  bool exportAvalancheCollisions = false;
  bool exportAvalancheDriftLines = false;
  std::string avalancheEndpointsFilename = "avalanche_endpoints.csv";
  std::string avalancheCollisionsFilename = "avalanche_collisions.jsonl";
  std::string avalancheDriftLinesFilename = "avalanche_drift_lines.jsonl";

  // Source for avalanche_drift_lines.jsonl.
  //
  //   micro = export the ViewDrift lines produced by AvalancheMicroscopic.
  //           This is the old avalanche-visualization behavior: one seed can
  //           produce many visible branch lines, with one drift_line_idx per
  //           plotted microscopic avalanche branch. ViewDrift is spatial-only
  //           and does not provide physical per-point time.
  //
  //   micro_physical = export the stored AvalancheMicroscopic electron paths.
  //           These rows include t_ns and are intended for physical-time
  //           WebGL trail animation. Geometry may be less visually branch-rich
  //           than ViewDrift if Garfield stores sparse paths for a given setup.
  //
  //   drift = export the separate AvalancheMC drift-only trajectory before
  //           microscopic avalanche multiplication. This is useful for
  //           chamber-scale drift debugging, but it generally gives one line
  //           per seed and does not show secondary avalanche branches.
  //
  //   both = export drift-only lines first, then microscopic ViewDrift branch
  //          lines with non-overlapping drift_line_idx values within each seed.
  std::string avalancheDriftLineSource = "micro";

  bool avalancheExportMicroOnly = false;

  bool seedCatalogOnly = false;
  std::string seedCatalogFilename = "seed_catalog.jsonl";
  std::string seedCatalogInput;
  int seedStartIdx = 0;
  int seedCount = -1;

  std::string geometryName;
  double senseVoltageV = 1000.0;
  double fieldVoltageV = 0.0;
  bool listGeometries = false;
  bool listWires = false;

  std::string primaryReadoutWireLabelOverride;
  bool listReadoutWires = false;

  double voltageV = 1000.0;
  double wireDiameterUm = 25.0;

  double outerRadiusCm = 5.0;
  double halfLengthCm = 5.0;
  double sensorRadiusCm = 5.0;

  double viewRadiusCm = 2.0;
  int nFieldSamples = 300;

  bool drawCell = true;
  bool drawEquipotentials = true;
  bool drawFieldMap = true;
  bool drawPotentialMap = true;
  bool drawFieldLines = true;
  bool drawDriftLines = true;
  bool drawRadialProfiles = true;

  bool batch = true;
  bool verbose = false;

  double x0Cm = -0.2;
  double y0Cm = 0.0;
  double z0Cm = 0.0;
  double dx = 0.0;
  double dy = 0.0;
  double dz = 1.0;
  double trackLengthCm = 0.02;

  int maxPlottedElectrons = 120;
  bool drawFieldBackgroundInDrift = true;

  bool enableMt = false;
  int nThreads = 1;
  int nEvents = 1;

  int nFieldLineSeeds = 28;
  int fieldLineMaxSteps = 2500;
  double fieldLineStepCm = 0.01;

  int nRadialSamples = 600;
  double radialRMaxCm = 0.8;
  std::vector<double> fieldThresholdsVPerCm{2.0e4, 3.0e4, 4.0e4, 5.0e4};

  bool writeJsonSummary = true;
};

struct Direction3 {
  double x = 1.0;
  double y = 0.0;
  double z = 0.0;
};

struct Direction2 {
  double x = 1.0;
  double y = 0.0;
  std::string label = "dir";
};

struct SafeTrackWindow {
  double entryXcm = 0.0;
  double entryYcm = 0.0;
  double entryZcm = 0.0;
  double exitXcm = 0.0;
  double exitYcm = 0.0;
  double exitZcm = 0.0;
  double safeLengthCm = 0.0;
  bool valid = false;
};

constexpr const char* kMicroSchemaVersion = "micro_vis_v1";

struct ElectronEndpointRow {
  std::string mode;
  int eventIdx = -1;
  int seedIdx = -1;
  std::string trackKind;
  double x0 = 0.0, y0 = 0.0, z0 = 0.0, t0 = 0.0;
  double x1 = 0.0, y1 = 0.0, z1 = 0.0, t1 = 0.0;
  int status = 0;
};

struct MicroRunHeaderRow {
  std::string recordType = "run_header";
  std::string schemaVersion = kMicroSchemaVersion;
  std::string producer = "field_debug_visualizer";
  std::string exportMode = "microscopic_avalanche";
  std::string runTag;
  std::string gasName;
  std::string gasFile;
  std::string geometryName;
  double senseVoltageV = 0.0;
  double fieldVoltageV = 0.0;
  double outerRadiusCm = 0.0;
  double halfLengthCm = 0.0;
  double sensorRadiusCm = 0.0;
  std::string primaryReadoutWireLabel;
  std::vector<std::string> readoutWireLabels;
};

struct MicroEventHeaderRow {
  std::string recordType = "event_header";
  std::string schemaVersion = kMicroSchemaVersion;
  std::string mode;
  int eventIdx = -1;
  std::string trackKind;
  std::string geometryName;
  std::string gasName;
  std::string gasFile;
  double senseVoltageV = 0.0;
  double fieldVoltageV = 0.0;
  std::string primaryReadoutWireLabel;
  std::vector<std::string> readoutWireLabels;
};

struct MicroSeedRow {
  std::string recordType = "seed";
  std::string schemaVersion = kMicroSchemaVersion;
  std::string mode;
  int eventIdx = -1;
  int seedIdx = -1;
  std::string seedKind;
  std::string trackKind;
  double x = 0.0, y = 0.0, z = 0.0, t = 0.0;
  double energyEv = 0.0;
  double dx = 0.0, dy = 0.0, dz = 0.0;
};

struct MicroElectronHeaderRow {
  std::string recordType = "electron_header";
  std::string schemaVersion = kMicroSchemaVersion;
  std::string mode;
  int eventIdx = -1;
  int seedIdx = -1;
  int electronIdx = -1;
  int nPoints = 0;
  int statusCode = 0;
  std::string statusLabel;
  double totalPathLengthCm = 0.0;
  double x0 = 0.0, y0 = 0.0, z0 = 0.0, t0 = 0.0;
  double x1 = 0.0, y1 = 0.0, z1 = 0.0, t1 = 0.0;
  double energy0Ev = 0.0;
  double energy1Ev = 0.0;
};


struct DriftLineHeaderRow {
  std::string recordType = "drift_line_header";
  std::string schemaVersion = kMicroSchemaVersion;
  std::string mode;
  int eventIdx = -1;
  int seedIdx = -1;
  int driftLineIdx = -1;
  bool isElectron = true;
  int nPoints = 0;
};

struct DriftLinePointRow {
  std::string recordType = "drift_line_point";
  std::string schemaVersion = kMicroSchemaVersion;
  std::string mode;
  int eventIdx = -1;
  int seedIdx = -1;
  int driftLineIdx = -1;
  int pointIdx = -1;
  double x = 0.0, y = 0.0, z = 0.0;

  // Optional physical point time. This is intentionally absent for ViewDrift
  // spatial-only exports and present for micro_physical exports built from
  // AvalancheMicroscopic stored electron paths.
  bool hasTimeNs = false;
  double tNs = std::numeric_limits<double>::quiet_NaN();

  double rCm = 0.0;
  double stepLengthCm = 0.0;
  double pathLengthCm = 0.0;
  double exVPerCm = 0.0;
  double eyVPerCm = 0.0;
  double ezVPerCm = 0.0;
  double emagVPerCm = 0.0;
  double potentialV = 0.0;
  int fieldStatus = 0;
  std::string nearestSenseWireLabel;
  double nearestSenseWireDistanceCm = 0.0;
  std::string nearestSenseWireReadoutLabel;
  bool nearestSenseWireIsReadout = false;
  bool isTerminalPoint = false;
};




struct AvalanchePathPointRow {
  std::string recordType = "electron_point";
  std::string schemaVersion = kMicroSchemaVersion;
  std::string mode;
  int eventIdx = -1;
  int seedIdx = -1;
  int electronIdx = -1;
  int pointIdx = -1;
  int statusCode = 0;
  std::string statusLabel;
  double stepLengthCm = 0.0;
  double pathLengthCm = 0.0;
  double rCm = 0.0;
  double x = 0.0, y = 0.0, z = 0.0, t = 0.0;
  double energyEv = 0.0;
  double kx = 0.0, ky = 0.0, kz = 0.0;
  double exVPerCm = 0.0;
  double eyVPerCm = 0.0;
  double ezVPerCm = 0.0;
  double emagVPerCm = 0.0;
  double potentialV = 0.0;
  int fieldStatus = 0;
  std::string nearestSenseWireLabel;
  double nearestSenseWireDistanceCm = 0.0;
  std::string nearestSenseWireReadoutLabel;
  bool nearestSenseWireIsReadout = false;
  bool isTerminalPoint = false;
};


struct TrackElectronSeed {
  int eventIdx = -1;
  int seedIdx = -1;
  std::string trackKind = "track_seed";
  double x = 0.0;
  double y = 0.0;
  double z = 0.0;
  double t = 0.0;
  double energyEv = 0.0;
  double dx = 0.0;
  double dy = 0.0;
  double dz = 0.0;
};

struct DriftLineKey {
  int eventIdx = -1;
  int seedIdx = -1;
  int driftLineIdx = -1;
  bool isElectron = true;
};

struct DriftViewExtractResult {
  std::size_t nLinesVisible = 0;
  std::size_t nLinesRequested = 0;
  std::size_t nHeadersWritten = 0;
  std::size_t nPointsWritten = 0;
};

struct MtAvalancheThreadResult {
  std::vector<ElectronEndpointRow> endpointRows;
  std::vector<MicroElectronHeaderRow> electronHeaders;
  std::vector<AvalanchePathPointRow> pathRows;
  std::vector<DriftLineHeaderRow> driftHeaders;
  std::vector<DriftLinePointRow> driftPointRows;
};

struct MtAvalancheThreadContext {
  std::unique_ptr<Garfield::MediumMagboltz> gas;
  std::unique_ptr<Garfield::ComponentAnalyticField> field;
  std::unique_ptr<Garfield::Sensor> sensor;

  // Microscopic avalanche object used for local avalanche/collision paths.
  std::unique_ptr<Garfield::AvalancheMicroscopic> avalanche;
  std::unique_ptr<Garfield::ViewDrift> avalancheView;

  // Separate macroscopic drift object/view used to capture chamber-scale
  // drift trajectories prior to avalanche multiplication.
  std::unique_ptr<Garfield::AvalancheMC> driftMc;
  std::unique_ptr<Garfield::ViewDrift> driftOnlyView;
};



struct RadialProfile {
  std::string label;
  std::vector<double> radius_cm;
  std::vector<double> field_V_per_cm;
  std::vector<double> potential_V;
};

double LegacyWireRadiusCm(const Options& opt);
double WireRadiusCm(const WireInstance& wire, const Options& opt);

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

int GetInt(const std::vector<std::string>& args, const std::string& key,
           const int fallback) {
  const auto value = GetValue(args, key, "");
  if (value.empty()) return fallback;
  try {
    return std::stoi(value);
  } catch (...) {
    Die("Invalid integer value for " + key + ": " + value);
  }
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
          os << "\\u"
             << std::hex << static_cast<int>(static_cast<unsigned char>(c))
             << std::dec;
        } else {
          os << c;
        }
        break;
    }
  }
  return os.str();
}




std::string JoinJsonStringArray(const std::vector<std::string>& values) {
  std::ostringstream os;
  os << "[";
  for (size_t i = 0; i < values.size(); ++i) {
    if (i > 0) os << ",";
    os << "\"" << JsonEscape(values[i]) << "\"";
  }
  os << "]";
  return os.str();
}



bool JsonExtractStringField(const std::string& line,
                            const std::string& key,
                            std::string* value) {
  if (value == nullptr) return false;
  const std::string needle = "\"" + key + "\":\"";
  const std::size_t pos = line.find(needle);
  if (pos == std::string::npos) return false;
  const std::size_t begin = pos + needle.size();

  std::string out;
  bool escaped = false;
  for (std::size_t i = begin; i < line.size(); ++i) {
    const char c = line[i];
    if (escaped) {
      switch (c) {
        case '"': out.push_back('"'); break;
        case '\\': out.push_back('\\'); break;
        case 'n': out.push_back('\n'); break;
        case 'r': out.push_back('\r'); break;
        case 't': out.push_back('\t'); break;
        case 'b': out.push_back('\b'); break;
        case 'f': out.push_back('\f'); break;
        default: out.push_back(c); break;
      }
      escaped = false;
      continue;
    }
    if (c == '\\') {
      escaped = true;
      continue;
    }
    if (c == '"') {
      *value = out;
      return true;
    }
    out.push_back(c);
  }
  return false;
}

bool JsonExtractRawField(const std::string& line,
                         const std::string& key,
                         std::string* value) {
  if (value == nullptr) return false;
  const std::string needle = "\"" + key + "\":";
  const std::size_t pos = line.find(needle);
  if (pos == std::string::npos) return false;
  std::size_t begin = pos + needle.size();
  while (begin < line.size() && std::isspace(static_cast<unsigned char>(line[begin]))) {
    ++begin;
  }
  std::size_t end = begin;
  while (end < line.size() &&
         line[end] != ',' &&
         line[end] != '}' &&
         line[end] != '\n' &&
         line[end] != '\r') {
    ++end;
  }
  *value = line.substr(begin, end - begin);
  return true;
}

bool JsonExtractIntField(const std::string& line,
                         const std::string& key,
                         int* value) {
  if (value == nullptr) return false;
  std::string raw;
  if (!JsonExtractRawField(line, key, &raw)) return false;
  try {
    *value = std::stoi(raw);
    return true;
  } catch (...) {
    return false;
  }
}

bool JsonExtractDoubleField(const std::string& line,
                            const std::string& key,
                            double* value) {
  if (value == nullptr) return false;
  std::string raw;
  if (!JsonExtractRawField(line, key, &raw)) return false;
  try {
    *value = std::stod(raw);
    return true;
  } catch (...) {
    return false;
  }
}



std::vector<std::string> ResolveReadoutWireLabels(const GeometryPreset& geometry) {
  return gcss::GetReadoutWireLabels(geometry);
}

std::string ResolvePrimaryReadoutWireLabel(const GeometryPreset& geometry,
                                           const Options& opt) {
  if (!opt.primaryReadoutWireLabelOverride.empty()) {
    if (!gcss::HasWireLabel(geometry, opt.primaryReadoutWireLabelOverride)) {
      Die("Requested --primary-readout-wire-label '" +
          opt.primaryReadoutWireLabelOverride +
          "' does not exist in geometry '" + geometry.name + "'.");
    }
    return opt.primaryReadoutWireLabelOverride;
  }
  return gcss::GetPrimaryReadoutWireLabelOrThrow(geometry);
}

const WireInstance* FindPrimaryReadoutWire(const GeometryPreset& geometry,
                                           const Options& opt) {
  const std::string label = ResolvePrimaryReadoutWireLabel(geometry, opt);
  return gcss::FindWireByLabel(geometry, label);
}

struct NearestSenseWireInfo {
  const WireInstance* wire = nullptr;
  double distanceCm = std::numeric_limits<double>::infinity();
  bool isReadout = false;
};

NearestSenseWireInfo FindNearestSenseWireInfo(const GeometryPreset& geometry,
                                              const double x_cm,
                                              const double y_cm) {
  NearestSenseWireInfo out;
  const auto readoutLabels = ResolveReadoutWireLabels(geometry);
  std::set<std::string> readoutSet(readoutLabels.begin(), readoutLabels.end());

  for (const auto& wire : geometry.wires) {
    if (wire.role != "sense") continue;
    const double dx = x_cm - wire.x_cm;
    const double dy = y_cm - wire.y_cm;
    const double dist = std::sqrt(dx * dx + dy * dy);
    if (dist < out.distanceCm) {
      out.wire = &wire;
      out.distanceCm = dist;
      const std::string effectiveReadoutLabel =
          !wire.readout_label.empty() ? wire.readout_label : wire.name;
      out.isReadout = (readoutSet.find(effectiveReadoutLabel) != readoutSet.end());
    }
  }
  return out;
}




Direction3 NormalizeDirection(const Options& opt) {
  const double norm = std::sqrt(opt.dx * opt.dx + opt.dy * opt.dy + opt.dz * opt.dz);
  if (norm <= 0.0) {
    Die("Track direction vector must be non-zero.");
  }
  return Direction3{opt.dx / norm, opt.dy / norm, opt.dz / norm};
}

Direction3 NormalizeSeedDirection(const Options& opt) {
  const double norm = std::sqrt(opt.seedDx * opt.seedDx +
                                opt.seedDy * opt.seedDy +
                                opt.seedDz * opt.seedDz);
  if (norm <= 0.0) {
    Die("Single-electron seed direction vector must be non-zero.");
  }
  return Direction3{opt.seedDx / norm, opt.seedDy / norm, opt.seedDz / norm};
}

Direction2 NormalizeDirection2(const double x, const double y, const std::string& label) {
  const double norm = std::sqrt(x * x + y * y);
  if (norm <= 0.0) return Direction2{1.0, 0.0, label};
  return Direction2{x / norm, y / norm, label};
}

void RemoveIfExists(const fs::path& path) {
  std::error_code ec;
  fs::remove(path, ec);
}

void AppendElectronEndpointsCsv(const fs::path& outdir,
                                const std::string& filename,
                                const std::vector<ElectronEndpointRow>& rows) {
  if (rows.empty()) return;
  const fs::path path = outdir / filename;
  const bool exists = fs::exists(path);
  std::ofstream os(path, std::ios::app);
  if (!exists) {
    os << "mode,event_idx,seed_idx,track_kind,"
          "x0_cm,y0_cm,z0_cm,t0_ns,"
          "x1_cm,y1_cm,z1_cm,t1_ns,status\n";
  }
  os << std::setprecision(17);
  for (const auto& r : rows) {
    os << r.mode << ','
       << r.eventIdx << ','
       << r.seedIdx << ','
       << r.trackKind << ','
       << r.x0 << ',' << r.y0 << ',' << r.z0 << ',' << r.t0 << ','
       << r.x1 << ',' << r.y1 << ',' << r.z1 << ',' << r.t1 << ','
       << r.status << '\n';
  }
}


std::string DecodeAvalancheStatus(const int status) {
  switch (status) {
    case -17: return "outside_time_window";
    case -16: return "left_drift_medium";
    case -15: return "left_drift_area";
    case -14: return "hit_plane";
    case -13: return "hit_wire";
    case -12: return "attached";
    case -11: return "energy_below_cut";
    case -10: return "aborted";
    case -9:  return "terminated";
    case -8:  return "null_collision";
    case -7:  return "inelastic";
    case -6:  return "elastic";
    case -5:  return "transported";
    case -4:  return "ionisation";
    case -3:  return "excitation";
    case -2:  return "collected";
    case -1:  return "unknown_negative";
    case 0:   return "ok_or_unknown";
    default:
      if (status > 0) return "positive_status";
      return "unknown_status";
  }
}

void AppendMicroRunHeaderJsonl(const fs::path& outdir,
                               const std::string& filename,
                               const MicroRunHeaderRow& row) {
  std::ofstream os(outdir / filename, std::ios::app);
  os << std::setprecision(17);
  os << "{"
     << "\"record_type\":\"" << JsonEscape(row.recordType) << "\","
     << "\"schema_version\":\"" << JsonEscape(row.schemaVersion) << "\","
     << "\"producer\":\"" << JsonEscape(row.producer) << "\","
     << "\"export_mode\":\"" << JsonEscape(row.exportMode) << "\","
     << "\"run_tag\":\"" << JsonEscape(row.runTag) << "\","
     << "\"gas_name\":\"" << JsonEscape(row.gasName) << "\","
     << "\"gas_file\":\"" << JsonEscape(row.gasFile) << "\","
     << "\"geometry_name\":\"" << JsonEscape(row.geometryName) << "\","
     << "\"sense_voltage_V\":" << row.senseVoltageV << ","
     << "\"field_voltage_V\":" << row.fieldVoltageV << ","
     << "\"outer_radius_cm\":" << row.outerRadiusCm << ","
     << "\"half_length_cm\":" << row.halfLengthCm << ","
     << "\"sensor_radius_cm\":" << row.sensorRadiusCm << ","
     << "\"primary_readout_wire_label\":\"" << JsonEscape(row.primaryReadoutWireLabel) << "\","
     << "\"readout_wire_labels\":" << JoinJsonStringArray(row.readoutWireLabels)
     << "}\n";
}


void AppendMicroGeometryJsonl(const fs::path& outdir,
                              const std::string& filename,
                              const GeometryPreset& geometry,
                              const Options& opt) {
  const auto readoutLabels = ResolveReadoutWireLabels(geometry);
  std::set<std::string> readoutSet(readoutLabels.begin(), readoutLabels.end());

  std::ofstream os(outdir / filename, std::ios::app);
  os << std::setprecision(17);

  os << "{"
     << "\"record_type\":\"geometry_header\","
     << "\"schema_version\":\"" << JsonEscape(kMicroSchemaVersion) << "\","
     << "\"geometry_name\":\"" << JsonEscape(geometry.name) << "\","
     << "\"outer_radius_cm\":" << geometry.outer_radius_cm << ","
     << "\"half_length_cm\":" << geometry.half_length_cm << ","
     << "\"sensor_radius_cm\":" << geometry.sensor_radius_cm << ","
     << "\"primary_readout_wire_label\":\""
     << JsonEscape(ResolvePrimaryReadoutWireLabel(geometry, opt)) << "\","
     << "\"readout_wire_labels\":" << JoinJsonStringArray(readoutLabels) << ","
     << "\"wires\":[";
  for (size_t i = 0; i < geometry.wires.size(); ++i) {
    const auto& wire = geometry.wires[i];
    const std::string effectiveReadoutLabel =
        !wire.readout_label.empty() ? wire.readout_label : wire.name;
    const bool isReadout = (readoutSet.find(effectiveReadoutLabel) != readoutSet.end());
    os << "{"
       << "\"name\":\"" << JsonEscape(wire.name) << "\","
       << "\"readout_label\":\"" << JsonEscape(effectiveReadoutLabel) << "\","
       << "\"role\":\"" << JsonEscape(wire.role) << "\","
       << "\"preset_name\":\"" << JsonEscape(wire.preset_name) << "\","
       << "\"x_cm\":" << wire.x_cm << ","
       << "\"y_cm\":" << wire.y_cm << ","
       << "\"radius_cm\":" << WireRadiusCm(wire, opt) << ","
       << "\"voltage_V\":" << wire.voltage_V << ","
       << "\"is_readout\":" << (isReadout ? "true" : "false")
       << "}";
    if (i + 1 != geometry.wires.size()) os << ",";
  }
  os << "]}\n";
}



void AppendMicroEventHeaderJsonl(const fs::path& outdir,
                                 const std::string& filename,
                                 const MicroEventHeaderRow& row) {
  std::ofstream os(outdir / filename, std::ios::app);
  os << std::setprecision(17);
  os << "{"
     << "\"record_type\":\"" << JsonEscape(row.recordType) << "\","
     << "\"schema_version\":\"" << JsonEscape(row.schemaVersion) << "\","
     << "\"mode\":\"" << JsonEscape(row.mode) << "\","
     << "\"event_idx\":" << row.eventIdx << ","
     << "\"track_kind\":\"" << JsonEscape(row.trackKind) << "\","
     << "\"geometry_name\":\"" << JsonEscape(row.geometryName) << "\","
     << "\"gas_name\":\"" << JsonEscape(row.gasName) << "\","
     << "\"gas_file\":\"" << JsonEscape(row.gasFile) << "\","
     << "\"sense_voltage_V\":" << row.senseVoltageV << ","
     << "\"field_voltage_V\":" << row.fieldVoltageV << ","
     << "\"primary_readout_wire_label\":\"" << JsonEscape(row.primaryReadoutWireLabel) << "\","
     << "\"readout_wire_labels\":" << JoinJsonStringArray(row.readoutWireLabels)
     << "}\n";
}

void AppendMicroSeedJsonl(const fs::path& outdir,
                          const std::string& filename,
                          const MicroSeedRow& row) {
  std::ofstream os(outdir / filename, std::ios::app);
  os << std::setprecision(17);
  os << "{"
     << "\"record_type\":\"" << JsonEscape(row.recordType) << "\","
     << "\"schema_version\":\"" << JsonEscape(row.schemaVersion) << "\","
     << "\"mode\":\"" << JsonEscape(row.mode) << "\","
     << "\"event_idx\":" << row.eventIdx << ","
     << "\"seed_idx\":" << row.seedIdx << ","
     << "\"seed_kind\":\"" << JsonEscape(row.seedKind) << "\","
     << "\"track_kind\":\"" << JsonEscape(row.trackKind) << "\","
     << "\"x_cm\":" << row.x << ","
     << "\"y_cm\":" << row.y << ","
     << "\"z_cm\":" << row.z << ","
     << "\"t_ns\":" << row.t << ","
     << "\"energy_eV\":" << row.energyEv << ","
     << "\"dx\":" << row.dx << ","
     << "\"dy\":" << row.dy << ","
     << "\"dz\":" << row.dz
     << "}\n";
}




MicroRunHeaderRow BuildMicroRunHeaderRow(const Options& opt,
                                         const GeometryPreset& geometry) {
  MicroRunHeaderRow row;
  row.runTag = opt.runTag;
  row.gasName = opt.gasName;
  row.gasFile = opt.gasFile;
  row.geometryName = geometry.name;
  row.senseVoltageV = opt.senseVoltageV;
  row.fieldVoltageV = opt.fieldVoltageV;
  row.outerRadiusCm = geometry.outer_radius_cm;
  row.halfLengthCm = geometry.half_length_cm;
  row.sensorRadiusCm = geometry.sensor_radius_cm;
  row.primaryReadoutWireLabel = ResolvePrimaryReadoutWireLabel(geometry, opt);
  row.readoutWireLabels = ResolveReadoutWireLabels(geometry);
  return row;
}

MicroEventHeaderRow BuildMicroEventHeaderRow(const Options& opt,
                                             const GeometryPreset& geometry,
                                             const int eventIdx,
                                             const std::string& trackKind) {
  MicroEventHeaderRow row;
  row.mode = "micro";
  row.eventIdx = eventIdx;
  row.trackKind = trackKind;
  row.geometryName = geometry.name;
  row.gasName = opt.gasName;
  row.gasFile = opt.gasFile;
  row.senseVoltageV = opt.senseVoltageV;
  row.fieldVoltageV = opt.fieldVoltageV;
  row.primaryReadoutWireLabel = ResolvePrimaryReadoutWireLabel(geometry, opt);
  row.readoutWireLabels = ResolveReadoutWireLabels(geometry);
  return row;
}

MicroSeedRow BuildMicroSeedRow(const TrackElectronSeed& seed,
                               const std::string& seedKind) {
  MicroSeedRow row;
  row.mode = "micro";
  row.eventIdx = seed.eventIdx;
  row.seedIdx = seed.seedIdx;
  row.seedKind = seedKind;
  row.trackKind = seed.trackKind;
  row.x = seed.x;
  row.y = seed.y;
  row.z = seed.z;
  row.t = seed.t;
  row.energyEv = seed.energyEv;
  row.dx = seed.dx;
  row.dy = seed.dy;
  row.dz = seed.dz;
  return row;
}

void WriteSeedCatalog(const fs::path& outdir,
                      const std::string& filename,
                      const Options& opt,
                      const GeometryPreset& geometry,
                      const std::vector<TrackElectronSeed>& seeds) {
  const fs::path path = outdir / filename;
  RemoveIfExists(path);

  AppendMicroRunHeaderJsonl(outdir, filename, BuildMicroRunHeaderRow(opt, geometry));
  AppendMicroGeometryJsonl(outdir, filename, geometry, opt);

  std::set<int> seenEvents;
  for (const auto& seed : seeds) {
    if (seenEvents.insert(seed.eventIdx).second) {
      AppendMicroEventHeaderJsonl(
          outdir, filename,
          BuildMicroEventHeaderRow(opt, geometry, seed.eventIdx, seed.trackKind));
    }
    AppendMicroSeedJsonl(
        outdir, filename,
        BuildMicroSeedRow(seed, "trackheed_primary_electron"));
  }
}

std::vector<TrackElectronSeed> ReadSeedCatalog(const fs::path& path) {
  std::ifstream is(path);
  if (!is) {
    Die("Failed to open seed catalog input: " + path.string());
  }

  std::vector<TrackElectronSeed> seeds;
  std::string line;
  int lineNo = 0;
  while (std::getline(is, line)) {
    ++lineNo;
    std::string recordType;
    if (!JsonExtractStringField(line, "record_type", &recordType)) continue;
    if (recordType != "seed") continue;

    TrackElectronSeed seed;
    seed.trackKind = "track_seed";

    if (!JsonExtractIntField(line, "event_idx", &seed.eventIdx)) {
      Die("Seed catalog parse error: missing event_idx at line " + std::to_string(lineNo));
    }
    if (!JsonExtractIntField(line, "seed_idx", &seed.seedIdx)) {
      Die("Seed catalog parse error: missing seed_idx at line " + std::to_string(lineNo));
    }

    std::string trackKind;
    if (JsonExtractStringField(line, "track_kind", &trackKind)) {
      seed.trackKind = trackKind;
    }

    if (!JsonExtractDoubleField(line, "x_cm", &seed.x) ||
        !JsonExtractDoubleField(line, "y_cm", &seed.y) ||
        !JsonExtractDoubleField(line, "z_cm", &seed.z) ||
        !JsonExtractDoubleField(line, "t_ns", &seed.t) ||
        !JsonExtractDoubleField(line, "energy_eV", &seed.energyEv) ||
        !JsonExtractDoubleField(line, "dx", &seed.dx) ||
        !JsonExtractDoubleField(line, "dy", &seed.dy) ||
        !JsonExtractDoubleField(line, "dz", &seed.dz)) {
      Die("Seed catalog parse error: incomplete seed payload at line " +
          std::to_string(lineNo));
    }

    seeds.push_back(seed);
  }

  if (seeds.empty()) {
    Die("Seed catalog contains no seed rows: " + path.string());
  }

  std::sort(seeds.begin(), seeds.end(),
            [](const TrackElectronSeed& a, const TrackElectronSeed& b) {
              return std::tie(a.eventIdx, a.seedIdx) < std::tie(b.eventIdx, b.seedIdx);
            });

  return seeds;
}

std::vector<TrackElectronSeed> SliceSeedRange(const std::vector<TrackElectronSeed>& seeds,
                                              const int seedStartIdx,
                                              const int seedCount) {
  if (seedStartIdx < 0) {
    Die("--seed-start-idx must be >= 0");
  }
  if (seedCount == 0 || seedCount < -1) {
    Die("--seed-count must be -1 or > 0");
  }

  if (seeds.empty()) return {};

  const std::size_t begin = std::min<std::size_t>(
      static_cast<std::size_t>(seedStartIdx), seeds.size());

  std::size_t end = seeds.size();
  if (seedCount > 0) {
    end = std::min<std::size_t>(
        begin + static_cast<std::size_t>(seedCount), seeds.size());
  }

  if (begin >= end) return {};

  return std::vector<TrackElectronSeed>(seeds.begin() + begin, seeds.begin() + end);
}





void AppendMicroElectronHeaderJsonl(const fs::path& outdir,
                                    const std::string& filename,
                                    const MicroElectronHeaderRow& row) {
  std::ofstream os(outdir / filename, std::ios::app);
  os << std::setprecision(17);
  os << "{"
     << "\"record_type\":\"" << JsonEscape(row.recordType) << "\","
     << "\"schema_version\":\"" << JsonEscape(row.schemaVersion) << "\","
     << "\"mode\":\"" << JsonEscape(row.mode) << "\","
     << "\"event_idx\":" << row.eventIdx << ","
     << "\"seed_idx\":" << row.seedIdx << ","
     << "\"electron_idx\":" << row.electronIdx << ","
     << "\"n_points\":" << row.nPoints << ","
     << "\"status_code\":" << row.statusCode << ","
     << "\"status_label\":\"" << JsonEscape(row.statusLabel) << "\","
     << "\"total_path_length_cm\":" << row.totalPathLengthCm << ","
     << "\"x0_cm\":" << row.x0 << ","
     << "\"y0_cm\":" << row.y0 << ","
     << "\"z0_cm\":" << row.z0 << ","
     << "\"t0_ns\":" << row.t0 << ","
     << "\"x1_cm\":" << row.x1 << ","
     << "\"y1_cm\":" << row.y1 << ","
     << "\"z1_cm\":" << row.z1 << ","
     << "\"t1_ns\":" << row.t1 << ","
     << "\"energy0_eV\":" << row.energy0Ev << ","
     << "\"energy1_eV\":" << row.energy1Ev
     << "}\n";
}


void AppendMicroElectronHeadersJsonl(const fs::path& outdir,
                                     const std::string& filename,
                                     const std::vector<MicroElectronHeaderRow>& rows) {
  if (rows.empty()) return;
  for (const auto& row : rows) {
    AppendMicroElectronHeaderJsonl(outdir, filename, row);
  }
}


void AppendDriftLineHeaderJsonl(const fs::path& outdir,
                                const std::string& filename,
                                const DriftLineHeaderRow& row) {
  std::ofstream os(outdir / filename, std::ios::app);
  os << std::setprecision(17);
  os << "{"
     << "\"record_type\":\"" << JsonEscape(row.recordType) << "\","
     << "\"schema_version\":\"" << JsonEscape(row.schemaVersion) << "\","
     << "\"mode\":\"" << JsonEscape(row.mode) << "\","
     << "\"event_idx\":" << row.eventIdx << ","
     << "\"seed_idx\":" << row.seedIdx << ","
     << "\"drift_line_idx\":" << row.driftLineIdx << ","
     << "\"is_electron\":" << (row.isElectron ? "true" : "false") << ","
     << "\"n_points\":" << row.nPoints
     << "}\n";
}

void AppendDriftLinePointJsonl(const fs::path& outdir,
                               const std::string& filename,
                               const std::vector<DriftLinePointRow>& rows) {
  if (rows.empty()) return;
  std::ofstream os(outdir / filename, std::ios::app);
  os << std::setprecision(17);
  for (const auto& r : rows) {
    os << "{"
       << "\"record_type\":\"" << JsonEscape(r.recordType) << "\","
       << "\"schema_version\":\"" << JsonEscape(r.schemaVersion) << "\","
       << "\"mode\":\"" << JsonEscape(r.mode) << "\","
       << "\"event_idx\":" << r.eventIdx << ","
       << "\"seed_idx\":" << r.seedIdx << ","
       << "\"drift_line_idx\":" << r.driftLineIdx << ","
       << "\"point_idx\":" << r.pointIdx << ","
       << "\"x_cm\":" << r.x << ","
       << "\"y_cm\":" << r.y << ","
       << "\"z_cm\":" << r.z << ",";
    if (r.hasTimeNs && std::isfinite(r.tNs)) {
      os << "\"t_ns\":" << r.tNs << ",";
    }
    os << "\"r_cm\":" << r.rCm << ","
       << "\"step_length_cm\":" << r.stepLengthCm << ","
       << "\"path_length_cm\":" << r.pathLengthCm << ","
       << "\"ex_V_per_cm\":" << r.exVPerCm << ","
       << "\"ey_V_per_cm\":" << r.eyVPerCm << ","
       << "\"ez_V_per_cm\":" << r.ezVPerCm << ","
       << "\"emag_V_per_cm\":" << r.emagVPerCm << ","
       << "\"potential_V\":" << r.potentialV << ","
       << "\"field_status\":" << r.fieldStatus << ","
       << "\"nearest_sense_wire_label\":\"" << JsonEscape(r.nearestSenseWireLabel) << "\","
       << "\"nearest_sense_wire_distance_cm\":" << r.nearestSenseWireDistanceCm << ","
       << "\"nearest_sense_wire_readout_label\":\""
       << JsonEscape(r.nearestSenseWireReadoutLabel) << "\","
       << "\"nearest_sense_wire_is_readout\":" << (r.nearestSenseWireIsReadout ? "true" : "false") << ","
       << "\"is_terminal_point\":" << (r.isTerminalPoint ? "true" : "false")
       << "}\n";
  }
}




void AppendAvalanchePathJsonl(const fs::path& outdir,
                              const std::string& filename,
                              const std::vector<AvalanchePathPointRow>& rows) {
  if (rows.empty()) return;
  std::ofstream os(outdir / filename, std::ios::app);
  os << std::setprecision(17);
  for (const auto& r : rows) {
    os << "{"
       << "\"record_type\":\"" << JsonEscape(r.recordType) << "\","
       << "\"schema_version\":\"" << JsonEscape(r.schemaVersion) << "\","
       << "\"mode\":\"" << JsonEscape(r.mode) << "\","
       << "\"event_idx\":" << r.eventIdx << ","
       << "\"seed_idx\":" << r.seedIdx << ","
       << "\"electron_idx\":" << r.electronIdx << ","
       << "\"point_idx\":" << r.pointIdx << ","
       << "\"status_code\":" << r.statusCode << ","
       << "\"status_label\":\"" << JsonEscape(r.statusLabel) << "\","
       << "\"step_length_cm\":" << r.stepLengthCm << ","
       << "\"path_length_cm\":" << r.pathLengthCm << ","
       << "\"r_cm\":" << r.rCm << ","
       << "\"x_cm\":" << r.x << ","
       << "\"y_cm\":" << r.y << ","
       << "\"z_cm\":" << r.z << ","
       << "\"t_ns\":" << r.t << ","
       << "\"energy_eV\":" << r.energyEv << ","
       << "\"kx\":" << r.kx << ","
       << "\"ky\":" << r.ky << ","
       << "\"kz\":" << r.kz << ","
       << "\"ex_V_per_cm\":" << r.exVPerCm << ","
       << "\"ey_V_per_cm\":" << r.eyVPerCm << ","
       << "\"ez_V_per_cm\":" << r.ezVPerCm << ","
       << "\"emag_V_per_cm\":" << r.emagVPerCm << ","
       << "\"potential_V\":" << r.potentialV << ","
       << "\"field_status\":" << r.fieldStatus << ","
       << "\"nearest_sense_wire_label\":\"" << JsonEscape(r.nearestSenseWireLabel) << "\","
       << "\"nearest_sense_wire_distance_cm\":" << r.nearestSenseWireDistanceCm << ","
       << "\"nearest_sense_wire_readout_label\":\""
       << JsonEscape(r.nearestSenseWireReadoutLabel) << "\","
       << "\"nearest_sense_wire_is_readout\":" << (r.nearestSenseWireIsReadout ? "true" : "false") << ","
       << "\"is_terminal_point\":" << (r.isTerminalPoint ? "true" : "false")
       << "}\n";
  }
}


bool IntersectCylinderRadially(const double x0,
                               const double y0,
                               const Direction3& u,
                               const double radius_cm,
                               double& s_enter,
                               double& s_exit) {
  const double a = u.x * u.x + u.y * u.y;
  const double b = 2.0 * (x0 * u.x + y0 * u.y);
  const double c = x0 * x0 + y0 * y0 - radius_cm * radius_cm;

  if (a <= 0.0) {
    if (c <= 0.0) {
      s_enter = -std::numeric_limits<double>::infinity();
      s_exit = std::numeric_limits<double>::infinity();
      return true;
    }
    return false;
  }

  const double disc = b * b - 4.0 * a * c;
  if (disc < 0.0) return false;

  const double sqrt_disc = std::sqrt(std::max(0.0, disc));
  const double inv = 0.5 / a;
  const double s1 = (-b - sqrt_disc) * inv;
  const double s2 = (-b + sqrt_disc) * inv;
  s_enter = std::min(s1, s2);
  s_exit = std::max(s1, s2);
  return true;
}

bool IntersectZSlab(const double z0,
                    const Direction3& u,
                    const double half_length_cm,
                    double& s_enter,
                    double& s_exit) {
  if (std::abs(u.z) <= 1.0e-18) {
    if (std::abs(z0) <= half_length_cm) {
      s_enter = -std::numeric_limits<double>::infinity();
      s_exit = std::numeric_limits<double>::infinity();
      return true;
    }
    return false;
  }

  const double s1 = (-half_length_cm - z0) / u.z;
  const double s2 = (half_length_cm - z0) / u.z;
  s_enter = std::min(s1, s2);
  s_exit = std::max(s1, s2);
  return true;
}

SafeTrackWindow ComputeSafeTrackWindow(const GeometryPreset& geometry,
                                       const Options& opt) {
  const Direction3 u = NormalizeDirection(opt);

  double s_cyl_min = 0.0;
  double s_cyl_max = 0.0;
  if (!IntersectCylinderRadially(opt.x0Cm, opt.y0Cm, u,
                                 geometry.outer_radius_cm, s_cyl_min, s_cyl_max)) {
    return SafeTrackWindow{};
  }

  double s_z_min = 0.0;
  double s_z_max = 0.0;
  if (!IntersectZSlab(opt.z0Cm, u, geometry.half_length_cm, s_z_min, s_z_max)) {
    return SafeTrackWindow{};
  }

  double s_min = std::max(s_cyl_min, s_z_min);
  double s_max = std::min(s_cyl_max, s_z_max);
  if (!(s_max > s_min)) return SafeTrackWindow{};

  const double requested_length_cm = std::max(0.0, opt.trackLengthCm);
  if (requested_length_cm > 0.0) {
    const double half_requested = 0.5 * requested_length_cm;
    const double mid = 0.5 * (s_min + s_max);
    s_min = std::max(s_min, mid - half_requested);
    s_max = std::min(s_max, mid + half_requested);
    if (!(s_max > s_min)) return SafeTrackWindow{};
  }

  SafeTrackWindow window;
  window.entryXcm = opt.x0Cm + s_min * u.x;
  window.entryYcm = opt.y0Cm + s_min * u.y;
  window.entryZcm = opt.z0Cm + s_min * u.z;
  window.exitXcm = opt.x0Cm + s_max * u.x;
  window.exitYcm = opt.y0Cm + s_max * u.y;
  window.exitZcm = opt.z0Cm + s_max * u.z;
  window.safeLengthCm = s_max - s_min;
  window.valid = true;
  return window;
}

void PrintHelp() {
  std::cout << R"(field_debug_visualizer

Preset-aware Garfield++ field/drift visualization helper aligned with the
multiwire visibility-scan geometry / voltage conventions.

Required:
  --gas-file PATH

Preset-driven usage:
  --geometry-name NAME
  --sense-voltage-V FLOAT
  [--field-voltage-V FLOAT]
  [--primary-readout-wire-label NAME]

Legacy fallback:
  --voltage-V FLOAT
  --wire-diameter-um FLOAT

Common options:
  --gas-name NAME
  --output-dir DIR
  --run-tag TAG
  --outer-radius-cm FLOAT
  --half-length-cm FLOAT
  --sensor-radius-cm FLOAT
  --view-radius-cm FLOAT
  --n-field-samples INT

Track / source options:
  --x0-cm FLOAT
  --y0-cm FLOAT
  --z0-cm FLOAT
  --dx FLOAT
  --dy FLOAT
  --dz FLOAT
  --track-length-cm FLOAT
  --events INT
  --max-plotted-electrons INT
  --no-drift-background

Field-line options:
  --n-field-line-seeds INT
  --field-line-max-steps INT
  --field-line-step-cm FLOAT

Radial diagnostic options:
  --n-radial-samples INT
  --radial-rmax-cm FLOAT
  --field-thresholds-kvcm CSV
  --no-radial-profiles

Threading:
  --mt
  --threads INT

Plot toggles:
  --no-cell
  --no-equipotentials
  --no-field-map
  --no-potential-map
  --no-field-lines
  --no-drift-lines
  --draw-avalanche-lines
  --max-plotted-avalanche-seeds INT

Single-electron avalanche debug:
  --single-electron-avalanche
  --seed-x-cm FLOAT
  --seed-y-cm FLOAT
  --seed-z-cm FLOAT
  --seed-t-ns FLOAT
  --seed-energy-eV FLOAT
  --seed-dx FLOAT
  --seed-dy FLOAT
  --seed-dz FLOAT

Seed catalog / replay:
  --seed-catalog-only
  --seed-catalog-filename NAME
  --seed-catalog-input PATH
  --seed-start-idx INT
  --seed-count INT

Export:
  --export-avalanche-endpoints
  --export-avalanche-collisions
  --export-avalanche-drift-lines
  --avalanche-endpoints-filename NAME
  --avalanche-collisions-filename NAME
  --avalanche-drift-lines-filename NAME
  --avalanche-drift-line-source micro|micro_physical|drift|both
      Source for avalanche_drift_lines.jsonl.
      micro:
        export AvalancheMicroscopic ViewDrift branch geometry.
        This reproduces the old static/cumulative avalanche-branch view,
        but ViewDrift is spatial-only and does not include physical t_ns.
      micro_physical:
        export AvalancheMicroscopic stored electron drift-line paths with t_ns.
        Use this for physical-time WebGL trail animation.
      drift:
        export pre-avalanche AvalancheMC drift-only lines.
      both:
        export drift-only lines first, then microscopic ViewDrift branch lines.
      Default: micro.
  --avalanche-export-micro-only

Misc:
  --list-geometries
  --list-wires
  --list-readout-wires
  --no-json-summary
  --interactive
  --verbose
  --help
)";
}

void PrintPresetList() {
  std::cout << "Available static geometry presets:\n";
  for (const auto& name : gcss::ListGeometryPresetNames()) {
    std::cout << "  " << name << "\n";
  }

  std::cout << "\nDynamic geometry pattern supported by presets.cc:\n"
            << "  idea_cells_<Nx>x<Ny>\n"
            << "  idea_cells_<Nx>x<Ny>_25um_carbon_sense\n"
            << "  idea_cells_<Nx>x<Ny>_7p7um_carbon_0p3um_nickel_sense\n";

  std::cout << "\nAvailable wire presets:\n";
  for (const auto& name : gcss::ListWirePresetNames()) {
    std::cout << "  " << name << "\n";
  }
}

std::vector<double> ParseThresholdListVPerCm(const std::string& csv) {
  std::vector<double> out;
  std::stringstream ss(csv);
  std::string item;
  while (std::getline(ss, item, ',')) {
    std::stringstream trimmer(item);
    std::string tok;
    trimmer >> tok;
    if (tok.empty()) continue;
    out.push_back(1.0e3 * std::stod(tok));
  }
  if (out.empty()) out = {2.0e4, 3.0e4, 4.0e4, 5.0e4};
  std::sort(out.begin(), out.end());
  return out;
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
  opt.listGeometries = HasFlag(args, "--list-geometries");
  opt.listWires = HasFlag(args, "--list-wires");
  opt.listReadoutWires = HasFlag(args, "--list-readout-wires");

  if (opt.listGeometries || opt.listWires) {
    PrintPresetList();
    std::exit(0);
  }

  opt.gasFile = GetValue(args, "--gas-file", "");
  if (opt.gasFile.empty()) Die("Missing required argument: --gas-file");

  opt.gasName = GetValue(args, "--gas-name", opt.gasName);
  opt.outputDir = GetValue(args, "--output-dir", opt.outputDir);
  opt.runTag = GetValue(args, "--run-tag", opt.runTag);

  opt.geometryName = GetValue(args, "--geometry-name", "");
  if (opt.geometryName.empty()) {
    opt.geometryName = GetValue(args, "--geometry", "");
  }

  opt.senseVoltageV = GetDouble(args, "--sense-voltage-V", opt.senseVoltageV);
  opt.fieldVoltageV = GetDouble(args, "--field-voltage-V", opt.fieldVoltageV);
  opt.primaryReadoutWireLabelOverride =
  GetValue(args, "--primary-readout-wire-label", "");

  opt.voltageV = GetDouble(args, "--voltage-V", opt.voltageV);
  opt.wireDiameterUm = GetDouble(args, "--wire-diameter-um", opt.wireDiameterUm);

  opt.outerRadiusCm = GetDouble(args, "--outer-radius-cm", opt.outerRadiusCm);
  opt.halfLengthCm = GetDouble(args, "--half-length-cm", opt.halfLengthCm);
  opt.sensorRadiusCm = GetDouble(args, "--sensor-radius-cm", opt.sensorRadiusCm);
  opt.viewRadiusCm = GetDouble(args, "--view-radius-cm", opt.viewRadiusCm);
  opt.nFieldSamples = GetInt(args, "--n-field-samples", opt.nFieldSamples);

  opt.x0Cm = GetDouble(args, "--x0-cm", opt.x0Cm);
  opt.y0Cm = GetDouble(args, "--y0-cm", opt.y0Cm);
  opt.z0Cm = GetDouble(args, "--z0-cm", opt.z0Cm);
  opt.dx = GetDouble(args, "--dx", opt.dx);
  opt.dy = GetDouble(args, "--dy", opt.dy);
  opt.dz = GetDouble(args, "--dz", opt.dz);
  opt.trackLengthCm = GetDouble(args, "--track-length-cm", opt.trackLengthCm);
  opt.maxPlottedElectrons = GetInt(args, "--max-plotted-electrons", opt.maxPlottedElectrons);

  opt.exportAvalancheEndpoints = HasFlag(args, "--export-avalanche-endpoints");
  opt.exportAvalancheCollisions = HasFlag(args, "--export-avalanche-collisions");
  opt.exportAvalancheDriftLines = HasFlag(args, "--export-avalanche-drift-lines");
  opt.avalancheEndpointsFilename =
      GetValue(args, "--avalanche-endpoints-filename", opt.avalancheEndpointsFilename);
  opt.avalancheCollisionsFilename =
      GetValue(args, "--avalanche-collisions-filename", opt.avalancheCollisionsFilename);
  opt.avalancheDriftLinesFilename =
      GetValue(args, "--avalanche-drift-lines-filename", opt.avalancheDriftLinesFilename);

  opt.avalancheDriftLineSource =
      GetValue(args, "--avalanche-drift-line-source", opt.avalancheDriftLineSource);
  if (opt.avalancheDriftLineSource != "micro" &&
      opt.avalancheDriftLineSource != "micro_physical" &&
      opt.avalancheDriftLineSource != "drift" &&
      opt.avalancheDriftLineSource != "both") {
    Die("--avalanche-drift-line-source must be one of: micro, micro_physical, drift, both");
  }

  opt.avalancheExportMicroOnly = HasFlag(args, "--avalanche-export-micro-only");

  opt.seedCatalogOnly = HasFlag(args, "--seed-catalog-only");
  opt.seedCatalogFilename =
      GetValue(args, "--seed-catalog-filename", opt.seedCatalogFilename);
  opt.seedCatalogInput =
      GetValue(args, "--seed-catalog-input", "");
  opt.seedStartIdx = GetInt(args, "--seed-start-idx", opt.seedStartIdx);
  opt.seedCount = GetInt(args, "--seed-count", opt.seedCount);



  opt.nEvents = GetInt(args, "--events", opt.nEvents);
  opt.enableMt = HasFlag(args, "--mt");
  opt.nThreads = GetInt(args, "--threads", opt.nThreads);

  opt.nFieldLineSeeds = GetInt(args, "--n-field-line-seeds", opt.nFieldLineSeeds);
  opt.fieldLineMaxSteps = GetInt(args, "--field-line-max-steps", opt.fieldLineMaxSteps);
  opt.fieldLineStepCm = GetDouble(args, "--field-line-step-cm", opt.fieldLineStepCm);

  opt.nRadialSamples = GetInt(args, "--n-radial-samples", opt.nRadialSamples);
  opt.radialRMaxCm = GetDouble(args, "--radial-rmax-cm", opt.radialRMaxCm);
  const std::string threshCsv = GetValue(args, "--field-thresholds-kvcm", "");
  if (!threshCsv.empty()) opt.fieldThresholdsVPerCm = ParseThresholdListVPerCm(threshCsv);

  opt.drawFieldBackgroundInDrift = !HasFlag(args, "--no-drift-background");
  opt.drawCell = !HasFlag(args, "--no-cell");
  opt.drawEquipotentials = !HasFlag(args, "--no-equipotentials");
  opt.drawFieldMap = !HasFlag(args, "--no-field-map");
  opt.drawPotentialMap = !HasFlag(args, "--no-potential-map");
  opt.drawFieldLines = !HasFlag(args, "--no-field-lines");
  opt.drawDriftLines = !HasFlag(args, "--no-drift-lines");
  opt.drawRadialProfiles = !HasFlag(args, "--no-radial-profiles");
  opt.writeJsonSummary = !HasFlag(args, "--no-json-summary");
  opt.batch = !HasFlag(args, "--interactive");
  opt.verbose = HasFlag(args, "--verbose");

  opt.drawAvalancheLines = HasFlag(args, "--draw-avalanche-lines");
  opt.maxPlottedAvalancheSeeds =
      GetInt(args, "--max-plotted-avalanche-seeds", opt.maxPlottedAvalancheSeeds);

  opt.singleElectronAvalanche = HasFlag(args, "--single-electron-avalanche");
  opt.seedXcm = GetDouble(args, "--seed-x-cm", opt.seedXcm);
  opt.seedYcm = GetDouble(args, "--seed-y-cm", opt.seedYcm);
  opt.seedZcm = GetDouble(args, "--seed-z-cm", opt.seedZcm);
  opt.seedTns = GetDouble(args, "--seed-t-ns", opt.seedTns);
  opt.seedEnergyEv = GetDouble(args, "--seed-energy-eV", opt.seedEnergyEv);
  opt.seedDx = GetDouble(args, "--seed-dx", opt.seedDx);
  opt.seedDy = GetDouble(args, "--seed-dy", opt.seedDy);
  opt.seedDz = GetDouble(args, "--seed-dz", opt.seedDz);

  if (opt.maxPlottedAvalancheSeeds < 1) {
    Die("--max-plotted-avalanche-seeds must be >= 1");
  }
  if (opt.seedEnergyEv <= 0.0) {
    Die("--seed-energy-eV must be > 0");
  }
  if (opt.singleElectronAvalanche) {
    (void)NormalizeSeedDirection(opt);
  }

  if (opt.seedStartIdx < 0) {
    Die("--seed-start-idx must be >= 0");
  }
  if (opt.seedCount == 0 || opt.seedCount < -1) {
    Die("--seed-count must be -1 or > 0");
  }
  if (opt.seedCatalogOnly && !opt.seedCatalogInput.empty()) {
    Die("--seed-catalog-only cannot be combined with --seed-catalog-input");
  }

  if (opt.nFieldSamples <= 1) Die("--n-field-samples must be > 1");
  if (opt.nThreads < 1) Die("--threads must be >= 1");
  if (opt.nEvents < 1) Die("--events must be >= 1");
  if (opt.nFieldLineSeeds < 4) Die("--n-field-line-seeds must be >= 4");
  if (opt.fieldLineMaxSteps < 10) Die("--field-line-max-steps must be >= 10");
  if (opt.fieldLineStepCm <= 0.0) Die("--field-line-step-cm must be > 0");
  if (opt.nRadialSamples < 10) Die("--n-radial-samples must be >= 10");
  if (opt.radialRMaxCm <= 0.0) Die("--radial-rmax-cm must be > 0");

  if (opt.geometryName.empty()) {
    opt.senseVoltageV = opt.voltageV;
    opt.fieldVoltageV = 0.0;
  } else if (!gcss::HasGeometryPreset(opt.geometryName)) {
    Die("Unknown geometry preset: " + opt.geometryName);
  }

  return opt;
}

void EnsureDir(const fs::path& dir) {
  std::error_code ec;
  fs::create_directories(dir, ec);
  if (ec) {
    Die("Failed to create output directory: " + dir.string() + " (" + ec.message() + ")");
  }
}

void ConfigureStyle() {
  gStyle->SetOptStat(0);
  gStyle->SetTitleBorderSize(0);
  gStyle->SetCanvasDefW(1200);
  gStyle->SetCanvasDefH(1000);
  gStyle->SetPadLeftMargin(0.12f);
  gStyle->SetPadRightMargin(0.14f);
  gStyle->SetPadBottomMargin(0.12f);
  gStyle->SetPadTopMargin(0.08f);
}

std::unique_ptr<Garfield::MediumMagboltz> MakeGas(const Options& opt) {
  auto gas = std::make_unique<Garfield::MediumMagboltz>();
  const bool ok = gas->LoadGasFile(opt.gasFile);
  if (!ok) {
    Die("Failed to load gas file: " + opt.gasFile);
  }
  gas->EnableDrift();
  return gas;
}

GeometryPreset BuildLegacySingleWireGeometry(const Options& opt) {
  GeometryPreset geometry;
  geometry.name = "legacy_single_wire_centered";
  geometry.short_label = "Legacy single centered sense wire";
  geometry.outer_radius_cm = opt.outerRadiusCm;
  geometry.half_length_cm = opt.halfLengthCm;
  geometry.sensor_radius_cm = opt.sensorRadiusCm;
  geometry.enable_explicit_drift_tube = true;
  geometry.enable_weighting_field = true;
  geometry.metadata["topology"] = "single_wire_legacy";
  geometry.wires = {
      WireInstance{
          "sense",
          "",
          "sense",
          0.0,
          0.0,
          opt.senseVoltageV,
          "sense",
          {},
      },
  };
  geometry.metadata["primary_readout_wire_label"] = "sense";
  geometry.metadata["readout_wire_labels"] = "sense";
  geometry.metadata["n_readout_wires"] = "1";
  geometry.metadata["readout_model"] = "single_sense_legacy";
  return geometry;
}

GeometryPreset ResolveGeometryFromOptions(const Options& opt) {
  if (opt.geometryName.empty()) {
    GeometryPreset geometry = BuildLegacySingleWireGeometry(opt);
    if (!opt.primaryReadoutWireLabelOverride.empty()) {
      if (opt.primaryReadoutWireLabelOverride != "sense") {
        Die("Legacy single-wire geometry only supports --primary-readout-wire-label sense");
      }
    }
    return geometry;
  }

  GeometryPreset geometry = gcss::GetGeometryPreset(opt.geometryName);
  geometry.outer_radius_cm = opt.outerRadiusCm > 0.0 ? opt.outerRadiusCm : geometry.outer_radius_cm;
  geometry.half_length_cm = opt.halfLengthCm > 0.0 ? opt.halfLengthCm : geometry.half_length_cm;
  geometry.sensor_radius_cm = opt.sensorRadiusCm > 0.0 ? opt.sensorRadiusCm : geometry.sensor_radius_cm;

  bool foundSense = false;
  for (auto& wire : geometry.wires) {
    if (wire.role == "sense") {
      wire.voltage_V = opt.senseVoltageV;
      foundSense = true;
    } else if (wire.role == "field") {
      wire.voltage_V = opt.fieldVoltageV;
    }
  }
  if (!foundSense) Die("Geometry '" + geometry.name + "' has no sense wire.");

  if (!opt.primaryReadoutWireLabelOverride.empty()) {
    if (!gcss::HasWireLabel(geometry, opt.primaryReadoutWireLabelOverride)) {
      Die("Requested --primary-readout-wire-label '" +
          opt.primaryReadoutWireLabelOverride +
          "' does not exist in geometry '" + geometry.name + "'.");
    }
    geometry.metadata["primary_readout_wire_label"] =
        opt.primaryReadoutWireLabelOverride;
  } else if (!gcss::HasPrimaryReadoutWireLabel(geometry)) {
    const auto senseWires = gcss::GetSenseWires(geometry);
    if (senseWires.empty()) {
      Die("Geometry '" + geometry.name + "' has no sense wires to assign as readout.");
    }
    geometry.metadata["primary_readout_wire_label"] = senseWires.front()->name;
  }

  if (geometry.metadata.find("readout_wire_labels") == geometry.metadata.end()) {
    const auto labels = gcss::GetReadoutWireLabels(geometry);
    std::ostringstream os;
    for (size_t i = 0; i < labels.size(); ++i) {
      if (i > 0) os << ",";
      os << labels[i];
    }
    geometry.metadata["readout_wire_labels"] = os.str();
  }

  return geometry;
}

double LegacyWireRadiusCm(const Options& opt) {
  return 0.5 * opt.wireDiameterUm * 1.e-4;
}

double WireRadiusCm(const WireInstance& wire, const Options& opt) {
  if (!wire.preset_name.empty() && gcss::HasWirePreset(wire.preset_name)) {
    return gcss::ComputeWireOuterRadiusCm(gcss::GetWirePreset(wire.preset_name));
  }
  return LegacyWireRadiusCm(opt);
}

bool IsInsideAnyWire(const GeometryPreset& geometry,
                     const Options& opt,
                     const double x_cm,
                     const double y_cm,
                     const double padding = 1.0) {
  for (const auto& wire : geometry.wires) {
    const double dx = x_cm - wire.x_cm;
    const double dy = y_cm - wire.y_cm;
    const double r = std::sqrt(dx * dx + dy * dy);
    if (r <= padding * WireRadiusCm(wire, opt)) return true;
  }
  return false;
}

void ConfigureField(const Options& opt,
                    const GeometryPreset& geometry,
                    Garfield::MediumMagboltz* gas,
                    Garfield::ComponentAnalyticField& field) {
  field.SetMedium(gas);

  for (const auto& wire : geometry.wires) {
    const double radius_cm = WireRadiusCm(wire, opt);
    const double diameter_cm = 2.0 * radius_cm;

    // Use unique per-wire labels for all explicit wires. This is essential for
    // independent multisense readout/electrode handling.
    const std::string electrodeLabel =
        !wire.readout_label.empty() ? wire.readout_label :
        (!wire.name.empty() ? wire.name :
         (!wire.role.empty() ? wire.role : "wire"));

    field.AddWire(wire.x_cm, wire.y_cm, diameter_cm, wire.voltage_V, electrodeLabel);
  }

  field.AddTube(geometry.outer_radius_cm, 0.0, 0, "tube");

  for (const auto& readoutLabel : ResolveReadoutWireLabels(geometry)) {
    field.AddReadout(readoutLabel);
  }
}

const WireInstance* FindPrimarySenseWire(const GeometryPreset& geometry,
  const Options& opt) {
return FindPrimaryReadoutWire(geometry, opt);
}

std::vector<const WireInstance*> FindAllSenseWires(const GeometryPreset& geometry) {
return gcss::GetSenseWires(geometry);
}

std::string DescribeWire(const WireInstance& wire, const Options& opt) {
  std::ostringstream ss;
  ss << "name=" << wire.name
     << " role=" << wire.role
     << " preset=" << wire.preset_name
     << " x_cm=" << wire.x_cm
     << " y_cm=" << wire.y_cm
     << " V=" << wire.voltage_V
     << " outer_radius_cm=" << WireRadiusCm(wire, opt);
  return ss.str();
}

double FieldMagnitudeAtPoint(Garfield::ComponentAnalyticField& field,
                             const double x_cm,
                             const double y_cm,
                             double* potential_V = nullptr,
                             int* status_out = nullptr) {
  double ex = 0.0, ey = 0.0, ez = 0.0, v = 0.0;
  int status = 0;
  Garfield::Medium* medium = nullptr;
  field.ElectricField(x_cm, y_cm, 0.0, ex, ey, ez, v, medium, status);
  if (potential_V) *potential_V = v;
  if (status_out) *status_out = status;
  return std::sqrt(ex * ex + ey * ey + ez * ez);
}

std::vector<Direction2> BuildDiagnosticDirections(const Options& opt,
                                                  const GeometryPreset& geometry) {
  std::vector<Direction2> dirs;
  const WireInstance* sense = FindPrimarySenseWire(geometry, opt);
  if (sense == nullptr) return dirs;

  dirs.push_back(Direction2{1.0, 0.0, "+x"});
  dirs.push_back(Direction2{0.0, 1.0, "+y"});
  dirs.push_back(NormalizeDirection2(1.0, 2.0, "diag_1_2"));
  dirs.push_back(NormalizeDirection2(2.0, 1.0, "diag_2_1"));
  dirs.push_back(NormalizeDirection2(-1.0, 2.0, "diag_m1_2"));
  dirs.push_back(NormalizeDirection2(1.0, -2.0, "diag_1_m2"));

  const double vx_track = opt.x0Cm - sense->x_cm;
  const double vy_track = opt.y0Cm - sense->y_cm;
  dirs.push_back(NormalizeDirection2(vx_track, vy_track, "toward_track"));

  const WireInstance* nearest_field = nullptr;
  double best_r2 = std::numeric_limits<double>::infinity();
  for (const auto& wire : geometry.wires) {
    if (wire.role != "field") continue;
    const double dx = wire.x_cm - sense->x_cm;
    const double dy = wire.y_cm - sense->y_cm;
    const double r2 = dx * dx + dy * dy;
    if (r2 < best_r2) {
      best_r2 = r2;
      nearest_field = &wire;
    }
  }
  if (nearest_field != nullptr) {
    dirs.push_back(NormalizeDirection2(nearest_field->x_cm - sense->x_cm,
                                       nearest_field->y_cm - sense->y_cm,
                                       "toward_nearest_field"));
    dirs.push_back(NormalizeDirection2(-(nearest_field->x_cm - sense->x_cm),
                                       -(nearest_field->y_cm - sense->y_cm),
                                       "away_from_nearest_field"));
  }

  std::vector<Direction2> unique;
  for (const auto& d : dirs) {
    bool duplicate = false;
    for (const auto& u : unique) {
      const double dot = d.x * u.x + d.y * u.y;
      if (std::abs(dot - 1.0) < 1.0e-6 || d.label == u.label) {
        duplicate = true;
        break;
      }
    }
    if (!duplicate) unique.push_back(d);
  }

  if (opt.verbose) {
    std::cout << "[radial-debug] diagnostic directions for geometry=" << geometry.name << "\n";
    for (const auto& d : unique) {
      const double norm = std::sqrt(d.x * d.x + d.y * d.y);
      std::cout << "  label=" << d.label
                << " ux=" << d.x
                << " uy=" << d.y
                << " norm=" << norm
                << "\n";
    }
  }
  return unique;
}

std::vector<RadialProfile> BuildRadialProfiles(const Options& opt,
                                               const GeometryPreset& geometry,
                                               Garfield::ComponentAnalyticField& field) {
  std::vector<RadialProfile> profiles;
  const WireInstance* sense = FindPrimarySenseWire(geometry, opt);
  if (sense == nullptr) return profiles;
  const double sense_r_cm = WireRadiusCm(*sense, opt);
  const double r_min = 1.05 * sense_r_cm;
  const double r_max = std::min(opt.radialRMaxCm, 0.98 * opt.viewRadiusCm);
  if (r_max <= r_min) return profiles;
  const auto dirs = BuildDiagnosticDirections(opt, geometry);

  for (const auto& dir : dirs) {
    RadialProfile prof;
    prof.label = dir.label;
    prof.radius_cm.reserve(static_cast<size_t>(opt.nRadialSamples));
    prof.field_V_per_cm.reserve(static_cast<size_t>(opt.nRadialSamples));
    prof.potential_V.reserve(static_cast<size_t>(opt.nRadialSamples));
    if (opt.verbose) {
      const double test_r1 = std::min(r_max, std::max(r_min, 0.01));
      const double test_r2 = std::min(r_max, std::max(r_min, 0.05));
      std::cout << "[radial-debug] direction=" << dir.label
                << " sample1: r=" << test_r1
                << " x=" << (sense->x_cm + test_r1 * dir.x)
                << " y=" << (sense->y_cm + test_r1 * dir.y)
                << " sample2: r=" << test_r2
                << " x=" << (sense->x_cm + test_r2 * dir.x)
                << " y=" << (sense->y_cm + test_r2 * dir.y)
                << "\n";
    }
    for (int i = 0; i < opt.nRadialSamples; ++i) {
      const double t = (opt.nRadialSamples == 1)
                           ? 0.0
                           : static_cast<double>(i) / static_cast<double>(opt.nRadialSamples - 1);
      const double r = r_min + t * (r_max - r_min);
      const double x = sense->x_cm + r * dir.x;
      const double y = sense->y_cm + r * dir.y;
      double v = 0.0;
      const double emag = FieldMagnitudeAtPoint(field, x, y, &v);
      prof.radius_cm.push_back(r);
      prof.field_V_per_cm.push_back(emag);
      prof.potential_V.push_back(v);
    }
    profiles.push_back(std::move(prof));
  }
  return profiles;
}

double ThresholdRadiusFromProfile(const RadialProfile& prof, const double threshold_V_per_cm) {
  double out = 0.0;
  for (size_t i = 0; i < prof.radius_cm.size(); ++i) {
    if (prof.field_V_per_cm[i] >= threshold_V_per_cm) {
      out = prof.radius_cm[i];
    }
  }
  return out;
}

void WriteRadialProfilesCsv(const fs::path& outdir,
                            const std::vector<RadialProfile>& profiles) {
  std::ofstream os(outdir / "radial_field_profiles.csv");
  os << "direction,radius_cm,field_V_per_cm,potential_V\n";
  os << std::setprecision(17);
  for (const auto& prof : profiles) {
    for (size_t i = 0; i < prof.radius_cm.size(); ++i) {
      os << prof.label << ','
         << prof.radius_cm[i] << ','
         << prof.field_V_per_cm[i] << ','
         << prof.potential_V[i] << '\n';
    }
  }
}

void WriteThresholdSummaryCsv(const fs::path& outdir,
                              const std::vector<RadialProfile>& profiles,
                              const std::vector<double>& thresholds_V_per_cm) {
  std::ofstream os(outdir / "field_threshold_radii.csv");
  os << "direction,threshold_kV_per_cm,radius_cm\n";
  os << std::setprecision(17);
  for (const auto& prof : profiles) {
    for (const auto thr : thresholds_V_per_cm) {
      os << prof.label << ','
         << (thr * 1.0e-3) << ','
         << ThresholdRadiusFromProfile(prof, thr) << '\n';
    }
  }
}

void PrintFieldSummary(const Options& opt,
                       const GeometryPreset& geometry,
                       Garfield::ComponentAnalyticField& field,
                       const SafeTrackWindow& safe_window,
                       const std::vector<RadialProfile>& profiles) {
  double ex = 0.0, ey = 0.0, ez = 0.0, v = 0.0;
  int status = 0;
  Garfield::Medium* medium = nullptr;

  const WireInstance* sense = FindPrimarySenseWire(geometry, opt);
  if (sense == nullptr) Die("No sense wire available for field summary.");

  const double rProbe = std::max(0.001, 1.05 * WireRadiusCm(*sense, opt));
  const double xProbe = sense->x_cm + rProbe;
  const double yProbe = sense->y_cm;

  field.ElectricField(xProbe, yProbe, 0.0, ex, ey, ez, v, medium, status);
  const double emag = std::sqrt(ex * ex + ey * ey + ez * ez);

  std::cout << "Field summary\n"
            << "  geometry       : " << geometry.name << "\n"
            << "  gas            : " << opt.gasName << "\n"
            << "  gas file       : " << opt.gasFile << "\n"
            << "  sense V        : " << opt.senseVoltageV << "\n"
            << "  field V        : " << opt.fieldVoltageV << "\n"
            << "  n wires        : " << geometry.wires.size() << "\n"
            << "  probe (x,y)    : (" << xProbe << ", " << yProbe << ") cm\n"
            << "  |E| @ probe    : " << emag << " V/cm\n"
            << "  potential      : " << v << " V\n"
            << "  status         : " << status << "\n"
            << "  safe track ok  : " << (safe_window.valid ? "true" : "false") << "\n";
  if (safe_window.valid) {
    std::cout << "  safe entry     : (" << safe_window.entryXcm << ", "
              << safe_window.entryYcm << ", " << safe_window.entryZcm << ") cm\n"
              << "  safe exit      : (" << safe_window.exitXcm << ", "
              << safe_window.exitYcm << ", " << safe_window.exitZcm << ") cm\n"
              << "  safe length    : " << safe_window.safeLengthCm << " cm\n";
  }
  for (const auto& wire : geometry.wires) {
    std::cout << "  wire           : " << DescribeWire(wire, opt) << "\n";
  }
  for (const auto& prof : profiles) {
    if (prof.radius_cm.empty()) continue;
    std::cout << "  radial profile : " << prof.label
              << " E(rmin)=" << prof.field_V_per_cm.front()
              << " V/cm, E(rmax)=" << prof.field_V_per_cm.back()
              << " V/cm\n";
    for (const auto thr : opt.fieldThresholdsVPerCm) {
      std::cout << "    threshold    : " << prof.label
                << " E>" << (thr * 1.0e-3) << " kV/cm out to r="
                << ThresholdRadiusFromProfile(prof, thr) << " cm\n";
    }
  }
#ifdef _OPENMP
  std::cout << "  openmp         : enabled\n";
  std::cout << "  n_threads      : " << (opt.enableMt ? opt.nThreads : 1) << "\n";
#else
  std::cout << "  openmp         : disabled at build time\n";
#endif
  std::cout << "  n_events       : " << opt.nEvents << "\n";
}

void SaveCanvas(TCanvas& canvas, const fs::path& out, const std::string& stem) {
  canvas.SaveAs((out / (stem + ".png")).string().c_str());
  canvas.SaveAs((out / (stem + ".pdf")).string().c_str());
}

void DrawRequestedTrack2D(const Options& opt) {
  const Direction3 u = NormalizeDirection(opt);
  const double halfL = 0.5 * opt.trackLengthCm;

  const double x1 = opt.x0Cm - halfL * u.x;
  const double y1 = opt.y0Cm - halfL * u.y;
  const double x2 = opt.x0Cm + halfL * u.x;
  const double y2 = opt.y0Cm + halfL * u.y;

  TLine line(x1, y1, x2, y2);
  line.SetLineColor(kMagenta + 1);
  line.SetLineWidth(3);
  line.Draw("SAME");
}

void DrawSafeTrackWindow2D(const SafeTrackWindow& safe_window) {
  if (!safe_window.valid) return;
  TLine line(safe_window.entryXcm, safe_window.entryYcm,
             safe_window.exitXcm, safe_window.exitYcm);
  line.SetLineColor(kGreen + 2);
  line.SetLineStyle(2);
  line.SetLineWidth(3);
  line.Draw("SAME");
}

void MakeCellPlot(const Options& opt,
                  Garfield::ComponentAnalyticField& field,
                  const SafeTrackWindow& safe_window,
                  const fs::path& outdir) {
  TCanvas canvas("cell_canvas", "Geometry", 1100, 1000);
  Garfield::ViewCell cellView;
  cellView.SetComponent(&field);
  cellView.SetArea(-opt.viewRadiusCm, -opt.viewRadiusCm, opt.viewRadiusCm, opt.viewRadiusCm);
  cellView.SetCanvas(&canvas);
  cellView.Plot2d();
  DrawRequestedTrack2D(opt);
  DrawSafeTrackWindow2D(safe_window);
  SaveCanvas(canvas, outdir, "cell_geometry");
}

void MakeEquipotentialPlot(const Options& opt,
                           Garfield::ComponentAnalyticField& field,
                           const SafeTrackWindow& safe_window,
                           const fs::path& outdir) {
  TCanvas canvas("equip_canvas", "Equipotentials", 1100, 1000);
  Garfield::ViewField fieldView;
  fieldView.SetComponent(&field);
  fieldView.SetArea(-opt.viewRadiusCm, -opt.viewRadiusCm, opt.viewRadiusCm, opt.viewRadiusCm);
  fieldView.SetCanvas(&canvas);
  fieldView.PlotContour("v");
  DrawRequestedTrack2D(opt);
  DrawSafeTrackWindow2D(safe_window);
  SaveCanvas(canvas, outdir, "equipotential_contours");
}

void MakeScalarMapPlot(const Options& opt,
                       const GeometryPreset& geometry,
                       Garfield::ComponentAnalyticField& field,
                       const SafeTrackWindow& safe_window,
                       const fs::path& outdir,
                       const std::string& hist_name,
                       const std::string& title,
                       const std::string& stem,
                       const bool use_log_emag) {
  TCanvas canvas((stem + "_canvas").c_str(), title.c_str(), 1100, 1000);
  const int n = opt.nFieldSamples;
  auto hist = std::make_unique<TH2D>(
      hist_name.c_str(),
      title.c_str(),
      n, -opt.viewRadiusCm, opt.viewRadiusCm,
      n, -opt.viewRadiusCm, opt.viewRadiusCm);

  std::vector<double> contents(static_cast<size_t>(n * n), 0.0);

#ifdef _OPENMP
  if (opt.enableMt) omp_set_num_threads(opt.nThreads);
#pragma omp parallel for collapse(2) schedule(dynamic) if(opt.enableMt)
#endif
  for (int ix = 1; ix <= n; ++ix) {
    for (int iy = 1; iy <= n; ++iy) {
      const double x = hist->GetXaxis()->GetBinCenter(ix);
      const double y = hist->GetYaxis()->GetBinCenter(iy);
      double value = 0.0;
      if (!IsInsideAnyWire(geometry, opt, x, y, 1.15)) {
        double ex = 0.0, ey = 0.0, ez = 0.0, v = 0.0;
        int status = 0;
        Garfield::Medium* medium = nullptr;
        field.ElectricField(x, y, 0.0, ex, ey, ez, v, medium, status);
        if (use_log_emag) {
          const double emag = std::sqrt(ex * ex + ey * ey + ez * ez);
          value = std::log10(std::max(1.0, emag));
        } else {
          value = v;
        }
      }
      contents[static_cast<size_t>((ix - 1) * n + (iy - 1))] = value;
    }
  }

  for (int ix = 1; ix <= n; ++ix) {
    for (int iy = 1; iy <= n; ++iy) {
      hist->SetBinContent(ix, iy, contents[static_cast<size_t>((ix - 1) * n + (iy - 1))]);
    }
  }

  hist->GetXaxis()->SetTitle("x [cm]");
  hist->GetYaxis()->SetTitle("y [cm]");
  if (use_log_emag) hist->SetMinimum(1.0);
  hist->Draw("COLZ");
  DrawRequestedTrack2D(opt);
  DrawSafeTrackWindow2D(safe_window);
  SaveCanvas(canvas, outdir, stem);
}

void TraceFieldLine(const GeometryPreset& geometry,
                    const Options& opt,
                    Garfield::ComponentAnalyticField& field,
                    const double x_seed,
                    const double y_seed,
                    const int direction,
                    std::vector<double>* xs,
                    std::vector<double>* ys) {
  xs->clear();
  ys->clear();

  double x = x_seed;
  double y = y_seed;
  xs->push_back(x);
  ys->push_back(y);

  for (int step = 0; step < opt.fieldLineMaxSteps; ++step) {
    if (std::abs(x) > opt.viewRadiusCm || std::abs(y) > opt.viewRadiusCm) break;
    if (IsInsideAnyWire(geometry, opt, x, y, 1.03)) break;

    double ex = 0.0, ey = 0.0, ez = 0.0, v = 0.0;
    int status = 0;
    Garfield::Medium* medium = nullptr;
    field.ElectricField(x, y, 0.0, ex, ey, ez, v, medium, status);
    const double emag = std::sqrt(ex * ex + ey * ey + ez * ez);
    if (emag <= 0.0) break;

    x += direction * opt.fieldLineStepCm * ex / emag;
    y += direction * opt.fieldLineStepCm * ey / emag;

    xs->push_back(x);
    ys->push_back(y);
  }
}

void MakeFieldLinesPlot(const Options& opt,
                        const GeometryPreset& geometry,
                        Garfield::ComponentAnalyticField& field,
                        const SafeTrackWindow& safe_window,
                        const fs::path& outdir) {
  TCanvas canvas("field_lines_canvas", "Field lines", 1100, 1000);
  auto frame = std::make_unique<TH2D>(
      "field_lines_frame",
      "Electric field lines;x [cm];y [cm]",
      2, -opt.viewRadiusCm, opt.viewRadiusCm,
      2, -opt.viewRadiusCm, opt.viewRadiusCm);
  frame->SetMinimum(0.0);
  frame->SetMaximum(1.0);
  frame->Draw();

  std::vector<double> xs;
  std::vector<double> ys;
  int n_drawn = 0;

  const WireInstance* sense = FindPrimarySenseWire(geometry, opt);
  const auto readoutLabels = ResolveReadoutWireLabels(geometry);
  const double sense_r = (sense != nullptr) ? WireRadiusCm(*sense, opt) : 0.001;

  for (const double seed_ring : {0.95 * opt.viewRadiusCm, 1.25 * sense_r}) {
    for (int i = 0; i < opt.nFieldLineSeeds; ++i) {
      const double t = (2.0 * M_PI * static_cast<double>(i)) /
                       static_cast<double>(opt.nFieldLineSeeds);
      const double x_seed = seed_ring * std::cos(t);
      const double y_seed = seed_ring * std::sin(t);

      for (const int direction : {+1, -1}) {
        TraceFieldLine(geometry, opt, field, x_seed, y_seed, direction, &xs, &ys);
        if (xs.size() < 3) continue;
        TPolyLine line(static_cast<int>(xs.size()), xs.data(), ys.data());
        line.SetLineColor(seed_ring > 0.5 * opt.viewRadiusCm ? (kBlue + 2) : (kOrange + 7));
        line.SetLineWidth(1);
        line.Draw("SAME");
        ++n_drawn;
      }
    }
  }

  for (const auto& wire : geometry.wires) {
    const double radius = WireRadiusCm(wire, opt);
    const int nseg = 100;
    std::vector<double> wx(nseg + 1);
    std::vector<double> wy(nseg + 1);
    for (int i = 0; i <= nseg; ++i) {
      const double t = (2.0 * M_PI * static_cast<double>(i)) / static_cast<double>(nseg);
      wx[i] = wire.x_cm + radius * std::cos(t);
      wy[i] = wire.y_cm + radius * std::sin(t);
    }
    TPolyLine circle(nseg + 1, wx.data(), wy.data());
    circle.SetLineColor((wire.role == "sense") ? kRed + 1 : kBlack);
    circle.SetLineWidth(2);
    circle.Draw("SAME");
  }

  DrawRequestedTrack2D(opt);
  DrawSafeTrackWindow2D(safe_window);

  if (n_drawn == 0) {
    std::cerr << "[field-debug] warning: no field lines were drawn; inspect seeding / step size.\n";
  }
  SaveCanvas(canvas, outdir, "field_lines");
}

void MakeRadialFieldPlot(const Options&,
                         const std::vector<RadialProfile>& profiles,
                         const std::vector<double>& thresholds_V_per_cm,
                         const fs::path& outdir) {
  if (profiles.empty()) return;

  const double xmax = profiles.front().radius_cm.empty() ? 1.0 : profiles.front().radius_cm.back();

  std::array<int, 8> colors{{kBlue + 1, kRed + 1, kGreen + 2, kMagenta + 1,
                             kOrange + 7, kCyan + 2, kViolet + 1, kGray + 2}};

  {
    TCanvas canvas("radial_field_canvas_raw", "Radial field profiles (raw)", 1400, 1000);
    canvas.SetLogy();

    TMultiGraph mg;
    TLegend leg(0.58, 0.52, 0.90, 0.88);
    leg.SetTextSize(0.022);
    leg.SetBorderSize(0);
    leg.SetFillStyle(0);

    std::vector<std::unique_ptr<TGraph>> graphs;
    graphs.reserve(profiles.size());

    double ymax = 1.0e3;
    for (size_t ip = 0; ip < profiles.size(); ++ip) {
      const auto& prof = profiles[ip];
      auto gr = std::make_unique<TGraph>(static_cast<int>(prof.radius_cm.size()));
      for (size_t i = 0; i < prof.radius_cm.size(); ++i) {
        const double y = std::max(1.0, prof.field_V_per_cm[i]);
        gr->SetPoint(static_cast<int>(i), prof.radius_cm[i], y);
        ymax = std::max(ymax, y);
      }
      gr->SetLineColor(colors[ip % colors.size()]);
      gr->SetLineWidth(3);
      gr->SetLineStyle(1 + static_cast<int>(ip / colors.size()));
      leg.AddEntry(gr.get(), prof.label.c_str(), "l");
      mg.Add(gr.get(), "L");
      graphs.push_back(std::move(gr));
    }

    mg.SetTitle("Field magnitude vs radius from sense center;r [cm];|E| [V/cm]");
    mg.Draw("A");
    mg.GetXaxis()->SetLimits(0.0, xmax);
    mg.SetMinimum(1.0e3);
    mg.SetMaximum(std::max(1.0e5, 1.3 * ymax));

    for (const auto thr : thresholds_V_per_cm) {
      TLine line(0.0, thr, xmax, thr);
      line.SetLineStyle(2);
      line.SetLineColor(kGray + 2);
      line.Draw("SAME");
    }

    leg.Draw();
    SaveCanvas(canvas, outdir, "radial_field_profiles_raw");
  }

  {
    TCanvas canvas("radial_field_canvas_comp", "Radial field profiles (compensated)", 1400, 1000);

    TMultiGraph mg;
    TLegend leg(0.58, 0.52, 0.90, 0.88);
    leg.SetTextSize(0.022);
    leg.SetBorderSize(0);
    leg.SetFillStyle(0);

    std::vector<std::unique_ptr<TGraph>> graphs;
    graphs.reserve(profiles.size());

    double ymin = 1.0e99;
    double ymax = -1.0e99;

    for (size_t ip = 0; ip < profiles.size(); ++ip) {
      const auto& prof = profiles[ip];
      auto gr = std::make_unique<TGraph>(static_cast<int>(prof.radius_cm.size()));
      for (size_t i = 0; i < prof.radius_cm.size(); ++i) {
        const double r = prof.radius_cm[i];
        const double y = r * prof.field_V_per_cm[i];
        gr->SetPoint(static_cast<int>(i), r, y);
        ymin = std::min(ymin, y);
        ymax = std::max(ymax, y);
      }
      gr->SetLineColor(colors[ip % colors.size()]);
      gr->SetLineWidth(3);
      gr->SetLineStyle(1 + static_cast<int>(ip / colors.size()));
      leg.AddEntry(gr.get(), prof.label.c_str(), "l");
      mg.Add(gr.get(), "L");
      graphs.push_back(std::move(gr));
    }

    if (!std::isfinite(ymin) || !std::isfinite(ymax) || ymin >= ymax) {
      ymin = 0.0;
      ymax = 1.0;
    }

    const double pad = 0.08 * (ymax - ymin);
    mg.SetTitle("Compensated field vs radius;r [cm];r #times |E| [V]");
    mg.Draw("A");
    mg.GetXaxis()->SetLimits(0.0, xmax);
    mg.SetMinimum(ymin - pad);
    mg.SetMaximum(ymax + pad);

    leg.Draw();
    SaveCanvas(canvas, outdir, "radial_field_profiles_compensated");
  }

  {
    const size_t npts = profiles.front().radius_cm.size();
    if (npts > 1) {
      TCanvas canvas("radial_field_spread_canvas", "Directional spread", 1400, 1000);

      auto grSpread = std::make_unique<TGraph>(static_cast<int>(npts));
      auto grMean   = std::make_unique<TGraph>(static_cast<int>(npts));

      double ymaxSpread = 0.0;

      for (size_t i = 0; i < npts; ++i) {
        const double r = profiles.front().radius_cm[i];

        double emin =  1.0e99;
        double emax = -1.0e99;
        double esum =  0.0;
        int nvalid = 0;

        for (const auto& prof : profiles) {
          if (i >= prof.field_V_per_cm.size()) continue;
          const double e = prof.field_V_per_cm[i];
          emin = std::min(emin, e);
          emax = std::max(emax, e);
          esum += e;
          ++nvalid;
        }

        double mean = 0.0;
        double fracSpread = 0.0;
        if (nvalid > 0) {
          mean = esum / static_cast<double>(nvalid);
          if (mean > 0.0) fracSpread = (emax - emin) / mean;
        }

        grSpread->SetPoint(static_cast<int>(i), r, fracSpread);
        grMean->SetPoint(static_cast<int>(i), r, mean);
        ymaxSpread = std::max(ymaxSpread, fracSpread);
      }

      grSpread->SetLineColor(kBlue + 1);
      grSpread->SetLineWidth(3);
      grSpread->SetTitle("Directional field spread vs radius;r [cm];(E_{max}-E_{min}) / E_{mean}");
      grSpread->Draw("AL");
      grSpread->GetXaxis()->SetLimits(0.0, xmax);
      grSpread->SetMinimum(0.0);
      grSpread->SetMaximum(std::max(1.0e-4, 1.15 * ymaxSpread));

      SaveCanvas(canvas, outdir, "radial_field_directional_spread");
    }
  }
}





void MakeThresholdRadiusPlot(const Options&,
                             const std::vector<RadialProfile>& profiles,
                             const std::vector<double>& thresholds_V_per_cm,
                             const fs::path& outdir) {
  TCanvas canvas("threshold_radius_canvas", "Threshold radii", 1200, 1000);
  const int nx = static_cast<int>(thresholds_V_per_cm.size());
  const int ny = static_cast<int>(profiles.size());
  auto hist = std::make_unique<TH2D>(
      "threshold_radius_map",
      "Outer radius with |E| above threshold;Threshold [kV/cm];Direction",
      nx, 0.0, static_cast<double>(nx),
      ny, 0.0, static_cast<double>(ny));

  for (int ix = 1; ix <= nx; ++ix) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(0) << thresholds_V_per_cm[static_cast<size_t>(ix - 1)] * 1.0e-3;
    hist->GetXaxis()->SetBinLabel(ix, ss.str().c_str());
  }
  for (int iy = 1; iy <= ny; ++iy) {
    hist->GetYaxis()->SetBinLabel(iy, profiles[static_cast<size_t>(iy - 1)].label.c_str());
  }

  for (size_t iy = 0; iy < profiles.size(); ++iy) {
    for (size_t ix = 0; ix < thresholds_V_per_cm.size(); ++ix) {
      hist->SetBinContent(static_cast<int>(ix + 1), static_cast<int>(iy + 1),
                          ThresholdRadiusFromProfile(profiles[iy], thresholds_V_per_cm[ix]));
    }
  }

  hist->Draw("COLZ TEXT");
  SaveCanvas(canvas, outdir, "threshold_radius_map");
}

void AppendMicroExportsFromAvalanche(const Garfield::AvalancheMicroscopic& aval,
                                     const GeometryPreset& geometry,
                                     Garfield::ComponentAnalyticField& field,
                                     const size_t startElectronIdx,
                                     const int eventIdx,
                                     const int seedIdx,
                                     const std::string& trackKind,
                                     const fs::path& outdir,
                                     const std::string& jsonlFilename,
                                     std::vector<ElectronEndpointRow>* endpointRows,
                                     std::vector<AvalanchePathPointRow>* pathRows) {
  const auto& electrons = aval.GetElectrons();
  const size_t begin = std::min(startElectronIdx, electrons.size());

  const auto readoutLabels = ResolveReadoutWireLabels(geometry);
  std::set<std::string> readoutSet(readoutLabels.begin(), readoutLabels.end());

  const WireInstance* primaryReadout =
      gcss::FindWireByLabel(geometry, gcss::GetPrimaryReadoutWireLabelOrThrow(geometry));
  const double senseX = primaryReadout ? primaryReadout->x_cm : 0.0;
  const double senseY = primaryReadout ? primaryReadout->y_cm : 0.0;

  for (size_t ie = begin; ie < electrons.size(); ++ie) {
    const auto& electron = electrons[ie];
    if (electron.path.empty()) continue;

    const auto& p0 = electron.path.front();
    const auto& p1 = electron.path.back();
    const std::string statusLabel = DecodeAvalancheStatus(electron.status);

    if (endpointRows != nullptr) {
      ElectronEndpointRow row;
      row.mode = "micro";
      row.eventIdx = eventIdx;
      row.seedIdx = seedIdx;
      row.trackKind = trackKind;
      row.x0 = p0.x;
      row.y0 = p0.y;
      row.z0 = p0.z;
      row.t0 = p0.t;
      row.x1 = p1.x;
      row.y1 = p1.y;
      row.z1 = p1.z;
      row.t1 = p1.t;
      row.status = electron.status;
      endpointRows->push_back(row);
    }

    {
      double totalPathLengthCm = 0.0;
      for (size_t ip = 1; ip < electron.path.size(); ++ip) {
        const auto& prev = electron.path[ip - 1];
        const auto& cur = electron.path[ip];
        const double dx = cur.x - prev.x;
        const double dy = cur.y - prev.y;
        const double dz = cur.z - prev.z;
        totalPathLengthCm += std::sqrt(dx * dx + dy * dy + dz * dz);
      }

      MicroElectronHeaderRow erow;
      erow.mode = "micro";
      erow.eventIdx = eventIdx;
      erow.seedIdx = seedIdx;
      erow.electronIdx = static_cast<int>(ie);
      erow.nPoints = static_cast<int>(electron.path.size());
      erow.statusCode = electron.status;
      erow.statusLabel = statusLabel;
      erow.totalPathLengthCm = totalPathLengthCm;
      erow.x0 = p0.x;
      erow.y0 = p0.y;
      erow.z0 = p0.z;
      erow.t0 = p0.t;
      erow.x1 = p1.x;
      erow.y1 = p1.y;
      erow.z1 = p1.z;
      erow.t1 = p1.t;
      erow.energy0Ev = p0.energy;
      erow.energy1Ev = p1.energy;

      AppendMicroElectronHeaderJsonl(outdir, jsonlFilename, erow);
    }

    if (pathRows != nullptr) {
      double cumulativePathCm = 0.0;

      for (size_t ip = 0; ip < electron.path.size(); ++ip) {
        const auto& p = electron.path[ip];

        double stepLengthCm = 0.0;
        if (ip > 0) {
          const auto& prev = electron.path[ip - 1];
          const double dx = p.x - prev.x;
          const double dy = p.y - prev.y;
          const double dz = p.z - prev.z;
          stepLengthCm = std::sqrt(dx * dx + dy * dy + dz * dz);
          cumulativePathCm += stepLengthCm;
        }

        double ex = 0.0;
        double ey = 0.0;
        double ez = 0.0;
        double v = 0.0;
        int fieldStatus = 0;
        Garfield::Medium* medium = nullptr;
        field.ElectricField(p.x, p.y, p.z, ex, ey, ez, v, medium, fieldStatus);
        const double emag = std::sqrt(ex * ex + ey * ey + ez * ez);
        const NearestSenseWireInfo nearest =
            FindNearestSenseWireInfo(geometry, p.x, p.y);


        AvalanchePathPointRow row;
        row.mode = "micro";
        row.eventIdx = eventIdx;
        row.seedIdx = seedIdx;
        row.electronIdx = static_cast<int>(ie);
        row.pointIdx = static_cast<int>(ip);
        row.statusCode = electron.status;
        row.statusLabel = statusLabel;
        row.stepLengthCm = stepLengthCm;
        row.pathLengthCm = cumulativePathCm;
        row.rCm = std::sqrt((p.x - senseX) * (p.x - senseX) +
                            (p.y - senseY) * (p.y - senseY));
        row.x = p.x;
        row.y = p.y;
        row.z = p.z;
        row.t = p.t;
        row.energyEv = p.energy;
        row.kx = p.kx;
        row.ky = p.ky;
        row.kz = p.kz;
        row.exVPerCm = ex;
        row.eyVPerCm = ey;
        row.ezVPerCm = ez;
        row.emagVPerCm = emag;
        row.potentialV = v;
        row.fieldStatus = fieldStatus;
        row.isTerminalPoint = (ip + 1 == electron.path.size());


        row.nearestSenseWireLabel = nearest.wire ? nearest.wire->name : "";
        row.nearestSenseWireReadoutLabel =
            nearest.wire
                ? (!nearest.wire->readout_label.empty()
                       ? nearest.wire->readout_label
                       : nearest.wire->name)
                : "";
        row.nearestSenseWireDistanceCm =
            std::isfinite(nearest.distanceCm) ? nearest.distanceCm : 0.0;
        row.nearestSenseWireIsReadout = nearest.isReadout;
        pathRows->push_back(row);
      }
    }
  }
}



void AppendDriftViewExports(const GeometryPreset& geometry,
                            Garfield::ComponentAnalyticField& field,
                            Garfield::ViewDrift& driftView,
                            const std::size_t startLineIdx,
                            const int eventIdx,
                            const int seedIdx,
                            const fs::path& outdir,
                            const std::string& jsonlFilename) {
  const WireInstance* primaryReadout =
      gcss::FindWireByLabel(geometry, gcss::GetPrimaryReadoutWireLabelOrThrow(geometry));
  const double senseX = primaryReadout ? primaryReadout->x_cm : 0.0;
  const double senseY = primaryReadout ? primaryReadout->y_cm : 0.0;

  const std::size_t nLines = driftView.GetNumberOfDriftLines();
  for (std::size_t iL = startLineIdx; iL < nLines; ++iL) {
    std::vector<std::array<float, 3>> pts;
    bool isElectron = true;
    driftView.GetDriftLine(iL, pts, isElectron);
    if (pts.empty()) continue;

    DriftLineHeaderRow h;
    h.mode = "micro";
    h.eventIdx = eventIdx;
    h.seedIdx = seedIdx;
    h.driftLineIdx = static_cast<int>(iL);
    h.isElectron = isElectron;
    h.nPoints = static_cast<int>(pts.size());
    AppendDriftLineHeaderJsonl(outdir, jsonlFilename, h);

    double cumulative = 0.0;
    std::vector<DriftLinePointRow> rows;
    rows.reserve(pts.size());

    for (std::size_t ip = 0; ip < pts.size(); ++ip) {
      const auto& p = pts[ip];

      double step = 0.0;
      if (ip > 0) {
        const auto& q = pts[ip - 1];
        const double dx = static_cast<double>(p[0]) - static_cast<double>(q[0]);
        const double dy = static_cast<double>(p[1]) - static_cast<double>(q[1]);
        const double dz = static_cast<double>(p[2]) - static_cast<double>(q[2]);
        step = std::sqrt(dx * dx + dy * dy + dz * dz);
        cumulative += step;
      }

      double ex = 0.0;
      double ey = 0.0;
      double ez = 0.0;
      double v = 0.0;
      int fieldStatus = 0;
      Garfield::Medium* medium = nullptr;
      field.ElectricField(p[0], p[1], p[2], ex, ey, ez, v, medium, fieldStatus);
      const NearestSenseWireInfo nearest =
          FindNearestSenseWireInfo(geometry, p[0], p[1]);

      DriftLinePointRow row;
      row.mode = "micro";
      row.eventIdx = eventIdx;
      row.seedIdx = seedIdx;
      row.driftLineIdx = static_cast<int>(iL);
      row.pointIdx = static_cast<int>(ip);
      row.x = p[0];
      row.y = p[1];
      row.z = p[2];
      row.rCm = std::sqrt((static_cast<double>(p[0]) - senseX) * (static_cast<double>(p[0]) - senseX) +
                          (static_cast<double>(p[1]) - senseY) * (static_cast<double>(p[1]) - senseY));
      row.stepLengthCm = step;
      row.pathLengthCm = cumulative;
      row.exVPerCm = ex;
      row.eyVPerCm = ey;
      row.ezVPerCm = ez;
      row.emagVPerCm = std::sqrt(ex * ex + ey * ey + ez * ez);
      row.potentialV = v;
      row.fieldStatus = fieldStatus;

      row.nearestSenseWireLabel = nearest.wire ? nearest.wire->name : "";
      row.nearestSenseWireReadoutLabel =
          nearest.wire
              ? (!nearest.wire->readout_label.empty()
                     ? nearest.wire->readout_label
                     : nearest.wire->name)
              : "";
      row.nearestSenseWireDistanceCm =
          std::isfinite(nearest.distanceCm) ? nearest.distanceCm : 0.0;
      row.nearestSenseWireIsReadout = nearest.isReadout;
      row.isTerminalPoint = (ip + 1 == pts.size());
      rows.push_back(row);
    }

    AppendDriftLinePointJsonl(outdir, jsonlFilename, rows);
  }
}







std::vector<TrackElectronSeed> CollectTrackElectronSeeds(const Options& opt,
                                                         const GeometryPreset& geometry,
                                                         Garfield::ComponentAnalyticField& field,
                                                         const SafeTrackWindow& safe_window) {
  std::vector<TrackElectronSeed> seeds;

  if (!safe_window.valid || safe_window.safeLengthCm <= 0.0) return seeds;

  Garfield::Sensor sensor;
  sensor.AddComponent(&field);
  for (const auto& readoutLabel : ResolveReadoutWireLabels(geometry)) {
    sensor.AddElectrode(&field, readoutLabel);
  }

  Garfield::TrackHeed track;
  track.SetParticle("mu-");
  track.SetBetaGamma(100.0);
  track.SetSensor(&sensor);
  track.EnableElectricField();

  const Direction3 u = NormalizeDirection(opt);

  int globalSeedIdx = 0;
  for (int iev = 0; iev < opt.nEvents; ++iev) {
    if (!track.NewTrack(safe_window.entryXcm,
                        safe_window.entryYcm,
                        safe_window.entryZcm,
                        0.0,
                        u.x, u.y, u.z)) {
      std::cerr << "[field-debug] warning: TrackHeed::NewTrack failed for event "
                << iev << " during seed collection.\n";
      continue;
    }

    double xc = 0.0, yc = 0.0, zc = 0.0, tc = 0.0, ec = 0.0, extra = 0.0;
    int ne = 0;

    while (track.GetCluster(xc, yc, zc, tc, ne, ec, extra)) {
      for (unsigned int i = 0; i < static_cast<unsigned int>(ne); ++i) {
        if (globalSeedIdx >= opt.maxPlottedAvalancheSeeds) break;

        double xe = 0.0, ye = 0.0, ze = 0.0, te = 0.0, ee = 0.0;
        double dxe = 0.0, dye = 0.0, dze = 0.0;
        if (!track.GetElectron(i, xe, ye, ze, te, ee, dxe, dye, dze)) continue;

        TrackElectronSeed seed;
        seed.eventIdx = iev;
        seed.seedIdx = globalSeedIdx;
        seed.trackKind = "track_seed";
        seed.x = xe;
        seed.y = ye;
        seed.z = ze;
        seed.t = te;
        seed.energyEv = ee;
        seed.dx = dxe;
        seed.dy = dye;
        seed.dz = dze;
        seeds.push_back(seed);

        ++globalSeedIdx;
      }
      if (globalSeedIdx >= opt.maxPlottedAvalancheSeeds) break;
    }
    if (globalSeedIdx >= opt.maxPlottedAvalancheSeeds) break;
  }

  return seeds;
}



void ExportSeedCatalogOnly(const Options& opt,
                           const GeometryPreset& geometry,
                           Garfield::ComponentAnalyticField& field,
                           const SafeTrackWindow& safe_window,
                           const fs::path& outdir) {
  if (!safe_window.valid || safe_window.safeLengthCm <= 0.0) {
    Die("Seed catalog export requested but safe track window is invalid.");
  }

  const std::vector<TrackElectronSeed> seeds =
      CollectTrackElectronSeeds(opt, geometry, field, safe_window);

  if (seeds.empty()) {
    Die("Seed catalog export requested but no seeds were collected.");
  }

  WriteSeedCatalog(outdir, opt.seedCatalogFilename, opt, geometry, seeds);

  if (opt.verbose) {
    std::cout << "[field-debug][seed-catalog] wrote "
              << seeds.size() << " seeds to "
              << (outdir / opt.seedCatalogFilename).string()
              << "\n";
  }
}

MtAvalancheThreadContext BuildMtAvalancheThreadContext(const Options& opt,
                                                       const GeometryPreset& geometry) {
  MtAvalancheThreadContext ctx;

  ctx.gas = MakeGas(opt);

  ctx.field = std::make_unique<Garfield::ComponentAnalyticField>();
  ConfigureField(opt, geometry, ctx.gas.get(), *ctx.field);

  ctx.sensor = std::make_unique<Garfield::Sensor>();
  ctx.sensor->AddComponent(ctx.field.get());
  for (const auto& readoutLabel : ResolveReadoutWireLabels(geometry)) {
    ctx.sensor->AddElectrode(ctx.field.get(), readoutLabel);
  }

  // Microscopic avalanche object + view for local avalanche paths.
  ctx.avalanche = std::make_unique<Garfield::AvalancheMicroscopic>();
  ctx.avalanche->SetSensor(ctx.sensor.get());
  ctx.avalanche->EnableSignalCalculation();

  // Required for physical-time drift-line export from AvalancheMicroscopic.
  // Without this, GetElectrons()[i].path is usually endpoint-like/sparse and
  // not suitable for physical-time WebGL trail animation.
  if (opt.avalancheDriftLineSource == "micro_physical") {
    ctx.avalanche->EnableDriftLines(true);
  }

  ctx.avalancheView = std::make_unique<Garfield::ViewDrift>();
  ctx.avalancheView->SetArea(-opt.viewRadiusCm, -opt.viewRadiusCm, 0.0,
                             opt.viewRadiusCm, opt.viewRadiusCm, 0.2);
  ctx.avalancheView->SetClusterMarkerSize(1);
  ctx.avalancheView->SetCollisionMarkerSize(1);
  ctx.avalanche->EnablePlotting(ctx.avalancheView.get());

  // Separate drift-only object + view for chamber-scale drift trajectories.
  ctx.driftMc = std::make_unique<Garfield::AvalancheMC>();
  ctx.driftMc->SetSensor(ctx.sensor.get());

  ctx.driftOnlyView = std::make_unique<Garfield::ViewDrift>();
  ctx.driftOnlyView->SetArea(-opt.viewRadiusCm, -opt.viewRadiusCm, 0.0,
                             opt.viewRadiusCm, opt.viewRadiusCm, 0.2);
  ctx.driftOnlyView->SetClusterMarkerSize(1);
  ctx.driftOnlyView->SetCollisionMarkerSize(1);
  ctx.driftMc->EnablePlotting(ctx.driftOnlyView.get());

  return ctx;
}

void CollectMicroExportsFromAvalancheToVectors(
    const Garfield::AvalancheMicroscopic& aval,
    const GeometryPreset& geometry,
    Garfield::ComponentAnalyticField& field,
    const std::size_t startElectronIdx,
    const int eventIdx,
    const int seedIdx,
    const std::string& trackKind,
    std::vector<ElectronEndpointRow>* endpointRows,
    std::vector<MicroElectronHeaderRow>* electronHeaders,
    std::vector<AvalanchePathPointRow>* pathRows) {
  const auto& electrons = aval.GetElectrons();
  const std::size_t begin = std::min(startElectronIdx, electrons.size());

  const WireInstance* primaryReadout =
      gcss::FindWireByLabel(geometry, gcss::GetPrimaryReadoutWireLabelOrThrow(geometry));
  const double senseX = primaryReadout ? primaryReadout->x_cm : 0.0;
  const double senseY = primaryReadout ? primaryReadout->y_cm : 0.0;

  for (std::size_t ie = begin; ie < electrons.size(); ++ie) {
    const auto& electron = electrons[ie];
    if (electron.path.empty()) continue;

    const auto& p0 = electron.path.front();
    const auto& p1 = electron.path.back();
    const std::string statusLabel = DecodeAvalancheStatus(electron.status);

    if (endpointRows != nullptr) {
      ElectronEndpointRow row;
      row.mode = "micro";
      row.eventIdx = eventIdx;
      row.seedIdx = seedIdx;
      row.trackKind = trackKind;
      row.x0 = p0.x;
      row.y0 = p0.y;
      row.z0 = p0.z;
      row.t0 = p0.t;
      row.x1 = p1.x;
      row.y1 = p1.y;
      row.z1 = p1.z;
      row.t1 = p1.t;
      row.status = electron.status;
      endpointRows->push_back(row);
    }
    
    double totalPathLengthCm = 0.0;
    for (std::size_t ip = 1; ip < electron.path.size(); ++ip) {
      const auto& prev = electron.path[ip - 1];
      const auto& cur = electron.path[ip];
      const double dx = cur.x - prev.x;
      const double dy = cur.y - prev.y;
      const double dz = cur.z - prev.z;
      totalPathLengthCm += std::sqrt(dx * dx + dy * dy + dz * dz);
    }
    
    if (electronHeaders != nullptr) {
      MicroElectronHeaderRow erow;
      erow.mode = "micro";
      erow.eventIdx = eventIdx;
      erow.seedIdx = seedIdx;
      erow.electronIdx = static_cast<int>(ie);
      erow.nPoints = static_cast<int>(electron.path.size());
      erow.statusCode = electron.status;
      erow.statusLabel = statusLabel;
      erow.totalPathLengthCm = totalPathLengthCm;
      erow.x0 = p0.x;
      erow.y0 = p0.y;
      erow.z0 = p0.z;
      erow.t0 = p0.t;
      erow.x1 = p1.x;
      erow.y1 = p1.y;
      erow.z1 = p1.z;
      erow.t1 = p1.t;
      erow.energy0Ev = p0.energy;
      erow.energy1Ev = p1.energy;
      electronHeaders->push_back(erow);
    }
    
    if (pathRows != nullptr) {
      double cumulativePathCm = 0.0;
    
      for (std::size_t ip = 0; ip < electron.path.size(); ++ip) {
        const auto& p = electron.path[ip];

        double stepLengthCm = 0.0;
        if (ip > 0) {
          const auto& prev = electron.path[ip - 1];
          const double dx = p.x - prev.x;
          const double dy = p.y - prev.y;
          const double dz = p.z - prev.z;
          stepLengthCm = std::sqrt(dx * dx + dy * dy + dz * dz);
          cumulativePathCm += stepLengthCm;
        }

        double ex = 0.0;
        double ey = 0.0;
        double ez = 0.0;
        double v = 0.0;
        int fieldStatus = 0;
        Garfield::Medium* medium = nullptr;
        field.ElectricField(p.x, p.y, p.z, ex, ey, ez, v, medium, fieldStatus);
        const double emag = std::sqrt(ex * ex + ey * ey + ez * ez);
        const NearestSenseWireInfo nearest =
            FindNearestSenseWireInfo(geometry, p.x, p.y);

        AvalanchePathPointRow row;
        row.mode = "micro";
        row.eventIdx = eventIdx;
        row.seedIdx = seedIdx;
        row.electronIdx = static_cast<int>(ie);
        row.pointIdx = static_cast<int>(ip);
        row.statusCode = electron.status;
        row.statusLabel = statusLabel;
        row.stepLengthCm = stepLengthCm;
        row.pathLengthCm = cumulativePathCm;
        row.rCm = std::sqrt((p.x - senseX) * (p.x - senseX) +
                            (p.y - senseY) * (p.y - senseY));
        row.x = p.x;
        row.y = p.y;
        row.z = p.z;
        row.t = p.t;
        row.energyEv = p.energy;
        row.kx = p.kx;
        row.ky = p.ky;
        row.kz = p.kz;
        row.exVPerCm = ex;
        row.eyVPerCm = ey;
        row.ezVPerCm = ez;
        row.emagVPerCm = emag;
        row.potentialV = v;
        row.fieldStatus = fieldStatus;
        row.isTerminalPoint = (ip + 1 == electron.path.size());
        row.nearestSenseWireLabel = nearest.wire ? nearest.wire->name : "";
        row.nearestSenseWireReadoutLabel =
            nearest.wire
                ? (!nearest.wire->readout_label.empty()
                       ? nearest.wire->readout_label
                       : nearest.wire->name)
                : "";
        row.nearestSenseWireDistanceCm =
            std::isfinite(nearest.distanceCm) ? nearest.distanceCm : 0.0;
        row.nearestSenseWireIsReadout = nearest.isReadout;

        pathRows->push_back(row);
      }
    }
  }
}




DriftViewExtractResult CollectMicroPhysicalDriftLinesToVectors(
    const Garfield::AvalancheMicroscopic& aval,
    const GeometryPreset& geometry,
    Garfield::ComponentAnalyticField& field,
    const std::size_t startElectronIdx,
    const int eventIdx,
    const int seedIdx,
    const int driftLineIdxBase,
    std::vector<DriftLineHeaderRow>* headers,
    std::vector<DriftLinePointRow>* rows) {
  DriftViewExtractResult result;
  if (headers == nullptr || rows == nullptr) return result;

  const auto& electrons = aval.GetElectrons();
  const std::size_t begin = std::min(startElectronIdx, electrons.size());

  const WireInstance* primaryReadout =
      gcss::FindWireByLabel(geometry, gcss::GetPrimaryReadoutWireLabelOrThrow(geometry));
  const double senseX = primaryReadout ? primaryReadout->x_cm : 0.0;
  const double senseY = primaryReadout ? primaryReadout->y_cm : 0.0;

  int exportedLocalLineIdx = 0;

  for (std::size_t ie = begin; ie < electrons.size(); ++ie) {
    const auto& electron = electrons[ie];

    // A visible drift-line branch requires at least two points.
    if (electron.path.size() < 2) continue;

    const int exportedDriftLineIdx = driftLineIdxBase + exportedLocalLineIdx;

    DriftLineHeaderRow h;
    h.mode = "micro_physical";
    h.eventIdx = eventIdx;
    h.seedIdx = seedIdx;
    h.driftLineIdx = exportedDriftLineIdx;
    h.isElectron = true;
    h.nPoints = static_cast<int>(electron.path.size());
    headers->push_back(h);

    ++result.nHeadersWritten;
    ++result.nLinesRequested;

    double cumulative = 0.0;

    for (std::size_t ip = 0; ip < electron.path.size(); ++ip) {
      const auto& p = electron.path[ip];

      double step = 0.0;
      if (ip > 0) {
        const auto& q = electron.path[ip - 1];
        const double dx = p.x - q.x;
        const double dy = p.y - q.y;
        const double dz = p.z - q.z;
        step = std::sqrt(dx * dx + dy * dy + dz * dz);
        cumulative += step;
      }

      double ex = 0.0;
      double ey = 0.0;
      double ez = 0.0;
      double v = 0.0;
      int fieldStatus = 0;
      Garfield::Medium* medium = nullptr;
      field.ElectricField(p.x, p.y, p.z, ex, ey, ez, v, medium, fieldStatus);

      const NearestSenseWireInfo nearest =
          FindNearestSenseWireInfo(geometry, p.x, p.y);

      DriftLinePointRow row;
      row.mode = "micro_physical";
      row.eventIdx = eventIdx;
      row.seedIdx = seedIdx;
      row.driftLineIdx = exportedDriftLineIdx;
      row.pointIdx = static_cast<int>(ip);

      row.x = p.x;
      row.y = p.y;
      row.z = p.z;
      row.hasTimeNs = true;
      row.tNs = p.t;
      row.rCm = std::sqrt((p.x - senseX) * (p.x - senseX) +
                          (p.y - senseY) * (p.y - senseY));

      row.stepLengthCm = step;
      row.pathLengthCm = cumulative;

      row.exVPerCm = ex;
      row.eyVPerCm = ey;
      row.ezVPerCm = ez;
      row.emagVPerCm = std::sqrt(ex * ex + ey * ey + ez * ez);
      row.potentialV = v;
      row.fieldStatus = fieldStatus;

      row.nearestSenseWireLabel = nearest.wire ? nearest.wire->name : "";
      row.nearestSenseWireReadoutLabel =
          nearest.wire
              ? (!nearest.wire->readout_label.empty()
                     ? nearest.wire->readout_label
                     : nearest.wire->name)
              : "";
      row.nearestSenseWireDistanceCm =
          std::isfinite(nearest.distanceCm) ? nearest.distanceCm : 0.0;
      row.nearestSenseWireIsReadout = nearest.isReadout;

      row.isTerminalPoint = (ip + 1 == electron.path.size());

      rows->push_back(row);
      ++result.nPointsWritten;
    }

    ++exportedLocalLineIdx;
  }

  result.nLinesVisible = result.nHeadersWritten;
  return result;
}

DriftViewExtractResult CollectDriftViewExportsToVectors(
  const GeometryPreset& geometry,
  Garfield::ComponentAnalyticField& field,
  Garfield::ViewDrift& driftView,
  const std::size_t startLineIdx,
  const int eventIdx,
  const int seedIdx,
  const int driftLineIdxBase,
  std::vector<DriftLineHeaderRow>* headers,
  std::vector<DriftLinePointRow>* rows) {
DriftViewExtractResult result;
if (headers == nullptr || rows == nullptr) return result;

const WireInstance* primaryReadout =
    gcss::FindWireByLabel(geometry, gcss::GetPrimaryReadoutWireLabelOrThrow(geometry));
const double senseX = primaryReadout ? primaryReadout->x_cm : 0.0;
const double senseY = primaryReadout ? primaryReadout->y_cm : 0.0;

const std::size_t nLines = driftView.GetNumberOfDriftLines();
result.nLinesVisible = nLines;

if (nLines <= startLineIdx) return result;
result.nLinesRequested = nLines - startLineIdx;

int exportedLocalLineIdx = 0;
for (std::size_t iL = startLineIdx; iL < nLines; ++iL) {
  std::vector<std::array<float, 3>> pts;
  bool isElectron = true;
  driftView.GetDriftLine(iL, pts, isElectron);
  if (pts.empty()) continue;

  const int exportedDriftLineIdx = driftLineIdxBase + exportedLocalLineIdx;

  DriftLineHeaderRow h;
  h.mode = "micro";
  h.eventIdx = eventIdx;
  h.seedIdx = seedIdx;
  h.driftLineIdx = exportedDriftLineIdx;
  h.isElectron = isElectron;
  h.nPoints = static_cast<int>(pts.size());
  headers->push_back(h);
  ++result.nHeadersWritten;

  double cumulative = 0.0;
  for (std::size_t ip = 0; ip < pts.size(); ++ip) {
    const auto& p = pts[ip];

    double step = 0.0;
    if (ip > 0) {
      const auto& q = pts[ip - 1];
      const double dx = static_cast<double>(p[0]) - static_cast<double>(q[0]);
      const double dy = static_cast<double>(p[1]) - static_cast<double>(q[1]);
      const double dz = static_cast<double>(p[2]) - static_cast<double>(q[2]);
      step = std::sqrt(dx * dx + dy * dy + dz * dz);
      cumulative += step;
    }

    double ex = 0.0;
    double ey = 0.0;
    double ez = 0.0;
    double v = 0.0;
    int fieldStatus = 0;
    Garfield::Medium* medium = nullptr;
    field.ElectricField(p[0], p[1], p[2], ex, ey, ez, v, medium, fieldStatus);
    const NearestSenseWireInfo nearest =
        FindNearestSenseWireInfo(geometry, p[0], p[1]);

    DriftLinePointRow row;
    row.mode = "micro";
    row.eventIdx = eventIdx;
    row.seedIdx = seedIdx;
    row.driftLineIdx = exportedDriftLineIdx;
    row.pointIdx = static_cast<int>(ip);
    row.x = p[0];
    row.y = p[1];
    row.z = p[2];
    row.rCm = std::sqrt((static_cast<double>(p[0]) - senseX) * (static_cast<double>(p[0]) - senseX) +
                        (static_cast<double>(p[1]) - senseY) * (static_cast<double>(p[1]) - senseY));
    row.stepLengthCm = step;
    row.pathLengthCm = cumulative;
    row.exVPerCm = ex;
    row.eyVPerCm = ey;
    row.ezVPerCm = ez;
    row.emagVPerCm = std::sqrt(ex * ex + ey * ey + ez * ez);
    row.potentialV = v;
    row.fieldStatus = fieldStatus;
    row.nearestSenseWireLabel = nearest.wire ? nearest.wire->name : "";
    row.nearestSenseWireReadoutLabel =
        nearest.wire
            ? (!nearest.wire->readout_label.empty()
                   ? nearest.wire->readout_label
                   : nearest.wire->name)
            : "";
    row.nearestSenseWireDistanceCm =
        std::isfinite(nearest.distanceCm) ? nearest.distanceCm : 0.0;
    row.nearestSenseWireIsReadout = nearest.isReadout;
    row.isTerminalPoint = (ip + 1 == pts.size());

    rows->push_back(row);
    ++result.nPointsWritten;
  }

  ++exportedLocalLineIdx;
}

return result;
}

void SortMtAvalancheOutputs(MtAvalancheThreadResult* merged) {
  if (merged == nullptr) return;

  std::sort(merged->endpointRows.begin(), merged->endpointRows.end(),
            [](const ElectronEndpointRow& a, const ElectronEndpointRow& b) {
              return std::tie(a.eventIdx, a.seedIdx, a.trackKind, a.x0, a.y0, a.z0, a.t0) <
                     std::tie(b.eventIdx, b.seedIdx, b.trackKind, b.x0, b.y0, b.z0, b.t0);
            });

  std::sort(merged->electronHeaders.begin(), merged->electronHeaders.end(),
            [](const MicroElectronHeaderRow& a, const MicroElectronHeaderRow& b) {
              return std::tie(a.eventIdx, a.seedIdx, a.electronIdx) <
                     std::tie(b.eventIdx, b.seedIdx, b.electronIdx);
            });

  std::sort(merged->pathRows.begin(), merged->pathRows.end(),
            [](const AvalanchePathPointRow& a, const AvalanchePathPointRow& b) {
              return std::tie(a.eventIdx, a.seedIdx, a.electronIdx, a.pointIdx) <
                     std::tie(b.eventIdx, b.seedIdx, b.electronIdx, b.pointIdx);
            });

  std::sort(merged->driftHeaders.begin(), merged->driftHeaders.end(),
            [](const DriftLineHeaderRow& a, const DriftLineHeaderRow& b) {
              return std::tie(a.eventIdx, a.seedIdx, a.driftLineIdx) <
                     std::tie(b.eventIdx, b.seedIdx, b.driftLineIdx);
            });

  std::sort(merged->driftPointRows.begin(), merged->driftPointRows.end(),
            [](const DriftLinePointRow& a, const DriftLinePointRow& b) {
              return std::tie(a.eventIdx, a.seedIdx, a.driftLineIdx, a.pointIdx) <
                     std::tie(b.eventIdx, b.seedIdx, b.driftLineIdx, b.pointIdx);
            });
}

void AppendDriftHeadersJsonl(const fs::path& outdir,
                             const std::string& filename,
                             const std::vector<DriftLineHeaderRow>& headers) {
  if (headers.empty()) return;
  for (const auto& h : headers) {
    AppendDriftLineHeaderJsonl(outdir, filename, h);
  }
}


void BuildFallbackEndpointRowsFromPathRows(
    const std::vector<AvalanchePathPointRow>& pathRows,
    std::vector<ElectronEndpointRow>* endpointRows) {
  if (endpointRows == nullptr) return;
  if (!endpointRows->empty()) return;
  if (pathRows.empty()) return;

  std::size_t i = 0;
  while (i < pathRows.size()) {
    const int eventIdx = pathRows[i].eventIdx;
    const int seedIdx = pathRows[i].seedIdx;
    const int electronIdx = pathRows[i].electronIdx;
    const std::string mode = pathRows[i].mode;

    const auto& first = pathRows[i];
    const AvalanchePathPointRow* last = &pathRows[i];

    while (i < pathRows.size() &&
           pathRows[i].eventIdx == eventIdx &&
           pathRows[i].seedIdx == seedIdx &&
           pathRows[i].electronIdx == electronIdx) {
      last = &pathRows[i];
      ++i;
    }

    ElectronEndpointRow row;
    row.mode = mode;
    row.eventIdx = eventIdx;
    row.seedIdx = seedIdx;
    row.trackKind = "track_seed";
    row.x0 = first.x;
    row.y0 = first.y;
    row.z0 = first.z;
    row.t0 = first.t;
    row.x1 = last->x;
    row.y1 = last->y;
    row.z1 = last->z;
    row.t1 = last->t;
    row.status = last->statusCode;
    endpointRows->push_back(row);
  }
}

void BuildFallbackDriftRowsFromPathRows(
    const std::vector<AvalanchePathPointRow>& pathRows,
    std::vector<DriftLineHeaderRow>* headers,
    std::vector<DriftLinePointRow>* rows) {
  if (headers == nullptr || rows == nullptr) return;
  if (!headers->empty() || !rows->empty()) return;
  if (pathRows.empty()) return;

  int driftLineCounter = 0;
  std::size_t i = 0;
  while (i < pathRows.size()) {
    const int eventIdx = pathRows[i].eventIdx;
    const int seedIdx = pathRows[i].seedIdx;
    const int electronIdx = pathRows[i].electronIdx;

    std::size_t begin = i;
    while (i < pathRows.size() &&
           pathRows[i].eventIdx == eventIdx &&
           pathRows[i].seedIdx == seedIdx &&
           pathRows[i].electronIdx == electronIdx) {
      ++i;
    }
    const std::size_t end = i;
    const int nPoints = static_cast<int>(end - begin);
    if (nPoints <= 0) continue;

    DriftLineHeaderRow h;
    h.mode = "micro";
    h.eventIdx = eventIdx;
    h.seedIdx = seedIdx;
    h.driftLineIdx = driftLineCounter;
    h.isElectron = true;
    h.nPoints = nPoints;
    headers->push_back(h);

    for (std::size_t j = begin; j < end; ++j) {
      const auto& p = pathRows[j];

      DriftLinePointRow row;
      row.mode = "micro";
      row.eventIdx = p.eventIdx;
      row.seedIdx = p.seedIdx;
      row.driftLineIdx = driftLineCounter;
      row.pointIdx = static_cast<int>(j - begin);
      row.x = p.x;
      row.y = p.y;
      row.z = p.z;
      row.hasTimeNs = true;
      row.tNs = p.t;
      row.rCm = p.rCm;
      row.stepLengthCm = p.stepLengthCm;
      row.pathLengthCm = p.pathLengthCm;
      row.exVPerCm = p.exVPerCm;
      row.eyVPerCm = p.eyVPerCm;
      row.ezVPerCm = p.ezVPerCm;
      row.emagVPerCm = p.emagVPerCm;
      row.potentialV = p.potentialV;
      row.fieldStatus = p.fieldStatus;
      row.nearestSenseWireLabel = p.nearestSenseWireLabel;
      row.nearestSenseWireDistanceCm = p.nearestSenseWireDistanceCm;
      row.nearestSenseWireReadoutLabel = p.nearestSenseWireReadoutLabel;
      row.nearestSenseWireIsReadout = p.nearestSenseWireIsReadout;
      row.isTerminalPoint = p.isTerminalPoint;
      rows->push_back(row);
    }

    ++driftLineCounter;
  }
}
void DrawMergedAvalancheRows(const std::vector<AvalanchePathPointRow>& pathRows,
                             const std::vector<DriftLinePointRow>& driftRows) {
  if (!driftRows.empty()) {
    std::size_t i = 0;
    while (i < driftRows.size()) {
      const int eventIdx = driftRows[i].eventIdx;
      const int seedIdx = driftRows[i].seedIdx;
      const int driftLineIdx = driftRows[i].driftLineIdx;

      std::vector<double> xs;
      std::vector<double> ys;
      while (i < driftRows.size() &&
             driftRows[i].eventIdx == eventIdx &&
             driftRows[i].seedIdx == seedIdx &&
             driftRows[i].driftLineIdx == driftLineIdx) {
        xs.push_back(driftRows[i].x);
        ys.push_back(driftRows[i].y);
        ++i;
      }
      if (xs.size() >= 2) {
        TPolyLine line(static_cast<int>(xs.size()), xs.data(), ys.data());
        line.SetLineColor(kAzure + 2);
        line.SetLineWidth(1);
        line.Draw("SAME");
      }
    }
    return;
  }

  if (!pathRows.empty()) {
    std::size_t i = 0;
    while (i < pathRows.size()) {
      const int eventIdx = pathRows[i].eventIdx;
      const int seedIdx = pathRows[i].seedIdx;
      const int electronIdx = pathRows[i].electronIdx;

      std::vector<double> xs;
      std::vector<double> ys;
      while (i < pathRows.size() &&
             pathRows[i].eventIdx == eventIdx &&
             pathRows[i].seedIdx == seedIdx &&
             pathRows[i].electronIdx == electronIdx) {
        xs.push_back(pathRows[i].x);
        ys.push_back(pathRows[i].y);
        ++i;
      }
      if (xs.size() >= 2) {
        TPolyLine line(static_cast<int>(xs.size()), xs.data(), ys.data());
        line.SetLineColor(kAzure + 2);
        line.SetLineWidth(1);
        line.Draw("SAME");
      }
    }
  }
}













void MakeAvalanchePlot(const Options& opt,
                       const GeometryPreset& geometry,
                       Garfield::ComponentAnalyticField& field,
                       Garfield::MediumMagboltz*,
                       const SafeTrackWindow& safe_window,
                       const fs::path& outdir) {
  TCanvas canvas("avalanche_canvas", "Microscopic avalanche lines", 1100, 1000);

  if (opt.drawFieldBackgroundInDrift) {
    Garfield::ViewField background;
    background.SetComponent(&field);
    background.SetArea(-opt.viewRadiusCm, -opt.viewRadiusCm,
                       opt.viewRadiusCm, opt.viewRadiusCm);
    background.SetCanvas(&canvas);
    background.PlotContour("v");
  } else {
    auto frame = std::make_unique<TH2D>(
        "avalanche_frame",
        "Microscopic avalanche lines;x [cm];y [cm]",
        2, -opt.viewRadiusCm, opt.viewRadiusCm,
        2, -opt.viewRadiusCm, opt.viewRadiusCm);
    frame->Draw();
  }

  std::vector<ElectronEndpointRow> endpointRows;
  std::vector<MicroElectronHeaderRow> electronHeaders;
  std::vector<AvalanchePathPointRow> pathRows;
  std::vector<DriftLineHeaderRow> driftHeaders;
  std::vector<DriftLinePointRow> driftPointRows;

  bool wroteCollisionRunHeader = false;
  bool wroteDriftRunHeader = false;

  auto writeRunHeadersIfNeeded = [&]() {
    MicroRunHeaderRow row;
    row.runTag = opt.runTag;
    row.gasName = opt.gasName;
    row.gasFile = opt.gasFile;
    row.geometryName = geometry.name;
    row.senseVoltageV = opt.senseVoltageV;
    row.fieldVoltageV = opt.fieldVoltageV;
    row.outerRadiusCm = geometry.outer_radius_cm;
    row.halfLengthCm = geometry.half_length_cm;
    row.sensorRadiusCm = geometry.sensor_radius_cm;
    row.primaryReadoutWireLabel = ResolvePrimaryReadoutWireLabel(geometry, opt);
    row.readoutWireLabels = ResolveReadoutWireLabels(geometry);

    if (opt.exportAvalancheCollisions && !wroteCollisionRunHeader) {
      AppendMicroRunHeaderJsonl(outdir, opt.avalancheCollisionsFilename, row);
      AppendMicroGeometryJsonl(outdir, opt.avalancheCollisionsFilename, geometry, opt);
      wroteCollisionRunHeader = true;
    }

    if (opt.exportAvalancheDriftLines && !wroteDriftRunHeader) {
      AppendMicroRunHeaderJsonl(outdir, opt.avalancheDriftLinesFilename, row);
      AppendMicroGeometryJsonl(outdir, opt.avalancheDriftLinesFilename, geometry, opt);
      wroteDriftRunHeader = true;
    }
  };

  auto writeEventHeader = [&](const int eventIdx, const std::string& trackKind) {
    MicroEventHeaderRow row;
    row.mode = "micro";
    row.eventIdx = eventIdx;
    row.trackKind = trackKind;
    row.geometryName = geometry.name;
    row.gasName = opt.gasName;
    row.gasFile = opt.gasFile;
    row.senseVoltageV = opt.senseVoltageV;
    row.fieldVoltageV = opt.fieldVoltageV;
    row.primaryReadoutWireLabel = ResolvePrimaryReadoutWireLabel(geometry, opt);
    row.readoutWireLabels = ResolveReadoutWireLabels(geometry);

    if (opt.exportAvalancheCollisions) {
      AppendMicroEventHeaderJsonl(outdir, opt.avalancheCollisionsFilename, row);
    }
    if (opt.exportAvalancheDriftLines) {
      AppendMicroEventHeaderJsonl(outdir, opt.avalancheDriftLinesFilename, row);
    }
  };

  auto writeSeedRecord = [&](const TrackElectronSeed& seed, const std::string& seedKind) {
    MicroSeedRow row;
    row.mode = "micro";
    row.eventIdx = seed.eventIdx;
    row.seedIdx = seed.seedIdx;
    row.seedKind = seedKind;
    row.trackKind = seed.trackKind;
    row.x = seed.x;
    row.y = seed.y;
    row.z = seed.z;
    row.t = seed.t;
    row.energyEv = seed.energyEv;
    row.dx = seed.dx;
    row.dy = seed.dy;
    row.dz = seed.dz;

    if (opt.exportAvalancheCollisions) {
      AppendMicroSeedJsonl(outdir, opt.avalancheCollisionsFilename, row);
    }
    if (opt.exportAvalancheDriftLines) {
      AppendMicroSeedJsonl(outdir, opt.avalancheDriftLinesFilename, row);
    }
  };
  const bool needDriftLineRows =
    opt.exportAvalancheDriftLines || opt.drawAvalancheLines;

  const bool wantDriftOnlyDriftLines =
    needDriftLineRows &&
    (opt.avalancheDriftLineSource == "drift" ||
    opt.avalancheDriftLineSource == "both");

  const bool wantMicroViewDriftLines =
    needDriftLineRows &&
    (opt.avalancheDriftLineSource == "micro" ||
     opt.avalancheDriftLineSource == "both");

  const bool wantMicroPhysicalDriftLines =
    needDriftLineRows &&
    opt.avalancheDriftLineSource == "micro_physical";

  // Single-electron injection path stays serial and unchanged in spirit.
  if (opt.singleElectronAvalanche) {
    Garfield::Sensor sensor;
    sensor.AddComponent(&field);
    for (const auto& readoutLabel : ResolveReadoutWireLabels(geometry)) {
      sensor.AddElectrode(&field, readoutLabel);
    }

    Garfield::ViewDrift avalancheView;
    avalancheView.SetArea(-opt.viewRadiusCm, -opt.viewRadiusCm, 0.0,
                          opt.viewRadiusCm, opt.viewRadiusCm, 0.2);
    avalancheView.SetClusterMarkerSize(1);
    avalancheView.SetCollisionMarkerSize(1);

    Garfield::AvalancheMicroscopic aval;
    aval.SetSensor(&sensor);
    aval.EnablePlotting(&avalancheView);
    aval.EnableSignalCalculation();

    // Required for physical-time drift-line export from AvalancheMicroscopic.
    if (opt.avalancheDriftLineSource == "micro_physical") {
      aval.EnableDriftLines(true);
    }

    Garfield::ViewDrift driftOnlyView;
    driftOnlyView.SetArea(-opt.viewRadiusCm, -opt.viewRadiusCm, 0.0,
                          opt.viewRadiusCm, opt.viewRadiusCm, 0.2);
    driftOnlyView.SetClusterMarkerSize(1);
    driftOnlyView.SetCollisionMarkerSize(1);

    Garfield::AvalancheMC driftMc;
    driftMc.SetSensor(&sensor);
    driftMc.EnablePlotting(&driftOnlyView);

    const Direction3 s = NormalizeSeedDirection(opt);

    if (std::abs(opt.seedXcm) > opt.viewRadiusCm || std::abs(opt.seedYcm) > opt.viewRadiusCm) {
      std::cerr << "[field-debug] warning: seed point lies outside current view window.\n";
    }
    if (IsInsideAnyWire(geometry, opt, opt.seedXcm, opt.seedYcm, 1.0)) {
      std::cerr << "[field-debug] warning: seed point appears to be inside a wire.\n";
    }

    writeRunHeadersIfNeeded();
    writeEventHeader(0, "single_seed");

    TrackElectronSeed seed;
    seed.eventIdx = 0;
    seed.seedIdx = 0;
    seed.trackKind = "single_seed";
    seed.x = opt.seedXcm;
    seed.y = opt.seedYcm;
    seed.z = opt.seedZcm;
    seed.t = opt.seedTns;
    seed.energyEv = opt.seedEnergyEv;
    seed.dx = s.x;
    seed.dy = s.y;
    seed.dz = s.z;
    writeSeedRecord(seed, "single_electron_injection");

    int nextDriftLineIdxBase = 0;

    if (wantDriftOnlyDriftLines) {
      const std::size_t nDriftLinesBefore = driftOnlyView.GetNumberOfDriftLines();

      driftMc.DriftElectron(opt.seedXcm, opt.seedYcm, opt.seedZcm, opt.seedTns);

      const DriftViewExtractResult driftExtract = CollectDriftViewExportsToVectors(
          geometry,
          field,
          driftOnlyView,
          nDriftLinesBefore,
          0,
          0,
          nextDriftLineIdxBase,
          &driftHeaders,
          &driftPointRows);

      nextDriftLineIdxBase += static_cast<int>(driftExtract.nHeadersWritten);

      if (opt.verbose) {
        std::cout << "[field-debug][single-drift-debug] "
                  << "source=drift"
                  << " drift_lines_before=" << nDriftLinesBefore
                  << " drift_lines_after=" << driftOnlyView.GetNumberOfDriftLines()
                  << " requested_new_lines=" << driftExtract.nLinesRequested
                  << " exported_headers=" << driftExtract.nHeadersWritten
                  << " exported_points=" << driftExtract.nPointsWritten
                  << "\n";
      }
    }

    const std::size_t nMicroDriftLinesBefore =
    wantMicroViewDriftLines ? avalancheView.GetNumberOfDriftLines() : 0;

    const std::size_t nBefore = aval.GetElectrons().size();

    aval.AvalancheElectron(opt.seedXcm, opt.seedYcm, opt.seedZcm,
                           opt.seedTns, opt.seedEnergyEv,
                           s.x, s.y, s.z);

    CollectMicroExportsFromAvalancheToVectors(
        aval,
        geometry,
        field,
        nBefore,
        0,
        0,
        "single_seed",
        opt.exportAvalancheEndpoints ? &endpointRows : nullptr,
        opt.exportAvalancheCollisions ? &electronHeaders : nullptr,
        opt.exportAvalancheCollisions ? &pathRows : nullptr);

    if (wantMicroViewDriftLines) {
      const DriftViewExtractResult microDriftExtract =
          CollectDriftViewExportsToVectors(
              geometry,
              field,
              avalancheView,
              nMicroDriftLinesBefore,
              0,
              0,
              nextDriftLineIdxBase,
              &driftHeaders,
              &driftPointRows);

      nextDriftLineIdxBase += static_cast<int>(microDriftExtract.nHeadersWritten);

      if (opt.verbose) {
        std::cout << "[field-debug][single-drift-debug] "
                  << "source=micro_viewdrift"
                  << " avalanche_electrons_before=" << nBefore
                  << " avalanche_electrons_after=" << aval.GetElectrons().size()
                  << " micro_drift_lines_before=" << nMicroDriftLinesBefore
                  << " micro_drift_lines_after=" << avalancheView.GetNumberOfDriftLines()
                  << " requested_new_lines=" << microDriftExtract.nLinesRequested
                  << " exported_headers=" << microDriftExtract.nHeadersWritten
                  << " exported_points=" << microDriftExtract.nPointsWritten
                  << "\n";
      }
    }

    if (wantMicroPhysicalDriftLines) {
      // For the physical-time source, collect all stored electron paths from
      // the current AvalancheElectron call.
      const std::size_t microPhysicalStartElectronIdx = 0;

      const DriftViewExtractResult microPhysicalExtract =
          CollectMicroPhysicalDriftLinesToVectors(
              aval,
              geometry,
              field,
              microPhysicalStartElectronIdx,
              0,
              0,
              nextDriftLineIdxBase,
              &driftHeaders,
              &driftPointRows);

      nextDriftLineIdxBase += static_cast<int>(microPhysicalExtract.nHeadersWritten);

      if (opt.verbose) {
        std::cout << "[field-debug][single-drift-debug] "
                  << "source=micro_physical"
                  << " avalanche_electrons_before=" << nBefore
                  << " avalanche_electrons_after=" << aval.GetElectrons().size()
                  << " collection_start_idx=" << microPhysicalStartElectronIdx
                  << " exported_headers=" << microPhysicalExtract.nHeadersWritten
                  << " exported_points=" << microPhysicalExtract.nPointsWritten
                  << "\n";
      }
    }

    if (opt.exportAvalancheEndpoints) {
      AppendElectronEndpointsCsv(outdir, opt.avalancheEndpointsFilename, endpointRows);
    }
    if (opt.exportAvalancheCollisions) {
      AppendMicroElectronHeadersJsonl(outdir, opt.avalancheCollisionsFilename, electronHeaders);
      AppendAvalanchePathJsonl(outdir, opt.avalancheCollisionsFilename, pathRows);
    }
    if (opt.exportAvalancheDriftLines) {
      AppendDriftHeadersJsonl(outdir, opt.avalancheDriftLinesFilename, driftHeaders);
      AppendDriftLinePointJsonl(outdir, opt.avalancheDriftLinesFilename, driftPointRows);
    }

    if ((opt.exportAvalancheDriftLines || opt.drawAvalancheLines) &&
        driftHeaders.empty() && driftPointRows.empty()) {
      std::cerr << "[field-debug] warning: single-electron AvalancheMC/ViewDrift produced zero "
                << "drift-line rows; PNG will fall back to microscopic avalanche path rows.\n";
    }

    DrawMergedAvalancheRows(pathRows, driftPointRows);
    DrawRequestedTrack2D(opt);
    DrawSafeTrackWindow2D(safe_window);
    SaveCanvas(canvas, outdir, "electron_avalanche_lines");
    return;
  }

  if (!safe_window.valid || safe_window.safeLengthCm <= 0.0) {
    std::cerr << "[field-debug] warning: safe track window invalid; "
              << "avalanche plot will contain only background.\n";
    DrawRequestedTrack2D(opt);
    DrawSafeTrackWindow2D(safe_window);
    SaveCanvas(canvas, outdir, "electron_avalanche_lines");
    return;
  }

  std::vector<TrackElectronSeed> seeds;
  if (!opt.seedCatalogInput.empty()) {
    const std::vector<TrackElectronSeed> allSeeds =
        ReadSeedCatalog(opt.seedCatalogInput);
    seeds = SliceSeedRange(allSeeds, opt.seedStartIdx, opt.seedCount);
    if (opt.verbose) {
      std::cout << "[field-debug][seed-replay] catalog=" << opt.seedCatalogInput
                << " total_seeds=" << allSeeds.size()
                << " selected_seeds=" << seeds.size()
                << " seed_start_idx=" << opt.seedStartIdx
                << " seed_count=" << opt.seedCount
                << "\n";
    }
  } else {
    seeds = CollectTrackElectronSeeds(opt, geometry, field, safe_window);
  }

  if (seeds.empty()) {
    std::cerr << "[field-debug] warning: no avalanche seeds were available for processing.\n";
    DrawRequestedTrack2D(opt);
    DrawSafeTrackWindow2D(safe_window);
    SaveCanvas(canvas, outdir, "electron_avalanche_lines");
    return;
  }

  writeRunHeadersIfNeeded();
  {
    std::set<int> seenEvents;
    for (const auto& seed : seeds) {
      if (seenEvents.insert(seed.eventIdx).second) {
        writeEventHeader(seed.eventIdx, seed.trackKind);
      }
      writeSeedRecord(seed, "trackheed_primary_electron");
    }
  }


  if (opt.verbose && !opt.seedCatalogInput.empty()) {
    std::cout << "[field-debug][seed-replay] wrote replay seed headers for "
              << seeds.size() << " selected seeds\n";
  }

  const int requestedThreads =
#ifdef _OPENMP
      (opt.enableMt ? std::max(1, opt.nThreads) : 1);
#else
      1;
#endif

  std::vector<MtAvalancheThreadResult> threadResults(static_cast<std::size_t>(requestedThreads));
  std::vector<MtAvalancheThreadContext> threadContexts;
  threadContexts.reserve(static_cast<std::size_t>(requestedThreads));
  for (int it = 0; it < requestedThreads; ++it) {
    threadContexts.emplace_back(BuildMtAvalancheThreadContext(opt, geometry));
  }

#ifdef _OPENMP
  if (opt.enableMt) omp_set_num_threads(requestedThreads);
#pragma omp parallel for schedule(dynamic, 1) if(opt.enableMt)
#endif
  for (int iseed = 0; iseed < static_cast<int>(seeds.size()); ++iseed) {
#ifdef _OPENMP
    const int tid = opt.enableMt ? omp_get_thread_num() : 0;
#else
    const int tid = 0;
#endif
    auto& ctx = threadContexts[static_cast<std::size_t>(tid)];
    auto& local = threadResults[static_cast<std::size_t>(tid)];
    const auto& seed = seeds[static_cast<std::size_t>(iseed)];

    int nextDriftLineIdxBase = 0;

    // Optional chamber-scale pre-avalanche drift trajectory.
    // This is useful for drift debugging but does not show microscopic
    // avalanche multiplication. It is only exported when requested via
    // --avalanche-drift-line-source drift|both.
    if (wantDriftOnlyDriftLines) {
      const std::size_t nDriftLinesBefore =
          ctx.driftOnlyView->GetNumberOfDriftLines();

      ctx.driftMc->DriftElectron(seed.x, seed.y, seed.z, seed.t);

      const std::size_t nDriftLinesAfter =
          ctx.driftOnlyView->GetNumberOfDriftLines();

      if (opt.verbose) {
#ifdef _OPENMP
#pragma omp critical(field_debug_mt_print)
#endif
        {
          std::cout << "[field-debug][drift-debug] "
                    << "source=drift"
                    << " event=" << seed.eventIdx
                    << " seed=" << seed.seedIdx
                    << " x=" << seed.x
                    << " y=" << seed.y
                    << " z=" << seed.z
                    << " t=" << seed.t
                    << " drift_lines_before=" << nDriftLinesBefore
                    << " drift_lines_after=" << nDriftLinesAfter
                    << " produced=" << (nDriftLinesAfter - nDriftLinesBefore)
                    << "\n";
        }
      }

      const DriftViewExtractResult driftExtract =
          CollectDriftViewExportsToVectors(
              geometry,
              *ctx.field,
              *ctx.driftOnlyView,
              nDriftLinesBefore,
              seed.eventIdx,
              seed.seedIdx,
              nextDriftLineIdxBase,
              &local.driftHeaders,
              &local.driftPointRows);

      nextDriftLineIdxBase +=
          static_cast<int>(driftExtract.nHeadersWritten);

      if (opt.verbose) {
#ifdef _OPENMP
#pragma omp critical(field_debug_mt_print)
#endif
        {
          std::cout << "[field-debug][drift-export-debug] "
                    << "source=drift"
                    << " event=" << seed.eventIdx
                    << " seed=" << seed.seedIdx
                    << " visible_total_lines=" << driftExtract.nLinesVisible
                    << " requested_new_lines=" << driftExtract.nLinesRequested
                    << " exported_headers=" << driftExtract.nHeadersWritten
                    << " exported_points=" << driftExtract.nPointsWritten
                    << "\n";
        }
      }

      if (nDriftLinesAfter > nDriftLinesBefore &&
          driftExtract.nHeadersWritten == 0 &&
          driftExtract.nPointsWritten == 0) {
#ifdef _OPENMP
#pragma omp critical(field_debug_mt_print)
#endif
        {
          std::cerr << "[field-debug] warning: drift view line count increased but "
                    << "collector exported zero rows "
                    << "(event=" << seed.eventIdx
                    << ", seed=" << seed.seedIdx
                    << "). This indicates a collector/extraction bug, not a Garfield "
                    << "transport failure.\n";
        }
      }
    }

    // The microscopic avalanche ViewDrift is the source that should contain
    // the full plotted branch paths. This is what should reproduce the old
    // ROOT-style avalanche visualization with many drift_line_idx branches
    // per seed.
    const std::size_t nMicroDriftLinesBefore =
        wantMicroViewDriftLines
            ? ctx.avalancheView->GetNumberOfDriftLines()
            : 0;

    const std::size_t nBefore = ctx.avalanche->GetElectrons().size();

    ctx.avalanche->AvalancheElectron(seed.x, seed.y, seed.z,
                                     seed.t, seed.energyEv,
                                     seed.dx, seed.dy, seed.dz);

    CollectMicroExportsFromAvalancheToVectors(
        *ctx.avalanche,
        geometry,
        *ctx.field,
        nBefore,
        seed.eventIdx,
        seed.seedIdx,
        seed.trackKind,
        opt.exportAvalancheEndpoints ? &local.endpointRows : nullptr,
        opt.exportAvalancheCollisions ? &local.electronHeaders : nullptr,
        opt.exportAvalancheCollisions ? &local.pathRows : nullptr);

    if (wantMicroPhysicalDriftLines) {
      // AvalancheMicroscopic::AvalancheElectron appears to replace/clear the
      // internal electron list for each independent avalanche call. Therefore,
      // for the physical-time source we must collect the current call's
      // electron paths starting from index 0. Using nBefore here causes
      // replay seeds after the first to skip their primary electron trajectory
      // and retain only late secondary fragments.
      const std::size_t microPhysicalStartElectronIdx = 0;

      const DriftViewExtractResult microPhysicalExtract =
          CollectMicroPhysicalDriftLinesToVectors(
              *ctx.avalanche,
              geometry,
              *ctx.field,
              microPhysicalStartElectronIdx,
              seed.eventIdx,
              seed.seedIdx,
              nextDriftLineIdxBase,
              &local.driftHeaders,
              &local.driftPointRows);

      nextDriftLineIdxBase +=
          static_cast<int>(microPhysicalExtract.nHeadersWritten);

      if (opt.verbose) {
#ifdef _OPENMP
#pragma omp critical(field_debug_mt_print)
#endif
        {
          std::cout << "[field-debug][drift-export-debug] "
                    << "source=micro_physical"
                    << " event=" << seed.eventIdx
                    << " seed=" << seed.seedIdx
                    << " avalanche_electrons_before=" << nBefore
                    << " avalanche_electrons_after=" << ctx.avalanche->GetElectrons().size()
                    << " collection_start_idx=" << microPhysicalStartElectronIdx
                    << " exported_headers=" << microPhysicalExtract.nHeadersWritten
                    << " exported_points=" << microPhysicalExtract.nPointsWritten
                    << "\n";
        }
      }

      if (microPhysicalExtract.nHeadersWritten == 0 &&
          microPhysicalExtract.nPointsWritten == 0 &&
          !ctx.avalanche->GetElectrons().empty()) {
#ifdef _OPENMP
#pragma omp critical(field_debug_mt_print)
#endif
        {
          std::cerr << "[field-debug] warning: microscopic physical-time avalanche "
                    << "collector exported zero rows even though stored electrons exist "
                    << "(event=" << seed.eventIdx
                    << ", seed=" << seed.seedIdx
                    << "). Check EnableDriftLines(true), stored electron paths, "
                    << "and Garfield transport status.\n";
        }
      }
    }
  }

  MtAvalancheThreadResult merged;
  for (auto& tr : threadResults) {
    merged.endpointRows.insert(merged.endpointRows.end(),
                               tr.endpointRows.begin(), tr.endpointRows.end());
    merged.electronHeaders.insert(merged.electronHeaders.end(),
                                  tr.electronHeaders.begin(), tr.electronHeaders.end());
    merged.pathRows.insert(merged.pathRows.end(),
                           tr.pathRows.begin(), tr.pathRows.end());
    merged.driftHeaders.insert(merged.driftHeaders.end(),
                               tr.driftHeaders.begin(), tr.driftHeaders.end());
    merged.driftPointRows.insert(merged.driftPointRows.end(),
                                 tr.driftPointRows.begin(), tr.driftPointRows.end());
  }

  SortMtAvalancheOutputs(&merged);

  if (opt.verbose) {
    std::cout << "[field-debug][merge-debug] "
              << "endpoint_rows=" << merged.endpointRows.size()
              << " electron_headers=" << merged.electronHeaders.size()
              << " path_rows=" << merged.pathRows.size()
              << " drift_headers=" << merged.driftHeaders.size()
              << " drift_points=" << merged.driftPointRows.size()
              << "\n";
  }

  if ((opt.exportAvalancheDriftLines || opt.drawAvalancheLines) &&
      merged.driftHeaders.empty() &&
      merged.driftPointRows.empty()) {
    std::cerr << "[field-debug] warning: merged avalanche drift-line export is empty "
              << "for --avalanche-drift-line-source="
              << opt.avalancheDriftLineSource
              << "; electron_avalanche_lines.png will fall back to microscopic "
              << "electron path rows if available.\n";
  }

  

  if (opt.exportAvalancheEndpoints &&
      merged.endpointRows.empty() &&
      !merged.pathRows.empty()) {
    BuildFallbackEndpointRowsFromPathRows(
        merged.pathRows,
        &merged.endpointRows);
  }

  if (opt.exportAvalancheDriftLines &&
    merged.driftPointRows.empty() &&
    !merged.pathRows.empty()) {
  std::cerr << "[field-debug] warning: avalanche drift-line export is empty while "
            << "microscopic path rows exist. Requested --avalanche-drift-line-source="
            << opt.avalancheDriftLineSource
            << ". For old-style static/cumulative avalanche branches, use "
            << "--avalanche-drift-line-source micro. For physical-time trail "
            << "animation, use --avalanche-drift-line-source micro_physical.\n";
}

  if (opt.exportAvalancheEndpoints) {
    AppendElectronEndpointsCsv(outdir, opt.avalancheEndpointsFilename, merged.endpointRows);
  }
  if (opt.exportAvalancheCollisions) {
    AppendMicroElectronHeadersJsonl(outdir, opt.avalancheCollisionsFilename, merged.electronHeaders);
    AppendAvalanchePathJsonl(outdir, opt.avalancheCollisionsFilename, merged.pathRows);
  }
  if (opt.exportAvalancheDriftLines) {
    AppendDriftHeadersJsonl(outdir, opt.avalancheDriftLinesFilename, merged.driftHeaders);
    AppendDriftLinePointJsonl(outdir, opt.avalancheDriftLinesFilename, merged.driftPointRows);
  }

  if (merged.pathRows.empty() && merged.driftPointRows.empty()) {
    std::cerr << "[field-debug] warning: no avalanche rows were produced "
              << "(no path rows and no drift-line rows after merge/fallback).\n";
  }

  DrawMergedAvalancheRows(merged.pathRows, merged.driftPointRows);
  DrawRequestedTrack2D(opt);
  DrawSafeTrackWindow2D(safe_window);
  SaveCanvas(canvas, outdir, "electron_avalanche_lines");
}

void MakeDriftPlot(const Options& opt,
                   const GeometryPreset& geometry,
                   Garfield::ComponentAnalyticField& field,
                   Garfield::MediumMagboltz*,
                   const SafeTrackWindow& safe_window,
                   const fs::path& outdir) {
  Garfield::Sensor sensor;
  sensor.AddComponent(&field);
  for (const auto& readoutLabel : ResolveReadoutWireLabels(geometry)) {
    sensor.AddElectrode(&field, readoutLabel);
  }

  TCanvas canvas("drift_canvas", "Electron drift lines", 1100, 1000);

  if (opt.drawFieldBackgroundInDrift) {
    Garfield::ViewField background;
    background.SetComponent(&field);
    background.SetArea(-opt.viewRadiusCm, -opt.viewRadiusCm, opt.viewRadiusCm, opt.viewRadiusCm);
    background.SetCanvas(&canvas);
    background.PlotContour("v");
  }

  Garfield::ViewDrift driftView;
  driftView.SetArea(-opt.viewRadiusCm, -opt.viewRadiusCm, 0.0,
                    opt.viewRadiusCm, opt.viewRadiusCm, 0.2);
  driftView.SetClusterMarkerSize(1);
  driftView.SetCollisionMarkerSize(1);
  driftView.SetCanvas(&canvas);

  if (!safe_window.valid || safe_window.safeLengthCm <= 0.0) {
    std::cerr << "[field-debug] warning: safe track window invalid; drift plot will contain only background.\n";
    driftView.Plot(true, true);
    DrawRequestedTrack2D(opt);
    DrawSafeTrackWindow2D(safe_window);
    SaveCanvas(canvas, outdir, "electron_drift_lines");
    return;
  }

  Garfield::TrackHeed track;
  track.SetParticle("mu-");
  track.SetBetaGamma(100.0);
  track.SetSensor(&sensor);
  track.EnableElectricField();
  track.EnablePlotting(&driftView);

  Garfield::AvalancheMC aval;
  aval.SetSensor(&sensor);
  aval.EnablePlotting(&driftView);

  const Direction3 u = NormalizeDirection(opt);

  std::vector<ElectronEndpointRow> endpointRows;
  std::vector<MicroElectronHeaderRow> electronHeaders;
  int plotted = 0;
  for (int iev = 0; iev < opt.nEvents; ++iev) {
    if (!track.NewTrack(safe_window.entryXcm,
                        safe_window.entryYcm,
                        safe_window.entryZcm,
                        0.0,
                        u.x, u.y, u.z)) {
      std::cerr << "[field-debug] warning: TrackHeed::NewTrack failed for event "
                << iev << " even after safe-window clipping.\n";
      continue;
    }

    double xc = 0.0, yc = 0.0, zc = 0.0, tc = 0.0, ec = 0.0, extra = 0.0;
    int ne = 0;
    while (track.GetCluster(xc, yc, zc, tc, ne, ec, extra)) {
      for (unsigned int i = 0; i < static_cast<unsigned int>(ne); ++i) {
        if (plotted >= opt.maxPlottedElectrons) break;
        double xe = 0.0, ye = 0.0, ze = 0.0, te = 0.0, ee = 0.0;
        double dxe = 0.0, dye = 0.0, dze = 0.0;
        if (!track.GetElectron(i, xe, ye, ze, te, ee, dxe, dye, dze)) continue;

        size_t nBefore = 0;
        if (opt.exportAvalancheEndpoints && !opt.avalancheExportMicroOnly) {
          nBefore = aval.GetNumberOfElectronEndpoints();
        }

        aval.DriftElectron(xe, ye, ze, te);

        if (opt.exportAvalancheEndpoints && !opt.avalancheExportMicroOnly) {
          const size_t nAfter = aval.GetNumberOfElectronEndpoints();
          const size_t begin = (nAfter >= nBefore) ? nBefore : size_t{0};
          for (size_t iep = begin; iep < nAfter; ++iep) {
            double x0 = 0.0, y0 = 0.0, z0 = 0.0, t0 = 0.0;
            double x1 = 0.0, y1 = 0.0, z1 = 0.0, t1 = 0.0;
            int status = 0;

            aval.GetElectronEndpoint(iep, x0, y0, z0, t0,
                                          x1, y1, z1, t1, status);

            ElectronEndpointRow row;
            row.mode = "macro";
            row.eventIdx = iev;
            row.seedIdx = plotted;
            row.trackKind = "drift_seed";
            row.x0 = x0;
            row.y0 = y0;
            row.z0 = z0;
            row.t0 = t0;
            row.x1 = x1;
            row.y1 = y1;
            row.z1 = z1;
            row.t1 = t1;
            row.status = status;
            endpointRows.push_back(row);
          }
        }

        ++plotted;
      }
      if (plotted >= opt.maxPlottedElectrons) break;
    }
    if (plotted >= opt.maxPlottedElectrons) break;
  }

  if (opt.exportAvalancheEndpoints && !opt.avalancheExportMicroOnly) {
    AppendElectronEndpointsCsv(outdir, opt.avalancheEndpointsFilename, endpointRows);
  }

  driftView.Plot(true, true);
  DrawRequestedTrack2D(opt);
  DrawSafeTrackWindow2D(safe_window);
  SaveCanvas(canvas, outdir, "electron_drift_lines");
}

void WriteJsonSummary(const Options& opt,
                      const GeometryPreset& geometry,
                      const SafeTrackWindow& safe_window,
                      const std::vector<RadialProfile>& profiles,
                      const fs::path& outdir) {
  const WireInstance* sense = FindPrimarySenseWire(geometry, opt);
  const auto readoutLabels = ResolveReadoutWireLabels(geometry);
  std::ofstream os(outdir / "field_debug_summary.json");
  os << "{\n";
  os << "  \"run_tag\": \"" << JsonEscape(opt.runTag) << "\",\n";
  os << "  \"micro_schema_version\": \"" << JsonEscape(kMicroSchemaVersion) << "\",\n";
  os << "  \"geometry_name\": \"" << JsonEscape(geometry.name) << "\",\n";
  os << "  \"gas_name\": \"" << JsonEscape(opt.gasName) << "\",\n";
  os << "  \"gas_file\": \"" << JsonEscape(opt.gasFile) << "\",\n";
  os << "  \"sense_voltage_V\": " << opt.senseVoltageV << ",\n";
  os << "  \"field_voltage_V\": " << opt.fieldVoltageV << ",\n";
  os << "  \"single_electron_avalanche\": " << (opt.singleElectronAvalanche ? "true" : "false") << ",\n";
  os << "  \"seed_catalog_only\": " << (opt.seedCatalogOnly ? "true" : "false") << ",\n";
  os << "  \"seed_catalog_filename\": \"" << JsonEscape(opt.seedCatalogFilename) << "\",\n";
  os << "  \"seed_catalog_input\": \"" << JsonEscape(opt.seedCatalogInput) << "\",\n";
  os << "  \"seed_start_idx\": " << opt.seedStartIdx << ",\n";
  os << "  \"seed_count\": " << opt.seedCount << ",\n";
  os << "  \"seed_x_cm\": " << opt.seedXcm << ",\n";
  os << "  \"seed_y_cm\": " << opt.seedYcm << ",\n";
  os << "  \"seed_z_cm\": " << opt.seedZcm << ",\n";
  os << "  \"seed_t_ns\": " << opt.seedTns << ",\n";
  os << "  \"seed_energy_eV\": " << opt.seedEnergyEv << ",\n";
  os << "  \"seed_dx\": " << opt.seedDx << ",\n";
  os << "  \"seed_dy\": " << opt.seedDy << ",\n";
  os << "  \"seed_dz\": " << opt.seedDz << ",\n";
  os << "  \"export_avalanche_endpoints\": " << (opt.exportAvalancheEndpoints ? "true" : "false") << ",\n";
  os << "  \"export_avalanche_collisions\": " << (opt.exportAvalancheCollisions ? "true" : "false") << ",\n";
  os << "  \"export_avalanche_drift_lines\": " << (opt.exportAvalancheDriftLines ? "true" : "false") << ",\n";
  os << "  \"avalanche_drift_line_source\": \"" << JsonEscape(opt.avalancheDriftLineSource) << "\",\n";
  os << "  \"avalanche_export_micro_only\": " << (opt.avalancheExportMicroOnly ? "true" : "false") << ",\n";
  os << "  \"x0_cm\": " << opt.x0Cm << ",\n";
  os << "  \"y0_cm\": " << opt.y0Cm << ",\n";
  os << "  \"z0_cm\": " << opt.z0Cm << ",\n";
  os << "  \"dx\": " << opt.dx << ",\n";
  os << "  \"dy\": " << opt.dy << ",\n";
  os << "  \"dz\": " << opt.dz << ",\n";
  os << "  \"track_length_cm\": " << opt.trackLengthCm << ",\n";
  os << "  \"safe_track_window\": {\n";
  os << "    \"valid\": " << (safe_window.valid ? "true" : "false") << ",\n";
  os << "    \"entry_x_cm\": " << safe_window.entryXcm << ",\n";
  os << "    \"entry_y_cm\": " << safe_window.entryYcm << ",\n";
  os << "    \"entry_z_cm\": " << safe_window.entryZcm << ",\n";
  os << "    \"exit_x_cm\": " << safe_window.exitXcm << ",\n";
  os << "    \"exit_y_cm\": " << safe_window.exitYcm << ",\n";
  os << "    \"exit_z_cm\": " << safe_window.exitZcm << ",\n";
  os << "    \"safe_length_cm\": " << safe_window.safeLengthCm << "\n";
  os << "  },\n";
  os << "  \"outer_radius_cm\": " << geometry.outer_radius_cm << ",\n";
  os << "  \"half_length_cm\": " << geometry.half_length_cm << ",\n";
  os << "  \"sensor_radius_cm\": " << geometry.sensor_radius_cm << ",\n";
  os << "  \"n_events\": " << opt.nEvents << ",\n";
  os << "  \"enable_mt\": " << (opt.enableMt ? "true" : "false") << ",\n";
  os << "  \"n_threads\": " << opt.nThreads << ",\n";
  os << "  \"n_wires_total\": " << geometry.wires.size() << ",\n";
  os << "  \"n_field_wires\": " << gcss::CountWiresWithRole(geometry, "field") << ",\n";
  os << "  \"n_sense_wires\": " << gcss::CountSenseWires(geometry) << ",\n";
  os << "  \"n_readout_wires\": " << gcss::CountReadoutWires(geometry) << ",\n";
  os << "  \"primary_readout_wire_label\": \"" 
     << JsonEscape(ResolvePrimaryReadoutWireLabel(geometry, opt)) << "\",\n";
  os << "  \"readout_wire_labels\": " << JoinJsonStringArray(readoutLabels) << ",\n";
  os << "  \"sense_wire_name\": \"" << JsonEscape(sense ? sense->name : "") << "\",\n";
  os << "  \"sense_wire_preset_name\": \"" << JsonEscape(sense ? sense->preset_name : "") << "\",\n";
  os << "  \"field_thresholds_kV_per_cm\": [";
  for (size_t i = 0; i < opt.fieldThresholdsVPerCm.size(); ++i) {
    if (i) os << ", ";
    os << opt.fieldThresholdsVPerCm[i] * 1.0e-3;
  }
  os << "],\n";
  os << "  \"radial_profiles\": [\n";
  for (size_t ip = 0; ip < profiles.size(); ++ip) {
    const auto& prof = profiles[ip];
    os << "    {\n";
    os << "      \"label\": \"" << JsonEscape(prof.label) << "\",\n";
    for (size_t it = 0; it < opt.fieldThresholdsVPerCm.size(); ++it) {
      const double thr = opt.fieldThresholdsVPerCm[it];
      os << "      \"radius_above_" << std::fixed << std::setprecision(0) << (thr * 1.0e-3)
         << "_kV_per_cm\": " << std::setprecision(17) << ThresholdRadiusFromProfile(prof, thr) << ",\n";
    }
    os << "      \"r_min_cm\": " << (prof.radius_cm.empty() ? 0.0 : prof.radius_cm.front()) << ",\n";
    os << "      \"r_max_cm\": " << (prof.radius_cm.empty() ? 0.0 : prof.radius_cm.back()) << ",\n";
    os << "      \"E_at_r_min_V_per_cm\": " << (prof.field_V_per_cm.empty() ? 0.0 : prof.field_V_per_cm.front()) << ",\n";
    os << "      \"E_at_r_max_V_per_cm\": " << (prof.field_V_per_cm.empty() ? 0.0 : prof.field_V_per_cm.back()) << "\n";
    os << "    }";
    if (ip + 1 != profiles.size()) os << ",";
    os << "\n";
  }
  os << "  ],\n";
  os << "  \"exports\": {\n";
  os << "    \"avalanche_endpoints_csv\": \""
     << JsonEscape((outdir / opt.avalancheEndpointsFilename).string()) << "\",\n";
  os << "    \"avalanche_collisions_jsonl\": \""
     << JsonEscape((outdir / opt.avalancheCollisionsFilename).string()) << "\",\n";
  os << "    \"avalanche_drift_lines_jsonl\": \""
     << JsonEscape((outdir / opt.avalancheDriftLinesFilename).string()) << "\",\n";
  os << "    \"micro_point_fields_included\": true,\n";
  os << "    \"geometry_header_included\": true,\n";
  os << "    \"drift_line_export_included\": "
     << (opt.exportAvalancheDriftLines ? "true" : "false") << ",\n";
  os << "    \"drift_line_source\": \""
     << JsonEscape(opt.avalancheDriftLineSource) << "\"\n";
  os << "  },\n";
  os << "  \"plots\": {\n";
  os << "    \"cell_geometry\": \"" << JsonEscape((outdir / "cell_geometry.png").string()) << "\",\n";
  os << "    \"equipotential_contours\": \"" << JsonEscape((outdir / "equipotential_contours.png").string()) << "\",\n";
  os << "    \"field_magnitude_log10\": \"" << JsonEscape((outdir / "field_magnitude_log10.png").string()) << "\",\n";
  os << "    \"potential_map\": \"" << JsonEscape((outdir / "potential_map.png").string()) << "\",\n";
  os << "    \"field_lines\": \"" << JsonEscape((outdir / "field_lines.png").string()) << "\",\n";
  os << "    \"electron_drift_lines\": \"" << JsonEscape((outdir / "electron_drift_lines.png").string()) << "\",\n";
  os << "    \"electron_avalanche_lines\": \"" 
     << JsonEscape((outdir / "electron_avalanche_lines.png").string()) << "\",\n";
  os << "    \"radial_field_profiles_raw\": \"" 
     << JsonEscape((outdir / "radial_field_profiles_raw.png").string()) << "\",\n";
  os << "    \"radial_field_profiles_compensated\": \"" 
     << JsonEscape((outdir / "radial_field_profiles_compensated.png").string()) << "\",\n";
  os << "    \"radial_field_directional_spread\": \"" 
     << JsonEscape((outdir / "radial_field_directional_spread.png").string()) << "\",\n";
  os << "    \"threshold_radius_map\": \"" << JsonEscape((outdir / "threshold_radius_map.png").string()) << "\"\n";
  os << "  }\n";
  os << "}\n";
}

}  // namespace

int main(int argc, char* argv[]) {
  try {
    const auto opt = ParseArgs(argc, argv);

    if (opt.verbose) {
      if (opt.seedCatalogOnly) {
        std::cout << "[field-debug] seed-catalog-only mode enabled, output="
                  << opt.seedCatalogFilename << "\n";
      }
      if (!opt.seedCatalogInput.empty()) {
        std::cout << "[field-debug] seed-replay mode enabled, input="
                  << opt.seedCatalogInput
                  << " seed_start_idx=" << opt.seedStartIdx
                  << " seed_count=" << opt.seedCount
                  << "\n";
      }
    }
    EnsureDir(opt.outputDir);

    if (opt.batch) gROOT->SetBatch(kTRUE);
    ConfigureStyle();

    auto gas = MakeGas(opt);
    const GeometryPreset geometry = ResolveGeometryFromOptions(opt);
    if (opt.listReadoutWires) {
      std::cout << "Geometry: " << geometry.name << "\n";
      std::cout << "Primary readout: "
                << ResolvePrimaryReadoutWireLabel(geometry, opt) << "\n";
      std::cout << "Readout wires:\n";
      for (const auto& label : ResolveReadoutWireLabels(geometry)) {
        std::cout << "  " << label << "\n";
      }
      std::cout << "Sense wires:\n";
      for (const auto* wire : FindAllSenseWires(geometry)) {
        if (wire == nullptr) continue;
        std::cout << "  name=" << wire->name
                  << " readout_label="
                  << (!wire->readout_label.empty() ? wire->readout_label : wire->name)
                  << " preset=" << wire->preset_name
                  << " x_cm=" << wire->x_cm
                  << " y_cm=" << wire->y_cm
                  << "\n";
      }
      return 0;
    }
    const SafeTrackWindow safe_window = ComputeSafeTrackWindow(geometry, opt);

    Garfield::ComponentAnalyticField field;
    ConfigureField(opt, geometry, gas.get(), field);

    const std::vector<RadialProfile> profiles =
        opt.drawRadialProfiles ? BuildRadialProfiles(opt, geometry, field) : std::vector<RadialProfile>{};

    if (opt.verbose) PrintFieldSummary(opt, geometry, field, safe_window, profiles);

    const fs::path outdir(opt.outputDir);

    if (opt.exportAvalancheEndpoints) {
      RemoveIfExists(outdir / opt.avalancheEndpointsFilename);
    }
    if (opt.exportAvalancheCollisions) {
      RemoveIfExists(outdir / opt.avalancheCollisionsFilename);
    }
    if (opt.exportAvalancheDriftLines) {
      RemoveIfExists(outdir / opt.avalancheDriftLinesFilename);
    }
    if (opt.seedCatalogOnly) {
      RemoveIfExists(outdir / opt.seedCatalogFilename);
    }

    if (opt.seedCatalogOnly) {
      ExportSeedCatalogOnly(opt, geometry, field, safe_window, outdir);
      if (opt.writeJsonSummary) {
        WriteJsonSummary(opt, geometry, safe_window, profiles, outdir);
      }
      std::cout << "Wrote seed catalog to: "
                << (outdir / opt.seedCatalogFilename).string() << "\n";

      if (opt.batch) {
        std::cout.flush();
        std::cerr.flush();
        std::_Exit(0);
      }
      return 0;
    }

    if (opt.drawCell) MakeCellPlot(opt, field, safe_window, outdir);
    if (opt.drawEquipotentials) MakeEquipotentialPlot(opt, field, safe_window, outdir);
    if (opt.drawFieldMap) {
      MakeScalarMapPlot(opt, geometry, field, safe_window, outdir,
                        "hElog",
                        "log_{10}(|E| [V/cm]);x [cm];y [cm]",
                        "field_magnitude_log10",
                        true);
    }
    if (opt.drawPotentialMap) {
      MakeScalarMapPlot(opt, geometry, field, safe_window, outdir,
                        "hV",
                        "Potential [V];x [cm];y [cm]",
                        "potential_map",
                        false);
    }
    if (opt.drawFieldLines) MakeFieldLinesPlot(opt, geometry, field, safe_window, outdir);

    // The track-driven drift plot is not meaningful in seed-replay mode because
    // replay jobs are no longer generating seeds from TrackHeed inside this process.
    if (opt.drawDriftLines && opt.seedCatalogInput.empty()) {
      MakeDriftPlot(opt, geometry, field, gas.get(), safe_window, outdir);
    }

    if (opt.drawAvalancheLines || !opt.seedCatalogInput.empty()) {
      MakeAvalanchePlot(opt, geometry, field, gas.get(), safe_window, outdir);
    }

    if (opt.drawRadialProfiles) {
      WriteRadialProfilesCsv(outdir, profiles);
      WriteThresholdSummaryCsv(outdir, profiles, opt.fieldThresholdsVPerCm);
      MakeRadialFieldPlot(opt, profiles, opt.fieldThresholdsVPerCm, outdir);
      MakeThresholdRadiusPlot(opt, profiles, opt.fieldThresholdsVPerCm, outdir);
    }
    if (opt.writeJsonSummary) WriteJsonSummary(opt, geometry, safe_window, profiles, outdir);

    std::cout << "Wrote field debug plots to: " << outdir.string() << "\n";

    if (opt.batch) {
      std::cout.flush();
      std::cerr.flush();
      std::_Exit(0);
    }
    return 0;
  } catch (const std::exception& ex) {
    std::cerr << "field_debug_visualizer error: " << ex.what() << "\n";
    return 1;
  }
}