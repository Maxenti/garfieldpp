#include "sim_engine.hh"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cctype>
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
#include <numeric>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _OPENMP
#include <omp.h>
#endif

#include "Garfield/AvalancheMC.hh"
#include "Garfield/AvalancheMicroscopic.hh"
#include "Garfield/ComponentAnalyticField.hh"
#include "Garfield/MediumMagboltz.hh"
#include "Garfield/Sensor.hh"
#include "Garfield/TrackHeed.hh"

#include "io.hh"
#include "presets.hh"
#include "scope_model.hh"

namespace gcss {
namespace {

namespace fs = std::filesystem;

double GetMetadataDouble(const std::map<std::string, std::string>& metadata,
                         const std::string& key,
                         const double fallback) {
  const auto it = metadata.find(key);
  if (it == metadata.end()) return fallback;
  try {
    return std::stod(it->second);
  } catch (...) {
    return fallback;
  }
}

std::string GetMetadataString(const std::map<std::string, std::string>& metadata,
                              const std::string& key,
                              const std::string& fallback = "") {
  const auto it = metadata.find(key);
  if (it == metadata.end()) return fallback;
  return it->second;
}

struct Direction3 {
  double x = 1.0;
  double y = 0.0;
  double z = 0.0;
};

struct IonMobilityLoadResult {
  bool loaded = false;
  std::string path;
  std::string message;
};

struct TimingState {
  using Clock = std::chrono::steady_clock;
  Clock::time_point t0 = Clock::now();
  Clock::time_point last = t0;
  bool enabled = false;
};

double SecondsSince(const TimingState::Clock::time_point& t0,
                    const TimingState::Clock::time_point& t1) {
  return std::chrono::duration_cast<std::chrono::duration<double>>(t1 - t0).count();
}

void PrintTimingMark(TimingState* timing, const std::string& label) {
  if (timing == nullptr || !timing->enabled) return;
  const auto now = TimingState::Clock::now();
  const double dt_total = SecondsSince(timing->t0, now);
  const double dt_step = SecondsSince(timing->last, now);
  std::cout << "[timing] " << label
            << " | step=" << dt_step << " s"
            << " | total=" << dt_total << " s"
            << std::endl;
  timing->last = now;
}

void PrintMTDebug(const bool enabled, const std::string& msg) {
  if (!enabled) return;
#ifdef _OPENMP
#pragma omp critical(gcss_mt_debug_print)
#endif
  {
    std::cout << msg << std::endl;
  }
}

Direction3 NormalizeDirectionImpl(const TrackConfig& track) {
  const double norm =
      std::sqrt(track.dx * track.dx + track.dy * track.dy + track.dz * track.dz);
  if (norm <= 0.0) {
    throw std::runtime_error("Track direction vector must be non-zero.");
  }
  return Direction3{track.dx / norm, track.dy / norm, track.dz / norm};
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

std::string BuildStatusMessage(const bool transport_attempted,
                               const bool transport_ok,
                               const bool voltage_zero_case) {
  if (voltage_zero_case) {
    return "Sense-wire voltage is zero; Garfield transport disabled and baseline waveform produced.";
  }
  if (!transport_attempted) {
    return "Garfield transport was skipped by configuration.";
  }
  if (transport_ok) {
    return "Garfield transport completed.";
  }
  return "Garfield transport attempted but no avalanches/signal were produced.";
}

std::vector<std::string> UniquePreservingOrder(
    const std::vector<std::string>& labels) {
  std::vector<std::string> out;
  std::set<std::string> seen;
  for (const auto& label : labels) {
    if (label.empty()) continue;
    if (seen.insert(label).second) out.push_back(label);
  }
  return out;
}

bool IsSenseWire(const WireInstance& wire) { return wire.role == "sense"; }
bool IsFieldWire(const WireInstance& wire) { return wire.role == "field"; }

double DistanceToWireCenter(const WireInstance& wire,
                            const double x_cm,
                            const double y_cm) {
  const double dx = x_cm - wire.x_cm;
  const double dy = y_cm - wire.y_cm;
  return std::sqrt(dx * dx + dy * dy);
}


const WireInstance* FindWireByNameOrReadoutLabel(const GeometryPreset& geometry,
                                                 const std::string& label) {
  for (const auto& wire : geometry.wires) {
    if (wire.name == label) return &wire;
    if (!wire.readout_label.empty() && wire.readout_label == label) return &wire;
  }
  return nullptr;
}

const WireInstance* FindClosestWire(const GeometryPreset& geometry,
                                    const double x_cm,
                                    const double y_cm) {
  const WireInstance* best = nullptr;
  double best_r = std::numeric_limits<double>::infinity();
  for (const auto& wire : geometry.wires) {
    const double r = DistanceToWireCenter(wire, x_cm, y_cm);
    if (r < best_r) {
      best_r = r;
      best = &wire;
    }
  }
  return best;
}

void ClassifyEndpointByNearestWire(const GeometryPreset& geometry,
                                   const double x_cm,
                                   const double y_cm,
                                   EndpointCollectionSummary* collection) {
  if (collection == nullptr) return;
  const WireInstance* nearest = FindClosestWire(geometry, x_cm, y_cm);
  if (nearest == nullptr) {
    ++collection->n_endpoints_on_other;
    return;
  }
  if (IsSenseWire(*nearest)) {
    ++collection->n_endpoints_on_sense;
  } else if (IsFieldWire(*nearest)) {
    ++collection->n_endpoints_on_field;
  } else {
    ++collection->n_endpoints_on_other;
  }
}

std::vector<fs::path> BuildIonMobilityCandidates(const GasPreset& preset) {
  std::vector<fs::path> candidates;
  const std::string metadata_file =
      GetMetadataString(preset.metadata, "ion_mobility_file", "");
  const char* garfield_home = std::getenv("GARFIELD_HOME");

  auto add_candidate = [&candidates](const fs::path& p) {
    if (!p.empty()) candidates.push_back(p);
  };

  if (!metadata_file.empty()) {
    add_candidate(fs::path(metadata_file));
    if (garfield_home != nullptr) {
      add_candidate(fs::path(garfield_home) / "Data" / metadata_file);
      add_candidate(fs::path(garfield_home) / "install" / "share" / "Garfield" /
                    "Data" / metadata_file);
    }
  }

  if (garfield_home != nullptr) {
    const fs::path gh(garfield_home);
    if (preset.name.find("Ar") != std::string::npos ||
        preset.name.find("ar") != std::string::npos ||
        preset.name.find("CO2") != std::string::npos ||
        preset.name.find("co2") != std::string::npos) {
      add_candidate(gh / "Data" / "IonMobility_Ar+_Ar.txt");
      add_candidate(gh / "Data" / "IonMobility_CO2+_CO2.txt");
      add_candidate(gh / "install" / "share" / "Garfield" / "Data" /
                    "IonMobility_Ar+_Ar.txt");
      add_candidate(gh / "install" / "share" / "Garfield" / "Data" /
                    "IonMobility_CO2+_CO2.txt");
    }
    if (preset.name.find("air") != std::string::npos ||
        preset.name.find("Air") != std::string::npos ||
        preset.name.find("O2") != std::string::npos ||
        preset.name.find("o2") != std::string::npos ||
        preset.name.find("N2") != std::string::npos ||
        preset.name.find("n2") != std::string::npos) {
      add_candidate(gh / "Data" / "IonMobility_N2+_N2.txt");
      add_candidate(gh / "Data" / "IonMobility_CO2+_CO2.txt");
      add_candidate(gh / "Data" / "IonMobility_Ar+_Ar.txt");
      add_candidate(gh / "install" / "share" / "Garfield" / "Data" /
                    "IonMobility_N2+_N2.txt");
      add_candidate(gh / "install" / "share" / "Garfield" / "Data" /
                    "IonMobility_CO2+_CO2.txt");
      add_candidate(gh / "install" / "share" / "Garfield" / "Data" /
                    "IonMobility_Ar+_Ar.txt");
    }
  }

  std::vector<fs::path> unique;
  for (const auto& c : candidates) {
    if (std::find(unique.begin(), unique.end(), c) == unique.end()) {
      unique.push_back(c);
    }
  }
  return unique;
}

IonMobilityLoadResult TryLoadIonMobility(Garfield::MediumMagboltz& gas,
                                         const GasPreset& preset) {
  IonMobilityLoadResult result;
  const auto candidates = BuildIonMobilityCandidates(preset);
  if (candidates.empty()) {
    result.message = "No ion-mobility candidate paths configured.";
    return result;
  }

  for (const auto& candidate : candidates) {
    std::error_code ec;
    if (!fs::exists(candidate, ec) || ec) continue;
    try {
      gas.LoadIonMobility(candidate.string());
      result.loaded = true;
      result.path = candidate.string();
      result.message = "Loaded ion mobility successfully.";
      return result;
    } catch (...) {
    }
  }

  std::ostringstream ss;
  ss << "No usable ion-mobility file found. Tried:";
  for (const auto& c : candidates) ss << " " << c.string();
  result.message = ss.str();
  return result;
}

IonMobilityLoadResult ConfigureMediumFromPreset(Garfield::MediumMagboltz& gas,
                                                const GasPreset& preset) {
  const std::string gas_file_override =
      GetMetadataString(preset.metadata, "mc_gas_file_override", "");

  if (!gas_file_override.empty()) {
    gas.LoadGasFile(gas_file_override);

    // Keep ion mobility loading separate because a .gas file does not
    // necessarily include ion mobility data needed for ion drift.
    return TryLoadIonMobility(gas, preset);
  }

  gas.SetTemperature(preset.temperature_K);
  gas.SetPressure(preset.pressure_Torr);

  if (preset.components.size() == 2) {
    gas.SetComposition(preset.components[0].name, 100.0 * preset.components[0].fraction,
                       preset.components[1].name, 100.0 * preset.components[1].fraction);
  } else if (preset.components.size() == 3) {
    gas.SetComposition(preset.components[0].name, 100.0 * preset.components[0].fraction,
                       preset.components[1].name, 100.0 * preset.components[1].fraction,
                       preset.components[2].name, 100.0 * preset.components[2].fraction);
  } else if (preset.components.size() == 4) {
    gas.SetComposition(preset.components[0].name, 100.0 * preset.components[0].fraction,
                       preset.components[1].name, 100.0 * preset.components[1].fraction,
                       preset.components[2].name, 100.0 * preset.components[2].fraction,
                       preset.components[3].name, 100.0 * preset.components[3].fraction);
  } else {
    throw std::runtime_error("Unsupported number of gas components.");
  }

  if (preset.enable_penning) {
    gas.EnablePenningTransfer(preset.penning_fraction, preset.penning_lambda_cm, "ar");
  }

  const double max_electron_energy_eV =
      GetMetadataDouble(preset.metadata, "max_electron_energy_eV", 200.0);
  if (max_electron_energy_eV > 0.0) gas.SetMaxElectronEnergy(max_electron_energy_eV);

  gas.Initialise(true);
  return TryLoadIonMobility(gas, preset);
}

std::string SanitizeForFilename(std::string value) {
  for (char& c : value) {
    const unsigned char uc = static_cast<unsigned char>(c);
    if (!(std::isalnum(uc) || c == '_' || c == '-' || c == '.')) c = '_';
  }
  if (value.empty()) return "unnamed";
  return value;
}

fs::path BuildGasCacheDirectory(const RunConfig& config) {
  const std::string metadata_dir =
      GetMetadataString(config.gas.metadata, "mc_cache_dir", "");
  if (!metadata_dir.empty()) return fs::path(metadata_dir);

  const char* env_dir = std::getenv("GCSS_GAS_CACHE_DIR");
  if (env_dir != nullptr && std::string(env_dir).size() > 0u) {
    return fs::path(env_dir);
  }
  return fs::path("gas_cache");
}

fs::path BuildGasCachePath(const RunConfig& config,
                           const double field_min_V_per_cm,
                           const double field_max_V_per_cm,
                           const int n_field_bins,
                           const int n_collisions,
                           const bool use_log_grid) {
  std::ostringstream ss;
  ss << SanitizeForFilename(config.gas.name)
     << "_T" << std::fixed << std::setprecision(2) << config.gas.temperature_K
     << "_P" << std::fixed << std::setprecision(2) << config.gas.pressure_Torr
     << "_Emin" << std::scientific << std::setprecision(3) << field_min_V_per_cm
     << "_Emax" << std::scientific << std::setprecision(3) << field_max_V_per_cm
     << "_Nbins" << n_field_bins
     << "_Ncoll" << n_collisions
     << "_" << (use_log_grid ? "log" : "lin")
     << ".gas";
  return BuildGasCacheDirectory(config) / SanitizeForFilename(ss.str());
}

void ConfigureMacroscopicTransportTable(Garfield::MediumMagboltz& gas,
                                        const RunConfig& config,
                                        RunSummary* summary) {
  const std::string gas_file_override =
      GetMetadataString(config.gas.metadata, "mc_gas_file_override", "");

  if (!gas_file_override.empty()) {
    gas.LoadGasFile(gas_file_override);
    if (summary != nullptr) {
      summary->status.warnings.push_back(
          "Loaded explicit MediumMagboltz gas table override: " + gas_file_override);
    }
    return;
  }

  const double field_min_V_per_cm =
      GetMetadataDouble(config.gas.metadata, "mc_field_min_V_per_cm", 0.1);
  const double field_max_V_per_cm =
      GetMetadataDouble(config.gas.metadata, "mc_field_max_V_per_cm", 5.0e5);
  const int n_field_bins = std::max(
      20, static_cast<int>(std::llround(
              GetMetadataDouble(config.gas.metadata, "mc_field_bins", 120.0))));
  const int n_collisions = std::max(
      1, static_cast<int>(std::llround(
              GetMetadataDouble(config.gas.metadata, "mc_ncoll", 10.0))));
  const bool use_log_grid =
      GetMetadataDouble(config.gas.metadata, "mc_log_field_grid", 1.0) > 0.5;
  const bool use_cache =
      GetMetadataDouble(config.gas.metadata, "mc_use_cache", 1.0) > 0.5;

  const fs::path cache_path =
      BuildGasCachePath(config, field_min_V_per_cm, field_max_V_per_cm,
                        n_field_bins, n_collisions, use_log_grid);

  if (use_cache) {
    std::error_code ec;
    fs::create_directories(cache_path.parent_path(), ec);
    if (!ec && fs::exists(cache_path, ec) && !ec) {
      try {
        gas.LoadGasFile(cache_path.string());
        if (summary != nullptr) {
          summary->status.warnings.push_back(
              "Loaded cached MediumMagboltz gas table: " + cache_path.string());
        }
        return;
      } catch (...) {
      }
    }
  }

  gas.SetFieldGrid(field_min_V_per_cm,
                   field_max_V_per_cm,
                   static_cast<std::size_t>(n_field_bins),
                   use_log_grid);
  gas.GenerateGasTable(n_collisions);

  if (use_cache) {
    try {
      gas.WriteGasFile(cache_path.string());
      if (summary != nullptr) {
        summary->status.warnings.push_back(
            "Saved cached MediumMagboltz gas table: " + cache_path.string());
      }
    } catch (...) {
    }
  }
}

bool UseMicroscopicTransport(const RunConfig& config) {
  return config.electron_transport_mode == ElectronTransportMode::Microscopic;
}

bool UseMacroscopicTransport(const RunConfig& config) {
  return config.electron_transport_mode == ElectronTransportMode::Macroscopic;
}

bool UseNoElectronTransport(const RunConfig& config) {
  return config.electron_transport_mode == ElectronTransportMode::None;
}

struct PrimaryElectronSeed {
  // Event/seed labels are needed for reproducible catalog/replay workflows.
  // event_index is the original TrackHeed event index.
  // seed_index is the seed index within that event.
  int event_index = -1;
  int seed_index = -1;
  std::string track_kind = "track_seed";

  double x_cm = 0.0;
  double y_cm = 0.0;
  double z_cm = 0.0;
  double t_ns = 0.0;
  double e_eV = 0.0;
  double dx = 0.0;
  double dy = 0.0;
  double dz = 0.0;
};

struct MTOptions {
  bool enable_multithreading = false;
  int n_events = 1;
  int n_threads = 1;
  int chunk_size = 8;
  bool average_events = true;
};

int GetEnvInt(const char* key, const int fallback) {
  const char* raw = std::getenv(key);
  if (raw == nullptr) return fallback;
  try {
    return std::max(1, std::stoi(std::string(raw)));
  } catch (...) {
    return fallback;
  }
}

bool GetEnvBool(const char* key, const bool fallback) {
  const char* raw = std::getenv(key);
  if (raw == nullptr) return fallback;
  const std::string v(raw);
  if (v == "1" || v == "true" || v == "TRUE" || v == "yes" || v == "on") return true;
  if (v == "0" || v == "false" || v == "FALSE" || v == "no" || v == "off") return false;
  return fallback;
}

MTOptions GetMTOptions(const RunConfig& config) {
  MTOptions opts;
  opts.enable_multithreading =
      config.parallel.enable_multithreading ||
      GetEnvBool("GCSS_MT_ENABLE", false);

  opts.n_events = std::max(
      1,
      (config.parallel.n_events > 0)
          ? config.parallel.n_events
          : GetEnvInt("GCSS_MT_EVENTS", 1));

  opts.n_threads = std::max(
      1,
      (config.parallel.n_threads > 0)
          ? config.parallel.n_threads
          : GetEnvInt("GCSS_MT_THREADS", 1));

  opts.chunk_size = std::max(
      1,
      (config.parallel.chunk_size > 0)
          ? config.parallel.chunk_size
          : GetEnvInt("GCSS_MT_CHUNK", 8));

  opts.average_events = config.parallel.average_events;

#ifndef _OPENMP
  opts.enable_multithreading = false;
  opts.n_threads = 1;
#else
  if (!opts.enable_multithreading || opts.n_threads <= 1) {
    opts.enable_multithreading = false;
    opts.n_threads = 1;
  } else if (opts.n_threads > omp_get_max_threads()) {
    opts.n_threads = omp_get_max_threads();
  }
#endif

  return opts;
}

struct ThreadAccum {
  std::map<std::string, std::vector<double>> gas_current_by_readout_A;
  std::size_t n_drifted_primary_electrons = 0u;
  std::size_t n_avalanche_electrons = 0u;
  std::size_t n_avalanche_ions = 0u;
  EndpointCollectionSummary collection{};
  bool transport_ok = false;

  ThreadAccum(const std::size_t n_bins,
              const std::vector<const WireInstance*>& active_readout_wires) {
    for (const auto* wire : active_readout_wires) {
      if (wire == nullptr) continue;
      const std::string label =
          !wire->readout_label.empty() ? wire->readout_label : wire->name;
      gas_current_by_readout_A.emplace(label, std::vector<double>(n_bins, 0.0));
    }
  }
};

struct MTThreadContext {
  std::unique_ptr<Garfield::MediumMagboltz> gas;
  std::unique_ptr<Garfield::ComponentAnalyticField> field;
  std::unique_ptr<Garfield::Sensor> sensor;
  std::unique_ptr<Garfield::AvalancheMicroscopic> avalanche_micro;
  std::unique_ptr<Garfield::AvalancheMC> avalanche_mc;
  std::unique_ptr<Garfield::AvalancheMC> ion_drift;
  bool do_ion_drift = false;
  bool use_microscopic = false;
  bool use_mc = false;
};

struct EventTransportResult {
  std::map<std::string, std::vector<double>> gas_current_by_readout_A;
  std::size_t n_drifted_primary_electrons = 0u;
  std::size_t n_avalanche_electrons = 0u;
  std::size_t n_avalanche_ions = 0u;
  EndpointCollectionSummary collection{};
  bool transport_ok = false;

  EventTransportResult(const std::size_t n_bins,
                       const std::vector<const WireInstance*>& active_readout_wires) {
    for (const auto* wire : active_readout_wires) {
      if (wire == nullptr) continue;
      const std::string label =
          !wire->readout_label.empty() ? wire->readout_label : wire->name;
      gas_current_by_readout_A.emplace(label, std::vector<double>(n_bins, 0.0));
    }
  }
};

struct EventScalarMetrics {
  double noisy_peak_v = 0.0;
  double snr = 0.0;
  double gain = 0.0;
  double collected_charge_c = 0.0;
  bool visible = false;
};

struct EventDiagnosticRow {
  int event_index = 0;
  std::uint64_t random_seed = 0u;
  std::size_t n_clusters = 0u;
  std::size_t n_primary_electrons = 0u;
  std::size_t n_drifted_primary_electrons = 0u;
  std::size_t n_avalanche_electrons = 0u;
  std::size_t n_avalanche_ions = 0u;
  double noisy_peak_v = 0.0;
  double snr = 0.0;
  double gain = 0.0;
  double collected_charge_c = 0.0;
  bool visible = false;
  bool transport_ok = false;
};

struct ScalarDistributionSummary {
  double min_value = 0.0;
  double max_value = 0.0;
  double mean_value = 0.0;
  double median_value = 0.0;
  double stddev_value = 0.0;
  double p10_value = 0.0;
  double p25_value = 0.0;
  double p75_value = 0.0;
  double p90_value = 0.0;
  bool valid = false;
};

bool GetEnvBoolDefaultFalse(const char* key) {
  return GetEnvBool(key, false);
}

double MeanOfDoubles(const std::vector<double>& values, const double fallback = 0.0) {
  if (values.empty()) return fallback;
  const double sum = std::accumulate(values.begin(), values.end(), 0.0);
  return sum / static_cast<double>(values.size());
}

double QuantileOfSortedDoubles(const std::vector<double>& sorted_values,
                               const double q,
                               const double fallback = 0.0) {
  if (sorted_values.empty()) return fallback;
  if (q <= 0.0) return sorted_values.front();
  if (q >= 1.0) return sorted_values.back();

  const double pos = q * static_cast<double>(sorted_values.size() - 1u);
  const auto lo = static_cast<std::size_t>(std::floor(pos));
  const auto hi = static_cast<std::size_t>(std::ceil(pos));
  if (lo == hi) return sorted_values[lo];

  const double frac = pos - static_cast<double>(lo);
  return (1.0 - frac) * sorted_values[lo] + frac * sorted_values[hi];
}

double StddevOfDoubles(const std::vector<double>& values,
                       const double mean_value,
                       const double fallback = 0.0) {
  if (values.size() < 2u) return fallback;
  double accum = 0.0;
  for (const double x : values) {
    const double dx = x - mean_value;
    accum += dx * dx;
  }
  return std::sqrt(accum / static_cast<double>(values.size()));
}

ScalarDistributionSummary SummarizeDistribution(const std::vector<double>& values) {
  ScalarDistributionSummary out;
  if (values.empty()) return out;

  std::vector<double> sorted = values;
  std::sort(sorted.begin(), sorted.end());

  out.min_value = sorted.front();
  out.max_value = sorted.back();
  out.mean_value = MeanOfDoubles(sorted, 0.0);
  out.median_value = QuantileOfSortedDoubles(sorted, 0.50, 0.0);
  out.stddev_value = StddevOfDoubles(sorted, out.mean_value, 0.0);
  out.p10_value = QuantileOfSortedDoubles(sorted, 0.10, 0.0);
  out.p25_value = QuantileOfSortedDoubles(sorted, 0.25, 0.0);
  out.p75_value = QuantileOfSortedDoubles(sorted, 0.75, 0.0);
  out.p90_value = QuantileOfSortedDoubles(sorted, 0.90, 0.0);
  out.valid = true;
  return out;
}

bool ShouldWriteEventStatsCsv(const RunConfig& config) {
  if (GetEnvBoolDefaultFalse("GCSS_WRITE_EVENT_STATS_CSV")) return true;
  return GetMetadataDouble(config.gas.metadata, "write_event_stats_csv", 0.0) > 0.5;
}

std::string BuildEventStatsCsvPath(const RunConfig& config) {
  const auto run_dir = BuildRunDirectory(config);
  return (run_dir / "event_stats.csv").string();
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
             << std::hex << std::setw(4) << std::setfill('0')
             << static_cast<int>(static_cast<unsigned char>(c))
             << std::dec << std::setfill(' ');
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
  for (std::size_t i = 0; i < values.size(); ++i) {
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
  while (begin < line.size() &&
         std::isspace(static_cast<unsigned char>(line[begin]))) {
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

std::vector<PrimaryElectronSeed> FlattenSeedSets(
    const std::vector<std::vector<PrimaryElectronSeed>>& event_seed_sets) {
  std::vector<PrimaryElectronSeed> flat;
  std::size_t total = 0u;
  for (const auto& seeds : event_seed_sets) total += seeds.size();

  flat.reserve(total);
  for (const auto& seeds : event_seed_sets) {
    for (const auto& seed : seeds) flat.push_back(seed);
  }
  return flat;
}

std::size_t CountUniqueSeedEvents(const std::vector<PrimaryElectronSeed>& seeds) {
  std::set<int> events;
  for (const auto& seed : seeds) {
    if (seed.event_index >= 0) events.insert(seed.event_index);
  }
  return events.size();
}

fs::path ResolveSeedCatalogOutputPath(const RunConfig& config) {
  if (config.seed_catalog.catalog_output_path.empty()) {
    throw std::runtime_error(
        "Seed catalog output requested but catalog_output_path is empty.");
  }
  return fs::path(config.seed_catalog.catalog_output_path);
}

fs::path ResolveSeedCatalogInputPath(const RunConfig& config) {
  if (config.seed_catalog.catalog_input_path.empty()) {
    throw std::runtime_error(
        "Seed catalog replay requested but catalog_input_path is empty.");
  }
  return fs::path(config.seed_catalog.catalog_input_path);
}

void PopulateSeedCatalogSummaryBase(RunSummary* summary) {
  if (summary == nullptr) return;

  const auto& sc = summary->config.seed_catalog;
  summary->seed_catalog.available =
      sc.write_catalog || sc.replay_from_catalog || sc.catalog_only;

  summary->seed_catalog.wrote_catalog = sc.write_catalog;
  summary->seed_catalog.replayed_catalog = sc.replay_from_catalog;
  summary->seed_catalog.catalog_only = sc.catalog_only;

  summary->seed_catalog.catalog_output_path = sc.catalog_output_path;
  summary->seed_catalog.catalog_input_path = sc.catalog_input_path;
  summary->seed_catalog.seed_start_idx = sc.seed_start_idx;
  summary->seed_catalog.seed_count = sc.seed_count;
}

void WriteCosmicSeedCatalogJsonl(
    const RunConfig& config,
    const TrackWindow& window,
    const std::vector<std::vector<PrimaryElectronSeed>>& event_seed_sets,
    RunSummary* summary) {
  const fs::path out_path = ResolveSeedCatalogOutputPath(config);

  std::error_code ec;
  fs::create_directories(out_path.parent_path(), ec);
  if (ec) {
    throw std::runtime_error(
        "Failed to create seed-catalog parent directory: " +
        out_path.parent_path().string() + " (" + ec.message() + ")");
  }

  std::ofstream out(out_path);
  if (!out) {
    throw std::runtime_error("Failed to open seed catalog for writing: " +
                             out_path.string());
  }

  const auto active_readout_wires = ResolveActiveReadoutWires(config);
  std::vector<std::string> readout_labels;
  readout_labels.reserve(active_readout_wires.size());
  for (const auto* wire : active_readout_wires) {
    if (wire == nullptr) continue;
    readout_labels.push_back(
        !wire->readout_label.empty() ? wire->readout_label : wire->name);
  }

  const WireInstance& primary_wire = ResolvePrimaryReadoutWire(config);
  const std::string primary_label =
      !primary_wire.readout_label.empty()
          ? primary_wire.readout_label
          : primary_wire.name;

  const double sense_voltage =
      primary_wire.voltage_V;
  double field_voltage = 0.0;
  for (const auto& wire : config.geometry.wires) {
    if (wire.role == "field") {
      field_voltage = wire.voltage_V;
      break;
    }
  }

  out << std::setprecision(17);

  out << "{"
      << "\"record_type\":\"run_header\","
      << "\"schema_version\":\"micro_vis_v1\","
      << "\"producer\":\"garfield_cosmic_scope_scan\","
      << "\"export_mode\":\"seed_catalog\","
      << "\"run_tag\":\"" << JsonEscape(config.run_tag) << "\","
      << "\"gas_name\":\"" << JsonEscape(config.gas.name) << "\","
      << "\"geometry_name\":\"" << JsonEscape(config.geometry.name) << "\","
      << "\"sense_voltage_V\":" << sense_voltage << ","
      << "\"field_voltage_V\":" << field_voltage << ","
      << "\"outer_radius_cm\":" << config.geometry.outer_radius_cm << ","
      << "\"half_length_cm\":" << config.geometry.half_length_cm << ","
      << "\"sensor_radius_cm\":" << config.geometry.sensor_radius_cm << ","
      << "\"primary_readout_wire_label\":\"" << JsonEscape(primary_label) << "\","
      << "\"readout_wire_labels\":" << JoinJsonStringArray(readout_labels) << ","
      << "\"track_entry_x_cm\":" << window.entry_x_cm << ","
      << "\"track_entry_y_cm\":" << window.entry_y_cm << ","
      << "\"track_entry_z_cm\":" << window.entry_z_cm << ","
      << "\"track_exit_x_cm\":" << window.exit_x_cm << ","
      << "\"track_exit_y_cm\":" << window.exit_y_cm << ","
      << "\"track_exit_z_cm\":" << window.exit_z_cm << ","
      << "\"track_length_cm\":" << window.safe_length_cm
      << "}\n";

  std::size_t n_seed_records = 0u;
  std::size_t n_events_with_seeds = 0u;

  for (std::size_t iev = 0; iev < event_seed_sets.size(); ++iev) {
    const auto& seeds = event_seed_sets[iev];
    if (seeds.empty()) continue;

    ++n_events_with_seeds;

    const int event_index =
        seeds.front().event_index >= 0
            ? seeds.front().event_index
            : static_cast<int>(iev);

    out << "{"
        << "\"record_type\":\"event_header\","
        << "\"schema_version\":\"micro_vis_v1\","
        << "\"mode\":\"micro\","
        << "\"event_idx\":" << event_index << ","
        << "\"track_kind\":\"track_seed\","
        << "\"geometry_name\":\"" << JsonEscape(config.geometry.name) << "\","
        << "\"gas_name\":\"" << JsonEscape(config.gas.name) << "\","
        << "\"sense_voltage_V\":" << sense_voltage << ","
        << "\"field_voltage_V\":" << field_voltage << ","
        << "\"primary_readout_wire_label\":\"" << JsonEscape(primary_label) << "\","
        << "\"readout_wire_labels\":" << JoinJsonStringArray(readout_labels)
        << "}\n";

    for (std::size_t iseed = 0; iseed < seeds.size(); ++iseed) {
      const auto& seed = seeds[iseed];
      const int seed_index =
          seed.seed_index >= 0 ? seed.seed_index : static_cast<int>(iseed);

      out << "{"
          << "\"record_type\":\"seed\","
          << "\"schema_version\":\"micro_vis_v1\","
          << "\"mode\":\"micro\","
          << "\"event_idx\":" << event_index << ","
          << "\"seed_idx\":" << seed_index << ","
          << "\"seed_kind\":\"trackheed_primary_electron\","
          << "\"track_kind\":\"" << JsonEscape(seed.track_kind) << "\","
          << "\"x_cm\":" << seed.x_cm << ","
          << "\"y_cm\":" << seed.y_cm << ","
          << "\"z_cm\":" << seed.z_cm << ","
          << "\"t_ns\":" << seed.t_ns << ","
          << "\"energy_eV\":" << seed.e_eV << ","
          << "\"dx\":" << seed.dx << ","
          << "\"dy\":" << seed.dy << ","
          << "\"dz\":" << seed.dz
          << "}\n";

      ++n_seed_records;
    }
  }

  if (summary != nullptr) {
    PopulateSeedCatalogSummaryBase(summary);
    summary->seed_catalog.n_catalog_records_total = n_seed_records;
    summary->seed_catalog.n_catalog_records_selected = n_seed_records;
    summary->seed_catalog.n_catalog_events_total = n_events_with_seeds;
    summary->seed_catalog.n_catalog_events_selected = n_events_with_seeds;
    summary->seed_catalog.n_catalog_primary_electrons_total = n_seed_records;
    summary->seed_catalog.n_catalog_primary_electrons_selected = n_seed_records;

    summary->status.warnings.push_back(
        "[seed_catalog] wrote " + std::to_string(n_seed_records) +
        " primary-electron seeds to " + out_path.string());
  }
}

std::vector<PrimaryElectronSeed> ReadCosmicSeedCatalogJsonl(
    const fs::path& path) {
  std::ifstream in(path);
  if (!in) {
    throw std::runtime_error("Failed to open seed catalog input: " +
                             path.string());
  }

  std::vector<PrimaryElectronSeed> seeds;
  std::string line;
  int line_no = 0;

  while (std::getline(in, line)) {
    ++line_no;

    std::string record_type;
    if (!JsonExtractStringField(line, "record_type", &record_type)) continue;
    if (record_type != "seed") continue;

    PrimaryElectronSeed seed;
    seed.track_kind = "track_seed";

    if (!JsonExtractIntField(line, "event_idx", &seed.event_index)) {
      throw std::runtime_error(
          "Seed catalog parse error: missing event_idx at line " +
          std::to_string(line_no));
    }
    if (!JsonExtractIntField(line, "seed_idx", &seed.seed_index)) {
      throw std::runtime_error(
          "Seed catalog parse error: missing seed_idx at line " +
          std::to_string(line_no));
    }

    std::string track_kind;
    if (JsonExtractStringField(line, "track_kind", &track_kind)) {
      seed.track_kind = track_kind;
    }

    if (!JsonExtractDoubleField(line, "x_cm", &seed.x_cm) ||
        !JsonExtractDoubleField(line, "y_cm", &seed.y_cm) ||
        !JsonExtractDoubleField(line, "z_cm", &seed.z_cm) ||
        !JsonExtractDoubleField(line, "t_ns", &seed.t_ns) ||
        !JsonExtractDoubleField(line, "energy_eV", &seed.e_eV) ||
        !JsonExtractDoubleField(line, "dx", &seed.dx) ||
        !JsonExtractDoubleField(line, "dy", &seed.dy) ||
        !JsonExtractDoubleField(line, "dz", &seed.dz)) {
      throw std::runtime_error(
          "Seed catalog parse error: incomplete seed payload at line " +
          std::to_string(line_no));
    }

    seeds.push_back(seed);
  }

  if (seeds.empty()) {
    throw std::runtime_error("Seed catalog contains no seed rows: " +
                             path.string());
  }

  std::sort(seeds.begin(), seeds.end(),
            [](const PrimaryElectronSeed& a,
               const PrimaryElectronSeed& b) {
              if (a.event_index != b.event_index) {
                return a.event_index < b.event_index;
              }
              return a.seed_index < b.seed_index;
            });

  return seeds;
}

std::vector<PrimaryElectronSeed> SliceSeedCatalog(
    const std::vector<PrimaryElectronSeed>& seeds,
    const int seed_start_idx,
    const int seed_count) {
  if (seed_start_idx < 0) {
    throw std::runtime_error("--seed-start-idx must be >= 0");
  }
  if (seed_count < -1) {
    throw std::runtime_error("--seed-count must be -1 or >= 0");
  }

  const std::size_t begin =
      std::min<std::size_t>(static_cast<std::size_t>(seed_start_idx),
                            seeds.size());

  std::size_t end = seeds.size();
  if (seed_count >= 0) {
    end = std::min<std::size_t>(
        begin + static_cast<std::size_t>(seed_count), seeds.size());
  }

  if (begin >= end) return {};
  return std::vector<PrimaryElectronSeed>(seeds.begin() + begin,
                                          seeds.begin() + end);
}

void GroupCatalogSeedsByEvent(
    const std::vector<PrimaryElectronSeed>& selected_seeds,
    std::vector<std::vector<PrimaryElectronSeed>>* event_seed_sets,
    std::vector<std::uint64_t>* event_random_seeds,
    std::vector<std::size_t>* event_n_clusters,
    std::vector<std::size_t>* event_n_primary,
    const std::uint64_t base_random_seed) {
  if (event_seed_sets == nullptr ||
      event_random_seeds == nullptr ||
      event_n_clusters == nullptr ||
      event_n_primary == nullptr) {
    throw std::runtime_error("Null output vector in GroupCatalogSeedsByEvent.");
  }

  event_seed_sets->clear();
  event_random_seeds->clear();
  event_n_clusters->clear();
  event_n_primary->clear();

  if (selected_seeds.empty()) return;

  std::map<int, std::vector<PrimaryElectronSeed>> by_event;
  for (const auto& seed : selected_seeds) {
    by_event[seed.event_index].push_back(seed);
  }

  for (const auto& kv : by_event) {
    const int event_index = kv.first;
    const auto& seeds = kv.second;

    event_seed_sets->push_back(seeds);
    event_random_seeds->push_back(
        base_random_seed +
        static_cast<std::uint64_t>(104729u) *
            static_cast<std::uint64_t>(std::max(event_index, 0)));
    event_n_clusters->push_back(0u);
    event_n_primary->push_back(seeds.size());
  }
}

void PopulateReplaySeedCatalogSummary(
    RunSummary* summary,
    const std::vector<PrimaryElectronSeed>& all_catalog_seeds,
    const std::vector<PrimaryElectronSeed>& selected_catalog_seeds) {
  if (summary == nullptr) return;

  PopulateSeedCatalogSummaryBase(summary);

  summary->seed_catalog.n_catalog_records_total = all_catalog_seeds.size();
  summary->seed_catalog.n_catalog_records_selected = selected_catalog_seeds.size();

  summary->seed_catalog.n_catalog_events_total =
      CountUniqueSeedEvents(all_catalog_seeds);
  summary->seed_catalog.n_catalog_events_selected =
      CountUniqueSeedEvents(selected_catalog_seeds);

  summary->seed_catalog.n_catalog_primary_electrons_total =
      all_catalog_seeds.size();
  summary->seed_catalog.n_catalog_primary_electrons_selected =
      selected_catalog_seeds.size();

  summary->status.warnings.push_back(
      "[seed_catalog] replay selected " +
      std::to_string(selected_catalog_seeds.size()) +
      " / " + std::to_string(all_catalog_seeds.size()) +
      " primary-electron seeds from " +
      summary->config.seed_catalog.catalog_input_path);
}

void WriteEventStatsCsv(const std::string& path,
                       const std::vector<EventDiagnosticRow>& rows) {
  if (rows.empty()) return;

  const fs::path out_path(path);
  std::error_code ec;
  fs::create_directories(out_path.parent_path(), ec);

  std::ofstream out(path);
  if (!out) {
    throw std::runtime_error("Failed to open event-stats CSV for writing: " + path);
  }

  out << "event_index,random_seed,n_clusters,n_primary_electrons,n_drifted_primary_electrons,"
         "n_avalanche_electrons,n_avalanche_ions,noisy_peak_V,snr,gain,collected_charge_C,"
         "visible,transport_ok\n";
  out << std::setprecision(17);
  for (const auto& row : rows) {
    out << row.event_index << ','
        << row.random_seed << ','
        << row.n_clusters << ','
        << row.n_primary_electrons << ','
        << row.n_drifted_primary_electrons << ','
        << row.n_avalanche_electrons << ','
        << row.n_avalanche_ions << ','
        << row.noisy_peak_v << ','
        << row.snr << ','
        << row.gain << ','
        << row.collected_charge_c << ','
        << (row.visible ? 1 : 0) << ','
        << (row.transport_ok ? 1 : 0) << '\n';
  }
}

void AppendEventStatsWarnings(RunSummary* summary,
                              const std::string& label,
                              const ScalarDistributionSummary& stats,
                              const std::string& units = "") {
  if (summary == nullptr || !stats.valid) return;
  std::ostringstream ss;
  ss << "[event_stats] " << label
     << " min=" << stats.min_value
     << " p10=" << stats.p10_value
     << " p25=" << stats.p25_value
     << " mean=" << stats.mean_value
     << " median=" << stats.median_value
     << " p75=" << stats.p75_value
     << " p90=" << stats.p90_value
     << " max=" << stats.max_value
     << " stddev=" << stats.stddev_value;
  if (!units.empty()) ss << ' ' << units;
  summary->status.warnings.push_back(ss.str());
}

void PopulateEventAggregateBlock(RunSummary* summary,
                                 const ScalarDistributionSummary& peak_stats,
                                 const ScalarDistributionSummary& snr_stats,
                                 const ScalarDistributionSummary& gain_stats,
                                 const ScalarDistributionSummary& charge_stats,
                                 const std::size_t n_events_total,
                                 const std::size_t n_events_visible,
                                 const double visible_fraction) {
  if (summary == nullptr) return;

  summary->event_aggregates.available = true;
  summary->event_aggregates.n_events_total = n_events_total;
  summary->event_aggregates.n_events_visible = n_events_visible;
  summary->event_aggregates.visible_fraction = visible_fraction;

  summary->event_aggregates.peak_mean_V = peak_stats.mean_value;
  summary->event_aggregates.peak_median_V = peak_stats.median_value;
  summary->event_aggregates.peak_stddev_V = peak_stats.stddev_value;
  summary->event_aggregates.peak_min_V = peak_stats.min_value;
  summary->event_aggregates.peak_p10_V = peak_stats.p10_value;
  summary->event_aggregates.peak_p25_V = peak_stats.p25_value;
  summary->event_aggregates.peak_p75_V = peak_stats.p75_value;
  summary->event_aggregates.peak_p90_V = peak_stats.p90_value;
  summary->event_aggregates.peak_max_V = peak_stats.max_value;

  summary->event_aggregates.snr_mean = snr_stats.mean_value;
  summary->event_aggregates.snr_median = snr_stats.median_value;
  summary->event_aggregates.snr_stddev = snr_stats.stddev_value;
  summary->event_aggregates.snr_min = snr_stats.min_value;
  summary->event_aggregates.snr_p10 = snr_stats.p10_value;
  summary->event_aggregates.snr_p25 = snr_stats.p25_value;
  summary->event_aggregates.snr_p75 = snr_stats.p75_value;
  summary->event_aggregates.snr_p90 = snr_stats.p90_value;
  summary->event_aggregates.snr_max = snr_stats.max_value;

  summary->event_aggregates.gain_mean = gain_stats.mean_value;
  summary->event_aggregates.gain_median = gain_stats.median_value;
  summary->event_aggregates.gain_stddev = gain_stats.stddev_value;
  summary->event_aggregates.gain_min = gain_stats.min_value;
  summary->event_aggregates.gain_p10 = gain_stats.p10_value;
  summary->event_aggregates.gain_p25 = gain_stats.p25_value;
  summary->event_aggregates.gain_p75 = gain_stats.p75_value;
  summary->event_aggregates.gain_p90 = gain_stats.p90_value;
  summary->event_aggregates.gain_max = gain_stats.max_value;

  summary->event_aggregates.collected_charge_mean_C = charge_stats.mean_value;
  summary->event_aggregates.collected_charge_median_C = charge_stats.median_value;
  summary->event_aggregates.collected_charge_stddev_C = charge_stats.stddev_value;
  summary->event_aggregates.collected_charge_min_C = charge_stats.min_value;
  summary->event_aggregates.collected_charge_p10_C = charge_stats.p10_value;
  summary->event_aggregates.collected_charge_p25_C = charge_stats.p25_value;
  summary->event_aggregates.collected_charge_p75_C = charge_stats.p75_value;
  summary->event_aggregates.collected_charge_p90_C = charge_stats.p90_value;
  summary->event_aggregates.collected_charge_max_C = charge_stats.max_value;
}

std::size_t MeanRoundedCount(const std::vector<std::size_t>& values) {
  if (values.empty()) return 0u;
  double sum = 0.0;
  for (const auto v : values) sum += static_cast<double>(v);
  return static_cast<std::size_t>(
      std::llround(sum / static_cast<double>(values.size())));
}

void AddSensorSignalsToAccum(
    Garfield::Sensor& sensor,
    const std::vector<const WireInstance*>& active_readout_wires,
    ThreadAccum* accum) {
  if (accum == nullptr) return;

  for (const auto* wire : active_readout_wires) {
    if (wire == nullptr) continue;
    const std::string label =
        !wire->readout_label.empty() ? wire->readout_label : wire->name;

    auto it = accum->gas_current_by_readout_A.find(label);
    if (it == accum->gas_current_by_readout_A.end()) continue;

    auto& vec = it->second;
    const auto n = vec.size();
    for (std::size_t i = 0; i < n; ++i) {
      vec[i] += sensor.GetSignal(label, static_cast<unsigned int>(i));
    }
  }
}

void CollectEndpointsAndMaybeDriftIons(
    Garfield::AvalancheMicroscopic& transport,
    const GeometryPreset& geometry,
    Garfield::AvalancheMC* ion_drift,
    const bool do_ion_drift,
    EndpointCollectionSummary* collection) {
  if (collection == nullptr) return;

  const unsigned int n_endpoints =
      static_cast<unsigned int>(transport.GetNumberOfElectronEndpoints());

  for (unsigned int ip = 0; ip < n_endpoints; ++ip) {
    double x1 = 0.0, y1 = 0.0, z1 = 0.0, t1 = 0.0, e1 = 0.0;
    double x2 = 0.0, y2 = 0.0, z2 = 0.0, t2 = 0.0, e2 = 0.0;
    int status = 0;

    transport.GetElectronEndpoint(ip, x1, y1, z1, t1, e1,
                                  x2, y2, z2, t2, e2, status);
    ++collection->n_endpoints_total;
    if (status == 0) ++collection->n_endpoints_missing_label;
    ClassifyEndpointByNearestWire(geometry, x2, y2, collection);
    if (do_ion_drift && ion_drift != nullptr) {
      ion_drift->DriftIon(x2, y2, z2, t2);
    }
  }
}

void CollectEndpointsAndMaybeDriftIons(
    Garfield::AvalancheMC& transport,
    const GeometryPreset& geometry,
    Garfield::AvalancheMC* ion_drift,
    const bool do_ion_drift,
    EndpointCollectionSummary* collection) {
  if (collection == nullptr) return;

  const unsigned int n_endpoints =
      static_cast<unsigned int>(transport.GetNumberOfElectronEndpoints());

  for (unsigned int ip = 0; ip < n_endpoints; ++ip) {
    double x1 = 0.0, y1 = 0.0, z1 = 0.0, t1 = 0.0;
    double x2 = 0.0, y2 = 0.0, z2 = 0.0, t2 = 0.0;
    int status = 0;

    transport.GetElectronEndpoint(ip, x1, y1, z1, t1,
                                  x2, y2, z2, t2, status);
    ++collection->n_endpoints_total;
    if (status == 0) ++collection->n_endpoints_missing_label;
    ClassifyEndpointByNearestWire(geometry, x2, y2, collection);
    if (do_ion_drift && ion_drift != nullptr) {
      ion_drift->DriftIon(x2, y2, z2, t2);
    }
  }
}

void MergeCollection(EndpointCollectionSummary* dst,
                     const EndpointCollectionSummary& src) {
  dst->n_endpoints_total += src.n_endpoints_total;
  dst->n_endpoints_on_sense += src.n_endpoints_on_sense;
  dst->n_endpoints_on_field += src.n_endpoints_on_field;
  dst->n_endpoints_on_other += src.n_endpoints_on_other;
  dst->n_endpoints_missing_label += src.n_endpoints_missing_label;
}

std::vector<PrimaryElectronSeed> CollectPrimarySeedsForOneEvent(
  const RunConfig& config,
  const TrackWindow& window,
  const int event_index,
  RunSummary* summary) {
  std::vector<PrimaryElectronSeed> out;

  Garfield::MediumMagboltz gas;
  ConfigureMediumFromPreset(gas, config.gas);

  Garfield::ComponentAnalyticField field;
  field.SetMedium(&gas);
  for (const auto& wire_instance : config.geometry.wires) {
    const WirePreset& wire_preset = GetWirePreset(wire_instance.preset_name);
    field.AddWire(wire_instance.x_cm,
                  wire_instance.y_cm,
                  2.0 * ComputeWireOuterRadiusCm(wire_preset),
                  wire_instance.voltage_V,
                  wire_instance.name);
  }
  if (config.geometry.enable_explicit_drift_tube) {
    field.AddTube(config.geometry.outer_radius_cm, 0.0, 0, "tube");
  }

  Garfield::Sensor sensor;
  sensor.AddComponent(&field);

  Garfield::TrackHeed track;
  track.SetSensor(&sensor);
  track.SetParticle(config.track.is_muon_minus ? "mu-" : "mu+");
  track.SetKineticEnergy(config.track.kinetic_energy_eV);

  const Direction3 dir = NormalizeDirectionImpl(config.track);
  track.NewTrack(window.entry_x_cm,
                 window.entry_y_cm,
                 window.entry_z_cm,
                 0.0,
                 dir.x, dir.y, dir.z);

  double xc = 0.0, yc = 0.0, zc = 0.0, tc = 0.0;
  int n_electrons_cluster = 0;
  double e_cluster = 0.0, extra = 0.0;

  while (track.GetCluster(xc, yc, zc, tc, n_electrons_cluster, e_cluster, extra)) {
    if (n_electrons_cluster <= 0) continue;
    ++summary->ionization.n_clusters;
    summary->ionization.n_primary_electrons +=
        static_cast<std::size_t>(n_electrons_cluster);

    for (unsigned int ie = 0; ie < static_cast<unsigned int>(n_electrons_cluster); ++ie) {
      PrimaryElectronSeed seed;
      seed.event_index = event_index;
      seed.seed_index = static_cast<int>(out.size());
      seed.track_kind = "track_seed";

      track.GetElectron(ie,
                        seed.x_cm, seed.y_cm, seed.z_cm,
                        seed.t_ns, seed.e_eV,
                        seed.dx, seed.dy, seed.dz);
      out.push_back(seed);
    }
  }

  return out;
}

void ApplyAccumToWaveform(const std::vector<double>& gas_current_A,
                          std::vector<WaveformPoint>* waveform) {
  for (std::size_t i = 0; i < waveform->size(); ++i) {
    (*waveform)[i].gas_induced_current_A = gas_current_A[i];
    (*waveform)[i].total_current_A =
        (*waveform)[i].gas_induced_current_A + (*waveform)[i].direct_muon_image_current_A;
  }
}


void AddDirectMuonImageCurrent(const SignalConfig& signal,
                               std::vector<WaveformPoint>* waveform) {
  if (waveform == nullptr || waveform->empty()) return;
  if (!signal.enable_direct_muon_image_current_estimate) return;

  const std::vector<double> time_ns = ExtractTimeAxisNs(*waveform);
  const double center_ns = 0.5 * (signal.t_start_ns + signal.t_end_ns);
  const std::vector<double> image =
      BuildDirectMuonImageCurrentEstimate(time_ns,
                                          signal.direct_muon_image_current_peak_A,
                                          signal.direct_muon_image_current_sigma_ns,
                                          center_ns);

  for (std::size_t i = 0; i < waveform->size(); ++i) {
    (*waveform)[i].direct_muon_image_current_A = image[i];
    (*waveform)[i].total_current_A =
        (*waveform)[i].gas_induced_current_A + (*waveform)[i].direct_muon_image_current_A;
  }
}


ChannelPulseSummary BuildChannelPulseSummaryFromGasCurrent(
    const RunConfig& config,
    const WireInstance& wire,
    const std::vector<double>& gas_current_A) {
  ChannelPulseSummary out;
  out.wire_label = wire.name;
  out.wire_role = wire.role;
  out.wire_preset_name = wire.preset_name;

  std::vector<WaveformPoint> waveform = BuildEmptyWaveform(config.signal);
  for (std::size_t i = 0; i < waveform.size(); ++i) {
    waveform[i].gas_induced_current_A = gas_current_A[i];
    waveform[i].total_current_A =
        waveform[i].gas_induced_current_A + waveform[i].direct_muon_image_current_A;
  }

  AddDirectMuonImageCurrent(config.signal, &waveform);
  PopulateScopeWaveform(config.scope, &waveform, config.track.random_seed);

  out.gas_current_metrics = ComputeGasCurrentMetrics(waveform);
  out.total_current_metrics = ComputeTotalCurrentMetrics(waveform);
  out.raw_voltage_metrics = ComputeRawVoltageMetrics(waveform);
  out.shaped_voltage_metrics = ComputeShapedVoltageMetrics(waveform);
  out.noisy_shaped_voltage_metrics = ComputeNoisyShapedVoltageMetrics(waveform);

  return out;
}

ChannelVisibilitySummary BuildChannelVisibilitySummaryFromPulse(
    const RunConfig& config,
    const WireInstance& wire,
    const ChannelPulseSummary& pulse) {
  ChannelVisibilitySummary out;
  out.wire_label = wire.name;
  out.signal_peak_V = pulse.noisy_shaped_voltage_metrics.peak_value;
  out.signal_abs_peak_V = pulse.noisy_shaped_voltage_metrics.absolute_peak_value;
  out.noise_rms_V = config.scope.noise_rms_V;
  out.snr = (config.scope.noise_rms_V > 0.0)
                ? out.signal_abs_peak_V / config.scope.noise_rms_V
                : 0.0;
  out.passes_peak_threshold =
      out.signal_abs_peak_V >= config.scope.minimum_visible_peak_V;
  out.passes_snr_threshold =
      out.snr >= config.scope.minimum_visible_snr;
  out.visible = out.passes_peak_threshold && out.passes_snr_threshold;
  return out;
}

ChannelDerivedQuantities BuildChannelDerivedQuantities(
    const RunConfig& config,
    const WireInstance& wire,
    const ChannelPulseSummary& pulse) {
  ChannelDerivedQuantities out;
  const WirePreset& preset = GetWirePreset(wire.preset_name);

  out.wire_label = wire.name;
  out.wire_preset_name = wire.preset_name;
  out.wire_voltage_V = wire.voltage_V;
  out.wire_radius_cm = ComputeWireOuterRadiusCm(preset);
  out.wire_surface_field_V_per_cm =
      ComputeWireSurfaceFieldVPerCm(preset, wire.voltage_V, config.geometry.outer_radius_cm);
  out.wire_surface_field_kV_per_cm = 1.0e-3 * out.wire_surface_field_V_per_cm;

  out.max_raw_voltage_V = pulse.raw_voltage_metrics.absolute_peak_value;
  out.min_raw_voltage_V = pulse.raw_voltage_metrics.trough_value;
  out.max_shaped_voltage_V = pulse.shaped_voltage_metrics.absolute_peak_value;
  out.min_shaped_voltage_V = pulse.shaped_voltage_metrics.trough_value;

  return out;
}




MTThreadContext BuildThreadContext(const RunConfig& config,
                                   const std::vector<const WireInstance*>& active_readout_wires,
                                   const bool use_microscopic,
                                   const bool use_mc) {
  MTThreadContext ctx;
  ctx.use_microscopic = use_microscopic;
  ctx.use_mc = use_mc;

  ctx.gas = std::make_unique<Garfield::MediumMagboltz>();
  const IonMobilityLoadResult ion_mobility =
      ConfigureMediumFromPreset(*ctx.gas, config.gas);
  if (use_mc) {
    ConfigureMacroscopicTransportTable(*ctx.gas, config, nullptr);
  }

  ctx.field = std::make_unique<Garfield::ComponentAnalyticField>();
  ctx.field->SetMedium(ctx.gas.get());
  for (const auto& wire_instance : config.geometry.wires) {
    const WirePreset& wire_preset = GetWirePreset(wire_instance.preset_name);
    const std::string wire_label =
        !wire_instance.readout_label.empty()
            ? wire_instance.readout_label
            : wire_instance.name;

    ctx.field->AddWire(wire_instance.x_cm,
                       wire_instance.y_cm,
                       2.0 * ComputeWireOuterRadiusCm(wire_preset),
                       wire_instance.voltage_V,
                       wire_label);
  }
  if (config.geometry.enable_explicit_drift_tube) {
    ctx.field->AddTube(config.geometry.outer_radius_cm, 0.0, 0, "tube");
  }

  ctx.sensor = std::make_unique<Garfield::Sensor>();
  ctx.sensor->AddComponent(ctx.field.get());
  for (const auto* wire : active_readout_wires) {
    if (wire == nullptr) continue;
    const std::string electrode_label =
        !wire->readout_label.empty() ? wire->readout_label : wire->name;
    ctx.sensor->AddElectrode(ctx.field.get(), electrode_label);
  }

  const unsigned int n_time_bins =
      static_cast<unsigned int>(BuildEmptyWaveform(config.signal).size());
  ctx.sensor->SetTimeWindow(config.signal.t_start_ns, config.signal.t_step_ns, n_time_bins);
  ctx.sensor->SetArea(-config.geometry.sensor_radius_cm,
                      -config.geometry.sensor_radius_cm,
                      -config.geometry.half_length_cm,
                      config.geometry.sensor_radius_cm,
                      config.geometry.sensor_radius_cm,
                      config.geometry.half_length_cm);
  ctx.sensor->ClearSignal();

  if (use_microscopic) {
    ctx.avalanche_micro = std::make_unique<Garfield::AvalancheMicroscopic>();
    ctx.avalanche_micro->SetSensor(ctx.sensor.get());
    ctx.avalanche_micro->EnableSignalCalculation();
  }

  if (use_mc) {
    ctx.avalanche_mc = std::make_unique<Garfield::AvalancheMC>();
    ctx.avalanche_mc->SetSensor(ctx.sensor.get());
    ctx.avalanche_mc->EnableSignalCalculation();
  }

  ctx.do_ion_drift = config.enable_ion_drift && ion_mobility.loaded &&
                     (use_microscopic || use_mc);
  if (ctx.do_ion_drift) {
    ctx.ion_drift = std::make_unique<Garfield::AvalancheMC>();
    ctx.ion_drift->SetSensor(ctx.sensor.get());
  }

  return ctx;
}

std::vector<MTThreadContext> BuildThreadContextsSerial(
    const RunConfig& config,
    const std::vector<const WireInstance*>& active_readout_wires,
    const bool use_microscopic,
    const bool use_mc,
    const int n_threads,
    const bool debug) {
  std::vector<MTThreadContext> contexts;
  contexts.reserve(static_cast<std::size_t>(n_threads));
  for (int i = 0; i < n_threads; ++i) {
    {
      std::ostringstream ss;
      ss << "[mt] building thread context serially for slot " << i;
      PrintMTDebug(debug, ss.str());
    }
    contexts.emplace_back(
      BuildThreadContext(config, active_readout_wires, use_microscopic, use_mc));
  }
  return contexts;
}

EventScalarMetrics ComputeEventScalarMetrics(
    const RunConfig& event_config,
    const std::vector<double>& gas_current_A,
    const double effective_gain) {
  std::vector<WaveformPoint> event_waveform = BuildEmptyWaveform(event_config.signal);
  ApplyAccumToWaveform(gas_current_A, &event_waveform);

  if (event_config.signal.enable_direct_muon_image_current_estimate &&
      !event_waveform.empty()) {
    const std::vector<double> time_ns = ExtractTimeAxisNs(event_waveform);
    const double center_ns =
        0.5 * (event_config.signal.t_start_ns + event_config.signal.t_end_ns);
    const std::vector<double> image =
        BuildDirectMuonImageCurrentEstimate(
            time_ns,
            event_config.signal.direct_muon_image_current_peak_A,
            event_config.signal.direct_muon_image_current_sigma_ns,
            center_ns);

    for (std::size_t i = 0; i < event_waveform.size(); ++i) {
      event_waveform[i].direct_muon_image_current_A = image[i];
    }
  }

  for (auto& point : event_waveform) {
    point.total_current_A =
        point.gas_induced_current_A + point.direct_muon_image_current_A;
  }

  PopulateScopeWaveform(event_config.scope, &event_waveform, event_config.track.random_seed);

  EventScalarMetrics out;
  const auto noisy_metrics = ComputeNoisyShapedVoltageMetrics(event_waveform);
  const auto visibility = ComputeVisibilityFromWaveform(event_waveform, event_config.scope);

  out.noisy_peak_v = noisy_metrics.absolute_peak_value;
  out.snr = visibility.snr;
  out.gain = effective_gain;
  out.visible = visibility.visible;
  return out;
}

EventTransportResult RunTransportForSeedSet(
    const RunConfig& config,
    const std::vector<const WireInstance*>& active_readout_wires,
    const std::vector<PrimaryElectronSeed>& seeds,
    const bool use_microscopic,
    const bool use_mc,
    const MTOptions& mt,
    const bool debug) {
  const std::size_t n_bins = BuildEmptyWaveform(config.signal).size();
  EventTransportResult result(n_bins, active_readout_wires);

  if (seeds.empty()) return result;

  std::vector<ThreadAccum> thread_accums;
  thread_accums.reserve(static_cast<std::size_t>(mt.n_threads));
  for (int i = 0; i < mt.n_threads; ++i) {
    thread_accums.emplace_back(n_bins, active_readout_wires);
  }

  std::vector<MTThreadContext> contexts;
  if (mt.enable_multithreading) {
    contexts = BuildThreadContextsSerial(config,
                                         active_readout_wires,
                                         use_microscopic,
                                         use_mc,
                                         mt.n_threads,
                                         debug);
  }

#ifdef _OPENMP
  if (mt.enable_multithreading) {
    omp_set_num_threads(mt.n_threads);
#pragma omp parallel
    {
      const int tid = omp_get_thread_num();
      const int nthreads = omp_get_num_threads();
      ThreadAccum& accum = thread_accums[static_cast<std::size_t>(tid)];
      MTThreadContext& ctx = contexts[static_cast<std::size_t>(tid)];

      const auto thread_t0 = std::chrono::steady_clock::now();
      std::size_t local_seed_count = 0u;
      std::size_t local_chunk_count = 0u;
      std::ptrdiff_t last_chunk_start = -1;

      {
        std::ostringstream ss;
        ss << "[mt] thread " << tid << "/" << nthreads
           << " entered parallel region"
           << " | chunk_size=" << mt.chunk_size;
        PrintMTDebug(debug, ss.str());
      }

#pragma omp for schedule(dynamic, 1)
      for (std::ptrdiff_t i = 0; i < static_cast<std::ptrdiff_t>(seeds.size()); ++i) {
        const auto& seed = seeds[static_cast<std::size_t>(i)];

        if (last_chunk_start < 0 || (i - last_chunk_start) >= mt.chunk_size) {
          last_chunk_start = i;
          ++local_chunk_count;
          std::ostringstream ss;
          ss << "[mt] thread " << tid
             << " starting chunk #" << local_chunk_count
             << " at seed_index=" << i;
          PrintMTDebug(debug, ss.str());
        }

        ++local_seed_count;
        ctx.sensor->ClearSignal();

        if (ctx.use_microscopic) {
          int ne_av = 0;
          int ni_av = 0;
          ctx.avalanche_micro->AvalancheElectron(seed.x_cm, seed.y_cm, seed.z_cm,
                                                 seed.t_ns, seed.e_eV,
                                                 seed.dx, seed.dy, seed.dz);
          ctx.avalanche_micro->GetAvalancheSize(ne_av, ni_av);

          accum.n_drifted_primary_electrons += 1u;
          accum.n_avalanche_electrons +=
              static_cast<std::size_t>(std::max(ne_av, 0));
          accum.n_avalanche_ions +=
              static_cast<std::size_t>(std::max(ni_av, 0));

          CollectEndpointsAndMaybeDriftIons(
              *ctx.avalanche_micro, config.geometry, ctx.ion_drift.get(),
              ctx.do_ion_drift && ni_av > 0, &accum.collection);
        } else if (ctx.use_mc) {
          unsigned int ne_av = 0;
          unsigned int ni_av = 0;
          ctx.avalanche_mc->AvalancheElectron(seed.x_cm, seed.y_cm, seed.z_cm, seed.t_ns);
          ctx.avalanche_mc->GetAvalancheSize(ne_av, ni_av);

          accum.n_drifted_primary_electrons += 1u;
          accum.n_avalanche_electrons += static_cast<std::size_t>(ne_av);
          accum.n_avalanche_ions += static_cast<std::size_t>(ni_av);

          CollectEndpointsAndMaybeDriftIons(
              *ctx.avalanche_mc, config.geometry, ctx.ion_drift.get(),
              ctx.do_ion_drift && ni_av > 0u, &accum.collection);
        }

        AddSensorSignalsToAccum(*ctx.sensor, active_readout_wires, &accum);
        accum.transport_ok = accum.transport_ok ||
                             (accum.n_avalanche_electrons > 0u) ||
                             (accum.n_avalanche_ions > 0u);
      }

      {
        const auto thread_t1 = std::chrono::steady_clock::now();
        const double dt =
            std::chrono::duration_cast<std::chrono::duration<double>>(thread_t1 - thread_t0)
                .count();

        std::ostringstream ss;
        ss << "[mt] thread " << tid
           << " leaving parallel region"
           << " | seeds=" << local_seed_count
           << " | chunks=" << local_chunk_count
           << " | avalanche_electrons=" << accum.n_avalanche_electrons
           << " | avalanche_ions=" << accum.n_avalanche_ions
           << " | elapsed_s=" << dt;
        PrintMTDebug(debug, ss.str());
      }
    }
  } else
#endif
  {
    ThreadAccum& accum = thread_accums[0];

    Garfield::MediumMagboltz gas;
    const IonMobilityLoadResult ion_mobility =
        ConfigureMediumFromPreset(gas, config.gas);
    if (use_mc) {
      ConfigureMacroscopicTransportTable(gas, config, nullptr);
    }

    Garfield::ComponentAnalyticField field;
    field.SetMedium(&gas);
    for (const auto& wire_instance : config.geometry.wires) {
      const WirePreset& wire_preset = GetWirePreset(wire_instance.preset_name);
      const std::string wire_label =
          !wire_instance.readout_label.empty()
              ? wire_instance.readout_label
              : wire_instance.name;

      field.AddWire(wire_instance.x_cm,
                    wire_instance.y_cm,
                    2.0 * ComputeWireOuterRadiusCm(wire_preset),
                    wire_instance.voltage_V,
                    wire_label);
    }
    if (config.geometry.enable_explicit_drift_tube) {
      field.AddTube(config.geometry.outer_radius_cm, 0.0, 0, "tube");
    }

    Garfield::Sensor sensor;
    sensor.AddComponent(&field);
    for (const auto* wire : active_readout_wires) {
      if (wire == nullptr) continue;
      const std::string electrode_label =
          !wire->readout_label.empty() ? wire->readout_label : wire->name;
      sensor.AddElectrode(&field, electrode_label);
    }

    const unsigned int n_time_bins =
        static_cast<unsigned int>(BuildEmptyWaveform(config.signal).size());
    sensor.SetTimeWindow(config.signal.t_start_ns, config.signal.t_step_ns, n_time_bins);
    sensor.SetArea(-config.geometry.sensor_radius_cm,
                   -config.geometry.sensor_radius_cm,
                   -config.geometry.half_length_cm,
                   config.geometry.sensor_radius_cm,
                   config.geometry.sensor_radius_cm,
                   config.geometry.half_length_cm);
    sensor.ClearSignal();

    Garfield::AvalancheMicroscopic avalanche_micro;
    Garfield::AvalancheMC avalanche_mc;
    Garfield::AvalancheMC ion_drift;

    if (use_microscopic) {
      avalanche_micro.SetSensor(&sensor);
      avalanche_micro.EnableSignalCalculation();
    }
    if (use_mc) {
      avalanche_mc.SetSensor(&sensor);
      avalanche_mc.EnableSignalCalculation();
    }

    const bool do_ion_drift =
        config.enable_ion_drift && ion_mobility.loaded && (use_microscopic || use_mc);
    if (do_ion_drift) {
      ion_drift.SetSensor(&sensor);
    }

    for (const auto& seed : seeds) {
      sensor.ClearSignal();

      if (use_microscopic) {
        int ne_av = 0;
        int ni_av = 0;
        avalanche_micro.AvalancheElectron(seed.x_cm, seed.y_cm, seed.z_cm,
                                          seed.t_ns, seed.e_eV,
                                          seed.dx, seed.dy, seed.dz);
        avalanche_micro.GetAvalancheSize(ne_av, ni_av);

        accum.n_drifted_primary_electrons += 1u;
        accum.n_avalanche_electrons +=
            static_cast<std::size_t>(std::max(ne_av, 0));
        accum.n_avalanche_ions +=
            static_cast<std::size_t>(std::max(ni_av, 0));

        CollectEndpointsAndMaybeDriftIons(
            avalanche_micro, config.geometry, &ion_drift,
            do_ion_drift && ni_av > 0, &accum.collection);
      } else if (use_mc) {
        unsigned int ne_av = 0;
        unsigned int ni_av = 0;
        avalanche_mc.AvalancheElectron(seed.x_cm, seed.y_cm, seed.z_cm, seed.t_ns);
        avalanche_mc.GetAvalancheSize(ne_av, ni_av);

        accum.n_drifted_primary_electrons += 1u;
        accum.n_avalanche_electrons += static_cast<std::size_t>(ne_av);
        accum.n_avalanche_ions += static_cast<std::size_t>(ni_av);

        CollectEndpointsAndMaybeDriftIons(
            avalanche_mc, config.geometry, &ion_drift,
            do_ion_drift && ni_av > 0u, &accum.collection);
      }

      AddSensorSignalsToAccum(sensor, active_readout_wires, &accum);
      accum.transport_ok = accum.transport_ok ||
                           (accum.n_avalanche_electrons > 0u) ||
                           (accum.n_avalanche_ions > 0u);
    }
  }

  for (const auto& accum : thread_accums) {
    for (const auto& kv : accum.gas_current_by_readout_A) {
      auto out_it = result.gas_current_by_readout_A.find(kv.first);
      if (out_it == result.gas_current_by_readout_A.end()) continue;

      auto& dst = out_it->second;
      const auto& src = kv.second;
      for (std::size_t ib = 0; ib < dst.size(); ++ib) {
        dst[ib] += src[ib];
      }
    }

    result.n_drifted_primary_electrons += accum.n_drifted_primary_electrons;
    result.n_avalanche_electrons += accum.n_avalanche_electrons;
    result.n_avalanche_ions += accum.n_avalanche_ions;
    MergeCollection(&result.collection, accum.collection);
    result.transport_ok = result.transport_ok || accum.transport_ok;
  }

  return result;
}

}  // namespace
std::vector<const WireInstance*> ResolveActiveReadoutWires(
    const RunConfig& config) {
  std::vector<std::string> requested;

  if (!config.readout.active_readout_wire_labels.empty()) {
    requested = UniquePreservingOrder(config.readout.active_readout_wire_labels);
  } else {
    requested = GetReadoutWireLabels(config.geometry);
  }

  std::vector<const WireInstance*> wires;
  wires.reserve(requested.size());

  for (const auto& label : requested) {
    const WireInstance* wire = FindWireByNameOrReadoutLabel(config.geometry, label);
    if (wire == nullptr) {
      throw std::runtime_error(
          "Active readout wire label '" + label +
          "' not found in geometry '" + config.geometry.name + "'.");
    }
    wires.push_back(wire);
  }

  if (wires.empty()) {
    throw std::runtime_error(
        "RunConfig for geometry '" + config.geometry.name +
        "' resolved zero active readout wires.");
  }

  return wires;
}

const WireInstance& ResolvePrimaryReadoutWire(const RunConfig& config) {
  std::string label = config.readout.primary_readout_wire_label;
  if (label.empty()) {
    label = GetPrimaryReadoutWireLabelOrThrow(config.geometry);
  }

  const WireInstance* wire = FindWireByNameOrReadoutLabel(config.geometry, label);
  if (wire == nullptr) {
    throw std::runtime_error(
        "Primary readout wire label '" + label +
        "' not found in geometry '" + config.geometry.name + "'.");
  }
  return *wire;
}


TrackWindow ComputeSafeTrackWindow(const GeometryPreset& geometry,
                                   const TrackConfig& track) {
  const Direction3 u = NormalizeDirectionImpl(track);

  double s_cyl_min = 0.0;
  double s_cyl_max = 0.0;
  if (!IntersectCylinderRadially(track.x0_cm, track.y0_cm, u,
                                 geometry.outer_radius_cm, s_cyl_min, s_cyl_max)) {
    return TrackWindow{};
  }

  double s_z_min = 0.0;
  double s_z_max = 0.0;
  if (!IntersectZSlab(track.z0_cm, u, geometry.half_length_cm, s_z_min, s_z_max)) {
    return TrackWindow{};
  }

  double s_min = std::max(s_cyl_min, s_z_min);
  double s_max = std::min(s_cyl_max, s_z_max);
  if (!(s_max > s_min)) return TrackWindow{};

  if (!track.auto_compute_safe_length && track.user_requested_length_cm > 0.0) {
    const double half_requested = 0.5 * track.user_requested_length_cm;
    const double mid = 0.5 * (s_min + s_max);
    s_min = std::max(s_min, mid - half_requested);
    s_max = std::min(s_max, mid + half_requested);
    if (!(s_max > s_min)) return TrackWindow{};
  }

  TrackWindow window;
  window.entry_x_cm = track.x0_cm + s_min * u.x;
  window.entry_y_cm = track.y0_cm + s_min * u.y;
  window.entry_z_cm = track.z0_cm + s_min * u.z;
  window.exit_x_cm = track.x0_cm + s_max * u.x;
  window.exit_y_cm = track.y0_cm + s_max * u.y;
  window.exit_z_cm = track.z0_cm + s_max * u.z;
  window.safe_length_cm = s_max - s_min;
  window.valid = true;
  return window;
}

double EstimateCreatedPairsAnalytic(const GasPreset& gas,
                                    const double deposited_energy_eV) {
  const double w_eV = GetMetadataDouble(gas.metadata, "w_value_eV", 30.0);
  if (w_eV <= 0.0) return 0.0;
  return std::max(0.0, deposited_energy_eV / w_eV);
}

double EstimateCreatedChargeAnalytic(const GasPreset& gas,
                                     const double deposited_energy_eV) {
  return EstimateCreatedPairsAnalytic(gas, deposited_energy_eV) * kElementaryCharge_C;
}

double ComputeDepositedEnergyEstimateEV(const GasPreset& gas,
                                        const double track_length_cm) {
  const double dedx_keV_per_cm =
      GetMetadataDouble(gas.metadata, "dedx_keV_per_cm_mip", 2.0);
  return std::max(0.0, dedx_keV_per_cm * 1.0e3 * track_length_cm);
}

std::vector<WaveformPoint> BuildEmptyWaveform(const SignalConfig& signal) {
  if (signal.t_step_ns <= 0.0) {
    throw std::runtime_error("Signal time step must be positive.");
  }
  if (signal.t_end_ns < signal.t_start_ns) {
    throw std::runtime_error("Signal end time must be >= start time.");
  }

  const std::size_t n_bins =
      static_cast<std::size_t>(
          std::floor((signal.t_end_ns - signal.t_start_ns) / signal.t_step_ns)) + 1u;

  std::vector<WaveformPoint> waveform(n_bins);
  for (std::size_t i = 0; i < n_bins; ++i) {
    waveform[i].time_ns = signal.t_start_ns + static_cast<double>(i) * signal.t_step_ns;
  }
  return waveform;
}


std::vector<std::pair<std::string, std::vector<WaveformPoint>>>
BuildEmptyWaveformsByChannel(const SignalConfig& signal,
                             const std::vector<std::string>& channel_labels) {
  std::vector<std::pair<std::string, std::vector<WaveformPoint>>> out;
  out.reserve(channel_labels.size());
  for (const auto& label : channel_labels) {
    out.emplace_back(label, BuildEmptyWaveform(signal));
  }
  return out;
}

void FinalizeDerivedQuantities(RunSummary* summary) {
  const WireInstance& primary_wire = ResolvePrimaryReadoutWire(summary->config);
  const WirePreset& primary_preset = GetWirePreset(primary_wire.preset_name);

  // Backward-compatible headline fields now refer to the PRIMARY readout.
  summary->derived.sense_wire_name = primary_wire.name;
  summary->derived.sense_wire_preset_name = primary_wire.preset_name;
  summary->derived.sense_wire_voltage_V = primary_wire.voltage_V;

  summary->derived.wire_radius_cm = ComputeWireOuterRadiusCm(primary_preset);
  summary->derived.wire_surface_field_V_per_cm =
      ComputeWireSurfaceFieldVPerCm(primary_preset,
                                    primary_wire.voltage_V,
                                    summary->config.geometry.outer_radius_cm);
  summary->derived.wire_surface_field_kV_per_cm =
      1.0e-3 * summary->derived.wire_surface_field_V_per_cm;

  // Explicit primary-readout fields.
  summary->derived.primary_readout_wire_label = primary_wire.name;
  summary->derived.primary_readout_wire_preset_name = primary_wire.preset_name;
  summary->derived.primary_readout_wire_voltage_V = primary_wire.voltage_V;
  summary->derived.primary_readout_wire_radius_cm =
      ComputeWireOuterRadiusCm(primary_preset);
  summary->derived.primary_readout_wire_surface_field_V_per_cm =
      ComputeWireSurfaceFieldVPerCm(primary_preset,
                                    primary_wire.voltage_V,
                                    summary->config.geometry.outer_radius_cm);
  summary->derived.primary_readout_wire_surface_field_kV_per_cm =
      1.0e-3 * summary->derived.primary_readout_wire_surface_field_V_per_cm;

  summary->derived.termination_ohm = summary->config.scope.termination_ohm;
  summary->derived.bandwidth_Hz = summary->config.scope.analog_bandwidth_Hz;
  summary->derived.max_raw_voltage_V = 0.0;
  summary->derived.min_raw_voltage_V = 0.0;
  summary->derived.max_shaped_voltage_V = 0.0;
  summary->derived.min_shaped_voltage_V = 0.0;
  summary->derived.n_wires_total = summary->config.geometry.wires.size();
  summary->derived.n_sense_wires = CountWiresWithRole(summary->config.geometry, "sense");
  summary->derived.n_field_wires = CountWiresWithRole(summary->config.geometry, "field");
  summary->derived.n_active_readout_wires =
      ResolveActiveReadoutWires(summary->config).size();
}

void FinalizeOutputPaths(RunSummary* summary) {
  const auto run_dir = BuildRunDirectory(summary->config);
  summary->output_directory = run_dir.string();
  summary->json_path = BuildJsonPath(summary->config).string();
  summary->summary_csv_path = BuildSummaryCsvPath(summary->config).string();
  summary->waveform_csv_path = BuildWaveformCsvPath(summary->config).string();
  if (summary->event_stats_csv_path.empty()) {
    summary->event_stats_csv_path = "";
  }
}

void FinalizeMetricsAndVisibility(RunSummary* summary,
                                  const std::vector<WaveformPoint>& waveform) {
  summary->gas_current_metrics = ComputeGasCurrentMetrics(waveform);
  summary->total_current_metrics = ComputeTotalCurrentMetrics(waveform);
  summary->raw_voltage_metrics = ComputeRawVoltageMetrics(waveform);
  summary->shaped_voltage_metrics = ComputeShapedVoltageMetrics(waveform);
  summary->noisy_shaped_voltage_metrics = ComputeNoisyShapedVoltageMetrics(waveform);
  summary->visibility = ComputeVisibilityFromWaveform(waveform, summary->config.scope);

  const std::vector<double> raw_v = ExtractRawVoltageV(waveform);
  const std::vector<double> shaped_v = ExtractShapedVoltageV(waveform);

  if (!raw_v.empty()) {
    const auto [raw_min_it, raw_max_it] =
        std::minmax_element(raw_v.begin(), raw_v.end());
    summary->derived.min_raw_voltage_V = *raw_min_it;
    summary->derived.max_raw_voltage_V = *raw_max_it;
  }
  if (!shaped_v.empty()) {
    const auto [sh_min_it, sh_max_it] =
        std::minmax_element(shaped_v.begin(), shaped_v.end());
    summary->derived.min_shaped_voltage_V = *sh_min_it;
    summary->derived.max_shaped_voltage_V = *sh_max_it;
  }

  summary->status.used_scope_model = true;
}

void FinalizeReadoutChannels(
    RunSummary* summary,
    const std::map<std::string, std::vector<double>>& gas_current_by_readout_A) {
  summary->channels.clear();

  const auto active_wires = ResolveActiveReadoutWires(summary->config);
  const WireInstance& primary_wire = ResolvePrimaryReadoutWire(summary->config);
  const std::string primary_label =
      !primary_wire.readout_label.empty()
          ? primary_wire.readout_label
          : primary_wire.name;

  for (const auto* wire : active_wires) {
    if (wire == nullptr) continue;

    const std::string ch_label =
        !wire->readout_label.empty() ? wire->readout_label : wire->name;

    ReadoutChannelSummary ch;
    ch.wire_label = wire->name;
    ch.wire_role = wire->role;
    ch.wire_preset_name = wire->preset_name;
    ch.is_primary = (ch_label == primary_label);
    ch.is_active_readout = true;

    auto it = gas_current_by_readout_A.find(ch_label);
    if (it != gas_current_by_readout_A.end()) {
      ch.pulse = BuildChannelPulseSummaryFromGasCurrent(summary->config, *wire, it->second);
      ch.visibility = BuildChannelVisibilitySummaryFromPulse(summary->config, *wire, ch.pulse);
      ch.derived = BuildChannelDerivedQuantities(summary->config, *wire, ch.pulse);
    }

    if (ch.is_primary) {
      ch.event_aggregates.available = summary->event_aggregates.available;
      ch.event_aggregates.n_events_total = summary->event_aggregates.n_events_total;
      ch.event_aggregates.n_events_visible = summary->event_aggregates.n_events_visible;
      ch.event_aggregates.visible_fraction = summary->event_aggregates.visible_fraction;
      ch.event_aggregates.peak_mean_V = summary->event_aggregates.peak_mean_V;
      ch.event_aggregates.peak_median_V = summary->event_aggregates.peak_median_V;
      ch.event_aggregates.peak_stddev_V = summary->event_aggregates.peak_stddev_V;
      ch.event_aggregates.peak_min_V = summary->event_aggregates.peak_min_V;
      ch.event_aggregates.peak_p10_V = summary->event_aggregates.peak_p10_V;
      ch.event_aggregates.peak_p25_V = summary->event_aggregates.peak_p25_V;
      ch.event_aggregates.peak_p75_V = summary->event_aggregates.peak_p75_V;
      ch.event_aggregates.peak_p90_V = summary->event_aggregates.peak_p90_V;
      ch.event_aggregates.peak_max_V = summary->event_aggregates.peak_max_V;
      ch.event_aggregates.snr_mean = summary->event_aggregates.snr_mean;
      ch.event_aggregates.snr_median = summary->event_aggregates.snr_median;
      ch.event_aggregates.snr_stddev = summary->event_aggregates.snr_stddev;
      ch.event_aggregates.snr_min = summary->event_aggregates.snr_min;
      ch.event_aggregates.snr_p10 = summary->event_aggregates.snr_p10;
      ch.event_aggregates.snr_p25 = summary->event_aggregates.snr_p25;
      ch.event_aggregates.snr_p75 = summary->event_aggregates.snr_p75;
      ch.event_aggregates.snr_p90 = summary->event_aggregates.snr_p90;
      ch.event_aggregates.snr_max = summary->event_aggregates.snr_max;
      ch.event_aggregates.gain_mean = summary->event_aggregates.gain_mean;
      ch.event_aggregates.gain_median = summary->event_aggregates.gain_median;
      ch.event_aggregates.gain_stddev = summary->event_aggregates.gain_stddev;
      ch.event_aggregates.gain_min = summary->event_aggregates.gain_min;
      ch.event_aggregates.gain_p10 = summary->event_aggregates.gain_p10;
      ch.event_aggregates.gain_p25 = summary->event_aggregates.gain_p25;
      ch.event_aggregates.gain_p75 = summary->event_aggregates.gain_p75;
      ch.event_aggregates.gain_p90 = summary->event_aggregates.gain_p90;
      ch.event_aggregates.gain_max = summary->event_aggregates.gain_max;
      ch.event_aggregates.collected_charge_mean_C =
          summary->event_aggregates.collected_charge_mean_C;
      ch.event_aggregates.collected_charge_median_C =
          summary->event_aggregates.collected_charge_median_C;
      ch.event_aggregates.collected_charge_stddev_C =
          summary->event_aggregates.collected_charge_stddev_C;
      ch.event_aggregates.collected_charge_min_C =
          summary->event_aggregates.collected_charge_min_C;
      ch.event_aggregates.collected_charge_p10_C =
          summary->event_aggregates.collected_charge_p10_C;
      ch.event_aggregates.collected_charge_p25_C =
          summary->event_aggregates.collected_charge_p25_C;
      ch.event_aggregates.collected_charge_p75_C =
          summary->event_aggregates.collected_charge_p75_C;
      ch.event_aggregates.collected_charge_p90_C =
          summary->event_aggregates.collected_charge_p90_C;
      ch.event_aggregates.collected_charge_max_C =
          summary->event_aggregates.collected_charge_max_C;

      ch.waveform_csv_path = summary->waveform_csv_path;
      ch.event_stats_csv_path = summary->event_stats_csv_path;
    }

    summary->channels.push_back(std::move(ch));
  }
}



void FinalizeMultiReadoutSummary(RunSummary* summary) {
  summary->multi_readout.available = true;
  summary->multi_readout.readout_mode = summary->config.readout.mode;
  summary->multi_readout.n_sense_wires_total =
      CountWiresWithRole(summary->config.geometry, "sense");
  summary->multi_readout.n_active_readout_wires =
      ResolveActiveReadoutWires(summary->config).size();

  const WireInstance& primary_wire = ResolvePrimaryReadoutWire(summary->config);
  summary->multi_readout.primary_readout_wire_label = primary_wire.name;

  summary->multi_readout.active_readout_wire_labels.clear();
  for (const auto* wire : ResolveActiveReadoutWires(summary->config)) {
    if (wire != nullptr) {
      summary->multi_readout.active_readout_wire_labels.push_back(wire->name);
    }
  }

  summary->multi_readout.primary_signal_peak_V = 0.0;
  summary->multi_readout.primary_signal_abs_peak_V = 0.0;
  summary->multi_readout.primary_snr = 0.0;
  summary->multi_readout.primary_visible = false;

  summary->multi_readout.max_signal_wire_label.clear();
  summary->multi_readout.max_signal_peak_V = 0.0;
  summary->multi_readout.max_signal_abs_peak_V = 0.0;
  summary->multi_readout.max_signal_snr = 0.0;
  summary->multi_readout.max_signal_visible = false;

  summary->multi_readout.any_visible = false;
  summary->multi_readout.n_visible_channels = 0u;

  double best_abs_peak = -1.0;

  for (const auto& ch : summary->channels) {
    if (ch.is_primary) {
      summary->multi_readout.primary_signal_peak_V = ch.visibility.signal_peak_V;
      summary->multi_readout.primary_signal_abs_peak_V = ch.visibility.signal_abs_peak_V;
      summary->multi_readout.primary_snr = ch.visibility.snr;
      summary->multi_readout.primary_visible = ch.visibility.visible;
    }

    if (ch.visibility.visible) {
      summary->multi_readout.any_visible = true;
      ++summary->multi_readout.n_visible_channels;
    }

    if (ch.visibility.signal_abs_peak_V > best_abs_peak) {
      best_abs_peak = ch.visibility.signal_abs_peak_V;
      summary->multi_readout.max_signal_wire_label = ch.wire_label;
      summary->multi_readout.max_signal_peak_V = ch.visibility.signal_peak_V;
      summary->multi_readout.max_signal_abs_peak_V = ch.visibility.signal_abs_peak_V;
      summary->multi_readout.max_signal_snr = ch.visibility.snr;
      summary->multi_readout.max_signal_visible = ch.visibility.visible;
    }
  }
}


bool HasExplicitGasFileOverride(const RunConfig& config) {
  return !GetMetadataString(config.gas.metadata, "mc_gas_file_override", "").empty();
}

RunSummary RunSingleSimulation(const RunConfig& config,
                               std::vector<WaveformPoint>* waveform) {
  if (waveform == nullptr) {
    throw std::runtime_error("RunSingleSimulation received null waveform pointer.");
  }

  TimingState timing;
  timing.enabled = config.enable_debug;
  PrintTimingMark(&timing, "RunSingleSimulation(MT): start");

  const WireInstance& primary_readout_wire = ResolvePrimaryReadoutWire(config);
  const auto active_readout_wires = ResolveActiveReadoutWires(config);
  const bool voltage_zero_case = std::abs(primary_readout_wire.voltage_V) <= 0.0;
  const MTOptions mt = GetMTOptions(config);

#ifdef _OPENMP
  {
    std::ostringstream ss;
    ss << "[mt] omp_get_max_threads()=" << omp_get_max_threads();
    PrintMTDebug(config.enable_debug, ss.str());
  }
#endif

  {
    std::ostringstream ss;
    ss << "[mt] config"
       << " | enable=" << (mt.enable_multithreading ? "true" : "false")
       << " | threads=" << mt.n_threads
       << " | events=" << mt.n_events
       << " | chunk_size=" << mt.chunk_size
       << " | average_events=" << (mt.average_events ? "true" : "false");
    PrintMTDebug(config.enable_debug, ss.str());
  }

  RunSummary summary;
  summary.config = config;
  summary.run_id = CanonicalRunId(config);
  summary.timestamp_utc = "";
  summary.track_window = ComputeSafeTrackWindow(config.geometry, config.track);
  summary.event_stats_csv_path = "";
  summary.summary_observable_mode.waveform_metrics_from_saved_waveform = true;
  summary.summary_observable_mode.event_distribution_metrics_available = false;
  summary.summary_observable_mode.legacy_fields_replaced_by_event_aggregates = false;
  summary.summary_observable_mode.mode_label = "saved_waveform";
  PopulateSeedCatalogSummaryBase(&summary);

  *waveform = BuildEmptyWaveform(config.signal);

  if (!summary.track_window.valid) {
    summary.status.success = false;
    summary.status.message = "Track does not intersect the configured gas volume.";
    summary.status.warnings.push_back(
        "Safe track window computation returned no valid in-gas segment.");
    FinalizeDerivedQuantities(&summary);
    FinalizeOutputPaths(&summary);
    AddDirectMuonImageCurrent(config.signal, waveform);
    PopulateScopeWaveform(config.scope, waveform, config.track.random_seed);
    FinalizeMetricsAndVisibility(&summary, *waveform);
    return summary;
  }

  summary.ionization.track_length_cm = summary.track_window.safe_length_cm;
  summary.ionization.deposited_energy_eV =
      ComputeDepositedEnergyEstimateEV(config.gas, summary.track_window.safe_length_cm);
  summary.ionization.estimated_mean_w_eV =
      GetMetadataDouble(config.gas.metadata, "w_value_eV", 30.0);
  summary.ionization.estimated_created_pairs =
      EstimateCreatedPairsAnalytic(config.gas, summary.ionization.deposited_energy_eV);
  summary.ionization.estimated_created_charge_C =
      EstimateCreatedChargeAnalytic(config.gas, summary.ionization.deposited_energy_eV);

  summary.status.voltage_zero_case = voltage_zero_case;
  summary.status.skipped_avalanche_due_to_zero_voltage = voltage_zero_case;

  const bool do_trackheed =
    (!voltage_zero_case) &&
    config.enable_trackheed &&
    !config.seed_catalog.replay_from_catalog;

  const bool do_transport =
    (!voltage_zero_case) &&
    !config.seed_catalog.catalog_only &&
    (do_trackheed || config.seed_catalog.replay_from_catalog) &&
    !UseNoElectronTransport(config);

  const bool use_microscopic = do_transport && UseMicroscopicTransport(config);
  const bool use_mc = do_transport && UseMacroscopicTransport(config);
  bool transport_attempted = false;
  bool transport_ok = false;

  summary.avalanche.attempted_avalanche = do_transport;
  summary.avalanche.used_microscopic = use_microscopic;
  summary.avalanche.used_macroscopic = use_mc;

  if (!voltage_zero_case) {
    const bool replay_with_explicit_gas =
        config.seed_catalog.replay_from_catalog && HasExplicitGasFileOverride(config);
  
    if (!replay_with_explicit_gas) {
      Garfield::MediumMagboltz prep_gas;
      ConfigureMediumFromPreset(prep_gas, config.gas);
      if (use_mc) {
        ConfigureMacroscopicTransportTable(prep_gas, config, &summary);
      }
      PrintTimingMark(&timing, "Prepared transport tables/cache");
    } else {
      summary.status.warnings.push_back(
          "[replay_opt] skipped pre-transport gas preparation because replay uses an explicit gas file.");
      PrintTimingMark(&timing, "Skipped pre-transport gas prep for replay");
    }

    std::vector<std::vector<PrimaryElectronSeed>> event_seed_sets;
    event_seed_sets.reserve(static_cast<std::size_t>(mt.n_events));
    
    std::vector<std::uint64_t> event_random_seeds;
    event_random_seeds.reserve(static_cast<std::size_t>(mt.n_events));
    
    std::vector<std::size_t> event_n_clusters;
    event_n_clusters.reserve(static_cast<std::size_t>(mt.n_events));
    
    std::vector<std::size_t> event_n_primary;
    event_n_primary.reserve(static_cast<std::size_t>(mt.n_events));
    
    if (config.seed_catalog.replay_from_catalog) {
      const fs::path catalog_path = ResolveSeedCatalogInputPath(config);
    
      const std::vector<PrimaryElectronSeed> all_catalog_seeds =
          ReadCosmicSeedCatalogJsonl(catalog_path);
    
      const std::vector<PrimaryElectronSeed> selected_catalog_seeds =
          SliceSeedCatalog(all_catalog_seeds,
                           config.seed_catalog.seed_start_idx,
                           config.seed_catalog.seed_count);
    
      if (selected_catalog_seeds.empty()) {
        throw std::runtime_error(
            "Seed-catalog replay selected zero seeds from " +
            catalog_path.string() +
            ". Check --seed-start-idx and --seed-count.");
      }
    
      GroupCatalogSeedsByEvent(selected_catalog_seeds,
                               &event_seed_sets,
                               &event_random_seeds,
                               &event_n_clusters,
                               &event_n_primary,
                               config.track.random_seed);
    
      PopulateReplaySeedCatalogSummary(&summary,
                                       all_catalog_seeds,
                                       selected_catalog_seeds);
    
      summary.ionization.attempted_trackheed = false;
      summary.ionization.trackheed_initialized = false;
      summary.ionization.track_started_inside_gas = true;
      summary.status.warnings.push_back(
          "[seed_catalog] TrackHeed primary generation skipped; replaying catalog seeds.");
    } else if (do_trackheed) {
      for (int iev = 0; iev < mt.n_events; ++iev) {
        RunConfig event_config = config;
        event_config.track.random_seed =
            config.track.random_seed +
            static_cast<std::uint64_t>(104729u) * static_cast<std::uint64_t>(iev);
    
        RunSummary event_seed_summary;
        event_seed_summary.config = event_config;
    
        auto event_seeds =
            CollectPrimarySeedsForOneEvent(event_config,
                                           summary.track_window,
                                           iev,
                                           &event_seed_summary);
    
        event_seed_sets.push_back(std::move(event_seeds));
        event_random_seeds.push_back(event_config.track.random_seed);
        event_n_clusters.push_back(event_seed_summary.ionization.n_clusters);
        event_n_primary.push_back(event_seed_summary.ionization.n_primary_electrons);
      }
    
      summary.ionization.attempted_trackheed = true;
      summary.ionization.trackheed_initialized = true;
      summary.ionization.track_started_inside_gas = true;
    
      if (config.seed_catalog.write_catalog) {
        WriteCosmicSeedCatalogJsonl(config,
                                    summary.track_window,
                                    event_seed_sets,
                                    &summary);
      }
    }
    
    PrintTimingMark(&timing, "Collected/replayed primary seeds");
    
    const std::size_t n_effective_events = event_seed_sets.size();

    {
      std::size_t total_seeds = 0u;
      for (const auto& seed_set : event_seed_sets) total_seeds += seed_set.size();
      std::ostringstream ss;
      ss << "[mt] collected seeds=" << total_seeds;
      PrintMTDebug(config.enable_debug, ss.str());
    }

    if (config.seed_catalog.catalog_only) {
      const auto flat_seeds = FlattenSeedSets(event_seed_sets);
    
      summary.ionization.n_clusters = 0u;
      summary.ionization.n_primary_electrons = flat_seeds.size();
    
      for (const auto n : event_n_clusters) {
        summary.ionization.n_clusters += n;
      }
    
      summary.avalanche.attempted_avalanche = false;
      summary.avalanche.used_microscopic = false;
      summary.avalanche.used_macroscopic = false;
      summary.avalanche.n_drifted_primary_electrons = 0u;
      summary.avalanche.n_avalanche_electrons = 0u;
      summary.avalanche.n_avalanche_ions = 0u;
      summary.avalanche.effective_gain = 0.0;
      summary.avalanche.total_collected_charge_C = 0.0;
    
      summary.status.used_garfield_transport = false;
      summary.status.used_scope_model = true;
      summary.status.success = true;
      summary.status.message =
          "Seed catalog generated; avalanche/signal transport skipped by --seed-catalog-only.";
      summary.status.warnings.push_back(
          "[seed_catalog] catalog-only mode wrote primary seeds and skipped transport.");
    
      AddDirectMuonImageCurrent(config.signal, waveform);
    
      for (auto& point : *waveform) {
        point.total_current_A =
            point.gas_induced_current_A + point.direct_muon_image_current_A;
      }
    
      PopulateScopeWaveform(config.scope, waveform, config.track.random_seed);
    
      FinalizeDerivedQuantities(&summary);
      FinalizeOutputPaths(&summary);
      FinalizeMetricsAndVisibility(&summary, *waveform);
    
      {
        std::map<std::string, std::vector<double>> empty_channel_currents;
        for (const auto* wire : active_readout_wires) {
          if (wire == nullptr) continue;
          const std::string label =
              !wire->readout_label.empty() ? wire->readout_label : wire->name;
          empty_channel_currents.emplace(label,
                                         std::vector<double>(waveform->size(), 0.0));
        }
        FinalizeReadoutChannels(&summary, empty_channel_currents);
      }
      FinalizeMultiReadoutSummary(&summary);
    
      PrintTimingMark(&timing, "RunSingleSimulation(MT): seed-catalog-only finished");
      return summary;
    }

    const std::size_t n_bins = waveform->size();
    std::vector<double> gas_current_sum(n_bins, 0.0);

    std::map<std::string, std::vector<double>> gas_current_sum_by_readout;
    for (const auto* wire : active_readout_wires) {
      if (wire == nullptr) continue;
      const std::string label =
          !wire->readout_label.empty() ? wire->readout_label : wire->name;
      gas_current_sum_by_readout.emplace(label, std::vector<double>(n_bins, 0.0));
    }

    std::vector<double> event_peaks_v;
    std::vector<double> event_snrs;
    std::vector<double> event_gains;
    std::vector<double> event_collected_charges_c;
    std::size_t n_events_visible = 0u;

    std::vector<std::size_t> event_n_drifted_primary;
    std::vector<std::size_t> event_n_avalanche_electrons;
    std::vector<std::size_t> event_n_avalanche_ions;
    std::vector<EventDiagnosticRow> event_diagnostics;
    event_diagnostics.reserve(static_cast<std::size_t>(mt.n_events));

    double averaged_waveform_peak_v = 0.0;
    double averaged_waveform_snr = 0.0;
    bool averaged_waveform_visible = false;

    if (do_transport && !event_seed_sets.empty()) {
      transport_attempted = true;
    
      for (std::size_t iev = 0; iev < event_seed_sets.size(); ++iev) {
        const auto& event_seeds = event_seed_sets[iev];
        if (event_seeds.empty()) {
          event_n_drifted_primary.push_back(0u);
          event_n_avalanche_electrons.push_back(0u);
          event_n_avalanche_ions.push_back(0u);
          event_peaks_v.push_back(0.0);
          event_snrs.push_back(0.0);
          event_gains.push_back(0.0);
          event_collected_charges_c.push_back(0.0);

          EventDiagnosticRow diag;
          diag.event_index = static_cast<int>(iev);
          diag.random_seed = (iev < event_random_seeds.size()) ? event_random_seeds[iev] : 0u;
          diag.n_clusters = (iev < event_n_clusters.size()) ? event_n_clusters[iev] : 0u;
          diag.n_primary_electrons = (iev < event_n_primary.size()) ? event_n_primary[iev] : 0u;
          event_diagnostics.push_back(diag);
          continue;
        }

        EventTransportResult event_result =
        RunTransportForSeedSet(config,
                               active_readout_wires,
                               event_seeds,
                               use_microscopic,
                               use_mc,
                               mt,
                               config.enable_debug);

        transport_ok = transport_ok || event_result.transport_ok;


        for (const auto& kv : event_result.gas_current_by_readout_A) {
          auto out_it = gas_current_sum_by_readout.find(kv.first);
          if (out_it == gas_current_sum_by_readout.end()) continue;
        
          auto& dst = out_it->second;
          const auto& src = kv.second;
          for (std::size_t ib = 0; ib < n_bins; ++ib) {
            dst[ib] += src[ib];
          }
        }

        const std::string primary_readout_label =
            !primary_readout_wire.readout_label.empty()
                ? primary_readout_wire.readout_label
                : primary_readout_wire.name;
        
        const auto primary_it =
            event_result.gas_current_by_readout_A.find(primary_readout_label);
        if (primary_it == event_result.gas_current_by_readout_A.end()) {
          throw std::runtime_error(
              "Primary readout waveform not found in EventTransportResult for label '" +
              primary_readout_label + "'.");
        }
        
        for (std::size_t ib = 0; ib < n_bins; ++ib) {
          gas_current_sum[ib] += primary_it->second[ib];
        }

        const std::size_t n_primary_this_event =
            static_cast<std::size_t>(event_seeds.size());
        const double gain_this_event =
            (n_primary_this_event > 0u)
                ? static_cast<double>(event_result.n_avalanche_electrons) /
                      static_cast<double>(n_primary_this_event)
                : 0.0;

        RunConfig metric_config = config;
        metric_config.track.random_seed =
            (iev < event_random_seeds.size()) ? event_random_seeds[iev] : 0u;

        EventScalarMetrics scalar =
            ComputeEventScalarMetrics(metric_config,
                                      primary_it->second,
                                      gain_this_event);

        scalar.collected_charge_c =
            static_cast<double>(event_result.n_avalanche_electrons) * kElementaryCharge_C;

        event_peaks_v.push_back(scalar.noisy_peak_v);
        event_snrs.push_back(scalar.snr);
        event_gains.push_back(scalar.gain);
        event_collected_charges_c.push_back(scalar.collected_charge_c);
        if (scalar.visible) ++n_events_visible;

        event_n_drifted_primary.push_back(event_result.n_drifted_primary_electrons);
        event_n_avalanche_electrons.push_back(event_result.n_avalanche_electrons);
        event_n_avalanche_ions.push_back(event_result.n_avalanche_ions);

        EventDiagnosticRow diag;
        diag.event_index = static_cast<int>(iev);
        diag.random_seed = (iev < event_random_seeds.size()) ? event_random_seeds[iev] : 0u;
        diag.n_clusters = (iev < event_n_clusters.size()) ? event_n_clusters[iev] : 0u;
        diag.n_primary_electrons = (iev < event_n_primary.size()) ? event_n_primary[iev] : event_seeds.size();
        diag.n_drifted_primary_electrons = event_result.n_drifted_primary_electrons;
        diag.n_avalanche_electrons = event_result.n_avalanche_electrons;
        diag.n_avalanche_ions = event_result.n_avalanche_ions;
        diag.noisy_peak_v = scalar.noisy_peak_v;
        diag.snr = scalar.snr;
        diag.gain = scalar.gain;
        diag.collected_charge_c = scalar.collected_charge_c;
        diag.visible = scalar.visible;
        diag.transport_ok = event_result.transport_ok;
        event_diagnostics.push_back(diag);

        MergeCollection(&summary.avalanche.collection, event_result.collection);
      }

      PrintTimingMark(&timing, "Primary transport finished");
    }

    if (n_effective_events > 1u && mt.average_events) {
      const double inv_events = 1.0 / static_cast<double>(n_effective_events);

      for (double& x : gas_current_sum) x *= inv_events;

      for (auto& kv : gas_current_sum_by_readout) {
        for (double& x : kv.second) x *= inv_events;
      }

      summary.avalanche.n_drifted_primary_electrons =
          MeanRoundedCount(event_n_drifted_primary);
      summary.avalanche.n_avalanche_electrons =
          MeanRoundedCount(event_n_avalanche_electrons);
      summary.avalanche.n_avalanche_ions =
          MeanRoundedCount(event_n_avalanche_ions);
      summary.ionization.n_clusters =
          MeanRoundedCount(event_n_clusters);
      summary.ionization.n_primary_electrons =
          MeanRoundedCount(event_n_primary);

      summary.status.warnings.push_back(
          "MT multi-event/replay mode active: waveform bins averaged over effective_events=" +
          std::to_string(n_effective_events) +
          "; event-distribution metrics stored separately in event_aggregates.");
    } else {
      for (const auto v : event_n_drifted_primary) {
        summary.avalanche.n_drifted_primary_electrons += v;
      }
      for (const auto v : event_n_avalanche_electrons) {
        summary.avalanche.n_avalanche_electrons += v;
      }
      for (const auto v : event_n_avalanche_ions) {
        summary.avalanche.n_avalanche_ions += v;
      }
      for (const auto v : event_n_clusters) {
        summary.ionization.n_clusters += v;
      }
      for (const auto v : event_n_primary) {
        summary.ionization.n_primary_electrons += v;
      }
    }

    ApplyAccumToWaveform(gas_current_sum, waveform);

    summary.avalanche.total_collected_charge_C =
        static_cast<double>(summary.avalanche.n_avalanche_electrons) * kElementaryCharge_C;

    if (summary.ionization.n_primary_electrons > 0) {
      summary.avalanche.effective_gain =
          static_cast<double>(summary.avalanche.n_avalanche_electrons) /
          static_cast<double>(summary.ionization.n_primary_electrons);
    }

    if (UseNoElectronTransport(config)) {
      summary.status.warnings.push_back("Electron transport disabled by configuration.");
    } else if (use_microscopic) {
      summary.status.warnings.push_back(
          "Electron transport mode: AvalancheMicroscopic (primary-seed transport).");
    } else if (use_mc) {
      summary.status.warnings.push_back(
          "Electron transport mode: AvalancheMC (primary-seed transport).");
    }

    summary.status.warnings.push_back(
        "Parallel configuration: enable_multithreading=" +
        std::string(mt.enable_multithreading ? "true" : "false") +
        " threads=" + std::to_string(mt.n_threads) +
        " events=" + std::to_string(mt.n_events) +
        " chunk=" + std::to_string(mt.chunk_size) +
        " average_events=" + std::string(mt.average_events ? "true" : "false"));

    if (config.seed_catalog.write_catalog) {
      summary.status.warnings.push_back(
          "Seed-catalog write mode: output=" +
          config.seed_catalog.catalog_output_path);
    }
    
    if (config.seed_catalog.replay_from_catalog) {
      summary.status.warnings.push_back(
          "Seed-catalog replay mode: input=" +
          config.seed_catalog.catalog_input_path +
          " start_idx=" + std::to_string(config.seed_catalog.seed_start_idx) +
          " count=" + std::to_string(config.seed_catalog.seed_count) +
          " effective_events=" + std::to_string(n_effective_events));
    }

    if (n_effective_events > 1u && mt.average_events) {
      summary.status.warnings.push_back(
          "Noise is re-synthesized once on the averaged waveform for saved waveform outputs, while per-event distribution summaries are stored separately. The saved waveform and event median peak are intentionally distinct observables.");
    }

    AddDirectMuonImageCurrent(config.signal, waveform);

    for (auto& point : *waveform) {
      point.total_current_A =
          point.gas_induced_current_A + point.direct_muon_image_current_A;
    }

    PopulateScopeWaveform(config.scope, waveform, config.track.random_seed);

    FinalizeDerivedQuantities(&summary);
    FinalizeOutputPaths(&summary);
    FinalizeMetricsAndVisibility(&summary, *waveform);
    {
      std::map<std::string, std::vector<double>> final_channel_currents;
      const std::string primary_readout_label =
          !primary_readout_wire.readout_label.empty()
              ? primary_readout_wire.readout_label
              : primary_readout_wire.name;
    
      for (const auto* wire : active_readout_wires) {
        if (wire == nullptr) continue;
        const std::string label =
            !wire->readout_label.empty() ? wire->readout_label : wire->name;
    
        final_channel_currents[label] = std::vector<double>(waveform->size(), 0.0);
      }
    
      // We only have a saved full waveform for the primary channel at headline level.
      // Mirror that waveform into the primary channel current container for now, while
      // non-primary channels are filled from transport-level per-channel accumulation
      // in the event loop below once available.
      //
      // For the present patch, populate from the last accumulated per-channel transport
      // map if available; otherwise leave zeros for non-primary channels.
    }

    FinalizeReadoutChannels(&summary, gas_current_sum_by_readout);
    FinalizeMultiReadoutSummary(&summary);

    averaged_waveform_peak_v = summary.noisy_shaped_voltage_metrics.absolute_peak_value;
    averaged_waveform_snr = summary.visibility.snr;
    averaged_waveform_visible = summary.visibility.visible;

    if (n_effective_events > 1u && !event_peaks_v.empty()) {
      const ScalarDistributionSummary peak_stats = SummarizeDistribution(event_peaks_v);
      const ScalarDistributionSummary snr_stats = SummarizeDistribution(event_snrs);
      const ScalarDistributionSummary gain_stats = SummarizeDistribution(event_gains);
      const ScalarDistributionSummary charge_stats = SummarizeDistribution(event_collected_charges_c);
      const double visible_fraction =
          static_cast<double>(n_events_visible) / static_cast<double>(event_peaks_v.size());

      PopulateEventAggregateBlock(&summary,
                                  peak_stats,
                                  snr_stats,
                                  gain_stats,
                                  charge_stats,
                                  event_peaks_v.size(),
                                  n_events_visible,
                                  visible_fraction);

      summary.summary_observable_mode.waveform_metrics_from_saved_waveform = true;
      summary.summary_observable_mode.event_distribution_metrics_available = true;
      summary.summary_observable_mode.legacy_fields_replaced_by_event_aggregates = false;
      summary.summary_observable_mode.mode_label =
          mt.average_events ? "saved_waveform_plus_event_distribution"
                            : "summed_waveform_plus_event_distribution";

      summary.status.warnings.push_back(
          "[event_stats] saved-waveform peak/SNR/visible remain in legacy summary fields; per-event distribution metrics are stored in typed event_aggregates fields.");

      {
        std::ostringstream ss;
        ss << "[event_stats] visibility n_visible=" << n_events_visible
           << " n_total=" << event_peaks_v.size()
           << " visible_fraction=" << visible_fraction
           << " averaged_waveform_visible=" << (averaged_waveform_visible ? 1 : 0);
        summary.status.warnings.push_back(ss.str());
      }
      {
        std::ostringstream ss;
        ss << "[event_stats] averaged_waveform noisy_peak_V=" << averaged_waveform_peak_v
           << " snr=" << averaged_waveform_snr
           << " visible=" << (averaged_waveform_visible ? 1 : 0);
        summary.status.warnings.push_back(ss.str());
      }

      AppendEventStatsWarnings(&summary, "noisy_peak_V", peak_stats, "V");
      AppendEventStatsWarnings(&summary, "snr", snr_stats);
      AppendEventStatsWarnings(&summary, "effective_gain", gain_stats);
      AppendEventStatsWarnings(&summary, "collected_charge_C", charge_stats, "C");

      if (mt.average_events) {
        summary.status.warnings.push_back(
            "Legacy headline fields were not replaced by event medians. Use event_aggregates.visible_fraction, event_aggregates.peak_mean_V, event_aggregates.peak_p75_V, and event_aggregates.peak_p90_V for turn-on studies.");
      } else {
        summary.status.warnings.push_back(
            "n_events>1 with average_events=false: waveform/bin currents are summed across events, so saved-waveform peaks are summed-event observables. Event_aggregates remain per-event distribution summaries.");
      }

      if (ShouldWriteEventStatsCsv(config) || config.seed_catalog.replay_from_catalog) {
        const std::string event_stats_csv_path = BuildEventStatsCsvPath(config);
        WriteEventStatsCsv(event_stats_csv_path, event_diagnostics);
        summary.event_stats_csv_path = event_stats_csv_path;
        summary.status.warnings.push_back(
            "[event_stats] wrote per-event diagnostics CSV: " + event_stats_csv_path);
      }
    }

    summary.status.used_garfield_transport = transport_ok;
    summary.status.success = summary.track_window.valid;
    summary.status.message =
        BuildStatusMessage(transport_attempted, transport_ok, voltage_zero_case);

    if (transport_attempted && !transport_ok && do_trackheed) {
      summary.status.warnings.push_back(
          "Garfield transport completed without a non-zero avalanche result; inspect gas, voltage, geometry, and track settings.");
    }

    PrintTimingMark(&timing, "RunSingleSimulation(MT): finished");
    return summary;
  }

  summary.status.warnings.push_back(
      "Zero-voltage case: waveform contains only configured direct image-current estimate and scope post-processing.");

  AddDirectMuonImageCurrent(config.signal, waveform);

  for (auto& point : *waveform) {
    point.total_current_A =
        point.gas_induced_current_A + point.direct_muon_image_current_A;
  }

  PopulateScopeWaveform(config.scope, waveform, config.track.random_seed);

  FinalizeDerivedQuantities(&summary);
  FinalizeOutputPaths(&summary);
  FinalizeMetricsAndVisibility(&summary, *waveform);
  {
    std::map<std::string, std::vector<double>> empty_channel_currents;
    for (const auto* wire : active_readout_wires) {
      if (wire == nullptr) continue;
      const std::string label =
          !wire->readout_label.empty() ? wire->readout_label : wire->name;
      empty_channel_currents.emplace(label, std::vector<double>(waveform->size(), 0.0));
    }
    FinalizeReadoutChannels(&summary, empty_channel_currents);
  }
  FinalizeMultiReadoutSummary(&summary);

  summary.status.used_garfield_transport = transport_ok;
  summary.status.success = summary.track_window.valid;
  summary.status.message =
      BuildStatusMessage(transport_attempted, transport_ok, voltage_zero_case);

  if (transport_attempted && !transport_ok && do_trackheed) {
    summary.status.warnings.push_back(
        "Garfield transport completed without a non-zero avalanche result; inspect gas, voltage, geometry, and track settings.");
  }

  PrintTimingMark(&timing, "RunSingleSimulation(MT): finished");
  return summary;
}

}  // namespace gcss