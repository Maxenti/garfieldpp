#include "io.hh"

#include <chrono>
#include <cmath>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <stdexcept>
#include <utility>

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

double GetFieldVoltageV(const GeometryPreset& geometry) {
  for (const auto& wire : geometry.wires) {
    if (wire.role == "field") return wire.voltage_V;
  }
  return 0.0;
}

bool HasFieldWires(const GeometryPreset& geometry) {
  for (const auto& wire : geometry.wires) {
    if (wire.role == "field") return true;
  }
  return false;
}

std::string BuildVoltageStem(const GeometryPreset& geometry) {
  std::ostringstream os;
  os << CanonicalVoltageTag(GetSenseVoltageV(geometry));
  if (HasFieldWires(geometry)) {
    os << "__field_" << CanonicalVoltageTag(GetFieldVoltageV(geometry));
  }
  return os.str();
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

std::string ReadoutModeToString(const ReadoutMode mode) {
  return ToString(mode);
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

std::string JoinCommaSeparated(const std::vector<std::string>& values) {
  std::ostringstream os;
  for (std::size_t i = 0; i < values.size(); ++i) {
    if (i > 0) os << ",";
    os << values[i];
  }
  return os.str();
}

std::string ResolvePrimaryReadoutWireLabel(const RunSummary& summary) {
  if (!summary.config.readout.primary_readout_wire_label.empty()) {
    return summary.config.readout.primary_readout_wire_label;
  }
  if (!summary.derived.primary_readout_wire_label.empty()) {
    return summary.derived.primary_readout_wire_label;
  }
  return GetPrimaryReadoutWireLabelOrThrow(summary.config.geometry);
}

std::vector<std::string> ResolveActiveReadoutWireLabels(const RunSummary& summary) {
  if (!summary.config.readout.active_readout_wire_labels.empty()) {
    return summary.config.readout.active_readout_wire_labels;
  }
  if (!summary.multi_readout.active_readout_wire_labels.empty()) {
    return summary.multi_readout.active_readout_wire_labels;
  }
  return GetReadoutWireLabels(summary.config.geometry);
}

const WireInstance* FindPrimaryReadoutWireInGeometry(const RunSummary& summary) {
  const std::string label = ResolvePrimaryReadoutWireLabel(summary);
  const WireInstance* by_label = FindWireByLabel(summary.config.geometry, label);
  if (by_label != nullptr) return by_label;

  for (const auto& wire : summary.config.geometry.wires) {
    if (!wire.readout_label.empty() && wire.readout_label == label) return &wire;
  }
  return nullptr;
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

void AppendJsonIntField(std::ostringstream& os, const std::string& key,
                        const int value, const int indent,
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
  AppendJsonStringField(os, "readout_label", wire.readout_label, indent + 1, true);
  AppendJsonStringField(os, "role", wire.role, indent + 1, true);
  AppendJsonDoubleField(os, "x_cm", wire.x_cm, indent + 1, true);
  AppendJsonDoubleField(os, "y_cm", wire.y_cm, indent + 1, true);
  AppendJsonDoubleField(os, "diameter_cm", 2.0 * ComputeWireOuterRadiusCm(preset),
                        indent + 1, true);
  AppendJsonDoubleField(os, "voltage_V", wire.voltage_V, indent + 1, true);
  AppendJsonStringField(os, "preset_name", wire.preset_name, indent + 1, true);
  os << Indent(indent + 1) << "\"metadata\": ";
  AppendStringMapJson(os, wire.metadata, indent + 1, false);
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

void AppendEventAggregateMetricsJson(std::ostringstream& os,
                                     const EventAggregateMetrics& e,
                                     const int indent,
                                     const bool trailing_comma) {
  os << Indent(indent) << "{\n";
  AppendJsonBoolField(os, "available", e.available, indent + 1, true);
  AppendJsonSizeField(os, "n_events_total", e.n_events_total, indent + 1, true);
  AppendJsonSizeField(os, "n_events_visible", e.n_events_visible, indent + 1, true);
  AppendJsonDoubleField(os, "visible_fraction", e.visible_fraction, indent + 1, true);

  AppendJsonDoubleField(os, "peak_mean_V", e.peak_mean_V, indent + 1, true);
  AppendJsonDoubleField(os, "peak_median_V", e.peak_median_V, indent + 1, true);
  AppendJsonDoubleField(os, "peak_stddev_V", e.peak_stddev_V, indent + 1, true);
  AppendJsonDoubleField(os, "peak_min_V", e.peak_min_V, indent + 1, true);
  AppendJsonDoubleField(os, "peak_p10_V", e.peak_p10_V, indent + 1, true);
  AppendJsonDoubleField(os, "peak_p25_V", e.peak_p25_V, indent + 1, true);
  AppendJsonDoubleField(os, "peak_p75_V", e.peak_p75_V, indent + 1, true);
  AppendJsonDoubleField(os, "peak_p90_V", e.peak_p90_V, indent + 1, true);
  AppendJsonDoubleField(os, "peak_max_V", e.peak_max_V, indent + 1, true);

  AppendJsonDoubleField(os, "snr_mean", e.snr_mean, indent + 1, true);
  AppendJsonDoubleField(os, "snr_median", e.snr_median, indent + 1, true);
  AppendJsonDoubleField(os, "snr_stddev", e.snr_stddev, indent + 1, true);
  AppendJsonDoubleField(os, "snr_min", e.snr_min, indent + 1, true);
  AppendJsonDoubleField(os, "snr_p10", e.snr_p10, indent + 1, true);
  AppendJsonDoubleField(os, "snr_p25", e.snr_p25, indent + 1, true);
  AppendJsonDoubleField(os, "snr_p75", e.snr_p75, indent + 1, true);
  AppendJsonDoubleField(os, "snr_p90", e.snr_p90, indent + 1, true);
  AppendJsonDoubleField(os, "snr_max", e.snr_max, indent + 1, true);

  AppendJsonDoubleField(os, "gain_mean", e.gain_mean, indent + 1, true);
  AppendJsonDoubleField(os, "gain_median", e.gain_median, indent + 1, true);
  AppendJsonDoubleField(os, "gain_stddev", e.gain_stddev, indent + 1, true);
  AppendJsonDoubleField(os, "gain_min", e.gain_min, indent + 1, true);
  AppendJsonDoubleField(os, "gain_p10", e.gain_p10, indent + 1, true);
  AppendJsonDoubleField(os, "gain_p25", e.gain_p25, indent + 1, true);
  AppendJsonDoubleField(os, "gain_p75", e.gain_p75, indent + 1, true);
  AppendJsonDoubleField(os, "gain_p90", e.gain_p90, indent + 1, true);
  AppendJsonDoubleField(os, "gain_max", e.gain_max, indent + 1, true);

  AppendJsonDoubleField(os, "collected_charge_mean_C", e.collected_charge_mean_C, indent + 1, true);
  AppendJsonDoubleField(os, "collected_charge_median_C", e.collected_charge_median_C, indent + 1, true);
  AppendJsonDoubleField(os, "collected_charge_stddev_C", e.collected_charge_stddev_C, indent + 1, true);
  AppendJsonDoubleField(os, "collected_charge_min_C", e.collected_charge_min_C, indent + 1, true);
  AppendJsonDoubleField(os, "collected_charge_p10_C", e.collected_charge_p10_C, indent + 1, true);
  AppendJsonDoubleField(os, "collected_charge_p25_C", e.collected_charge_p25_C, indent + 1, true);
  AppendJsonDoubleField(os, "collected_charge_p75_C", e.collected_charge_p75_C, indent + 1, true);
  AppendJsonDoubleField(os, "collected_charge_p90_C", e.collected_charge_p90_C, indent + 1, true);
  AppendJsonDoubleField(os, "collected_charge_max_C", e.collected_charge_max_C, indent + 1, false);

  os << Indent(indent) << "}";
  if (trailing_comma) os << ",";
  os << "\n";
}

void AppendSummaryObservableModeJson(std::ostringstream& os,
                                     const SummaryObservableMode& m,
                                     const int indent,
                                     const bool trailing_comma) {
  os << Indent(indent) << "{\n";
  AppendJsonBoolField(os, "waveform_metrics_from_saved_waveform",
                      m.waveform_metrics_from_saved_waveform, indent + 1, true);
  AppendJsonBoolField(os, "event_distribution_metrics_available",
                      m.event_distribution_metrics_available, indent + 1, true);
  AppendJsonBoolField(os, "legacy_fields_replaced_by_event_aggregates",
                      m.legacy_fields_replaced_by_event_aggregates, indent + 1, true);
  AppendJsonStringField(os, "mode_label", m.mode_label, indent + 1, false);
  os << Indent(indent) << "}";
  if (trailing_comma) os << ",";
  os << "\n";
}

void AppendReadoutConfigJson(std::ostringstream& os,
                             const ReadoutConfig& readout,
                             const int indent,
                             const bool trailing_comma) {
  os << Indent(indent) << "{\n";
  AppendJsonStringField(os, "mode", ReadoutModeToString(readout.mode), indent + 1, true);
  AppendJsonStringField(os, "primary_readout_wire_label",
                        readout.primary_readout_wire_label, indent + 1, true);
  os << Indent(indent + 1) << "\"active_readout_wire_labels\": "
     << JoinJsonStringArray(readout.active_readout_wire_labels) << "\n";
  os << Indent(indent) << "}";
  if (trailing_comma) os << ",";
  os << "\n";
}

void AppendChannelPulseSummaryJson(std::ostringstream& os,
                                   const ChannelPulseSummary& pulse,
                                   const int indent,
                                   const bool trailing_comma) {
  os << Indent(indent) << "{\n";
  AppendJsonStringField(os, "wire_label", pulse.wire_label, indent + 1, true);
  AppendJsonStringField(os, "wire_role", pulse.wire_role, indent + 1, true);
  AppendJsonStringField(os, "wire_preset_name", pulse.wire_preset_name, indent + 1, true);
  os << Indent(indent + 1) << "\"gas_current_metrics\": ";
  AppendPulseMetricsJson(os, pulse.gas_current_metrics, indent + 1, true);
  os << Indent(indent + 1) << "\"total_current_metrics\": ";
  AppendPulseMetricsJson(os, pulse.total_current_metrics, indent + 1, true);
  os << Indent(indent + 1) << "\"raw_voltage_metrics\": ";
  AppendPulseMetricsJson(os, pulse.raw_voltage_metrics, indent + 1, true);
  os << Indent(indent + 1) << "\"shaped_voltage_metrics\": ";
  AppendPulseMetricsJson(os, pulse.shaped_voltage_metrics, indent + 1, true);
  os << Indent(indent + 1) << "\"noisy_shaped_voltage_metrics\": ";
  AppendPulseMetricsJson(os, pulse.noisy_shaped_voltage_metrics, indent + 1, false);
  os << Indent(indent) << "}";
  if (trailing_comma) os << ",";
  os << "\n";
}

void AppendChannelVisibilitySummaryJson(std::ostringstream& os,
                                        const ChannelVisibilitySummary& vis,
                                        const int indent,
                                        const bool trailing_comma) {
  os << Indent(indent) << "{\n";
  AppendJsonStringField(os, "wire_label", vis.wire_label, indent + 1, true);
  AppendJsonDoubleField(os, "signal_peak_V", vis.signal_peak_V, indent + 1, true);
  AppendJsonDoubleField(os, "signal_abs_peak_V", vis.signal_abs_peak_V, indent + 1, true);
  AppendJsonDoubleField(os, "noise_rms_V", vis.noise_rms_V, indent + 1, true);
  AppendJsonDoubleField(os, "snr", vis.snr, indent + 1, true);
  AppendJsonBoolField(os, "passes_peak_threshold", vis.passes_peak_threshold, indent + 1, true);
  AppendJsonBoolField(os, "passes_snr_threshold", vis.passes_snr_threshold, indent + 1, true);
  AppendJsonBoolField(os, "visible", vis.visible, indent + 1, false);
  os << Indent(indent) << "}";
  if (trailing_comma) os << ",";
  os << "\n";
}

void AppendChannelDerivedQuantitiesJson(std::ostringstream& os,
                                        const ChannelDerivedQuantities& derived,
                                        const int indent,
                                        const bool trailing_comma) {
  os << Indent(indent) << "{\n";
  AppendJsonStringField(os, "wire_label", derived.wire_label, indent + 1, true);
  AppendJsonStringField(os, "wire_preset_name", derived.wire_preset_name, indent + 1, true);
  AppendJsonDoubleField(os, "wire_voltage_V", derived.wire_voltage_V, indent + 1, true);
  AppendJsonDoubleField(os, "wire_radius_cm", derived.wire_radius_cm, indent + 1, true);
  AppendJsonDoubleField(os, "wire_surface_field_V_per_cm",
                        derived.wire_surface_field_V_per_cm, indent + 1, true);
  AppendJsonDoubleField(os, "wire_surface_field_kV_per_cm",
                        derived.wire_surface_field_kV_per_cm, indent + 1, true);
  AppendJsonDoubleField(os, "max_raw_voltage_V", derived.max_raw_voltage_V, indent + 1, true);
  AppendJsonDoubleField(os, "min_raw_voltage_V", derived.min_raw_voltage_V, indent + 1, true);
  AppendJsonDoubleField(os, "max_shaped_voltage_V", derived.max_shaped_voltage_V, indent + 1, true);
  AppendJsonDoubleField(os, "min_shaped_voltage_V", derived.min_shaped_voltage_V, indent + 1, false);
  os << Indent(indent) << "}";
  if (trailing_comma) os << ",";
  os << "\n";
}

void AppendChannelAggregateMetricsJson(std::ostringstream& os,
                                       const ChannelAggregateMetrics& e,
                                       const int indent,
                                       const bool trailing_comma) {
  os << Indent(indent) << "{\n";
  AppendJsonBoolField(os, "available", e.available, indent + 1, true);
  AppendJsonSizeField(os, "n_events_total", e.n_events_total, indent + 1, true);
  AppendJsonSizeField(os, "n_events_visible", e.n_events_visible, indent + 1, true);
  AppendJsonDoubleField(os, "visible_fraction", e.visible_fraction, indent + 1, true);

  AppendJsonDoubleField(os, "peak_mean_V", e.peak_mean_V, indent + 1, true);
  AppendJsonDoubleField(os, "peak_median_V", e.peak_median_V, indent + 1, true);
  AppendJsonDoubleField(os, "peak_stddev_V", e.peak_stddev_V, indent + 1, true);
  AppendJsonDoubleField(os, "peak_min_V", e.peak_min_V, indent + 1, true);
  AppendJsonDoubleField(os, "peak_p10_V", e.peak_p10_V, indent + 1, true);
  AppendJsonDoubleField(os, "peak_p25_V", e.peak_p25_V, indent + 1, true);
  AppendJsonDoubleField(os, "peak_p75_V", e.peak_p75_V, indent + 1, true);
  AppendJsonDoubleField(os, "peak_p90_V", e.peak_p90_V, indent + 1, true);
  AppendJsonDoubleField(os, "peak_max_V", e.peak_max_V, indent + 1, true);

  AppendJsonDoubleField(os, "snr_mean", e.snr_mean, indent + 1, true);
  AppendJsonDoubleField(os, "snr_median", e.snr_median, indent + 1, true);
  AppendJsonDoubleField(os, "snr_stddev", e.snr_stddev, indent + 1, true);
  AppendJsonDoubleField(os, "snr_min", e.snr_min, indent + 1, true);
  AppendJsonDoubleField(os, "snr_p10", e.snr_p10, indent + 1, true);
  AppendJsonDoubleField(os, "snr_p25", e.snr_p25, indent + 1, true);
  AppendJsonDoubleField(os, "snr_p75", e.snr_p75, indent + 1, true);
  AppendJsonDoubleField(os, "snr_p90", e.snr_p90, indent + 1, true);
  AppendJsonDoubleField(os, "snr_max", e.snr_max, indent + 1, true);

  AppendJsonDoubleField(os, "gain_mean", e.gain_mean, indent + 1, true);
  AppendJsonDoubleField(os, "gain_median", e.gain_median, indent + 1, true);
  AppendJsonDoubleField(os, "gain_stddev", e.gain_stddev, indent + 1, true);
  AppendJsonDoubleField(os, "gain_min", e.gain_min, indent + 1, true);
  AppendJsonDoubleField(os, "gain_p10", e.gain_p10, indent + 1, true);
  AppendJsonDoubleField(os, "gain_p25", e.gain_p25, indent + 1, true);
  AppendJsonDoubleField(os, "gain_p75", e.gain_p75, indent + 1, true);
  AppendJsonDoubleField(os, "gain_p90", e.gain_p90, indent + 1, true);
  AppendJsonDoubleField(os, "gain_max", e.gain_max, indent + 1, true);

  AppendJsonDoubleField(os, "collected_charge_mean_C", e.collected_charge_mean_C, indent + 1, true);
  AppendJsonDoubleField(os, "collected_charge_median_C", e.collected_charge_median_C, indent + 1, true);
  AppendJsonDoubleField(os, "collected_charge_stddev_C", e.collected_charge_stddev_C, indent + 1, true);
  AppendJsonDoubleField(os, "collected_charge_min_C", e.collected_charge_min_C, indent + 1, true);
  AppendJsonDoubleField(os, "collected_charge_p10_C", e.collected_charge_p10_C, indent + 1, true);
  AppendJsonDoubleField(os, "collected_charge_p25_C", e.collected_charge_p25_C, indent + 1, true);
  AppendJsonDoubleField(os, "collected_charge_p75_C", e.collected_charge_p75_C, indent + 1, true);
  AppendJsonDoubleField(os, "collected_charge_p90_C", e.collected_charge_p90_C, indent + 1, true);
  AppendJsonDoubleField(os, "collected_charge_max_C", e.collected_charge_max_C, indent + 1, false);

  os << Indent(indent) << "}";
  if (trailing_comma) os << ",";
  os << "\n";
}

void AppendReadoutChannelSummaryJson(std::ostringstream& os,
                                     const ReadoutChannelSummary& ch,
                                     const int indent,
                                     const bool trailing_comma) {
  os << Indent(indent) << "{\n";
  AppendJsonStringField(os, "wire_label", ch.wire_label, indent + 1, true);
  AppendJsonStringField(os, "wire_role", ch.wire_role, indent + 1, true);
  AppendJsonStringField(os, "wire_preset_name", ch.wire_preset_name, indent + 1, true);
  AppendJsonBoolField(os, "is_primary", ch.is_primary, indent + 1, true);
  AppendJsonBoolField(os, "is_active_readout", ch.is_active_readout, indent + 1, true);
  os << Indent(indent + 1) << "\"pulse\": ";
  AppendChannelPulseSummaryJson(os, ch.pulse, indent + 1, true);
  os << Indent(indent + 1) << "\"visibility\": ";
  AppendChannelVisibilitySummaryJson(os, ch.visibility, indent + 1, true);
  os << Indent(indent + 1) << "\"derived\": ";
  AppendChannelDerivedQuantitiesJson(os, ch.derived, indent + 1, true);
  os << Indent(indent + 1) << "\"event_aggregates\": ";
  AppendChannelAggregateMetricsJson(os, ch.event_aggregates, indent + 1, true);
  AppendJsonStringField(os, "waveform_csv_path", ch.waveform_csv_path, indent + 1, true);
  AppendJsonStringField(os, "event_stats_csv_path", ch.event_stats_csv_path, indent + 1, false);
  os << Indent(indent) << "}";
  if (trailing_comma) os << ",";
  os << "\n";
}

void AppendMultiReadoutSummaryJson(std::ostringstream& os,
                                   const MultiReadoutSummary& mr,
                                   const int indent,
                                   const bool trailing_comma) {
  os << Indent(indent) << "{\n";
  AppendJsonBoolField(os, "available", mr.available, indent + 1, true);
  AppendJsonStringField(os, "readout_mode", ReadoutModeToString(mr.readout_mode), indent + 1, true);
  AppendJsonSizeField(os, "n_sense_wires_total", mr.n_sense_wires_total, indent + 1, true);
  AppendJsonSizeField(os, "n_active_readout_wires", mr.n_active_readout_wires, indent + 1, true);
  AppendJsonStringField(os, "primary_readout_wire_label", mr.primary_readout_wire_label,
                        indent + 1, true);
  os << Indent(indent + 1) << "\"active_readout_wire_labels\": "
     << JoinJsonStringArray(mr.active_readout_wire_labels) << ",\n";
  AppendJsonDoubleField(os, "primary_signal_peak_V", mr.primary_signal_peak_V, indent + 1, true);
  AppendJsonDoubleField(os, "primary_signal_abs_peak_V", mr.primary_signal_abs_peak_V, indent + 1, true);
  AppendJsonDoubleField(os, "primary_snr", mr.primary_snr, indent + 1, true);
  AppendJsonBoolField(os, "primary_visible", mr.primary_visible, indent + 1, true);
  AppendJsonStringField(os, "max_signal_wire_label", mr.max_signal_wire_label, indent + 1, true);
  AppendJsonDoubleField(os, "max_signal_peak_V", mr.max_signal_peak_V, indent + 1, true);
  AppendJsonDoubleField(os, "max_signal_abs_peak_V", mr.max_signal_abs_peak_V, indent + 1, true);
  AppendJsonDoubleField(os, "max_signal_snr", mr.max_signal_snr, indent + 1, true);
  AppendJsonBoolField(os, "max_signal_visible", mr.max_signal_visible, indent + 1, true);
  AppendJsonBoolField(os, "any_visible", mr.any_visible, indent + 1, true);
  AppendJsonSizeField(os, "n_visible_channels", mr.n_visible_channels, indent + 1, false);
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
         (BuildVoltageStem(config.geometry) + ".json");
}

std::filesystem::path BuildSummaryCsvPath(const RunConfig& config) {
  return BuildRunDirectory(config) /
         (BuildVoltageStem(config.geometry) + "_summary.csv");
}

std::filesystem::path BuildWaveformCsvPath(const RunConfig& config) {
  return BuildRunDirectory(config) /
         (BuildVoltageStem(config.geometry) + "_waveform.csv");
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
  row.field_voltage_V = GetFieldVoltageV(summary.config.geometry);

  // Backward-compatible headline / primary-readout identity.
  row.sense_wire_name = summary.derived.sense_wire_name;
  row.sense_wire_preset_name = summary.derived.sense_wire_preset_name;
  row.primary_readout_wire_label = summary.derived.primary_readout_wire_label;
  row.primary_readout_wire_preset_name =
      summary.derived.primary_readout_wire_preset_name;
  row.readout_mode = ReadoutModeToString(summary.config.readout.mode);

  row.wire_surface_field_kV_per_cm = summary.derived.wire_surface_field_kV_per_cm;

  row.n_clusters = summary.ionization.n_clusters;
  row.n_primary_electrons = summary.ionization.n_primary_electrons;
  row.n_avalanche_electrons = summary.avalanche.n_avalanche_electrons;
  row.n_avalanche_ions = summary.avalanche.n_avalanche_ions;

  row.n_sense_wires_total = summary.multi_readout.n_sense_wires_total;
  row.n_active_readout_wires = summary.multi_readout.n_active_readout_wires;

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

  row.any_visible = summary.multi_readout.any_visible;
  row.n_visible_channels = summary.multi_readout.n_visible_channels;
  row.max_signal_wire_label = summary.multi_readout.max_signal_wire_label;
  row.max_signal_peak_V = summary.multi_readout.max_signal_peak_V;
  row.max_signal_abs_peak_V = summary.multi_readout.max_signal_abs_peak_V;
  row.max_signal_snr = summary.multi_readout.max_signal_snr;
  row.max_signal_visible = summary.multi_readout.max_signal_visible;

  row.json_path = summary.json_path;
  row.waveform_csv_path = summary.waveform_csv_path;
  row.event_stats_csv_path = summary.event_stats_csv_path;
  row.n_channel_summaries = summary.channels.size();

  row.parallel_enable_multithreading = summary.config.parallel.enable_multithreading;
  row.parallel_n_threads = summary.config.parallel.n_threads;
  row.parallel_n_events = summary.config.parallel.n_events;
  row.parallel_chunk_size = summary.config.parallel.chunk_size;
  row.parallel_average_events = summary.config.parallel.average_events;

  row.event_aggregates_available = summary.event_aggregates.available;
  row.event_n_total = summary.event_aggregates.n_events_total;
  row.event_n_visible = summary.event_aggregates.n_events_visible;
  row.event_visible_fraction = summary.event_aggregates.visible_fraction;

  row.event_peak_mean_V = summary.event_aggregates.peak_mean_V;
  row.event_peak_median_V = summary.event_aggregates.peak_median_V;
  row.event_peak_stddev_V = summary.event_aggregates.peak_stddev_V;
  row.event_peak_min_V = summary.event_aggregates.peak_min_V;
  row.event_peak_p10_V = summary.event_aggregates.peak_p10_V;
  row.event_peak_p25_V = summary.event_aggregates.peak_p25_V;
  row.event_peak_p75_V = summary.event_aggregates.peak_p75_V;
  row.event_peak_p90_V = summary.event_aggregates.peak_p90_V;
  row.event_peak_max_V = summary.event_aggregates.peak_max_V;

  row.event_snr_mean = summary.event_aggregates.snr_mean;
  row.event_snr_median = summary.event_aggregates.snr_median;
  row.event_snr_stddev = summary.event_aggregates.snr_stddev;
  row.event_snr_min = summary.event_aggregates.snr_min;
  row.event_snr_p10 = summary.event_aggregates.snr_p10;
  row.event_snr_p25 = summary.event_aggregates.snr_p25;
  row.event_snr_p75 = summary.event_aggregates.snr_p75;
  row.event_snr_p90 = summary.event_aggregates.snr_p90;
  row.event_snr_max = summary.event_aggregates.snr_max;

  row.event_gain_mean = summary.event_aggregates.gain_mean;
  row.event_gain_median = summary.event_aggregates.gain_median;
  row.event_gain_stddev = summary.event_aggregates.gain_stddev;
  row.event_gain_min = summary.event_aggregates.gain_min;
  row.event_gain_p10 = summary.event_aggregates.gain_p10;
  row.event_gain_p25 = summary.event_aggregates.gain_p25;
  row.event_gain_p75 = summary.event_aggregates.gain_p75;
  row.event_gain_p90 = summary.event_aggregates.gain_p90;
  row.event_gain_max = summary.event_aggregates.gain_max;

  row.event_collected_charge_mean_C = summary.event_aggregates.collected_charge_mean_C;
  row.event_collected_charge_median_C = summary.event_aggregates.collected_charge_median_C;
  row.event_collected_charge_stddev_C = summary.event_aggregates.collected_charge_stddev_C;
  row.event_collected_charge_min_C = summary.event_aggregates.collected_charge_min_C;
  row.event_collected_charge_p10_C = summary.event_aggregates.collected_charge_p10_C;
  row.event_collected_charge_p25_C = summary.event_aggregates.collected_charge_p25_C;
  row.event_collected_charge_p75_C = summary.event_aggregates.collected_charge_p75_C;
  row.event_collected_charge_p90_C = summary.event_aggregates.collected_charge_p90_C;
  row.event_collected_charge_max_C = summary.event_aggregates.collected_charge_max_C;

  row.waveform_metrics_from_saved_waveform =
      summary.summary_observable_mode.waveform_metrics_from_saved_waveform;
  row.event_distribution_metrics_available =
      summary.summary_observable_mode.event_distribution_metrics_available;
  row.legacy_fields_replaced_by_event_aggregates =
      summary.summary_observable_mode.legacy_fields_replaced_by_event_aggregates;
  row.summary_observable_mode = summary.summary_observable_mode.mode_label;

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
  AppendJsonStringField(os, "event_stats_csv_path", summary.event_stats_csv_path, 1, true);

  os << Indent(1) << "\"config\": {\n";
  AppendJsonStringField(os, "run_tag", summary.config.run_tag, 2, true);
  AppendJsonStringField(os, "executable_name", summary.config.executable_name, 2, true);
  AppendJsonStringField(os, "executable_version", summary.config.executable_version, 2, true);
  AppendJsonDoubleField(os, "high_voltage_V", GetSenseVoltageV(summary.config.geometry), 2, true);
  AppendJsonDoubleField(os, "sense_voltage_V", GetSenseVoltageV(summary.config.geometry), 2, true);
  AppendJsonDoubleField(os, "field_voltage_V", GetFieldVoltageV(summary.config.geometry), 2, true);
  AppendJsonBoolField(os, "enable_trackheed", summary.config.enable_trackheed, 2, true);
  AppendJsonStringField(os, "electron_transport_mode",
                        ElectronTransportModeToString(summary.config.electron_transport_mode),
                        2, true);
  AppendJsonBoolField(os, "enable_ion_drift", summary.config.enable_ion_drift, 2, true);
  AppendJsonBoolField(os, "enable_debug", summary.config.enable_debug, 2, true);
  AppendJsonStringField(os, "output_root", summary.config.output_root, 2, true);

  os << Indent(2) << "\"geometry\": ";
  AppendGeometryPresetJson(os, summary.config.geometry, 2, true);

  if (const WireInstance* primary = FindPrimaryReadoutWireInGeometry(summary);
      primary != nullptr) {
    os << Indent(2) << "\"primary_readout_wire_preset\": ";
    AppendWirePresetJson(os, GetWirePreset(primary->preset_name), 2, true);
  } else {
    os << Indent(2) << "\"primary_readout_wire_preset\": null,\n";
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
  os << Indent(2) << "},\n";

  os << Indent(2) << "\"readout\": ";
  AppendReadoutConfigJson(os, summary.config.readout, 2, true);

  os << Indent(2) << "\"parallel\": {\n";
  AppendJsonBoolField(os, "enable_multithreading",
                      summary.config.parallel.enable_multithreading, 3, true);
  AppendJsonIntField(os, "n_threads", summary.config.parallel.n_threads, 3, true);
  AppendJsonIntField(os, "n_events", summary.config.parallel.n_events, 3, true);
  AppendJsonIntField(os, "chunk_size", summary.config.parallel.chunk_size, 3, true);
  AppendJsonBoolField(os, "average_events",
                      summary.config.parallel.average_events, 3, false);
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
  AppendJsonBoolField(os, "used_microscopic", summary.avalanche.used_microscopic, 2, true);
  AppendJsonBoolField(os, "used_macroscopic", summary.avalanche.used_macroscopic, 2, true);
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

  AppendJsonStringField(os, "primary_readout_wire_label",
                        summary.derived.primary_readout_wire_label, 2, true);
  AppendJsonStringField(os, "primary_readout_wire_preset_name",
                        summary.derived.primary_readout_wire_preset_name, 2, true);
  AppendJsonDoubleField(os, "primary_readout_wire_voltage_V",
                        summary.derived.primary_readout_wire_voltage_V, 2, true);
  AppendJsonDoubleField(os, "primary_readout_wire_radius_cm",
                        summary.derived.primary_readout_wire_radius_cm, 2, true);
  AppendJsonDoubleField(os, "primary_readout_wire_surface_field_V_per_cm",
                        summary.derived.primary_readout_wire_surface_field_V_per_cm, 2, true);
  AppendJsonDoubleField(os, "primary_readout_wire_surface_field_kV_per_cm",
                        summary.derived.primary_readout_wire_surface_field_kV_per_cm, 2, true);

  AppendJsonDoubleField(os, "termination_ohm", summary.derived.termination_ohm, 2, true);
  AppendJsonDoubleField(os, "bandwidth_Hz", summary.derived.bandwidth_Hz, 2, true);
  AppendJsonDoubleField(os, "max_raw_voltage_V", summary.derived.max_raw_voltage_V, 2, true);
  AppendJsonDoubleField(os, "min_raw_voltage_V", summary.derived.min_raw_voltage_V, 2, true);
  AppendJsonDoubleField(os, "max_shaped_voltage_V", summary.derived.max_shaped_voltage_V, 2, true);
  AppendJsonDoubleField(os, "min_shaped_voltage_V", summary.derived.min_shaped_voltage_V, 2, true);
  AppendJsonSizeField(os, "n_wires_total", summary.derived.n_wires_total, 2, true);
  AppendJsonSizeField(os, "n_sense_wires", summary.derived.n_sense_wires, 2, true);
  AppendJsonSizeField(os, "n_field_wires", summary.derived.n_field_wires, 2, true);
  AppendJsonSizeField(os, "n_active_readout_wires",
                      summary.derived.n_active_readout_wires, 2, false);
  os << Indent(1) << "},\n";

  os << Indent(1) << "\"event_aggregates\": ";
  AppendEventAggregateMetricsJson(os, summary.event_aggregates, 1, true);

  os << Indent(1) << "\"summary_observable_mode\": ";
  AppendSummaryObservableModeJson(os, summary.summary_observable_mode, 1, true);

  os << Indent(1) << "\"multi_readout\": ";
  AppendMultiReadoutSummaryJson(os, summary.multi_readout, 1, true);

  os << Indent(1) << "\"channels\": [\n";
  for (std::size_t i = 0; i < summary.channels.size(); ++i) {
    AppendReadoutChannelSummaryJson(os,
                                    summary.channels[i],
                                    2,
                                    i + 1 != summary.channels.size());
  }
  os << Indent(1) << "],\n";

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
  return "run_id,timestamp_utc,geometry_name,gas_name,high_voltage_V,field_voltage_V,"
         "sense_wire_name,sense_wire_preset_name,"
         "primary_readout_wire_label,primary_readout_wire_preset_name,readout_mode,"
         "wire_surface_field_kV_per_cm,n_clusters,n_primary_electrons,"
         "n_avalanche_electrons,n_avalanche_ions,"
         "n_sense_wires_total,n_active_readout_wires,"
         "effective_gain,created_charge_C,collected_charge_C,raw_peak_V,shaped_peak_V,"
         "noisy_shaped_peak_V,shaped_fwhm_ns,noisy_shaped_fwhm_ns,"
         "scope_noise_rms_V,scope_snr,visible,success,"
         "any_visible,n_visible_channels,max_signal_wire_label,max_signal_peak_V,"
         "max_signal_abs_peak_V,max_signal_snr,max_signal_visible,"
         "parallel_enable_multithreading,parallel_n_threads,parallel_n_events,"
         "parallel_chunk_size,parallel_average_events,"
         "event_aggregates_available,event_n_total,event_n_visible,event_visible_fraction,"
         "event_peak_mean_V,event_peak_median_V,event_peak_stddev_V,event_peak_min_V,"
         "event_peak_p10_V,event_peak_p25_V,event_peak_p75_V,event_peak_p90_V,event_peak_max_V,"
         "event_snr_mean,event_snr_median,event_snr_stddev,event_snr_min,"
         "event_snr_p10,event_snr_p25,event_snr_p75,event_snr_p90,event_snr_max,"
         "event_gain_mean,event_gain_median,event_gain_stddev,event_gain_min,"
         "event_gain_p10,event_gain_p25,event_gain_p75,event_gain_p90,event_gain_max,"
         "event_collected_charge_mean_C,event_collected_charge_median_C,"
         "event_collected_charge_stddev_C,event_collected_charge_min_C,"
         "event_collected_charge_p10_C,event_collected_charge_p25_C,"
         "event_collected_charge_p75_C,event_collected_charge_p90_C,"
         "event_collected_charge_max_C,"
         "waveform_metrics_from_saved_waveform,event_distribution_metrics_available,"
         "legacy_fields_replaced_by_event_aggregates,summary_observable_mode,"
         "n_channel_summaries,"
         "json_path,waveform_csv_path,event_stats_csv_path\n";
}

std::string SerializeManifestRow(const ManifestRow& row) {
  std::ostringstream os;
  os << EscapeCsvField(row.run_id) << ","
     << EscapeCsvField(row.timestamp_utc) << ","
     << EscapeCsvField(row.geometry_name) << ","
     << EscapeCsvField(row.gas_name) << ","
     << FormatDouble(row.high_voltage_V) << ","
     << FormatDouble(row.field_voltage_V) << ","
     << EscapeCsvField(row.sense_wire_name) << ","
     << EscapeCsvField(row.sense_wire_preset_name) << ","
     << EscapeCsvField(row.primary_readout_wire_label) << ","
     << EscapeCsvField(row.primary_readout_wire_preset_name) << ","
     << EscapeCsvField(row.readout_mode) << ","
     << FormatDouble(row.wire_surface_field_kV_per_cm) << ","
     << row.n_clusters << ","
     << row.n_primary_electrons << ","
     << row.n_avalanche_electrons << ","
     << row.n_avalanche_ions << ","
     << row.n_sense_wires_total << ","
     << row.n_active_readout_wires << ","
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
     << (row.any_visible ? "1" : "0") << ","
     << row.n_visible_channels << ","
     << EscapeCsvField(row.max_signal_wire_label) << ","
     << FormatDouble(row.max_signal_peak_V) << ","
     << FormatDouble(row.max_signal_abs_peak_V) << ","
     << FormatDouble(row.max_signal_snr) << ","
     << (row.max_signal_visible ? "1" : "0") << ","
     << (row.parallel_enable_multithreading ? "1" : "0") << ","
     << row.parallel_n_threads << ","
     << row.parallel_n_events << ","
     << row.parallel_chunk_size << ","
     << (row.parallel_average_events ? "1" : "0") << ","
     << (row.event_aggregates_available ? "1" : "0") << ","
     << row.event_n_total << ","
     << row.event_n_visible << ","
     << FormatDouble(row.event_visible_fraction) << ","
     << FormatDouble(row.event_peak_mean_V) << ","
     << FormatDouble(row.event_peak_median_V) << ","
     << FormatDouble(row.event_peak_stddev_V) << ","
     << FormatDouble(row.event_peak_min_V) << ","
     << FormatDouble(row.event_peak_p10_V) << ","
     << FormatDouble(row.event_peak_p25_V) << ","
     << FormatDouble(row.event_peak_p75_V) << ","
     << FormatDouble(row.event_peak_p90_V) << ","
     << FormatDouble(row.event_peak_max_V) << ","
     << FormatDouble(row.event_snr_mean) << ","
     << FormatDouble(row.event_snr_median) << ","
     << FormatDouble(row.event_snr_stddev) << ","
     << FormatDouble(row.event_snr_min) << ","
     << FormatDouble(row.event_snr_p10) << ","
     << FormatDouble(row.event_snr_p25) << ","
     << FormatDouble(row.event_snr_p75) << ","
     << FormatDouble(row.event_snr_p90) << ","
     << FormatDouble(row.event_snr_max) << ","
     << FormatDouble(row.event_gain_mean) << ","
     << FormatDouble(row.event_gain_median) << ","
     << FormatDouble(row.event_gain_stddev) << ","
     << FormatDouble(row.event_gain_min) << ","
     << FormatDouble(row.event_gain_p10) << ","
     << FormatDouble(row.event_gain_p25) << ","
     << FormatDouble(row.event_gain_p75) << ","
     << FormatDouble(row.event_gain_p90) << ","
     << FormatDouble(row.event_gain_max) << ","
     << FormatDouble(row.event_collected_charge_mean_C) << ","
     << FormatDouble(row.event_collected_charge_median_C) << ","
     << FormatDouble(row.event_collected_charge_stddev_C) << ","
     << FormatDouble(row.event_collected_charge_min_C) << ","
     << FormatDouble(row.event_collected_charge_p10_C) << ","
     << FormatDouble(row.event_collected_charge_p25_C) << ","
     << FormatDouble(row.event_collected_charge_p75_C) << ","
     << FormatDouble(row.event_collected_charge_p90_C) << ","
     << FormatDouble(row.event_collected_charge_max_C) << ","
     << (row.waveform_metrics_from_saved_waveform ? "1" : "0") << ","
     << (row.event_distribution_metrics_available ? "1" : "0") << ","
     << (row.legacy_fields_replaced_by_event_aggregates ? "1" : "0") << ","
     << EscapeCsvField(row.summary_observable_mode) << ","
     << row.n_channel_summaries << ","
     << EscapeCsvField(row.json_path) << ","
     << EscapeCsvField(row.waveform_csv_path) << ","
     << EscapeCsvField(row.event_stats_csv_path) << "\n";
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