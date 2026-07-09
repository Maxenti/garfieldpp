// FILE: src/sim_engine.cc
#include "sim_engine.hh"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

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

void PrintDebugLine(const bool enabled, const std::string& label, const std::string& message) {
  if (!enabled) return;
  std::cout << "[debug] " << label << ": " << message << std::endl;
}

Direction3 NormalizeDirection(const TrackConfig& track) {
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

const WireInstance& GetUniqueSenseWireOrThrow(const GeometryPreset& geometry) {
  const std::size_t n_sense = CountWiresWithRole(geometry, "sense");
  if (n_sense == 0u) {
    throw std::runtime_error(
        "Geometry '" + geometry.name +
        "' must contain exactly one wire with role 'sense'; found 0.");
  }
  if (n_sense != 1u) {
    throw std::runtime_error(
        "Geometry '" + geometry.name +
        "' must contain exactly one wire with role 'sense'; found " +
        std::to_string(n_sense) + ".");
  }
  return GetSenseWireOrThrow(geometry);
}

bool IsSenseWire(const WireInstance& wire) {
  return wire.role == "sense";
}

bool IsFieldWire(const WireInstance& wire) {
  return wire.role == "field";
}

double DistanceToWireCenter(const WireInstance& wire,
                            const double x_cm,
                            const double y_cm) {
  const double dx = x_cm - wire.x_cm;
  const double dy = y_cm - wire.y_cm;
  return std::sqrt(dx * dx + dy * dy);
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

std::string DescribeWire(const WireInstance& wire, const GeometryPreset& geometry) {
  const WirePreset& preset = GetWirePreset(wire.preset_name);
  std::ostringstream ss;
  ss << "name=" << wire.name
     << " role=" << wire.role
     << " preset=" << wire.preset_name
     << " x_cm=" << wire.x_cm
     << " y_cm=" << wire.y_cm
     << " V=" << wire.voltage_V
     << " outer_radius_cm=" << ComputeWireOuterRadiusCm(preset)
     << " surface_field_kV_per_cm="
     << 1.0e-3 * ComputeWireSurfaceFieldVPerCm(
            preset, wire.voltage_V, geometry.outer_radius_cm);
  return ss.str();
}

std::string DescribeNearestWire(const GeometryPreset& geometry,
                                const double x_cm,
                                const double y_cm) {
  const WireInstance* nearest = FindClosestWire(geometry, x_cm, y_cm);
  if (nearest == nullptr) return "nearest=none";
  std::ostringstream ss;
  ss << "nearest=" << nearest->name
     << " role=" << nearest->role
     << " dist_cm=" << DistanceToWireCenter(*nearest, x_cm, y_cm);
  return ss.str();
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
      add_candidate(fs::path(garfield_home) / "install" / "share" / "Garfield" / "Data" /
                    metadata_file);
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
  unique.reserve(candidates.size());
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
      // Keep trying fallbacks.
    }
  }

  std::ostringstream ss;
  ss << "No usable ion-mobility file found. Tried:";
  for (const auto& c : candidates) {
    ss << " " << c.string();
  }
  result.message = ss.str();
  return result;
}

IonMobilityLoadResult ConfigureMediumFromPreset(Garfield::MediumMagboltz& gas,
                                                const GasPreset& preset) {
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
    throw std::runtime_error(
        "Unsupported number of gas components for MediumMagboltz composition setup.");
  }

  if (preset.enable_penning) {
    gas.EnablePenningTransfer(preset.penning_fraction, preset.penning_lambda_cm, "ar");
  }

  const double max_electron_energy_eV =
      GetMetadataDouble(preset.metadata, "max_electron_energy_eV", 200.0);
  if (max_electron_energy_eV > 0.0) {
    gas.SetMaxElectronEnergy(max_electron_energy_eV);
  }

  gas.Initialise(true);
  return TryLoadIonMobility(gas, preset);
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

fs::path BuildGasCacheDirectory(const RunConfig& config) {
  const std::string metadata_dir =
      GetMetadataString(config.gas.metadata, "mc_cache_dir", "");
  if (!metadata_dir.empty()) {
    return fs::path(metadata_dir);
  }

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
    try {
      gas.LoadGasFile(gas_file_override);
      if (summary != nullptr) {
        summary->status.warnings.push_back(
            "Loaded explicit MediumMagboltz gas table override: " +
            gas_file_override);
      }
      return;
    } catch (const std::exception& e) {
      throw std::runtime_error(
          "Failed to load explicit gas-file override '" +
          gas_file_override + "': " + e.what());
    } catch (...) {
      throw std::runtime_error(
          "Failed to load explicit gas-file override '" +
          gas_file_override + "' due to unknown error.");
    }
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

  if (!(field_min_V_per_cm > 0.0)) {
    throw std::runtime_error("mc_field_min_V_per_cm must be positive.");
  }
  if (!(field_max_V_per_cm > field_min_V_per_cm)) {
    throw std::runtime_error(
        "mc_field_max_V_per_cm must be greater than mc_field_min_V_per_cm.");
  }

  const fs::path cache_path =
      BuildGasCachePath(config,
                        field_min_V_per_cm,
                        field_max_V_per_cm,
                        n_field_bins,
                        n_collisions,
                        use_log_grid);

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
      } catch (const std::exception& e) {
        if (summary != nullptr) {
          summary->status.warnings.push_back(
              "Failed to load cached gas table '" + cache_path.string() +
              "'. Regenerating. Reason: " + e.what());
        }
      } catch (...) {
        if (summary != nullptr) {
          summary->status.warnings.push_back(
              "Failed to load cached gas table '" + cache_path.string() +
              "'. Regenerating due to unknown error.");
        }
      }
    }
  }

  gas.SetFieldGrid(field_min_V_per_cm,
                   field_max_V_per_cm,
                   n_field_bins,
                   use_log_grid);
  gas.GenerateGasTable(n_collisions);

  if (summary != nullptr) {
    std::ostringstream ss;
    ss << "Generated geometry-independent MediumMagboltz transport table: "
       << "E=[" << field_min_V_per_cm << ", " << field_max_V_per_cm
       << "] V/cm, bins=" << n_field_bins
       << ", ncoll=" << n_collisions
       << ", log=" << (use_log_grid ? "true" : "false");
    summary->status.warnings.push_back(ss.str());
  }

  if (use_cache) {
    try {
      gas.WriteGasFile(cache_path.string());
      if (summary != nullptr) {
        summary->status.warnings.push_back(
            "Saved cached MediumMagboltz gas table: " + cache_path.string());
      }
    } catch (const std::exception& e) {
      if (summary != nullptr) {
        summary->status.warnings.push_back(
            "Failed to save gas-table cache '" + cache_path.string() +
            "': " + e.what());
      }
    } catch (...) {
      if (summary != nullptr) {
        summary->status.warnings.push_back(
            "Failed to save gas-table cache '" + cache_path.string() +
            "' due to unknown error.");
      }
    }
  }
}

void FillSensorSignalIntoWaveform(Garfield::Sensor& sensor,
                                  const std::string& readout_label,
                                  const SignalConfig& signal,
                                  std::vector<WaveformPoint>* waveform) {
  if (waveform == nullptr) {
    throw std::runtime_error("Null waveform pointer passed to FillSensorSignalIntoWaveform.");
  }
  for (std::size_t i = 0; i < waveform->size(); ++i) {
    (*waveform)[i].time_ns = signal.t_start_ns + static_cast<double>(i) * signal.t_step_ns;
    (*waveform)[i].gas_induced_current_A =
        sensor.GetSignal(readout_label, static_cast<unsigned int>(i));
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

bool UseMicroscopicTransport(const RunConfig& config) {
  return config.electron_transport_mode == ElectronTransportMode::Microscopic;
}

bool UseMacroscopicTransport(const RunConfig& config) {
  return config.electron_transport_mode == ElectronTransportMode::Macroscopic;
}

bool UseNoElectronTransport(const RunConfig& config) {
  return config.electron_transport_mode == ElectronTransportMode::None;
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
    if (status == 0) {
      ++collection->n_endpoints_missing_label;
    }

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
    if (status == 0) {
      ++collection->n_endpoints_missing_label;
    }

    ClassifyEndpointByNearestWire(geometry, x2, y2, collection);

    if (do_ion_drift && ion_drift != nullptr) {
      ion_drift->DriftIon(x2, y2, z2, t2);
    }
  }
}

}  // namespace

TrackWindow ComputeSafeTrackWindow(const GeometryPreset& geometry,
                                   const TrackConfig& track) {
  const Direction3 u = NormalizeDirection(track);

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
  if (!(s_max > s_min)) {
    return TrackWindow{};
  }

  if (!track.auto_compute_safe_length && track.user_requested_length_cm > 0.0) {
    const double half_requested = 0.5 * track.user_requested_length_cm;
    const double mid = 0.5 * (s_min + s_max);
    s_min = std::max(s_min, mid - half_requested);
    s_max = std::min(s_max, mid + half_requested);
    if (!(s_max > s_min)) {
      return TrackWindow{};
    }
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
          std::floor((signal.t_end_ns - signal.t_start_ns) / signal.t_step_ns)) +
      1u;

  std::vector<WaveformPoint> waveform(n_bins);
  for (std::size_t i = 0; i < n_bins; ++i) {
    waveform[i].time_ns = signal.t_start_ns + static_cast<double>(i) * signal.t_step_ns;
  }
  return waveform;
}

void FinalizeDerivedQuantities(RunSummary* summary) {
  if (summary == nullptr) {
    throw std::runtime_error("FinalizeDerivedQuantities received null summary.");
  }

  const WireInstance& sense_wire = GetUniqueSenseWireOrThrow(summary->config.geometry);
  const WirePreset& sense_preset = GetWirePreset(sense_wire.preset_name);

  summary->derived.sense_wire_name = sense_wire.name;
  summary->derived.sense_wire_preset_name = sense_wire.preset_name;
  summary->derived.sense_wire_voltage_V = sense_wire.voltage_V;

  summary->derived.wire_radius_cm = ComputeWireOuterRadiusCm(sense_preset);
  summary->derived.wire_surface_field_V_per_cm =
      ComputeWireSurfaceFieldVPerCm(sense_preset,
                                    sense_wire.voltage_V,
                                    summary->config.geometry.outer_radius_cm);
  summary->derived.wire_surface_field_kV_per_cm =
      1.0e-3 * summary->derived.wire_surface_field_V_per_cm;

  summary->derived.termination_ohm = summary->config.scope.termination_ohm;
  summary->derived.bandwidth_Hz = summary->config.scope.analog_bandwidth_Hz;

  summary->derived.n_wires_total = summary->config.geometry.wires.size();
  summary->derived.n_sense_wires = CountWiresWithRole(summary->config.geometry, "sense");
  summary->derived.n_field_wires = CountWiresWithRole(summary->config.geometry, "field");
}

void FinalizeOutputPaths(RunSummary* summary) {
  if (summary == nullptr) {
    throw std::runtime_error("FinalizeOutputPaths received null summary.");
  }

  const auto run_dir = BuildRunDirectory(summary->config);
  summary->output_directory = run_dir.string();
  summary->json_path = BuildJsonPath(summary->config).string();
  summary->summary_csv_path = BuildSummaryCsvPath(summary->config).string();
  summary->waveform_csv_path = BuildWaveformCsvPath(summary->config).string();
}

void FinalizeMetricsAndVisibility(RunSummary* summary,
                                  const std::vector<WaveformPoint>& waveform) {
  if (summary == nullptr) {
    throw std::runtime_error("FinalizeMetricsAndVisibility received null summary.");
  }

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

RunSummary RunSingleSimulation(const RunConfig& config,
                               std::vector<WaveformPoint>* waveform) {
  if (waveform == nullptr) {
    throw std::runtime_error("RunSingleSimulation received null waveform pointer.");
  }

  TimingState timing;
  timing.enabled = config.enable_debug;
  PrintTimingMark(&timing, "RunSingleSimulation: start");

  const WireInstance& sense_wire = GetUniqueSenseWireOrThrow(config.geometry);
  const WirePreset& sense_preset = GetWirePreset(sense_wire.preset_name);
  const bool voltage_zero_case = std::abs(sense_wire.voltage_V) <= 0.0;

  if (timing.enabled) {
    {
      std::ostringstream ss;
      ss << "geometry=" << config.geometry.name
         << " outer_radius_cm=" << config.geometry.outer_radius_cm
         << " half_length_cm=" << config.geometry.half_length_cm
         << " sensor_radius_cm=" << config.geometry.sensor_radius_cm
         << " explicit_drift_tube="
         << (config.geometry.enable_explicit_drift_tube ? "true" : "false")
         << " weighting_field="
         << (config.geometry.enable_weighting_field ? "true" : "false")
         << " n_wires=" << config.geometry.wires.size();
      PrintDebugLine(true, "Geometry", ss.str());
    }
    PrintDebugLine(true, "SenseWire", DescribeWire(sense_wire, config.geometry));
    for (std::size_t iw = 0; iw < config.geometry.wires.size(); ++iw) {
      PrintDebugLine(true,
                     "Wire[" + std::to_string(iw) + "]",
                     DescribeWire(config.geometry.wires[iw], config.geometry));
    }
  }

  RunSummary summary;
  summary.config = config;
  summary.run_id = CanonicalRunId(config);
  summary.timestamp_utc = "";
  summary.track_window = ComputeSafeTrackWindow(config.geometry, config.track);

  *waveform = BuildEmptyWaveform(config.signal);
  PrintTimingMark(&timing, "Built empty waveform");

  if (timing.enabled && summary.track_window.valid) {
    std::ostringstream ss;
    ss << "entry=("
       << summary.track_window.entry_x_cm << ", "
       << summary.track_window.entry_y_cm << ", "
       << summary.track_window.entry_z_cm << ")"
       << " exit=("
       << summary.track_window.exit_x_cm << ", "
       << summary.track_window.exit_y_cm << ", "
       << summary.track_window.exit_z_cm << ")"
       << " safe_length_cm=" << summary.track_window.safe_length_cm;
    PrintDebugLine(true, "TrackWindow", ss.str());
  }

  if (!summary.track_window.valid) {
    summary.status.success = false;
    summary.status.message = "Track does not intersect the configured gas volume.";
    summary.status.warnings.push_back(
        "Safe track window computation returned no valid in-gas segment.");
    FinalizeDerivedQuantities(&summary);
    FinalizeOutputPaths(&summary);
    AddDirectMuonImageCurrent(config.signal, waveform);
    PrintTimingMark(&timing, "Added direct muon image current (invalid window path)");
    PopulateScopeWaveform(config.scope, waveform, config.track.random_seed);
    PrintTimingMark(&timing, "Populated scope waveform (invalid window path)");
    FinalizeMetricsAndVisibility(&summary, *waveform);
    PrintTimingMark(&timing, "RunSingleSimulation: finished (invalid window path)");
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

  const bool do_trackheed = (!voltage_zero_case) && config.enable_trackheed;
  const bool do_transport =
      do_trackheed && !UseNoElectronTransport(config);
  const bool use_microscopic =
      do_transport && UseMicroscopicTransport(config);
  const bool use_mc =
      do_transport && UseMacroscopicTransport(config);

  bool transport_attempted = false;
  bool transport_ok = false;

  if (!voltage_zero_case) {
    Garfield::MediumMagboltz gas;
    const IonMobilityLoadResult ion_mobility = ConfigureMediumFromPreset(gas, config.gas);
    PrintTimingMark(&timing, "Configured medium from preset");

    if (use_mc) {
      ConfigureMacroscopicTransportTable(gas, config, &summary);
      PrintTimingMark(&timing, "Configured macroscopic transport table");
    }

    if (ion_mobility.loaded) {
      summary.status.warnings.push_back(
          "Ion mobility loaded from: " + ion_mobility.path);
    } else if (config.enable_ion_drift && do_transport) {
      summary.status.warnings.push_back(
          "Ion drift requested but no ion mobility was loaded. " + ion_mobility.message +
          " Ion drift will be disabled for this run.");
    }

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
    sensor.AddElectrode(&field, sense_wire.name);

    const unsigned int n_time_bins = static_cast<unsigned int>(waveform->size());
    sensor.SetTimeWindow(config.signal.t_start_ns, config.signal.t_step_ns, n_time_bins);
    sensor.SetArea(-config.geometry.sensor_radius_cm,
                   -config.geometry.sensor_radius_cm,
                   -config.geometry.half_length_cm,
                   config.geometry.sensor_radius_cm,
                   config.geometry.sensor_radius_cm,
                   config.geometry.half_length_cm);
    sensor.ClearSignal();
    PrintTimingMark(&timing, "Built field, sensor, and time window");

    Garfield::AvalancheMicroscopic avalanche_micro;
    Garfield::AvalancheMC avalanche_mc;
    Garfield::AvalancheMC ion_drift;

    if (use_microscopic) {
      avalanche_micro.SetSensor(&sensor);
      avalanche_micro.EnableSignalCalculation();
      summary.avalanche.attempted_avalanche = true;
    }

    if (use_mc) {
      avalanche_mc.SetSensor(&sensor);
      avalanche_mc.EnableSignalCalculation();
      summary.avalanche.attempted_avalanche = true;
    }

    if (config.enable_ion_drift && ion_mobility.loaded && do_transport) {
      ion_drift.SetSensor(&sensor);
    }

    const bool do_ion_drift =
        config.enable_ion_drift && ion_mobility.loaded && do_transport;
    PrintTimingMark(&timing, "Configured avalanche/ion-drift objects");

    if (do_trackheed) {
      Garfield::TrackHeed track;
      track.SetSensor(&sensor);
      track.SetParticle(config.track.is_muon_minus ? "mu-" : "mu+");
      track.SetKineticEnergy(config.track.kinetic_energy_eV);

      const Direction3 dir = NormalizeDirection(config.track);
      track.NewTrack(summary.track_window.entry_x_cm,
                     summary.track_window.entry_y_cm,
                     summary.track_window.entry_z_cm,
                     0.0,
                     dir.x, dir.y, dir.z);
      PrintTimingMark(&timing, "TrackHeed NewTrack completed");

      summary.ionization.attempted_trackheed = true;
      summary.ionization.trackheed_initialized = true;
      summary.ionization.track_started_inside_gas = true;

      std::size_t avalanche_calls = 0u;
      std::size_t cluster_progress_marks = 0u;
      std::size_t next_progress_report = 1u;
      std::size_t debug_cluster_prints = 0u;
      std::size_t debug_electron_prints = 0u;
      std::size_t debug_endpoint_prints = 0u;

      double xc = 0.0;
      double yc = 0.0;
      double zc = 0.0;
      double tc = 0.0;
      int n_electrons_cluster = 0;
      double e_cluster = 0.0;
      double extra = 0.0;

      while (track.GetCluster(xc, yc, zc, tc, n_electrons_cluster, e_cluster, extra)) {
        if (n_electrons_cluster <= 0) continue;

        ++summary.ionization.n_clusters;
        summary.ionization.n_primary_electrons +=
            static_cast<std::size_t>(n_electrons_cluster);

        if (timing.enabled && debug_cluster_prints < 8u) {
          std::ostringstream ss;
          ss << "cluster=" << summary.ionization.n_clusters
             << " x_cm=" << xc
             << " y_cm=" << yc
             << " z_cm=" << zc
             << " t_ns=" << tc
             << " n_electrons=" << n_electrons_cluster
             << " e_cluster=" << e_cluster
             << " " << DescribeNearestWire(config.geometry, xc, yc);
          PrintDebugLine(true, "TrackHeedCluster", ss.str());
          ++debug_cluster_prints;
        }

        if (timing.enabled) {
          const std::size_t ncl = summary.ionization.n_clusters;
          if (ncl == next_progress_report) {
            std::ostringstream ss;
            ss << "TrackHeed clusters=" << ncl
               << " primaries=" << summary.ionization.n_primary_electrons;
            PrintTimingMark(&timing, ss.str());
            ++cluster_progress_marks;
            if (cluster_progress_marks < 10u) {
              next_progress_report *= 2u;
            } else {
              next_progress_report += 100u;
            }
          }
        }

        if (!do_transport) {
          continue;
        }

        transport_attempted = true;

        for (unsigned int ie = 0; ie < static_cast<unsigned int>(n_electrons_cluster); ++ie) {
          double xe = 0.0;
          double ye = 0.0;
          double ze = 0.0;
          double te = 0.0;
          double ee = 0.0;
          double dx = 0.0;
          double dy = 0.0;
          double dz = 0.0;

          track.GetElectron(ie, xe, ye, ze, te, ee, dx, dy, dz);

          if (timing.enabled && debug_electron_prints < 8u) {
            const double r_center = DistanceToWireCenter(sense_wire, xe, ye);
            const double r_surface =
                r_center - ComputeWireOuterRadiusCm(sense_preset);
            std::ostringstream ss;
            ss << "electron_index=" << (debug_electron_prints + 1u)
               << " xe_cm=" << xe
               << " ye_cm=" << ye
               << " ze_cm=" << ze
               << " te_ns=" << te
               << " ee_eV=" << ee
               << " r_to_sense_center_cm=" << r_center
               << " r_to_sense_surface_cm=" << r_surface
               << " dir=(" << dx << ", " << dy << ", " << dz << ")"
               << " " << DescribeNearestWire(config.geometry, xe, ye);
            PrintDebugLine(true, "ElectronStart", ss.str());
            ++debug_electron_prints;
          }

          if (use_microscopic) {
            int ne_av = 0;
            int ni_av = 0;

            avalanche_micro.AvalancheElectron(xe, ye, ze, te, ee, dx, dy, dz);
            ++avalanche_calls;
            if (timing.enabled &&
                (avalanche_calls <= 5u || avalanche_calls % 25u == 0u)) {
              std::ostringstream ss;
              ss << "AvalancheMicroscopic call=" << avalanche_calls
                 << " clusters=" << summary.ionization.n_clusters
                 << " primaries=" << summary.ionization.n_primary_electrons;
              PrintTimingMark(&timing, ss.str());
            }

            avalanche_micro.GetAvalancheSize(ne_av, ni_av);

            summary.avalanche.n_drifted_primary_electrons += 1u;
            summary.avalanche.n_avalanche_electrons +=
                static_cast<std::size_t>(std::max(ne_av, 0));
            summary.avalanche.n_avalanche_ions +=
                static_cast<std::size_t>(std::max(ni_av, 0));

            CollectEndpointsAndMaybeDriftIons(
                avalanche_micro,
                config.geometry,
                &ion_drift,
                do_ion_drift && ni_av > 0,
                &summary.avalanche.collection);
          } else if (use_mc) {
            unsigned int ne_av = 0;
            unsigned int ni_av = 0;

            avalanche_mc.AvalancheElectron(xe, ye, ze, te);
            ++avalanche_calls;
            if (timing.enabled &&
                (avalanche_calls <= 5u || avalanche_calls % 25u == 0u)) {
              std::ostringstream ss;
              ss << "AvalancheMC call=" << avalanche_calls
                 << " clusters=" << summary.ionization.n_clusters
                 << " primaries=" << summary.ionization.n_primary_electrons;
              PrintTimingMark(&timing, ss.str());
            }

            avalanche_mc.GetAvalancheSize(ne_av, ni_av);

            summary.avalanche.n_drifted_primary_electrons += 1u;
            summary.avalanche.n_avalanche_electrons +=
                static_cast<std::size_t>(ne_av);
            summary.avalanche.n_avalanche_ions +=
                static_cast<std::size_t>(ni_av);

            CollectEndpointsAndMaybeDriftIons(
                avalanche_mc,
                config.geometry,
                &ion_drift,
                do_ion_drift && ni_av > 0u,
                &summary.avalanche.collection);
          }

          if (timing.enabled && debug_endpoint_prints < 8u) {
            std::ostringstream ss;
            ss << "after_call=" << avalanche_calls
               << " drifted_primaries=" << summary.avalanche.n_drifted_primary_electrons
               << " ne_total=" << summary.avalanche.n_avalanche_electrons
               << " ni_total=" << summary.avalanche.n_avalanche_ions
               << " endpoints_total=" << summary.avalanche.collection.n_endpoints_total
               << " on_sense=" << summary.avalanche.collection.n_endpoints_on_sense
               << " on_field=" << summary.avalanche.collection.n_endpoints_on_field
               << " on_other=" << summary.avalanche.collection.n_endpoints_on_other
               << " missing_label=" << summary.avalanche.collection.n_endpoints_missing_label;
            PrintDebugLine(true, "AvalanchePostCall", ss.str());
            ++debug_endpoint_prints;
          }
        }
      }

      {
        std::ostringstream ss;
        ss << "Completed TrackHeed + avalanche loop"
           << " clusters=" << summary.ionization.n_clusters
           << " primaries=" << summary.ionization.n_primary_electrons
           << " avalanche_calls=" << avalanche_calls
           << " drifted_primaries=" << summary.avalanche.n_drifted_primary_electrons
           << " ne=" << summary.avalanche.n_avalanche_electrons
           << " ni=" << summary.avalanche.n_avalanche_ions;
        PrintTimingMark(&timing, ss.str());
      }

      transport_ok =
          (summary.avalanche.n_drifted_primary_electrons > 0u) ||
          (summary.avalanche.n_avalanche_electrons > 0u) ||
          (summary.avalanche.n_avalanche_ions > 0u);
    } else {
      if (!config.enable_trackheed) {
        summary.status.warnings.push_back(
            "TrackHeed disabled by configuration; skipping ionization and transport.");
      }
    }

    if (UseNoElectronTransport(config)) {
      summary.status.warnings.push_back(
          "Electron transport disabled by configuration.");
    } else if (use_microscopic) {
      summary.status.warnings.push_back(
          "Electron transport mode: AvalancheMicroscopic.");
    } else if (use_mc) {
      summary.status.warnings.push_back(
          "Electron transport mode: AvalancheMC.");
    }

    if (do_transport) {
      FillSensorSignalIntoWaveform(sensor, sense_wire.name, config.signal, waveform);
      PrintTimingMark(&timing, "Filled sensor signal into waveform");
    }

    summary.avalanche.total_collected_charge_C =
        static_cast<double>(summary.avalanche.n_avalanche_electrons) * kElementaryCharge_C;

    if (summary.ionization.n_primary_electrons > 0) {
      summary.avalanche.effective_gain =
          static_cast<double>(summary.avalanche.n_avalanche_electrons) /
          static_cast<double>(summary.ionization.n_primary_electrons);
    }
  } else {
    summary.status.warnings.push_back(
        "Zero-voltage case: waveform contains only configured direct image-current estimate and scope post-processing.");
  }

  AddDirectMuonImageCurrent(config.signal, waveform);
  PrintTimingMark(&timing, "Added direct muon image current");

  for (auto& point : *waveform) {
    point.total_current_A =
        point.gas_induced_current_A + point.direct_muon_image_current_A;
  }

  PopulateScopeWaveform(config.scope, waveform, config.track.random_seed);
  PrintTimingMark(&timing, "Populated scope waveform");

  FinalizeDerivedQuantities(&summary);
  FinalizeOutputPaths(&summary);
  FinalizeMetricsAndVisibility(&summary, *waveform);

  summary.status.used_garfield_transport = transport_ok;
  summary.status.success = summary.track_window.valid;
  summary.status.message =
      BuildStatusMessage(transport_attempted, transport_ok, voltage_zero_case);

  if (transport_attempted && !transport_ok && do_trackheed) {
    summary.status.warnings.push_back(
        "Garfield transport completed without a non-zero avalanche result; inspect gas, voltage, geometry, and track settings.");
  }

  PrintTimingMark(&timing, "RunSingleSimulation: finished");
  return summary;
}

}  // namespace gcss