// FILE: src/io.cc
#include "io.hh"

#include <chrono>
#include <cmath>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

#include "presets.hh"

namespace gcss {
namespace {

std::string CurrentTimestampUtc() {
  using clock = std::chrono::system_clock;
  const auto now = clock::now();
  const std::time_t t = clock::to_time_t(now);
  std::tm tm_utc{};
#if defined(_WIN32)
  gmtime_s(&tm_utc, &t);
#else
  gmtime_r(&t, &tm_utc);
#endif
  std::ostringstream os;
  os << std::put_time(&tm_utc, "%Y-%m-%dT%H:%M:%SZ");
  return os.str();
}

std::string Indent(const int level) {
  return std::string(static_cast<std::size_t>(2 * level), ' ');
}

double GetSenseVoltageV(const GeometryPreset& geometry) {
  for (const auto& wire : geometry.wires) {
    if (wire.role == "sense") return wire.voltage_V;
  }
  return 0.0;
}

const WireInstance* FindSenseWire(const GeometryPreset& geometry) {
  for (const auto& wire : geometry.wires) {
    if (wire.role == "sense") return &wire;
  }
  return nullptr;
}

std::string ElectronTransportModeToString(const ElectronTransportMode mode) {
  switch (mode) {
    case ElectronTransportMode::None:
      return "none";
    case ElectronTransportMode::Microscopic:
      return "microscopic";
    case ElectronTransportMode::Macroscopic:
      return "macroscopic";
  }
  throw std::runtime_error("Unknown ElectronTransportMode enum value.");
}

void AppendJsonStringField(std::ostringstream& os, const std::string& key,
                           const std::string& value, const int indent,
                           const bool trailing_comma) {
  os << Indent(indent) << "\"" << JsonEscape(key) << "\": "
     << "\"" << JsonEscape(value) << "\"";
  if (trailing_comma) os << ",";
  os << "\n";
}

void AppendJsonDoubleField(std::ostringstream& os, const std::string& key,
                           const double value, const int indent,
                           const bool trailing_comma) {
  os << Indent(indent) << "\"" << JsonEscape(key) << "\": "
     << FormatDouble(value);
  if (trailing_comma) os << ",";
  os << "\n";
}

void AppendJsonBoolField(std::ostringstream& os, const std::string& key,
                         const bool value, const int indent,
                         const bool trailing_comma) {
  os << Indent(indent) << "\"" << JsonEscape(key) << "\": "
     << FormatBool(value);
  if (trailing_comma) os << ",";
  os << "\n";
}

void AppendJsonSizeField(std::ostringstream& os, const std::string& key,
                         const std::size_t value, const int indent,
                         const bool trailing_comma) {
  os << Indent(indent) << "\"" << JsonEscape(key) << "\": "
     << value;
  if (trailing_comma) os << ",";
  os << "\n";
}

void AppendStringMapJson(std::ostringstream& os,
                         const std::map<std::string, std::string>& values,
                         const int indent,
                         const bool trailing_comma) {
  os << Indent(indent) << "{\n";
  std::size_t i = 0;
  for (const auto& kv : values) {
    const bool comma = (i + 1 != values.size());
    os << Indent(indent + 1) << "\"" << JsonEscape(kv.first) << "\": "
       << "\"" << JsonEscape(kv.second) << "\"";
    if (comma) os << ",";
    os << "\n";
    ++i;
  }
  os << Indent(indent) << "}";
  if (trailing_comma) os << ",";
  os << "\n";
}

void AppendWirePresetJson(std::ostringstream& os, const WirePreset& wire,
                          const int indent, const bool trailing_comma) {
  os << Indent(indent) << "{\n";
  AppendJsonStringField(os, "name", wire.name, indent + 1, true);
  AppendJsonStringField(os, "short_label", wire.short_label, indent + 1, true);
  AppendJsonStringField(os, "core_material", wire.core_material, indent + 1, true);
  AppendJsonStringField(os, "coating_material", wire.coating_material, indent + 1, true);
  AppendJsonDoubleField(os, "core_diameter_um", wire.core_diameter_um, indent + 1, true);
  AppendJsonDoubleField(os, "coating_thickness_um", wire.coating_thickness_um, indent + 1, true);
  AppendJsonDoubleField(os, "effective_outer_diameter_um", wire.effective_outer_diameter_um,
                        indent + 1, true);
  AppendJsonDoubleField(os, "density_core_g_per_cm3", wire.density_core_g_per_cm3,
                        indent + 1, true);
  AppendJsonDoubleField(os, "density_coating_g_per_cm3", wire.density_coating_g_per_cm3,
                        indent + 1, true);
  AppendJsonDoubleField(os, "nominal_resistivity_ohm_m", wire.nominal_resistivity_ohm_m,
                        indent + 1, true);
  AppendJsonDoubleField(os, "nominal_work_function_eV", wire.nominal_work_function_eV,
                        indent + 1, true);
  AppendJsonBoolField(os, "has_conductive_coating", wire.has_conductive_coating,
                      indent + 1, true);
  AppendJsonBoolField(os, "treat_as_perfect_conductor_for_field",
                      wire.treat_as_perfect_conductor_for_field, indent + 1, true);

  os << Indent(indent + 1) << "\"radial_layers\": [\n";
  for (std::size_t i = 0; i < wire.radial_layers.size(); ++i) {
    const auto& layer = wire.radial_layers[i];
    const bool comma = (i + 1 != wire.radial_layers.size());
    os << Indent(indent + 2) << "{\n";
    AppendJsonStringField(os, "name", layer.name, indent + 3, true);
    AppendJsonStringField(os, "material", layer.material, indent + 3, true);
    AppendJsonDoubleField(os, "thickness_cm", layer.thickness_cm, indent + 3, true);
    AppendJsonDoubleField(os, "outer_radius_cm", layer.outer_radius_cm, indent + 3, true);
    AppendJsonDoubleField(os, "density_g_per_cm3", layer.density_g_per_cm3,
                          indent + 3, false);
    os << Indent(indent + 2) << "}";
    if (comma) os << ",";
    os << "\n";
  }
  os << Indent(indent + 1) << "],\n";

  os << Indent(indent + 1) << "\"metadata\": ";
  AppendStringMapJson(os, wire.metadata, indent + 1, false);

  os << Indent(indent) << "}";
  if (trailing_comma) os << ",";
  os << "\n";
}

void AppendGeometryWireJson(std::ostringstream& os, const WireInstance& wire,
                            const int indent, const bool trailing_comma) {
  const WirePreset& preset = GetWirePreset(wire.preset_name);

  os << Indent(indent) << "{\n";
  AppendJsonStringField(os, "name", wire.name, indent + 1, true);
  AppendJsonStringField(os, "role", wire.role, indent + 1, true);
  AppendJsonDoubleField(os, "x_cm", wire.x_cm, indent + 1, true);
  AppendJsonDoubleField(os, "y_cm", wire.y_cm, indent + 1, true);
  AppendJsonDoubleField(os, "diameter_cm", 2.0 * ComputeWireOuterRadiusCm(preset),
                        indent + 1, true);
  AppendJsonDoubleField(os, "voltage_V", wire.voltage_V, indent + 1, true);
  AppendJsonStringField(os, "preset_name", wire.preset_name, indent + 1, false);
  os << Indent(indent) << "}";
  if (trailing_comma) os << ",";
  os << "\n";
}

void AppendGeometryPresetJson(std::ostringstream& os, const GeometryPreset& geometry,
                              const int indent, const bool trailing_comma) {
  os << Indent(indent) << "{\n";
  AppendJsonStringField(os, "name", geometry.name, indent + 1, true);
  AppendJsonStringField(os, "short_label", geometry.short_label, indent + 1, true);
  AppendJsonDoubleField(os, "outer_radius_cm", geometry.outer_radius_cm, indent + 1, true);
  AppendJsonDoubleField(os, "half_length_cm", geometry.half_length_cm, indent + 1, true);
  AppendJsonDoubleField(os, "sensor_radius_cm", geometry.sensor_radius_cm, indent + 1, true);
  AppendJsonBoolField(os, "enable_explicit_drift_tube",
                      geometry.enable_explicit_drift_tube, indent + 1, true);
  AppendJsonBoolField(os, "enable_weighting_field",
                      geometry.enable_weighting_field, indent + 1, true);

  os << Indent(indent + 1) << "\"wires\": [\n";
  for (std::size_t i = 0; i < geometry.wires.size(); ++i) {
    AppendGeometryWireJson(os, geometry.wires[i], indent + 2,
                           i + 1 != geometry.wires.size());
  }
  os << Indent(indent + 1) << "],\n";

  os << Indent(indent + 1) << "\"metadata\": ";
  AppendStringMapJson(os, geometry.metadata, indent + 1, false);

  os << Indent(indent) << "}";
  if (trailing_comma) os << ",";
  os << "\n";
}

void AppendGasPresetJson(std::ostringstream& os, const GasPreset& gas,
                         const int indent, const bool trailing_comma) {
  os << Indent(indent) << "{\n";
  AppendJsonStringField(os, "name", gas.name, indent + 1, true);
  AppendJsonStringField(os, "short_label", gas.short_label, indent + 1, true);

  os << Indent(indent + 1) << "\"components\": [\n";
  for (std::size_t i = 0; i < gas.components.size(); ++i) {
    const auto& comp = gas.components[i];
    const bool comma = (i + 1 != gas.components.size());
    os << Indent(indent + 2) << "{\n";
    AppendJsonStringField(os, "name", comp.name, indent + 3, true);
    AppendJsonDoubleField(os, "fraction", comp.fraction, indent + 3, false);
    os << Indent(indent + 2) << "}";
    if (comma) os << ",";
    os << "\n";
  }
  os << Indent(indent + 1) << "],\n";

  AppendJsonDoubleField(os, "temperature_K", gas.temperature_K, indent + 1, true);
  AppendJsonDoubleField(os, "pressure_Torr", gas.pressure_Torr, indent + 1, true);
  AppendJsonBoolField(os, "enable_penning", gas.enable_penning, indent + 1, true);
  AppendJsonDoubleField(os, "penning_fraction", gas.penning_fraction, indent + 1, true);
  AppendJsonDoubleField(os, "penning_lambda_cm", gas.penning_lambda_cm, indent + 1, true);

  os << Indent(indent + 1) << "\"metadata\": ";
  AppendStringMapJson(os, gas.metadata, indent + 1, false);

  os << Indent(indent) << "}";
  if (trailing_comma) os << ",";
  os << "\n";
}

void AppendPulseMetricsJson(std::ostringstream& os, const PulseMetrics& m,
                            const int indent, const bool trailing_comma) {
  os << Indent(indent) << "{\n";
  AppendJsonDoubleField(os, "peak_value", m.peak_value, indent + 1, true);
  AppendJsonDoubleField(os, "peak_time_ns", m.peak_time_ns, indent + 1, true);
  AppendJsonDoubleField(os, "trough_value", m.trough_value, indent + 1, true);
  AppendJsonDoubleField(os, "trough_time_ns", m.trough_time_ns, indent + 1, true);
  AppendJsonDoubleField(os, "absolute_peak_value", m.absolute_peak_value, indent + 1, true);
  AppendJsonDoubleField(os, "integral_value", m.integral_value, indent + 1, true);
  AppendJsonDoubleField(os, "fwhm_ns", m.fwhm_ns, indent + 1, true);
  AppendJsonDoubleField(os, "rise_time_10_90_ns", m.rise_time_10_90_ns, indent + 1, true);
  AppendJsonDoubleField(os, "fall_time_90_10_ns", m.fall_time_90_10_ns, indent + 1, true);
  AppendJsonDoubleField(os, "baseline_mean", m.baseline_mean, indent + 1, true);
  AppendJsonDoubleField(os, "baseline_rms", m.baseline_rms, indent + 1, true);
  AppendJsonBoolField(os, "found_peak", m.found_peak, indent + 1, true);
  AppendJsonBoolField(os, "found_fwhm", m.found_fwhm, indent + 1, false);
  os << Indent(indent) << "}";
  if (trailing_comma) os << ",";
  os << "\n";
}

void AppendEndpointCollectionJson(std::ostringstream& os,
                                  const EndpointCollectionSummary& c,
                                  const int indent,
                                  const bool trailing_comma) {
  os << Indent(indent) << "{\n";
  AppendJsonSizeField(os, "n_endpoints_total", c.n_endpoints_total, indent + 1, true);
  AppendJsonSizeField(os, "n_endpoints_missing_label", c.n_endpoints_missing_label,
                      indent + 1, true);
  AppendJsonSizeField(os, "n_endpoints_on_sense", c.n_endpoints_on_sense,
                      indent + 1, true);
  AppendJsonSizeField(os, "n_endpoints_on_field", c.n_endpoints_on_field,
                      indent + 1, true);
  AppendJsonSizeField(os, "n_endpoints_on_other", c.n_endpoints_on_other,
                      indent + 1, false);
  os << Indent(indent) << "}";
  if (trailing_comma) os << ",";
  os << "\n";
}

}  // namespace

std::string EscapeCsvField(const std::string& value) {
  const bool needs_quotes =
      value.find(',') != std::string::npos ||
      value.find('"') != std::string::npos ||
      value.find('\n') != std::string::npos ||
      value.find('\r') != std::string::npos;
  if (!needs_quotes) return value;

  std::string escaped;
  escaped.reserve(value.size() + 8);
  escaped.push_back('"');
  for (const char c : value) {
    if (c == '"') {
      escaped.push_back('"');
      escaped.push_back('"');
    } else {
      escaped.push_back(c);
    }
  }
  escaped.push_back('"');
  return escaped;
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

std::string FormatDouble(const double value, const int precision) {
  if (std::isnan(value)) return "null";
  if (std::isinf(value)) return (value > 0.0) ? "\"inf\"" : "\"-inf\"";

  std::ostringstream os;
  os << std::setprecision(precision) << std::scientific << value;
  return os.str();
}

std::string FormatBool(const bool value) {
  return value ? "true" : "false";
}

std::filesystem::path BuildRunDirectory(const RunConfig& config) {
  return std::filesystem::path(config.output_root) /
         config.geometry.name /
         config.gas.name;
}

std::filesystem::path BuildJsonPath(const RunConfig& config) {
  return BuildRunDirectory(config) /
         (CanonicalVoltageTag(GetSenseVoltageV(config.geometry)) + ".json");
}

std::filesystem::path BuildSummaryCsvPath(const RunConfig& config) {
  return BuildRunDirectory(config) /
         (CanonicalVoltageTag(GetSenseVoltageV(config.geometry)) + "_summary.csv");
}

std::filesystem::path BuildWaveformCsvPath(const RunConfig& config) {
  return BuildRunDirectory(config) /
         (CanonicalVoltageTag(GetSenseVoltageV(config.geometry)) + "_waveform.csv");
}

std::filesystem::path BuildManifestPath(const std::string& output_root) {
  return std::filesystem::path(output_root) / "manifest.csv";
}

void EnsureDirectoryExists(const std::filesystem::path& directory) {
  if (directory.empty()) return;
  std::error_code ec;
  std::filesystem::create_directories(directory, ec);
  if (ec) {
    throw std::runtime_error("Failed to create directory '" + directory.string() +
                             "': " + ec.message());
  }
}

void EnsureParentDirectoryExists(const std::filesystem::path& file_path) {
  EnsureDirectoryExists(file_path.parent_path());
}

ManifestRow BuildManifestRow(const RunSummary& summary) {
  ManifestRow row;
  row.run_id = summary.run_id;
  row.timestamp_utc =
      summary.timestamp_utc.empty() ? CurrentTimestampUtc() : summary.timestamp_utc;
  row.geometry_name = summary.config.geometry.name;
  row.gas_name = summary.config.gas.name;
  row.high_voltage_V = GetSenseVoltageV(summary.config.geometry);
  row.wire_surface_field_kV_per_cm = summary.derived.wire_surface_field_kV_per_cm;
  row.n_clusters = summary.ionization.n_clusters;
  row.n_primary_electrons = summary.ionization.n_primary_electrons;
  row.n_avalanche_electrons = summary.avalanche.n_avalanche_electrons;
  row.n_avalanche_ions = summary.avalanche.n_avalanche_ions;
  row.effective_gain = summary.avalanche.effective_gain;
  row.created_charge_C = summary.ionization.estimated_created_charge_C;
  row.collected_charge_C = summary.avalanche.total_collected_charge_C;
  row.raw_peak_V = summary.raw_voltage_metrics.absolute_peak_value;
  row.shaped_peak_V = summary.shaped_voltage_metrics.absolute_peak_value;
  row.noisy_shaped_peak_V = summary.noisy_shaped_voltage_metrics.absolute_peak_value;
  row.shaped_fwhm_ns = summary.shaped_voltage_metrics.fwhm_ns;
  row.noisy_shaped_fwhm_ns = summary.noisy_shaped_voltage_metrics.fwhm_ns;
  row.scope_noise_rms_V = summary.visibility.noise_rms_V;
  row.scope_snr = summary.visibility.snr;
  row.visible = summary.visibility.visible;
  row.success = summary.status.success;
  row.json_path = summary.json_path;
  row.waveform_csv_path = summary.waveform_csv_path;

  const WireInstance* sense = FindSenseWire(summary.config.geometry);
  if (sense != nullptr) {
    row.sense_wire_name = sense->name;
    row.sense_wire_preset_name = sense->preset_name;
  }

  return row;
}

std::string SerializeRunSummaryJson(const RunSummary& summary) {
  std::ostringstream os;
  os << "{\n";
  AppendJsonStringField(os, "run_id", summary.run_id, 1, true);
  AppendJsonStringField(
      os,
      "timestamp_utc",
      summary.timestamp_utc.empty() ? CurrentTimestampUtc() : summary.timestamp_utc,
      1,
      true);
  AppendJsonStringField(os, "output_directory", summary.output_directory, 1, true);
  AppendJsonStringField(os, "json_path", summary.json_path, 1, true);
  AppendJsonStringField(os, "summary_csv_path", summary.summary_csv_path, 1, true);
  AppendJsonStringField(os, "waveform_csv_path", summary.waveform_csv_path, 1, true);

  os << Indent(1) << "\"config\": {\n";
  AppendJsonStringField(os, "run_tag", summary.config.run_tag, 2, true);
  AppendJsonStringField(os, "executable_name", summary.config.executable_name, 2, true);
  AppendJsonStringField(os, "executable_version", summary.config.executable_version, 2, true);
  AppendJsonDoubleField(os, "high_voltage_V", GetSenseVoltageV(summary.config.geometry), 2, true);
  AppendJsonBoolField(os, "enable_trackheed", summary.config.enable_trackheed, 2, true);
  AppendJsonStringField(os, "electron_transport_mode",
                        ElectronTransportModeToString(summary.config.electron_transport_mode),
                        2, true);
  AppendJsonBoolField(os, "enable_ion_drift", summary.config.enable_ion_drift, 2, true);
  AppendJsonBoolField(os, "enable_debug", summary.config.enable_debug, 2, true);
  AppendJsonStringField(os, "output_root", summary.config.output_root, 2, true);

  os << Indent(2) << "\"geometry\": ";
  AppendGeometryPresetJson(os, summary.config.geometry, 2, true);

  if (const WireInstance* sense = FindSenseWire(summary.config.geometry); sense != nullptr) {
    os << Indent(2) << "\"sense_wire_preset\": ";
    AppendWirePresetJson(os, GetWirePreset(sense->preset_name), 2, true);
  } else {
    os << Indent(2) << "\"sense_wire_preset\": null,\n";
  }

  os << Indent(2) << "\"gas\": ";
  AppendGasPresetJson(os, summary.config.gas, 2, true);

  os << Indent(2) << "\"track\": {\n";
  AppendJsonDoubleField(os, "impact_parameter_cm", summary.config.track.impact_parameter_cm, 3, true);
  AppendJsonDoubleField(os, "phi0_rad", summary.config.track.phi0_rad, 3, true);
  AppendJsonDoubleField(os, "x0_cm", summary.config.track.x0_cm, 3, true);
  AppendJsonDoubleField(os, "y0_cm", summary.config.track.y0_cm, 3, true);
  AppendJsonDoubleField(os, "z0_cm", summary.config.track.z0_cm, 3, true);
  AppendJsonDoubleField(os, "dx", summary.config.track.dx, 3, true);
  AppendJsonDoubleField(os, "dy", summary.config.track.dy, 3, true);
  AppendJsonDoubleField(os, "dz", summary.config.track.dz, 3, true);
  AppendJsonDoubleField(os, "kinetic_energy_eV", summary.config.track.kinetic_energy_eV, 3, true);
  os << Indent(3) << "\"pdg\": " << summary.config.track.pdg << ",\n";
  AppendJsonBoolField(os, "is_muon_minus", summary.config.track.is_muon_minus, 3, true);
  AppendJsonDoubleField(os, "user_requested_length_cm",
                        summary.config.track.user_requested_length_cm, 3, true);
  AppendJsonBoolField(os, "auto_compute_safe_length",
                      summary.config.track.auto_compute_safe_length, 3, true);
  os << Indent(3) << "\"random_seed\": " << summary.config.track.random_seed << "\n";
  os << Indent(2) << "},\n";

  os << Indent(2) << "\"signal\": {\n";
  AppendJsonDoubleField(os, "t_start_ns", summary.config.signal.t_start_ns, 3, true);
  AppendJsonDoubleField(os, "t_end_ns", summary.config.signal.t_end_ns, 3, true);
  AppendJsonDoubleField(os, "t_step_ns", summary.config.signal.t_step_ns, 3, true);
  AppendJsonBoolField(os, "enable_ion_signal", summary.config.signal.enable_ion_signal, 3, true);
  AppendJsonBoolField(os, "enable_electron_signal",
                      summary.config.signal.enable_electron_signal, 3, true);
  AppendJsonBoolField(os, "enable_direct_muon_image_current_estimate",
                      summary.config.signal.enable_direct_muon_image_current_estimate, 3, true);
  AppendJsonDoubleField(os, "direct_muon_image_current_peak_A",
                        summary.config.signal.direct_muon_image_current_peak_A, 3, true);
  AppendJsonDoubleField(os, "direct_muon_image_current_sigma_ns",
                        summary.config.signal.direct_muon_image_current_sigma_ns, 3, true);
  AppendJsonBoolField(os, "enable_signal_averaging",
                      summary.config.signal.enable_signal_averaging, 3, false);
  os << Indent(2) << "},\n";

  os << Indent(2) << "\"scope\": {\n";
  AppendJsonDoubleField(os, "termination_ohm", summary.config.scope.termination_ohm, 3, true);
  AppendJsonDoubleField(os, "analog_bandwidth_Hz", summary.config.scope.analog_bandwidth_Hz, 3, true);
  AppendJsonDoubleField(os, "noise_rms_V", summary.config.scope.noise_rms_V, 3, true);
  AppendJsonDoubleField(os, "minimum_visible_peak_V",
                        summary.config.scope.minimum_visible_peak_V, 3, true);
  AppendJsonDoubleField(os, "minimum_visible_snr",
                        summary.config.scope.minimum_visible_snr, 3, true);
  AppendJsonBoolField(os, "add_noise_for_waveform_output",
                      summary.config.scope.add_noise_for_waveform_output, 3, true);
  AppendJsonBoolField(os, "use_single_pole_lowpass",
                      summary.config.scope.use_single_pole_lowpass, 3, true);
  AppendJsonBoolField(os, "classify_on_shaped_waveform",
                      summary.config.scope.classify_on_shaped_waveform, 3, false);
  os << Indent(2) << "}\n";

  os << Indent(1) << "},\n";

  os << Indent(1) << "\"track_window\": {\n";
  AppendJsonDoubleField(os, "entry_x_cm", summary.track_window.entry_x_cm, 2, true);
  AppendJsonDoubleField(os, "entry_y_cm", summary.track_window.entry_y_cm, 2, true);
  AppendJsonDoubleField(os, "entry_z_cm", summary.track_window.entry_z_cm, 2, true);
  AppendJsonDoubleField(os, "exit_x_cm", summary.track_window.exit_x_cm, 2, true);
  AppendJsonDoubleField(os, "exit_y_cm", summary.track_window.exit_y_cm, 2, true);
  AppendJsonDoubleField(os, "exit_z_cm", summary.track_window.exit_z_cm, 2, true);
  AppendJsonDoubleField(os, "safe_length_cm", summary.track_window.safe_length_cm, 2, true);
  AppendJsonBoolField(os, "valid", summary.track_window.valid, 2, false);
  os << Indent(1) << "},\n";

  os << Indent(1) << "\"ionization\": {\n";
  AppendJsonBoolField(os, "attempted_trackheed", summary.ionization.attempted_trackheed, 2, true);
  AppendJsonBoolField(os, "trackheed_initialized", summary.ionization.trackheed_initialized, 2, true);
  AppendJsonBoolField(os, "track_started_inside_gas",
                      summary.ionization.track_started_inside_gas, 2, true);
  AppendJsonSizeField(os, "n_clusters", summary.ionization.n_clusters, 2, true);
  AppendJsonSizeField(os, "n_primary_electrons",
                      summary.ionization.n_primary_electrons, 2, true);
  AppendJsonDoubleField(os, "estimated_mean_w_eV",
                        summary.ionization.estimated_mean_w_eV, 2, true);
  AppendJsonDoubleField(os, "estimated_created_pairs",
                        summary.ionization.estimated_created_pairs, 2, true);
  AppendJsonDoubleField(os, "estimated_created_charge_C",
                        summary.ionization.estimated_created_charge_C, 2, true);
  AppendJsonDoubleField(os, "deposited_energy_eV",
                        summary.ionization.deposited_energy_eV, 2, true);
  AppendJsonDoubleField(os, "track_length_cm", summary.ionization.track_length_cm, 2, false);
  os << Indent(1) << "},\n";

  os << Indent(1) << "\"avalanche\": {\n";
  AppendJsonBoolField(os, "attempted_avalanche", summary.avalanche.attempted_avalanche, 2, true);
  AppendJsonSizeField(os, "n_drifted_primary_electrons",
                      summary.avalanche.n_drifted_primary_electrons, 2, true);
  AppendJsonSizeField(os, "n_avalanche_electrons",
                      summary.avalanche.n_avalanche_electrons, 2, true);
  AppendJsonSizeField(os, "n_avalanche_ions",
                      summary.avalanche.n_avalanche_ions, 2, true);
  AppendJsonDoubleField(os, "effective_gain", summary.avalanche.effective_gain, 2, true);
  AppendJsonDoubleField(os, "total_collected_charge_C",
                        summary.avalanche.total_collected_charge_C, 2, true);
  os << Indent(2) << "\"collection\": ";
  AppendEndpointCollectionJson(os, summary.avalanche.collection, 2, false);
  os << Indent(1) << "},\n";

  os << Indent(1) << "\"gas_current_metrics\": ";
  AppendPulseMetricsJson(os, summary.gas_current_metrics, 1, true);
  os << Indent(1) << "\"total_current_metrics\": ";
  AppendPulseMetricsJson(os, summary.total_current_metrics, 1, true);
  os << Indent(1) << "\"raw_voltage_metrics\": ";
  AppendPulseMetricsJson(os, summary.raw_voltage_metrics, 1, true);
  os << Indent(1) << "\"shaped_voltage_metrics\": ";
  AppendPulseMetricsJson(os, summary.shaped_voltage_metrics, 1, true);
  os << Indent(1) << "\"noisy_shaped_voltage_metrics\": ";
  AppendPulseMetricsJson(os, summary.noisy_shaped_voltage_metrics, 1, true);

  os << Indent(1) << "\"visibility\": {\n";
  AppendJsonDoubleField(os, "signal_peak_V", summary.visibility.signal_peak_V, 2, true);
  AppendJsonDoubleField(os, "signal_abs_peak_V", summary.visibility.signal_abs_peak_V, 2, true);
  AppendJsonDoubleField(os, "noise_rms_V", summary.visibility.noise_rms_V, 2, true);
  AppendJsonDoubleField(os, "snr", summary.visibility.snr, 2, true);
  AppendJsonBoolField(os, "passes_peak_threshold",
                      summary.visibility.passes_peak_threshold, 2, true);
  AppendJsonBoolField(os, "passes_snr_threshold",
                      summary.visibility.passes_snr_threshold, 2, true);
  AppendJsonBoolField(os, "visible", summary.visibility.visible, 2, false);
  os << Indent(1) << "},\n";

  os << Indent(1) << "\"derived\": {\n";
  AppendJsonStringField(os, "sense_wire_name", summary.derived.sense_wire_name, 2, true);
  AppendJsonStringField(os, "sense_wire_preset_name", summary.derived.sense_wire_preset_name, 2, true);
  AppendJsonDoubleField(os, "sense_wire_voltage_V", summary.derived.sense_wire_voltage_V, 2, true);
  AppendJsonDoubleField(os, "wire_radius_cm", summary.derived.wire_radius_cm, 2, true);
  AppendJsonDoubleField(os, "wire_surface_field_V_per_cm",
                        summary.derived.wire_surface_field_V_per_cm, 2, true);
  AppendJsonDoubleField(os, "wire_surface_field_kV_per_cm",
                        summary.derived.wire_surface_field_kV_per_cm, 2, true);
  AppendJsonDoubleField(os, "termination_ohm", summary.derived.termination_ohm, 2, true);
  AppendJsonDoubleField(os, "bandwidth_Hz", summary.derived.bandwidth_Hz, 2, true);
  AppendJsonDoubleField(os, "max_raw_voltage_V", summary.derived.max_raw_voltage_V, 2, true);
  AppendJsonDoubleField(os, "min_raw_voltage_V", summary.derived.min_raw_voltage_V, 2, true);
  AppendJsonDoubleField(os, "max_shaped_voltage_V", summary.derived.max_shaped_voltage_V, 2, true);
  AppendJsonDoubleField(os, "min_shaped_voltage_V", summary.derived.min_shaped_voltage_V, 2, true);
  AppendJsonSizeField(os, "n_wires_total", summary.derived.n_wires_total, 2, true);
  AppendJsonSizeField(os, "n_sense_wires", summary.derived.n_sense_wires, 2, true);
  AppendJsonSizeField(os, "n_field_wires", summary.derived.n_field_wires, 2, false);
  os << Indent(1) << "},\n";

  os << Indent(1) << "\"status\": {\n";
  AppendJsonBoolField(os, "success", summary.status.success, 2, true);
  AppendJsonBoolField(os, "used_garfield_transport", summary.status.used_garfield_transport, 2, true);
  AppendJsonBoolField(os, "used_scope_model", summary.status.used_scope_model, 2, true);
  AppendJsonBoolField(os, "voltage_zero_case", summary.status.voltage_zero_case, 2, true);
  AppendJsonBoolField(os, "skipped_avalanche_due_to_zero_voltage",
                      summary.status.skipped_avalanche_due_to_zero_voltage, 2, true);
  AppendJsonStringField(os, "message", summary.status.message, 2, true);

  os << Indent(2) << "\"warnings\": [\n";
  for (std::size_t i = 0; i < summary.status.warnings.size(); ++i) {
    os << Indent(3) << "\"" << JsonEscape(summary.status.warnings[i]) << "\"";
    if (i + 1 != summary.status.warnings.size()) os << ",";
    os << "\n";
  }
  os << Indent(2) << "]\n";
  os << Indent(1) << "}\n";

  os << "}\n";
  return os.str();
}

std::string SerializeWaveformCsv(const std::vector<WaveformPoint>& waveform) {
  std::ostringstream os;
  os << "time_ns,gas_induced_current_A,direct_muon_image_current_A,total_current_A,"
        "raw_voltage_V,shaped_voltage_V,noisy_shaped_voltage_V\n";
  for (const auto& p : waveform) {
    os << FormatDouble(p.time_ns) << ","
       << FormatDouble(p.gas_induced_current_A) << ","
       << FormatDouble(p.direct_muon_image_current_A) << ","
       << FormatDouble(p.total_current_A) << ","
       << FormatDouble(p.raw_voltage_V) << ","
       << FormatDouble(p.shaped_voltage_V) << ","
       << FormatDouble(p.noisy_shaped_voltage_V) << "\n";
  }
  return os.str();
}

std::string SerializeSingleRunSummaryCsv(const RunSummary& summary) {
  const ManifestRow row = BuildManifestRow(summary);
  std::ostringstream os;
  os << SerializeManifestHeader();
  os << SerializeManifestRow(row);
  return os.str();
}

std::string SerializeManifestHeader() {
  return "run_id,timestamp_utc,geometry_name,gas_name,high_voltage_V,"
         "sense_wire_name,sense_wire_preset_name,"
         "wire_surface_field_kV_per_cm,n_clusters,n_primary_electrons,"
         "n_avalanche_electrons,n_avalanche_ions,effective_gain,"
         "created_charge_C,collected_charge_C,raw_peak_V,shaped_peak_V,"
         "noisy_shaped_peak_V,shaped_fwhm_ns,noisy_shaped_fwhm_ns,"
         "scope_noise_rms_V,scope_snr,visible,success,json_path,waveform_csv_path\n";
}

std::string SerializeManifestRow(const ManifestRow& row) {
  std::ostringstream os;
  os << EscapeCsvField(row.run_id) << ","
     << EscapeCsvField(row.timestamp_utc) << ","
     << EscapeCsvField(row.geometry_name) << ","
     << EscapeCsvField(row.gas_name) << ","
     << FormatDouble(row.high_voltage_V) << ","
     << EscapeCsvField(row.sense_wire_name) << ","
     << EscapeCsvField(row.sense_wire_preset_name) << ","
     << FormatDouble(row.wire_surface_field_kV_per_cm) << ","
     << row.n_clusters << ","
     << row.n_primary_electrons << ","
     << row.n_avalanche_electrons << ","
     << row.n_avalanche_ions << ","
     << FormatDouble(row.effective_gain) << ","
     << FormatDouble(row.created_charge_C) << ","
     << FormatDouble(row.collected_charge_C) << ","
     << FormatDouble(row.raw_peak_V) << ","
     << FormatDouble(row.shaped_peak_V) << ","
     << FormatDouble(row.noisy_shaped_peak_V) << ","
     << FormatDouble(row.shaped_fwhm_ns) << ","
     << FormatDouble(row.noisy_shaped_fwhm_ns) << ","
     << FormatDouble(row.scope_noise_rms_V) << ","
     << FormatDouble(row.scope_snr) << ","
     << (row.visible ? "1" : "0") << ","
     << (row.success ? "1" : "0") << ","
     << EscapeCsvField(row.json_path) << ","
     << EscapeCsvField(row.waveform_csv_path) << "\n";
  return os.str();
}

void WriteTextFile(const std::filesystem::path& path, const std::string& content) {
  EnsureParentDirectoryExists(path);
  std::ofstream out(path);
  if (!out) {
    throw std::runtime_error("Failed to open file for writing: " + path.string());
  }
  out << content;
  if (!out) {
    throw std::runtime_error("Failed while writing file: " + path.string());
  }
}

void WriteRunSummaryJson(const RunSummary& summary) {
  WriteTextFile(summary.json_path, SerializeRunSummaryJson(summary));
}

void WriteWaveformCsv(const RunSummary& summary,
                      const std::vector<WaveformPoint>& waveform) {
  WriteTextFile(summary.waveform_csv_path, SerializeWaveformCsv(waveform));
}

void WriteSingleRunSummaryCsv(const RunSummary& summary) {
  WriteTextFile(summary.summary_csv_path, SerializeSingleRunSummaryCsv(summary));
}

void AppendManifestRow(const std::string& output_root, const ManifestRow& row) {
  const auto path = BuildManifestPath(output_root);
  EnsureParentDirectoryExists(path);

  const bool write_header =
      (!std::filesystem::exists(path)) || std::filesystem::file_size(path) == 0u;

  std::ofstream out(path, std::ios::app);
  if (!out) {
    throw std::runtime_error("Failed to open manifest for append: " + path.string());
  }

  if (write_header) {
    out << SerializeManifestHeader();
  }
  out << SerializeManifestRow(row);

  if (!out) {
    throw std::runtime_error("Failed while appending manifest: " + path.string());
  }
}

void WriteRunOutputs(const RunSummary& summary,
                     const std::vector<WaveformPoint>& waveform,
                     const bool write_json,
                     const bool write_summary_csv,
                     const bool write_waveform_csv,
                     const bool append_manifest) {
  if (write_json) {
    WriteRunSummaryJson(summary);
  }
  if (write_summary_csv) {
    WriteSingleRunSummaryCsv(summary);
  }
  if (write_waveform_csv) {
    WriteWaveformCsv(summary, waveform);
  }
  if (append_manifest) {
    AppendManifestRow(summary.config.output_root, BuildManifestRow(summary));
  }
}

}  // namespace gcss