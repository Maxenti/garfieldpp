// FILE: src/presets.cc
#include "presets.hh"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <map>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace gcss {
namespace {

std::map<std::string, WirePreset> BuildWirePresetMap() {
  std::map<std::string, WirePreset> presets;

  {
    WirePreset wire;
    wire.name = "25um_carbon";
    wire.short_label = "25 um carbon fiber";
    wire.core_material = "carbon_fiber";
    wire.coating_material = "";
    wire.core_diameter_um = 25.0;
    wire.coating_thickness_um = 0.0;
    wire.effective_outer_diameter_um = 25.0;
    wire.density_core_g_per_cm3 = 1.75;
    wire.density_coating_g_per_cm3 = 0.0;
    wire.nominal_resistivity_ohm_m = 1.0e-5;
    wire.nominal_work_function_eV = 4.8;
    wire.has_conductive_coating = false;
    wire.treat_as_perfect_conductor_for_field = true;
    wire.radial_layers = {
        MaterialLayer{"core", "carbon_fiber", 12.5 * kMicronToCm, 12.5 * kMicronToCm, 1.75},
    };
    wire.metadata["notes"] = "Nominal 25 micron carbon-fiber sense wire preset.";
    wire.metadata["field_model"] = "analytic cylindrical conductor approximation";
    wire.metadata["mechanical_role"] = "single sense wire";
    presets.emplace(wire.name, wire);
  }

  {
    WirePreset wire;
    wire.name = "20um_tungsten_0p3um_gold";
    wire.short_label = "20 um tungsten + 0.3 um gold";
    wire.core_material = "tungsten";
    wire.coating_material = "gold";
    wire.core_diameter_um = 20.0;
    wire.coating_thickness_um = 0.3;
    wire.effective_outer_diameter_um = 20.0 + 2.0 * 0.3;
    wire.density_core_g_per_cm3 = 19.25;
    wire.density_coating_g_per_cm3 = 19.32;
    wire.nominal_resistivity_ohm_m = 5.6e-8;
    wire.nominal_work_function_eV = 5.1;
    wire.has_conductive_coating = true;
    wire.treat_as_perfect_conductor_for_field = true;
    wire.radial_layers = {
        MaterialLayer{"core", "tungsten", 10.0 * kMicronToCm, 10.0 * kMicronToCm, 19.25},
        MaterialLayer{"coating", "gold", 0.3 * kMicronToCm,
                      (10.0 + 0.3) * kMicronToCm, 19.32},
    };
    wire.metadata["notes"] = "Nominal tungsten wire with thin gold coating.";
    wire.metadata["field_model"] = "analytic cylindrical conductor approximation";
    wire.metadata["mechanical_role"] = "single sense wire";
    presets.emplace(wire.name, wire);
  }

  {
    WirePreset wire;
    wire.name = "7p7um_carbon_0p3um_nickel";
    wire.short_label = "7.7 um carbon + 0.3 um nickel";
    wire.core_material = "carbon_fiber";
    wire.coating_material = "nickel";
    wire.core_diameter_um = 7.7;
    wire.coating_thickness_um = 0.3;
    wire.effective_outer_diameter_um = 7.7 + 2.0 * 0.3;
    wire.density_core_g_per_cm3 = 1.75;
    wire.density_coating_g_per_cm3 = 8.90;
    wire.nominal_resistivity_ohm_m = 6.9e-8;
    wire.nominal_work_function_eV = 5.0;
    wire.has_conductive_coating = true;
    wire.treat_as_perfect_conductor_for_field = true;
    wire.radial_layers = {
        MaterialLayer{"core", "carbon_fiber", 3.85 * kMicronToCm, 3.85 * kMicronToCm, 1.75},
        MaterialLayer{"coating", "nickel", 0.3 * kMicronToCm,
                      (3.85 + 0.3) * kMicronToCm, 8.90},
    };
    wire.metadata["notes"] = "Thin carbon fiber wire with nominal nickel coating.";
    wire.metadata["field_model"] = "analytic cylindrical conductor approximation";
    wire.metadata["mechanical_role"] = "single sense wire";
    presets.emplace(wire.name, wire);
  }

  return presets;
}

std::map<std::string, GasPreset> BuildGasPresetMap() {
  std::map<std::string, GasPreset> presets;

  {
    GasPreset gas;
    gas.name = "air";
    gas.short_label = "Air";
    gas.components = {
        GasComponent{"N2", 0.78084},
        GasComponent{"O2", 0.20946},
        GasComponent{"Ar", 0.00934},
        GasComponent{"CO2", 0.00036},
    };
    gas.temperature_K = 293.15;
    gas.pressure_Torr = 760.0;
    gas.enable_penning = false;
    gas.penning_fraction = 0.0;
    gas.penning_lambda_cm = 0.0;
    gas.metadata["notes"] = "Dry-air approximation by explicit composition for MediumMagboltz.";
    gas.metadata["w_value_eV"] = "34.0";
    gas.metadata["dedx_keV_per_cm_mip"] = "2.4";

    // Geometry-independent MC gas-table settings.
    gas.metadata["mc_field_min_V_per_cm"] = "0.1";
    gas.metadata["mc_field_max_V_per_cm"] = "2.0e5";
    gas.metadata["mc_field_bins"] = "100";
    gas.metadata["mc_ncoll"] = "10";
    gas.metadata["mc_log_field_grid"] = "1";
    gas.metadata["mc_use_cache"] = "1";

    presets.emplace(gas.name, gas);
  }

  {
    GasPreset gas;
    gas.name = "arco2_70_30";
    gas.short_label = "Ar/CO2 70/30";
    gas.components = {
        GasComponent{"Ar", 0.70},
        GasComponent{"CO2", 0.30},
    };
    gas.temperature_K = 293.15;
    gas.pressure_Torr = 760.0;
    gas.enable_penning = false;
    gas.penning_fraction = 0.0;
    gas.penning_lambda_cm = 0.0;
    gas.metadata["notes"] = "Argon/CO2 70/30 mixture for Garfield++ MediumMagboltz setup.";
    gas.metadata["w_value_eV"] = "27.5";
    gas.metadata["dedx_keV_per_cm_mip"] = "2.1";

    // Geometry-independent MC gas-table settings.
    gas.metadata["mc_field_min_V_per_cm"] = "0.1";
    gas.metadata["mc_field_max_V_per_cm"] = "5.0e5";
    gas.metadata["mc_field_bins"] = "120";
    gas.metadata["mc_ncoll"] = "10";
    gas.metadata["mc_log_field_grid"] = "1";
    gas.metadata["mc_use_cache"] = "1";

    presets.emplace(gas.name, gas);
  }

  {
    GasPreset gas;
    gas.name = "arco2_70_30_1atm";
    gas.short_label = "Ar/CO2 70/30";
    gas.components = {
        GasComponent{"Ar", 0.70},
        GasComponent{"CO2", 0.30},
    };
    gas.temperature_K = 293.15;
    gas.pressure_Torr = 760.0;
    gas.enable_penning = false;
    gas.penning_fraction = 0.0;
    gas.penning_lambda_cm = 0.0;
    gas.metadata["notes"] = "Alias of arco2_70_30 at 1 atm.";
    gas.metadata["alias_of"] = "arco2_70_30";
    gas.metadata["w_value_eV"] = "27.5";
    gas.metadata["dedx_keV_per_cm_mip"] = "2.1";

    gas.metadata["mc_field_min_V_per_cm"] = "0.1";
    gas.metadata["mc_field_max_V_per_cm"] = "5.0e5";
    gas.metadata["mc_field_bins"] = "120";
    gas.metadata["mc_ncoll"] = "10";
    gas.metadata["mc_log_field_grid"] = "1";
    gas.metadata["mc_use_cache"] = "1";

    presets.emplace(gas.name, gas);
  }

  {
    GasPreset gas;
    gas.name = "ar_co2_70_30_1atm";
    gas.short_label = "Ar/CO2 70/30";
    gas.components = {
        GasComponent{"Ar", 0.70},
        GasComponent{"CO2", 0.30},
    };
    gas.temperature_K = 293.15;
    gas.pressure_Torr = 760.0;
    gas.enable_penning = false;
    gas.penning_fraction = 0.0;
    gas.penning_lambda_cm = 0.0;
    gas.metadata["notes"] = "Alias of arco2_70_30 at 1 atm.";
    gas.metadata["alias_of"] = "arco2_70_30";
    gas.metadata["w_value_eV"] = "27.5";
    gas.metadata["dedx_keV_per_cm_mip"] = "2.1";

    gas.metadata["mc_field_min_V_per_cm"] = "0.1";
    gas.metadata["mc_field_max_V_per_cm"] = "5.0e5";
    gas.metadata["mc_field_bins"] = "120";
    gas.metadata["mc_ncoll"] = "10";
    gas.metadata["mc_log_field_grid"] = "1";
    gas.metadata["mc_use_cache"] = "1";

    presets.emplace(gas.name, gas);
  }

  {
    GasPreset gas;
    gas.name = "arco2_75_25";
    gas.short_label = "Ar/CO2 75/25";
    gas.components = {
        GasComponent{"Ar", 0.75},
        GasComponent{"CO2", 0.25},
    };
    gas.temperature_K = 293.15;
    gas.pressure_Torr = 760.0;
    gas.enable_penning = false;
    gas.penning_fraction = 0.0;
    gas.penning_lambda_cm = 0.0;
    gas.metadata["notes"] = "Argon/CO2 75/25 mixture for Garfield++ MediumMagboltz setup.";
    gas.metadata["w_value_eV"] = "27.0";
    gas.metadata["dedx_keV_per_cm_mip"] = "2.1";

    // Geometry-independent MC gas-table settings.
    gas.metadata["mc_field_min_V_per_cm"] = "0.1";
    gas.metadata["mc_field_max_V_per_cm"] = "5.0e5";
    gas.metadata["mc_field_bins"] = "120";
    gas.metadata["mc_ncoll"] = "10";
    gas.metadata["mc_log_field_grid"] = "1";
    gas.metadata["mc_use_cache"] = "1";

    presets.emplace(gas.name, gas);
  }

  {
    GasPreset gas;
    gas.name = "arco2_75_25_1atm";
    gas.short_label = "Ar/CO2 75/25";
    gas.components = {
        GasComponent{"Ar", 0.75},
        GasComponent{"CO2", 0.25},
    };
    gas.temperature_K = 293.15;
    gas.pressure_Torr = 760.0;
    gas.enable_penning = false;
    gas.penning_fraction = 0.0;
    gas.penning_lambda_cm = 0.0;
    gas.metadata["notes"] = "Alias of arco2_75_25 at 1 atm.";
    gas.metadata["alias_of"] = "arco2_75_25";
    gas.metadata["w_value_eV"] = "27.0";
    gas.metadata["dedx_keV_per_cm_mip"] = "2.1";

    gas.metadata["mc_field_min_V_per_cm"] = "0.1";
    gas.metadata["mc_field_max_V_per_cm"] = "5.0e5";
    gas.metadata["mc_field_bins"] = "120";
    gas.metadata["mc_ncoll"] = "10";
    gas.metadata["mc_log_field_grid"] = "1";
    gas.metadata["mc_use_cache"] = "1";

    presets.emplace(gas.name, gas);
  }

  {
    GasPreset gas;
    gas.name = "ar_co2_75_25_1atm";
    gas.short_label = "Ar/CO2 75/25";
    gas.components = {
        GasComponent{"Ar", 0.75},
        GasComponent{"CO2", 0.25},
    };
    gas.temperature_K = 293.15;
    gas.pressure_Torr = 760.0;
    gas.enable_penning = false;
    gas.penning_fraction = 0.0;
    gas.penning_lambda_cm = 0.0;
    gas.metadata["notes"] = "Alias of arco2_75_25 at 1 atm.";
    gas.metadata["alias_of"] = "arco2_75_25";
    gas.metadata["w_value_eV"] = "27.0";
    gas.metadata["dedx_keV_per_cm_mip"] = "2.1";

    gas.metadata["mc_field_min_V_per_cm"] = "0.1";
    gas.metadata["mc_field_max_V_per_cm"] = "5.0e5";
    gas.metadata["mc_field_bins"] = "120";
    gas.metadata["mc_ncoll"] = "10";
    gas.metadata["mc_log_field_grid"] = "1";
    gas.metadata["mc_use_cache"] = "1";

    presets.emplace(gas.name, gas);
  }

  return presets;
}

std::map<std::string, GeometryPreset> BuildGeometryPresetMap() {
  std::map<std::string, GeometryPreset> presets;

  {
    GeometryPreset geometry;
    geometry.name = "single_wire_centered";
    geometry.short_label = "Single centered sense wire";
    geometry.outer_radius_cm = 5.0;
    geometry.half_length_cm = 5.0;
    geometry.sensor_radius_cm = 5.0;
    geometry.enable_explicit_drift_tube = true;
    geometry.enable_weighting_field = true;
    geometry.wires = {
        WireInstance{
            "sense",
            "25um_carbon",
            "sense",
            0.0,
            0.0,
            0.0,
            {},
        },
    };
    geometry.metadata["notes"] =
        "Baseline single-wire geometry matching the previous centered-wire model.";
    geometry.metadata["topology"] = "single_wire";
    presets.emplace(geometry.name, geometry);
  }

  {
    GeometryPreset geometry;
    geometry.name = "three_wire_basic";
    geometry.short_label = "Three-wire symmetric basic cell";
    geometry.outer_radius_cm = 5.0;
    geometry.half_length_cm = 5.0;
    geometry.sensor_radius_cm = 5.0;
    geometry.enable_explicit_drift_tube = true;
    geometry.enable_weighting_field = true;
    geometry.wires = {
        WireInstance{
            "field_left",
            "20um_tungsten_0p3um_gold",
            "field",
            -0.7,
            0.0,
            0.0,
            {},
        },
        WireInstance{
            "sense",
            "25um_carbon",
            "sense",
            0.0,
            0.0,
            0.0,
            {},
        },
        WireInstance{
            "field_right",
            "20um_tungsten_0p3um_gold",
            "field",
            +0.7,
            0.0,
            0.0,
            {},
        },
    };
    geometry.metadata["notes"] =
        "First symmetric three-wire geometry preset with one central sense wire and two field wires.";
    geometry.metadata["topology"] = "three_wire";
    geometry.metadata["nominal_gap_cm"] = "0.7";
    presets.emplace(geometry.name, geometry);
  }

  {
    GeometryPreset geometry;
    geometry.name = "three_wire_tight";
    geometry.short_label = "Three-wire tight spacing";
    geometry.outer_radius_cm = 5.0;
    geometry.half_length_cm = 5.0;
    geometry.sensor_radius_cm = 5.0;
    geometry.enable_explicit_drift_tube = true;
    geometry.enable_weighting_field = true;
    geometry.wires = {
        WireInstance{
            "field_left",
            "20um_tungsten_0p3um_gold",
            "field",
            -0.4,
            0.0,
            0.0,
            {},
        },
        WireInstance{
            "sense",
            "25um_carbon",
            "sense",
            0.0,
            0.0,
            0.0,
            {},
        },
        WireInstance{
            "field_right",
            "20um_tungsten_0p3um_gold",
            "field",
            +0.4,
            0.0,
            0.0,
            {},
        },
    };
    geometry.metadata["notes"] =
        "Symmetric three-wire geometry with tighter field-wire spacing.";
    geometry.metadata["topology"] = "three_wire";
    geometry.metadata["nominal_gap_cm"] = "0.4";
    presets.emplace(geometry.name, geometry);
  }

  return presets;
}

const std::map<std::string, WirePreset>& WirePresetMap() {
  static const std::map<std::string, WirePreset> presets = BuildWirePresetMap();
  return presets;
}

const std::map<std::string, GasPreset>& GasPresetMap() {
  static const std::map<std::string, GasPreset> presets = BuildGasPresetMap();
  return presets;
}

const std::map<std::string, GeometryPreset>& GeometryPresetMap() {
  static const std::map<std::string, GeometryPreset> presets = BuildGeometryPresetMap();
  return presets;
}

double ClampPositive(const double value, const double fallback) {
  return value > 0.0 ? value : fallback;
}

}  // namespace

std::vector<WirePreset> BuildDefaultWirePresets() {
  std::vector<WirePreset> result;
  result.reserve(WirePresetMap().size());
  for (const auto& entry : WirePresetMap()) {
    result.push_back(entry.second);
  }
  return result;
}

std::vector<GasPreset> BuildDefaultGasPresets() {
  std::vector<GasPreset> result;
  result.reserve(GasPresetMap().size());
  for (const auto& entry : GasPresetMap()) {
    result.push_back(entry.second);
  }
  return result;
}

std::vector<GeometryPreset> BuildDefaultGeometryPresets() {
  std::vector<GeometryPreset> result;
  result.reserve(GeometryPresetMap().size());
  for (const auto& entry : GeometryPresetMap()) {
    result.push_back(entry.second);
  }
  return result;
}

const WirePreset& GetWirePreset(const std::string& name) {
  const auto& presets = WirePresetMap();
  const auto it = presets.find(name);
  if (it == presets.end()) {
    std::ostringstream os;
    os << "Unknown wire preset '" << name << "'. Available presets:";
    for (const auto& entry : presets) {
      os << ' ' << entry.first;
    }
    throw std::runtime_error(os.str());
  }
  return it->second;
}

const GasPreset& GetGasPreset(const std::string& name) {
  const auto& presets = GasPresetMap();
  const auto it = presets.find(name);
  if (it == presets.end()) {
    std::ostringstream os;
    os << "Unknown gas preset '" << name << "'. Available presets:";
    for (const auto& entry : presets) {
      os << ' ' << entry.first;
    }
    throw std::runtime_error(os.str());
  }
  return it->second;
}

const GeometryPreset& GetGeometryPreset(const std::string& name) {
  const auto& presets = GeometryPresetMap();
  const auto it = presets.find(name);
  if (it == presets.end()) {
    std::ostringstream os;
    os << "Unknown geometry preset '" << name << "'. Available presets:";
    for (const auto& entry : presets) {
      os << ' ' << entry.first;
    }
    throw std::runtime_error(os.str());
  }
  return it->second;
}

bool HasWirePreset(const std::string& name) {
  return WirePresetMap().find(name) != WirePresetMap().end();
}

bool HasGasPreset(const std::string& name) {
  return GasPresetMap().find(name) != GasPresetMap().end();
}

bool HasGeometryPreset(const std::string& name) {
  return GeometryPresetMap().find(name) != GeometryPresetMap().end();
}

std::vector<std::string> ListWirePresetNames() {
  std::vector<std::string> names;
  names.reserve(WirePresetMap().size());
  for (const auto& entry : WirePresetMap()) {
    names.push_back(entry.first);
  }
  return names;
}

std::vector<std::string> ListGasPresetNames() {
  std::vector<std::string> names;
  names.reserve(GasPresetMap().size());
  for (const auto& entry : GasPresetMap()) {
    names.push_back(entry.first);
  }
  return names;
}

std::vector<std::string> ListGeometryPresetNames() {
  std::vector<std::string> names;
  names.reserve(GeometryPresetMap().size());
  for (const auto& entry : GeometryPresetMap()) {
    names.push_back(entry.first);
  }
  return names;
}

std::vector<double> BuildVoltageGrid(const ScanConfig& scan) {
  std::vector<double> voltages;
  const double step = std::abs(scan.voltage_step_V);

  if (step <= 0.0) {
    throw std::runtime_error("Voltage step must be positive.");
  }

  const double start = scan.voltage_start_V;
  const double stop = scan.voltage_stop_V;
  const double direction = (stop >= start) ? 1.0 : -1.0;
  const double signed_step = direction * step;
  const double epsilon = 1.0e-9;

  double value = start;
  if (direction > 0.0) {
    while (value < stop - epsilon) {
      voltages.push_back(value);
      value += signed_step;
    }
    if (scan.include_endpoint) {
      voltages.push_back(stop);
    } else if (std::abs(value - stop) < epsilon) {
      voltages.push_back(stop);
    }
  } else {
    while (value > stop + epsilon) {
      voltages.push_back(value);
      value += signed_step;
    }
    if (scan.include_endpoint) {
      voltages.push_back(stop);
    } else if (std::abs(value - stop) < epsilon) {
      voltages.push_back(stop);
    }
  }

  if (voltages.empty()) {
    voltages.push_back(start);
    if (scan.include_endpoint && std::abs(stop - start) > epsilon) {
      voltages.push_back(stop);
    }
  }

  std::sort(voltages.begin(), voltages.end());
  voltages.erase(std::unique(voltages.begin(), voltages.end(),
                             [](const double a, const double b) {
                               return std::abs(a - b) < 1.0e-12;
                             }),
                 voltages.end());

  return voltages;
}

double ComputeWireCoreRadiusCm(const WirePreset& wire) {
  return 0.5 * ClampPositive(wire.core_diameter_um, wire.effective_outer_diameter_um) *
         kMicronToCm;
}

double ComputeWireOuterRadiusCm(const WirePreset& wire) {
  const double diameter_um =
      ClampPositive(wire.effective_outer_diameter_um,
                    ClampPositive(wire.core_diameter_um + 2.0 * wire.coating_thickness_um,
                                  wire.core_diameter_um));
  return 0.5 * diameter_um * kMicronToCm;
}

double ComputeWireSurfaceFieldVPerCm(const WirePreset& wire,
                                     const double voltage_V,
                                     const double outer_radius_cm) {
  const double a = ComputeWireOuterRadiusCm(wire);
  const double b = outer_radius_cm;

  if (a <= 0.0) {
    throw std::runtime_error("Wire radius must be positive.");
  }
  if (b <= a) {
    throw std::runtime_error("Outer radius must be larger than wire radius.");
  }

  if (std::abs(voltage_V) <= 0.0) {
    return 0.0;
  }

  const double log_ratio = std::log(b / a);
  if (log_ratio <= 0.0) {
    throw std::runtime_error("Invalid logarithmic radius ratio in cylindrical field calculation.");
  }

  return std::abs(voltage_V) / (a * log_ratio);
}

double ComputeWireSurfaceFieldKVPerCm(const WirePreset& wire,
                                      const double voltage_V,
                                      const double outer_radius_cm) {
  return 1.0e-3 * ComputeWireSurfaceFieldVPerCm(wire, voltage_V, outer_radius_cm);
}

std::size_t CountWiresWithRole(const GeometryPreset& geometry,
                               const std::string& role) {
  return static_cast<std::size_t>(std::count_if(
      geometry.wires.begin(),
      geometry.wires.end(),
      [&role](const WireInstance& wire) { return wire.role == role; }));
}

const WireInstance* FindFirstWireWithRole(const GeometryPreset& geometry,
                                          const std::string& role) {
  const auto it = std::find_if(
      geometry.wires.begin(),
      geometry.wires.end(),
      [&role](const WireInstance& wire) { return wire.role == role; });
  if (it == geometry.wires.end()) {
    return nullptr;
  }
  return &(*it);
}

const WireInstance& GetSenseWireOrThrow(const GeometryPreset& geometry) {
  const WireInstance* sense = FindFirstWireWithRole(geometry, "sense");
  if (sense == nullptr) {
    throw std::runtime_error("Geometry '" + geometry.name + "' has no wire with role 'sense'.");
  }
  return *sense;
}

const WirePreset& GetSenseWirePresetOrThrow(const GeometryPreset& geometry) {
  const WireInstance& sense = GetSenseWireOrThrow(geometry);
  return GetWirePreset(sense.preset_name);
}

std::string ToString(const ElectronTransportMode mode) {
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

bool IsValidElectronTransportModeName(const std::string& name) {
  return name == "microscopic" || name == "micro" ||
         name == "macroscopic" || name == "macro" ||
         name == "mc" || name == "montecarlo" || name == "monte_carlo";
}

ElectronTransportMode ParseElectronTransportMode(const std::string& name) {
  if (name == "none") {
    return ElectronTransportMode::None;
  }
  if (name == "microscopic" || name == "micro") {
    return ElectronTransportMode::Microscopic;
  }
  if (name == "macroscopic" || name == "macro" ||
      name == "mc" || name == "montecarlo" || name == "monte_carlo") {
    return ElectronTransportMode::Macroscopic;
  }

  std::ostringstream os;
  os << "Unknown electron transport mode '" << name
     << "'. Allowed values: none, microscopic, micro, macroscopic, macro, mc, montecarlo, monte_carlo.";
  throw std::runtime_error(os.str());
}

std::string CanonicalVoltageTag(const double voltage_V) {
  std::ostringstream os;
  const long rounded = std::lround(voltage_V);
  os << "voltage_" << std::setw(4) << std::setfill('0') << rounded << "V";
  return os.str();
}

std::string CanonicalRunId(const RunConfig& config) {
  std::ostringstream os;

  const WireInstance& sense = GetSenseWireOrThrow(config.geometry);

  os << config.geometry.name
     << "__" << config.gas.name
     << "__sense_" << sense.preset_name
     << "__" << CanonicalVoltageTag(sense.voltage_V);

  const long impact_um = std::lround(config.track.impact_parameter_cm * kCmToMicron);
  os << "__impact_" << impact_um << "um";

  const long angle_mrad = std::lround(
      std::atan2(std::sqrt(config.track.dy * config.track.dy +
                           config.track.dz * config.track.dz),
                 config.track.dx) *
      1.0e3);
  os << "__tilt_" << angle_mrad << "mrad";

  return os.str();
}

}  // namespace gcss