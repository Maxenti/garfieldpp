// FILE: src/garfield_cosmic_scope_scan.cc
#include <cstdint>
#include <exception>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "io.hh"
#include "presets.hh"
#include "sim_engine.hh"
#include "types.hh"

namespace gcss {
namespace {

void PrintUsage(std::ostream& os) {
  os
      << "Usage:\n"
      << "  garfield_cosmic_scope_scan [options]\n\n"
      << "Options:\n"
      << "  --geometry <name>             Run one geometry preset. May be repeated.\n"
      << "  --geometry-name <name>        Alias for --geometry.\n"
      << "  --gas <name>                  Run one gas preset. May be repeated.\n"
      << "  --gas-name <name>             Alias for --gas.\n"
      << "  --gas-file <path>             Explicit .gas file override for macroscopic mode.\n"
      << "  --voltage-V <V>               Backward-compatible alias for --sense-voltage-V.\n"
      << "  --sense-voltage-V <V>         Run a single sense-wire voltage point.\n"
      << "  --field-voltage-V <V>         Apply a fixed voltage to all field wires.\n"
      << "  --primary-readout-wire-label <name>\n"
      << "                                Override geometry primary readout wire label.\n"
      << "  --readout-mode <mode>         Readout contract mode: primary or all.\n"
      << "  --list-geometries             Print available geometry presets and exit.\n"
      << "  --list-wires                  Print available wire presets and exit.\n"
      << "  --list-gases                  Print available gas presets and exit.\n"
      << "  --list-readout-wires          Print readout-capable wires for selected geometry and exit.\n"
      << "  --output-root <path>          Output root directory.\n"
      << "  --voltage-start <V>           Sense-voltage scan start.\n"
      << "  --voltage-stop <V>            Sense-voltage scan stop.\n"
      << "  --voltage-step <V>            Sense-voltage scan step.\n"
      << "  --impact-parameter-cm <cm>    Cosmic-muon impact parameter.\n"
      << "  --x0-cm <cm>                  Track reference x.\n"
      << "  --y0-cm <cm>                  Track reference y.\n"
      << "  --z0-cm <cm>                  Track reference z.\n"
      << "  --dx <value>                  Track direction x component.\n"
      << "  --dy <value>                  Track direction y component.\n"
      << "  --dz <value>                  Track direction z component.\n"
      << "  --kinetic-energy-eV <eV>      Muon kinetic energy.\n"
      << "  --muon-plus                   Use mu+ instead of mu-.\n"
      << "  --track-length-cm <cm>        Requested finite track length.\n"
      << "  --disable-auto-track-length   Disable automatic safe-length use.\n"
      << "  --outer-radius-cm <cm>        Override geometry outer grounded radius.\n"
      << "  --half-length-cm <cm>         Override geometry half-length.\n"
      << "  --sensor-radius-cm <cm>       Override sensor transverse radius.\n"
      << "  --disable-explicit-drift-tube Disable explicit grounded outer tube.\n"
      << "  --disable-weighting-field     Disable weighting-field flag in geometry.\n"
      << "  --disable-ion-signal          Disable ion component in signal config.\n"
      << "  --disable-electron-signal     Disable electron component in signal config.\n"
      << "  --disable-ion-drift           Disable ion drift transport.\n"
      << "  --disable-trackheed           Disable TrackHeed in config metadata.\n"
      << "  --disable-avalanche           Disable avalanche transport.\n"
      << "  --electron-transport-mode <mode>\n"
      << "                                Electron transport mode: use preset-supported names.\n"
      << "  --t-start-ns <ns>             Waveform start time.\n"
      << "  --t-end-ns <ns>               Waveform end time.\n"
      << "  --t-step-ns <ns>              Waveform sampling step.\n"
      << "  --direct-image-current-peak-A <A>\n"
      << "                                Peak direct image-current estimate.\n"
      << "  --direct-image-current-sigma-ns <ns>\n"
      << "                                Width of direct image-current estimate.\n"
      << "  --enable-direct-image-current Enable direct muon image-current estimate.\n"
      << "  --termination-ohm <ohm>       Scope termination.\n"
      << "  --bandwidth-Hz <Hz>           Scope analog bandwidth.\n"
      << "  --noise-rms-V <V>             Scope RMS noise.\n"
      << "  --minimum-visible-peak-V <V>  Visibility peak threshold.\n"
      << "  --minimum-visible-snr <x>     Visibility SNR threshold.\n"
      << "  --add-noise                   Store noisy shaped waveform.\n"
      << "  --classify-on-raw             Classify visibility on raw voltage instead of shaped.\n"
      << "  --disable-lowpass             Disable low-pass shaping.\n"
      << "  --seed <integer>              Random seed for deterministic noise / TrackHeed config.\n"
      << "  --run-tag <tag>               User tag stored in outputs.\n"
      << "  --stop-on-error               Abort scan on first error.\n"
      << "  --no-json                     Do not write JSON summaries.\n"
      << "  --no-summary-csv              Do not write per-run CSV summaries.\n"
      << "  --no-waveform-csv             Do not write waveform CSV files.\n"
      << "  --no-manifest                 Do not append manifest.csv.\n"
      << "  --debug                       Enable debug flag in run config.\n"
      << "  --enable-multithreading <bool>\n"
      << "                                Enable MT engine behavior inside one run.\n"
      << "  --n-threads <N>               Number of worker threads inside one run.\n"
      << "  --n-events <N>                Number of independent events inside one run.\n"
      << "  --mt-chunk-size <N>           Chunk size for internal MT scheduling.\n"
      << "  --average-events <bool>       Average outputs over internal events.\n"
      << "\n"
      << "Seed-catalog / replay options:\n"
      << "  --seed-catalog-output <path>  Write TrackHeed primary-electron seed catalog.\n"
      << "  --seed-catalog-input <path>   Replay primary-electron seeds from catalog.\n"
      << "  --seed-catalog-only           Generate seed catalog and return before signal transport.\n"
      << "  --seed-start-idx <N>          First flattened catalog seed index to replay.\n"
      << "  --seed-count <N>              Number of catalog seeds to replay. Use -1 for all remaining.\n"
      << "\n"
      << "  --help                        Print this message.\n\n"
      << "Dynamic geometry pattern supported by presets:\n"
      << "  idea_cells_<Nx>x<Ny>[_<sense_preset_name>_sense]\n\n"
      << "Notes:\n"
      << "  All options also accept --option=value form.\n"
      << "  Condor single-point mode should use:\n"
      << "    --geometry-name=<name> --gas-name=<name> --sense-voltage-V=<V> --output-root=<path>\n"
      << "  Seed-catalog replay is intended to separate primary ionization fluctuations from\n"
      << "  geometry/readout effects. The engine implementation must support the catalog\n"
      << "  fields in RunConfig::seed_catalog.\n";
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
    throw std::runtime_error("Failed to parse numeric value for " + name + ": '" + value + "'");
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
    throw std::runtime_error("Failed to parse integer value for " + name + ": '" + value + "'");
  }
}

int ParseInt(const std::string& name, const std::string& value) {
  try {
    size_t idx = 0;
    const int parsed = std::stoi(value, &idx, 10);
    if (idx != value.size()) {
      throw std::runtime_error("");
    }
    return parsed;
  } catch (...) {
    throw std::runtime_error("Failed to parse integer value for " + name + ": '" + value + "'");
  }
}

bool ParseBool(const std::string& name, const std::string& value) {
  if (value == "true" || value == "1" || value == "yes" || value == "on") return true;
  if (value == "false" || value == "0" || value == "no" || value == "off") return false;
  throw std::runtime_error("Failed to parse boolean value for " + name + ": '" + value + "'");
}

std::string RequireValue(int argc, char** argv, int& i, const std::string& opt) {
  if (i + 1 >= argc) {
    throw std::runtime_error("Missing value after " + opt);
  }
  ++i;
  return argv[i];
}

std::string GetOptionValue(int argc,
                           char** argv,
                           int& i,
                           const std::string& arg,
                           const std::string& opt) {
  if (arg == opt) {
    return RequireValue(argc, argv, i, opt);
  }
  const std::string prefix = opt + "=";
  if (arg.rfind(prefix, 0) == 0) {
    const std::string value = arg.substr(prefix.size());
    if (value.empty()) {
      throw std::runtime_error("Missing value after " + opt);
    }
    return value;
  }
  throw std::runtime_error("Internal option parsing error for " + opt);
}

RunConfig BuildBaseRunConfig() {
  RunConfig config;
  config.geometry = GetGeometryPreset("single_wire_centered_25um_carbon_fiber");
  config.gas = GetGasPreset("air");
  config.output_root = "results";
  config.run_tag = "default";
  config.executable_name = "garfield_cosmic_scope_scan";
  config.executable_version = "0.1.0";
  config.enable_trackheed = true;
  config.electron_transport_mode = ElectronTransportMode::Microscopic;

  config.readout.mode = ReadoutMode::Primary;
  config.readout.primary_readout_wire_label.clear();
  config.readout.active_readout_wire_labels.clear();

  config.parallel.enable_multithreading = false;
  config.parallel.n_threads = 1;
  config.parallel.n_events = 1;
  config.parallel.chunk_size = 8;
  config.parallel.average_events = true;

  config.seed_catalog.write_catalog = false;
  config.seed_catalog.replay_from_catalog = false;
  config.seed_catalog.catalog_only = false;
  config.seed_catalog.catalog_output_path.clear();
  config.seed_catalog.catalog_input_path.clear();
  config.seed_catalog.seed_start_idx = 0;
  config.seed_catalog.seed_count = -1;
  config.seed_catalog.preserve_catalog_event_indices = true;
  config.seed_catalog.preserve_catalog_seed_indices = true;

  return config;
}

ScanConfig BuildDefaultScanConfig() {
  ScanConfig scan;
  scan.geometry_names = ListGeometryPresetNames();
  scan.gas_names = ListGasPresetNames();
  scan.output_root = "results";
  scan.voltage_start_V = 0.0;
  scan.voltage_stop_V = 3000.0;
  scan.voltage_step_V = 50.0;
  scan.include_endpoint = true;
  scan.stop_on_error = false;
  scan.write_waveforms = true;
  scan.write_json = true;
  scan.write_summary_csv = true;
  scan.append_manifest = true;
  return scan;
}

void PrintPresetList(const std::string& title, const std::vector<std::string>& names) {
  std::cout << title << ":\n";
  for (const auto& name : names) {
    std::cout << "  " << name << "\n";
  }
}

void ApplyRoleVoltageToGeometry(GeometryPreset* geometry,
                                const std::string& role,
                                const double voltage_V) {
  if (geometry == nullptr) {
    throw std::runtime_error("Null geometry passed to ApplyRoleVoltageToGeometry.");
  }

  bool found = false;
  for (auto& wire : geometry->wires) {
    if (wire.role == role) {
      wire.voltage_V = voltage_V;
      found = true;
    }
  }

  if (!found) {
    throw std::runtime_error(
        "Geometry '" + geometry->name + "' has no wire with role '" + role + "'.");
  }
}

void ApplySenseVoltageToGeometry(GeometryPreset* geometry, const double voltage_V) {
  ApplyRoleVoltageToGeometry(geometry, "sense", voltage_V);
}

void ApplyFieldVoltageToGeometry(GeometryPreset* geometry, const double voltage_V) {
  ApplyRoleVoltageToGeometry(geometry, "field", voltage_V);
}

double GetFirstWireVoltageForRole(const GeometryPreset& geometry,
                                  const std::string& role,
                                  const double fallback) {
  for (const auto& wire : geometry.wires) {
    if (wire.role == role) return wire.voltage_V;
  }
  return fallback;
}

std::string JoinCommaSeparated(const std::vector<std::string>& items) {
  std::ostringstream os;
  for (std::size_t i = 0; i < items.size(); ++i) {
    if (i > 0) os << ",";
    os << items[i];
  }
  return os.str();
}

void ApplyPrimaryReadoutOverride(GeometryPreset* geometry,
                                 const std::string& label) {
  if (geometry == nullptr) {
    throw std::runtime_error("Null geometry passed to ApplyPrimaryReadoutOverride.");
  }
  if (label.empty()) return;

  if (!HasWireLabel(*geometry, label)) {
    throw std::runtime_error(
        "Requested primary readout wire '" + label +
        "' does not exist in geometry '" + geometry->name + "'.");
  }

  geometry->metadata["primary_readout_wire_label"] = label;
}

void ConfigureReadoutMetadataForRun(GeometryPreset* geometry,
                                    const std::string& readout_mode) {
  if (geometry == nullptr) {
    throw std::runtime_error("Null geometry passed to ConfigureReadoutMetadataForRun.");
  }

  const auto readout_labels = GetReadoutWireLabels(*geometry);
  if (readout_labels.empty()) {
    throw std::runtime_error(
        "Geometry '" + geometry->name + "' has no readout-capable wires.");
  }

  const std::string primary_label =
      GetPrimaryReadoutWireLabelOrThrow(*geometry);

  if (readout_mode == "primary") {
    geometry->metadata["readout_wire_labels"] = primary_label;
    geometry->metadata["n_readout_wires"] = "1";
    geometry->metadata["readout_mode"] = "primary";
  } else if (readout_mode == "all") {
    geometry->metadata["readout_wire_labels"] = JoinCommaSeparated(readout_labels);
    geometry->metadata["n_readout_wires"] =
        std::to_string(readout_labels.size());
    geometry->metadata["readout_mode"] = "all";
  } else {
    throw std::runtime_error(
        "Unknown readout mode '" + readout_mode +
        "'. Allowed values: primary, all.");
  }

  geometry->metadata["primary_readout_wire_label"] = primary_label;
}

ReadoutMode ParseReadoutModeOrThrow(const std::string& readout_mode) {
  if (readout_mode == "primary") return ReadoutMode::Primary;
  if (readout_mode == "all") return ReadoutMode::All;
  throw std::runtime_error(
      "Unknown readout mode '" + readout_mode +
      "'. Allowed values: primary, all.");
}

void ApplyReadoutConfigToRun(RunConfig* config,
                             const std::string& readout_mode) {
  if (config == nullptr) {
    throw std::runtime_error("Null RunConfig passed to ApplyReadoutConfigToRun.");
  }

  config->readout.mode = ParseReadoutModeOrThrow(readout_mode);
  config->readout.primary_readout_wire_label =
      GetPrimaryReadoutWireLabelOrThrow(config->geometry);
  config->readout.active_readout_wire_labels =
      GetReadoutWireLabels(config->geometry);
}

void PrintGeometryReadoutInfo(const GeometryPreset& geometry) {
  const auto readout_labels = GetReadoutWireLabels(geometry);
  std::cout << "Geometry: " << geometry.name << "\n";
  std::cout << "Primary readout: "
            << GetPrimaryReadoutWireLabelOrThrow(geometry) << "\n";
  std::cout << "Readout-capable wires:\n";
  for (const auto& label : readout_labels) {
    std::cout << "  " << label << "\n";
  }
}

void ValidateSeedCatalogOptions(const RunConfig& base) {
  const SeedCatalogConfig& sc = base.seed_catalog;

  if (sc.seed_start_idx < 0) {
    throw std::runtime_error("--seed-start-idx must be >= 0");
  }
  if (sc.seed_count < -1) {
    throw std::runtime_error("--seed-count must be -1 or >= 0");
  }

  if (sc.catalog_only && !sc.write_catalog) {
    throw std::runtime_error(
        "--seed-catalog-only requires --seed-catalog-output.");
  }

  if (sc.write_catalog && sc.catalog_output_path.empty()) {
    throw std::runtime_error(
        "Seed-catalog write mode requested but catalog_output_path is empty.");
  }

  if (sc.replay_from_catalog && sc.catalog_input_path.empty()) {
    throw std::runtime_error(
        "Seed-catalog replay mode requested but catalog_input_path is empty.");
  }

  if (sc.replay_from_catalog && sc.catalog_only) {
    throw std::runtime_error(
        "--seed-catalog-input and --seed-catalog-only are mutually exclusive.");
  }

  if (sc.replay_from_catalog && sc.write_catalog) {
    throw std::runtime_error(
        "Using --seed-catalog-input and --seed-catalog-output in the same run is not "
        "currently supported. Generate the catalog in one run, then replay it in a "
        "separate run.");
  }

  if (!sc.replay_from_catalog && (sc.seed_start_idx != 0 || sc.seed_count != -1)) {
    throw std::runtime_error(
        "--seed-start-idx / --seed-count are only meaningful with --seed-catalog-input.");
  }
}

std::string SeedCatalogModeLabel(const SeedCatalogConfig& sc) {
  if (sc.catalog_only) return "catalog_only";
  if (sc.replay_from_catalog) return "replay";
  if (sc.write_catalog) return "write_catalog_and_run";
  return "normal";
}

}  // namespace
}  // namespace gcss

int main(int argc, char** argv) {
  using namespace gcss;

  try {
    RunConfig base = BuildBaseRunConfig();
    ScanConfig scan = BuildDefaultScanConfig();

    std::set<std::string> geometry_selection;
    std::set<std::string> gas_selection;

    bool list_geometries = false;
    bool list_wires = false;
    bool list_gases = false;
    bool list_readout_wires = false;
    bool single_voltage_mode = false;
    bool field_voltage_mode = false;
    double single_voltage_V = 0.0;
    double field_voltage_V = 0.0;
    std::string gas_file_override;
    std::string primary_readout_wire_label_override;
    std::string readout_mode = "primary";

    for (int i = 1; i < argc; ++i) {
      const std::string arg = argv[i];

      if (arg == "--help" || arg == "-h") {
        PrintUsage(std::cout);
        return 0;
      } else if (arg == "--list-geometries") {
        list_geometries = true;
      } else if (arg == "--list-wires") {
        list_wires = true;
      } else if (arg == "--list-gases") {
        list_gases = true;
      } else if (arg == "--list-readout-wires") {
        list_readout_wires = true;
      } else if (arg == "--geometry" || arg.rfind("--geometry=", 0) == 0 ||
                 arg == "--geometry-name" || arg.rfind("--geometry-name=", 0) == 0) {
        const std::string value =
            (arg.rfind("--geometry-name", 0) == 0)
                ? GetOptionValue(argc, argv, i, arg, "--geometry-name")
                : GetOptionValue(argc, argv, i, arg, "--geometry");
        if (!HasGeometryPreset(value)) {
          throw std::runtime_error("Unknown geometry preset: " + value);
        }
        geometry_selection.insert(value);
      } else if (arg == "--gas" || arg.rfind("--gas=", 0) == 0 ||
                 arg == "--gas-name" || arg.rfind("--gas-name=", 0) == 0) {
        const std::string value =
            (arg.rfind("--gas-name", 0) == 0)
                ? GetOptionValue(argc, argv, i, arg, "--gas-name")
                : GetOptionValue(argc, argv, i, arg, "--gas");
        if (!HasGasPreset(value)) {
          throw std::runtime_error("Unknown gas preset: " + value);
        }
        gas_selection.insert(value);
      } else if (arg == "--gas-file" || arg.rfind("--gas-file=", 0) == 0) {
        gas_file_override = GetOptionValue(argc, argv, i, arg, "--gas-file");
      } else if (arg == "--output-root" || arg.rfind("--output-root=", 0) == 0) {
        const std::string value = GetOptionValue(argc, argv, i, arg, "--output-root");
        base.output_root = value;
        scan.output_root = value;
      } else if (arg == "--voltage-start" || arg.rfind("--voltage-start=", 0) == 0) {
        scan.voltage_start_V =
            ParseDouble("--voltage-start", GetOptionValue(argc, argv, i, arg, "--voltage-start"));
      } else if (arg == "--voltage-stop" || arg.rfind("--voltage-stop=", 0) == 0) {
        scan.voltage_stop_V =
            ParseDouble("--voltage-stop", GetOptionValue(argc, argv, i, arg, "--voltage-stop"));
      } else if (arg == "--voltage-step" || arg.rfind("--voltage-step=", 0) == 0) {
        scan.voltage_step_V =
            ParseDouble("--voltage-step", GetOptionValue(argc, argv, i, arg, "--voltage-step"));
      } else if (arg == "--voltage-V" || arg.rfind("--voltage-V=", 0) == 0) {
        single_voltage_V =
            ParseDouble("--voltage-V", GetOptionValue(argc, argv, i, arg, "--voltage-V"));
        single_voltage_mode = true;
      } else if (arg == "--sense-voltage-V" || arg.rfind("--sense-voltage-V=", 0) == 0) {
        single_voltage_V = ParseDouble("--sense-voltage-V",
                                       GetOptionValue(argc, argv, i, arg, "--sense-voltage-V"));
        single_voltage_mode = true;
      } else if (arg == "--field-voltage-V" || arg.rfind("--field-voltage-V=", 0) == 0) {
        field_voltage_V = ParseDouble("--field-voltage-V",
                                      GetOptionValue(argc, argv, i, arg, "--field-voltage-V"));
        field_voltage_mode = true;
      } else if (arg == "--primary-readout-wire-label" ||
                 arg.rfind("--primary-readout-wire-label=", 0) == 0) {
        primary_readout_wire_label_override =
            GetOptionValue(argc, argv, i, arg, "--primary-readout-wire-label");
      } else if (arg == "--readout-mode" ||
                 arg.rfind("--readout-mode=", 0) == 0) {
        readout_mode = GetOptionValue(argc, argv, i, arg, "--readout-mode");
        if (readout_mode != "primary" && readout_mode != "all") {
          throw std::runtime_error(
              "Unknown value for --readout-mode: " + readout_mode +
              " (allowed: primary, all)");
        }
      } else if (arg == "--impact-parameter-cm" ||
                 arg.rfind("--impact-parameter-cm=", 0) == 0) {
        base.track.impact_parameter_cm = ParseDouble(
            "--impact-parameter-cm", GetOptionValue(argc, argv, i, arg, "--impact-parameter-cm"));
      } else if (arg == "--x0-cm" || arg.rfind("--x0-cm=", 0) == 0) {
        base.track.x0_cm =
            ParseDouble("--x0-cm", GetOptionValue(argc, argv, i, arg, "--x0-cm"));
      } else if (arg == "--y0-cm" || arg.rfind("--y0-cm=", 0) == 0) {
        base.track.y0_cm =
            ParseDouble("--y0-cm", GetOptionValue(argc, argv, i, arg, "--y0-cm"));
      } else if (arg == "--z0-cm" || arg.rfind("--z0-cm=", 0) == 0) {
        base.track.z0_cm =
            ParseDouble("--z0-cm", GetOptionValue(argc, argv, i, arg, "--z0-cm"));
      } else if (arg == "--dx" || arg.rfind("--dx=", 0) == 0) {
        base.track.dx =
            ParseDouble("--dx", GetOptionValue(argc, argv, i, arg, "--dx"));
      } else if (arg == "--dy" || arg.rfind("--dy=", 0) == 0) {
        base.track.dy =
            ParseDouble("--dy", GetOptionValue(argc, argv, i, arg, "--dy"));
      } else if (arg == "--dz" || arg.rfind("--dz=", 0) == 0) {
        base.track.dz =
            ParseDouble("--dz", GetOptionValue(argc, argv, i, arg, "--dz"));
      } else if (arg == "--kinetic-energy-eV" ||
                 arg.rfind("--kinetic-energy-eV=", 0) == 0) {
        base.track.kinetic_energy_eV = ParseDouble(
            "--kinetic-energy-eV", GetOptionValue(argc, argv, i, arg, "--kinetic-energy-eV"));
      } else if (arg == "--muon-plus") {
        base.track.is_muon_minus = false;
      } else if (arg == "--track-length-cm" ||
                 arg.rfind("--track-length-cm=", 0) == 0) {
        base.track.user_requested_length_cm = ParseDouble(
            "--track-length-cm", GetOptionValue(argc, argv, i, arg, "--track-length-cm"));
      } else if (arg == "--disable-auto-track-length") {
        base.track.auto_compute_safe_length = false;
      } else if (arg == "--outer-radius-cm" ||
                 arg.rfind("--outer-radius-cm=", 0) == 0) {
        base.geometry.outer_radius_cm = ParseDouble(
            "--outer-radius-cm", GetOptionValue(argc, argv, i, arg, "--outer-radius-cm"));
      } else if (arg == "--half-length-cm" ||
                 arg.rfind("--half-length-cm=", 0) == 0) {
        base.geometry.half_length_cm = ParseDouble(
            "--half-length-cm", GetOptionValue(argc, argv, i, arg, "--half-length-cm"));
      } else if (arg == "--sensor-radius-cm" ||
                 arg.rfind("--sensor-radius-cm=", 0) == 0) {
        base.geometry.sensor_radius_cm = ParseDouble(
            "--sensor-radius-cm", GetOptionValue(argc, argv, i, arg, "--sensor-radius-cm"));
      } else if (arg == "--disable-explicit-drift-tube") {
        base.geometry.enable_explicit_drift_tube = false;
      } else if (arg == "--disable-weighting-field") {
        base.geometry.enable_weighting_field = false;
      } else if (arg == "--disable-ion-signal") {
        base.signal.enable_ion_signal = false;
      } else if (arg == "--disable-electron-signal") {
        base.signal.enable_electron_signal = false;
      } else if (arg == "--disable-ion-drift") {
        base.enable_ion_drift = false;
      } else if (arg == "--disable-trackheed") {
        base.enable_trackheed = false;
      } else if (arg == "--disable-avalanche") {
        base.electron_transport_mode = ElectronTransportMode::None;
      } else if (arg == "--electron-transport-mode" ||
                 arg.rfind("--electron-transport-mode=", 0) == 0) {
        base.electron_transport_mode = gcss::ParseElectronTransportMode(
            GetOptionValue(argc, argv, i, arg, "--electron-transport-mode"));
      } else if (arg == "--t-start-ns" || arg.rfind("--t-start-ns=", 0) == 0) {
        base.signal.t_start_ns =
            ParseDouble("--t-start-ns", GetOptionValue(argc, argv, i, arg, "--t-start-ns"));
      } else if (arg == "--t-end-ns" || arg.rfind("--t-end-ns=", 0) == 0) {
        base.signal.t_end_ns =
            ParseDouble("--t-end-ns", GetOptionValue(argc, argv, i, arg, "--t-end-ns"));
      } else if (arg == "--t-step-ns" || arg.rfind("--t-step-ns=", 0) == 0) {
        base.signal.t_step_ns =
            ParseDouble("--t-step-ns", GetOptionValue(argc, argv, i, arg, "--t-step-ns"));
      } else if (arg == "--direct-image-current-peak-A" ||
                 arg.rfind("--direct-image-current-peak-A=", 0) == 0) {
        base.signal.direct_muon_image_current_peak_A = ParseDouble(
            "--direct-image-current-peak-A",
            GetOptionValue(argc, argv, i, arg, "--direct-image-current-peak-A"));
      } else if (arg == "--direct-image-current-sigma-ns" ||
                 arg.rfind("--direct-image-current-sigma-ns=", 0) == 0) {
        base.signal.direct_muon_image_current_sigma_ns = ParseDouble(
            "--direct-image-current-sigma-ns",
            GetOptionValue(argc, argv, i, arg, "--direct-image-current-sigma-ns"));
      } else if (arg == "--enable-direct-image-current") {
        base.signal.enable_direct_muon_image_current_estimate = true;
      } else if (arg == "--termination-ohm" || arg.rfind("--termination-ohm=", 0) == 0) {
        base.scope.termination_ohm = ParseDouble(
            "--termination-ohm", GetOptionValue(argc, argv, i, arg, "--termination-ohm"));
      } else if (arg == "--bandwidth-Hz" || arg.rfind("--bandwidth-Hz=", 0) == 0) {
        base.scope.analog_bandwidth_Hz = ParseDouble(
            "--bandwidth-Hz", GetOptionValue(argc, argv, i, arg, "--bandwidth-Hz"));
      } else if (arg == "--noise-rms-V" || arg.rfind("--noise-rms-V=", 0) == 0) {
        base.scope.noise_rms_V =
            ParseDouble("--noise-rms-V", GetOptionValue(argc, argv, i, arg, "--noise-rms-V"));
      } else if (arg == "--minimum-visible-peak-V" ||
                 arg.rfind("--minimum-visible-peak-V=", 0) == 0) {
        base.scope.minimum_visible_peak_V = ParseDouble(
            "--minimum-visible-peak-V",
            GetOptionValue(argc, argv, i, arg, "--minimum-visible-peak-V"));
      } else if (arg == "--minimum-visible-snr" ||
                 arg.rfind("--minimum-visible-snr=", 0) == 0) {
        base.scope.minimum_visible_snr = ParseDouble(
            "--minimum-visible-snr", GetOptionValue(argc, argv, i, arg, "--minimum-visible-snr"));
      } else if (arg == "--add-noise") {
        base.scope.add_noise_for_waveform_output = true;
      } else if (arg == "--classify-on-raw") {
        base.scope.classify_on_shaped_waveform = false;
      } else if (arg == "--disable-lowpass") {
        base.scope.use_single_pole_lowpass = false;
      } else if (arg == "--seed" || arg.rfind("--seed=", 0) == 0) {
        base.track.random_seed =
            ParseUInt64("--seed", GetOptionValue(argc, argv, i, arg, "--seed"));
      } else if (arg == "--seed-catalog-output" ||
                 arg.rfind("--seed-catalog-output=", 0) == 0) {
        base.seed_catalog.catalog_output_path =
            GetOptionValue(argc, argv, i, arg, "--seed-catalog-output");
        base.seed_catalog.write_catalog = true;
      } else if (arg == "--seed-catalog-input" ||
                 arg.rfind("--seed-catalog-input=", 0) == 0) {
        base.seed_catalog.catalog_input_path =
            GetOptionValue(argc, argv, i, arg, "--seed-catalog-input");
        base.seed_catalog.replay_from_catalog = true;
      } else if (arg == "--seed-catalog-only") {
        base.seed_catalog.catalog_only = true;
      } else if (arg == "--seed-start-idx" ||
                 arg.rfind("--seed-start-idx=", 0) == 0) {
        base.seed_catalog.seed_start_idx =
            ParseInt("--seed-start-idx", GetOptionValue(argc, argv, i, arg, "--seed-start-idx"));
      } else if (arg == "--seed-count" ||
                 arg.rfind("--seed-count=", 0) == 0) {
        base.seed_catalog.seed_count =
            ParseInt("--seed-count", GetOptionValue(argc, argv, i, arg, "--seed-count"));
      } else if (arg == "--run-tag" || arg.rfind("--run-tag=", 0) == 0) {
        base.run_tag = GetOptionValue(argc, argv, i, arg, "--run-tag");
      } else if (arg == "--stop-on-error") {
        scan.stop_on_error = true;
      } else if (arg == "--no-json") {
        scan.write_json = false;
      } else if (arg == "--no-summary-csv") {
        scan.write_summary_csv = false;
      } else if (arg == "--no-waveform-csv") {
        scan.write_waveforms = false;
      } else if (arg == "--no-manifest") {
        scan.append_manifest = false;
      } else if (arg == "--debug") {
        base.enable_debug = true;
      } else if (arg == "--enable-multithreading" ||
                 arg.rfind("--enable-multithreading=", 0) == 0) {
        base.parallel.enable_multithreading = ParseBool(
            "--enable-multithreading",
            GetOptionValue(argc, argv, i, arg, "--enable-multithreading"));
      } else if (arg == "--n-threads" || arg.rfind("--n-threads=", 0) == 0) {
        base.parallel.n_threads =
            ParseInt("--n-threads", GetOptionValue(argc, argv, i, arg, "--n-threads"));
        if (base.parallel.n_threads < 1) {
          throw std::runtime_error("--n-threads must be >= 1");
        }
      } else if (arg == "--n-events" || arg.rfind("--n-events=", 0) == 0) {
        base.parallel.n_events =
            ParseInt("--n-events", GetOptionValue(argc, argv, i, arg, "--n-events"));
        if (base.parallel.n_events < 1) {
          throw std::runtime_error("--n-events must be >= 1");
        }
      } else if (arg == "--mt-chunk-size" || arg.rfind("--mt-chunk-size=", 0) == 0) {
        base.parallel.chunk_size =
            ParseInt("--mt-chunk-size", GetOptionValue(argc, argv, i, arg, "--mt-chunk-size"));
        if (base.parallel.chunk_size < 1) {
          throw std::runtime_error("--mt-chunk-size must be >= 1");
        }
      } else if (arg == "--average-events" || arg.rfind("--average-events=", 0) == 0) {
        base.parallel.average_events = ParseBool(
            "--average-events", GetOptionValue(argc, argv, i, arg, "--average-events"));
      } else {
        throw std::runtime_error("Unknown argument: " + arg);
      }
    }

    ValidateSeedCatalogOptions(base);

    if (base.seed_catalog.catalog_only) {
      // Catalog-only is a generation mode. It should not accidentally scan every preset.
      if (geometry_selection.empty()) {
        throw std::runtime_error(
            "--seed-catalog-only requires an explicit --geometry-name/--geometry selection.");
      }
      if (gas_selection.empty()) {
        throw std::runtime_error(
            "--seed-catalog-only requires an explicit --gas-name/--gas selection.");
      }
    }

    if (base.seed_catalog.replay_from_catalog) {
      if (geometry_selection.empty()) {
        throw std::runtime_error(
            "--seed-catalog-input requires an explicit --geometry-name/--geometry selection.");
      }
      if (gas_selection.empty()) {
        throw std::runtime_error(
            "--seed-catalog-input requires an explicit --gas-name/--gas selection.");
      }
    }

    if (list_geometries) {
      PrintPresetList("Available static geometry presets", ListGeometryPresetNames());
      std::cout << "Dynamic geometry pattern:\n"
                << "  idea_cells_<Nx>x<Ny>\n"
                << "  idea_cells_<Nx>x<Ny>_25um_carbon_sense\n"
                << "  idea_cells_<Nx>x<Ny>_7p7um_carbon_0p3um_nickel_sense\n";
    }
    if (list_wires) {
      PrintPresetList("Available wire presets", ListWirePresetNames());
    }
    if (list_gases) {
      PrintPresetList("Available gas presets", ListGasPresetNames());
    }

    if (list_readout_wires) {
      if (geometry_selection.empty()) {
        throw std::runtime_error(
            "--list-readout-wires requires exactly one selected geometry "
            "(use --geometry or --geometry-name).");
      }
      if (geometry_selection.size() != 1u) {
        throw std::runtime_error(
            "--list-readout-wires requires exactly one selected geometry.");
      }

      GeometryPreset geometry = GetGeometryPreset(*geometry_selection.begin());
      if (!primary_readout_wire_label_override.empty()) {
        ApplyPrimaryReadoutOverride(&geometry, primary_readout_wire_label_override);
      }
      ConfigureReadoutMetadataForRun(&geometry, "all");

      RunConfig tmp = base;
      tmp.geometry = geometry;
      ApplyReadoutConfigToRun(&tmp, "all");

      PrintGeometryReadoutInfo(tmp.geometry);
      std::cout << "Resolved typed readout mode: "
                << ToString(tmp.readout.mode) << "\n";
    }

    if (list_geometries || list_wires || list_gases || list_readout_wires) {
      return 0;
    }

    if (!geometry_selection.empty()) {
      scan.geometry_names.assign(geometry_selection.begin(), geometry_selection.end());
    }
    if (!gas_selection.empty()) {
      scan.gas_names.assign(gas_selection.begin(), gas_selection.end());
    }

    if (single_voltage_mode) {
      scan.voltage_start_V = single_voltage_V;
      scan.voltage_stop_V = single_voltage_V;
      scan.voltage_step_V = 1.0;
      scan.include_endpoint = true;
    }

    if (scan.geometry_names.empty()) {
      throw std::runtime_error("No geometry presets selected.");
    }
    if (scan.gas_names.empty()) {
      throw std::runtime_error("No gas presets selected.");
    }

    const std::vector<double> voltages = BuildVoltageGrid(scan);
    if (voltages.empty()) {
      throw std::runtime_error("Voltage grid is empty.");
    }

    std::size_t n_total = 0;
    std::size_t n_success = 0;
    std::size_t n_failed = 0;

    std::cout << "Running scan with "
              << scan.geometry_names.size() << " geometry preset(s), "
              << scan.gas_names.size() << " gas preset(s), "
              << voltages.size() << " sense-voltage point(s)";
    if (field_voltage_mode) {
      std::cout << ", fixed field voltage=" << field_voltage_V << " V";
    }
    std::cout << ", readout_mode=" << readout_mode;
    if (!primary_readout_wire_label_override.empty()) {
      std::cout << ", primary_readout_override=" << primary_readout_wire_label_override;
    }
    std::cout << ", MT=" << (base.parallel.enable_multithreading ? "true" : "false")
              << ", threads=" << base.parallel.n_threads
              << ", events=" << base.parallel.n_events
              << ", chunk=" << base.parallel.chunk_size
              << ", average_events=" << (base.parallel.average_events ? "true" : "false")
              << ", seed_catalog_mode=" << SeedCatalogModeLabel(base.seed_catalog);
    if (!base.seed_catalog.catalog_input_path.empty()) {
      std::cout << ", seed_catalog_input=" << base.seed_catalog.catalog_input_path
                << ", seed_start_idx=" << base.seed_catalog.seed_start_idx
                << ", seed_count=" << base.seed_catalog.seed_count;
    }
    if (!base.seed_catalog.catalog_output_path.empty()) {
      std::cout << ", seed_catalog_output=" << base.seed_catalog.catalog_output_path;
    }
    std::cout << ".\n";

    for (const auto& geometry_name : scan.geometry_names) {
      for (const auto& gas_name : scan.gas_names) {
        for (const double voltage : voltages) {
          ++n_total;

          RunConfig config = base;
          config.geometry = GetGeometryPreset(geometry_name);
          config.gas = GetGasPreset(gas_name);
          config.output_root = scan.output_root;

          if (!gas_file_override.empty()) {
            config.gas.metadata["mc_gas_file_override"] = gas_file_override;
            config.gas.metadata["mc_use_cache"] = "0";
          }

          if (!config.enable_trackheed) {
            config.electron_transport_mode = ElectronTransportMode::None;
          }

          ApplySenseVoltageToGeometry(&config.geometry, voltage);
          if (field_voltage_mode &&
              CountWiresWithRole(config.geometry, "field") > 0u) {
            ApplyFieldVoltageToGeometry(&config.geometry, field_voltage_V);
          }

          if (!primary_readout_wire_label_override.empty()) {
            ApplyPrimaryReadoutOverride(&config.geometry,
                                        primary_readout_wire_label_override);
          }
          ConfigureReadoutMetadataForRun(&config.geometry, readout_mode);
          ApplyReadoutConfigToRun(&config, readout_mode);

          config.geometry.metadata["n_sense_wires_total"] =
              std::to_string(CountSenseWires(config.geometry));

          config.geometry.metadata["scan_driver_active_readout_wire_labels"] =
              JoinCommaSeparated(config.readout.active_readout_wire_labels);
          config.geometry.metadata["scan_driver_n_active_readout_wires"] =
              std::to_string(config.readout.active_readout_wire_labels.size());

          config.geometry.metadata["scan_driver_primary_readout_wire_label"] =
              config.readout.primary_readout_wire_label;
          config.geometry.metadata["scan_driver_readout_mode"] =
              ToString(config.readout.mode);

          config.geometry.metadata["seed_catalog_mode"] =
              SeedCatalogModeLabel(config.seed_catalog);
          if (!config.seed_catalog.catalog_input_path.empty()) {
            config.geometry.metadata["seed_catalog_input"] =
                config.seed_catalog.catalog_input_path;
            config.geometry.metadata["seed_catalog_start_idx"] =
                std::to_string(config.seed_catalog.seed_start_idx);
            config.geometry.metadata["seed_catalog_count"] =
                std::to_string(config.seed_catalog.seed_count);
          }
          if (!config.seed_catalog.catalog_output_path.empty()) {
            config.geometry.metadata["seed_catalog_output"] =
                config.seed_catalog.catalog_output_path;
          }

          const double applied_sense_voltage =
              GetFirstWireVoltageForRole(config.geometry, "sense", voltage);
          const double applied_field_voltage =
              GetFirstWireVoltageForRole(config.geometry, "field", 0.0);

          const std::string primary_readout_label =
              GetPrimaryReadoutWireLabelOrThrow(config.geometry);
          const std::size_t n_readout_wires =
              CountReadoutWires(config.geometry);

          const std::size_t n_sense_wires_total =
              CountSenseWires(config.geometry);

          std::vector<WaveformPoint> waveform;
          try {
            RunSummary summary = RunSingleSimulation(config, &waveform);
            WriteRunOutputs(summary,
                            waveform,
                            scan.write_json,
                            scan.write_summary_csv,
                            scan.write_waveforms,
                            scan.append_manifest);

            if (summary.status.success) {
              ++n_success;
            } else {
              ++n_failed;
            }

            std::cout
                << "["
                << geometry_name << " | "
                << gas_name << " | "
                << "sense=" << applied_sense_voltage << " V"
                << " | field=" << applied_field_voltage << " V"
                << " | primary_readout=" << primary_readout_label
                << " | n_sense_total=" << n_sense_wires_total
                << " | n_readouts=" << n_readout_wires
                << " | readout_mode=" << ToString(config.readout.mode)
                << " | MT=" << (config.parallel.enable_multithreading ? "true" : "false")
                << " | threads=" << config.parallel.n_threads
                << " | events=" << config.parallel.n_events
                << " | seed_catalog=" << SeedCatalogModeLabel(config.seed_catalog)
                << "] "
                << (summary.status.success ? "OK" : "WARN")
                << " visible=" << (summary.visibility.visible ? "true" : "false")
                << " gain=" << summary.avalanche.effective_gain
                << " peakV=" << summary.noisy_shaped_voltage_metrics.absolute_peak_value
                << " snr=" << summary.visibility.snr
                << "\n";

            if (!summary.status.warnings.empty()) {
              for (const auto& w : summary.status.warnings) {
                std::cout << "  warning: " << w << "\n";
              }
            }
          } catch (const std::exception& e) {
            ++n_failed;
            std::cerr << "["
                      << geometry_name << " | "
                      << gas_name << " | "
                      << "sense=" << applied_sense_voltage << " V"
                      << " | field=" << applied_field_voltage << " V"
                      << " | primary_readout=" << primary_readout_label
                      << " | n_sense_total=" << n_sense_wires_total
                      << " | n_readouts=" << n_readout_wires
                      << " | readout_mode=" << ToString(config.readout.mode)
                      << " | MT=" << (config.parallel.enable_multithreading ? "true" : "false")
                      << " | threads=" << config.parallel.n_threads
                      << " | events=" << config.parallel.n_events
                      << " | seed_catalog=" << SeedCatalogModeLabel(config.seed_catalog)
                      << "] ERROR: "
                      << e.what() << "\n";
            if (scan.stop_on_error) {
              throw;
            }
          }
        }
      }
    }

    std::cout << "Completed scan: total=" << n_total
              << " success=" << n_success
              << " failed=" << n_failed
              << "\n";

    return (n_failed == 0) ? 0 : 1;

  } catch (const std::exception& e) {
    std::cerr << "Fatal error: " << e.what() << "\n";
    std::cerr << "Use --help for usage.\n";
    return 2;
  }
}