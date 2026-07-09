// FILE: src/presets.cc
#include "presets.hh"


#include <cctype>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <map>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace gcss {
namespace {


  std::string ToCompactDecimalString(double value);
  WirePreset MakeDiameterAddedGoldCoatedSenseWirePreset(
    const std::string& name,
    const std::string& short_label,
    const std::string& core_material,
    const double core_diameter_um,
    const double diameter_added_um,
    const double density_core_g_per_cm3,
    const double nominal_resistivity_ohm_m,
    const double nominal_work_function_eV,
    const std::string& notes) {
  if (core_diameter_um <= 0.0) {
    throw std::runtime_error("Core diameter must be positive for wire preset '" + name + "'.");
  }
  if (diameter_added_um < 0.0) {
    throw std::runtime_error("Diameter-added coating must be non-negative for wire preset '" + name + "'.");
  }

  const double radial_coating_um = 0.5 * diameter_added_um;
  const double core_radius_um = 0.5 * core_diameter_um;
  const double outer_radius_um = core_radius_um + radial_coating_um;
  const double outer_diameter_um = core_diameter_um + diameter_added_um;

  WirePreset wire;
  wire.name = name;
  wire.short_label = short_label;
  wire.core_material = core_material;
  wire.coating_material = "gold";
  wire.core_diameter_um = core_diameter_um;

  // Struct field is radial coating thickness. The preset name/documentation
  // uses diameter-added coating semantics for compatibility with the DD4hep
  // material-budget convention.
  wire.coating_thickness_um = radial_coating_um;
  wire.effective_outer_diameter_um = outer_diameter_um;

  wire.density_core_g_per_cm3 = density_core_g_per_cm3;
  wire.density_coating_g_per_cm3 = 19.32;
  wire.nominal_resistivity_ohm_m = nominal_resistivity_ohm_m;
  wire.nominal_work_function_eV = nominal_work_function_eV;
  wire.has_conductive_coating = true;
  wire.treat_as_perfect_conductor_for_field = true;

  wire.radial_layers = {
      MaterialLayer{
          "core",
          core_material,
          core_radius_um * kMicronToCm,
          core_radius_um * kMicronToCm,
          density_core_g_per_cm3},
      MaterialLayer{
          "coating",
          "gold",
          radial_coating_um * kMicronToCm,
          outer_radius_um * kMicronToCm,
          19.32},
  };

  wire.metadata["notes"] = notes;
  wire.metadata["field_model"] = "analytic cylindrical conductor approximation";
  wire.metadata["mechanical_role"] = "single sense wire";
  wire.metadata["coating_convention"] = "diameter_added";
  wire.metadata["coating_diameter_added_um"] = ToCompactDecimalString(diameter_added_um);
  wire.metadata["coating_radial_thickness_um"] = ToCompactDecimalString(radial_coating_um);
  wire.metadata["effective_outer_diameter_um"] = ToCompactDecimalString(outer_diameter_um);
  wire.metadata["effective_outer_radius_um"] = ToCompactDecimalString(outer_radius_um);
  wire.metadata["garfield_material_interpretation"] =
      "Material identity is metadata for this analytic-field scan; electrostatic "
      "effect enters through effective conductor radius and voltage boundary.";

  return wire;
}

std::vector<std::pair<std::string, std::string>> GarfieldSenseWireStudyVariants() {
  return {
      {"25um_carbon", "25 um bare/effective carbon fiber"},
      {"20um_tungsten_0p3um_gold_diamadd", "20 um W + 0.3 um Au diameter-added"},
      {"25um_carbon_0p3um_gold_diamadd", "25 um CF + 0.3 um Au diameter-added"},
      {"25um_carbon_1p0um_gold_diamadd", "25 um CF + 1.0 um Au diameter-added"},
      {"25um_carbon_2p227um_gold_diamadd", "25 um CF + 2.227 um Au diameter-added"},
      {"20um_tungsten_0p3um_gold", "20 um W + 0.3 um Au radial legacy"},
      {"7p7um_carbon_0p3um_nickel", "7.7 um carbon + 0.3 um nickel radial legacy"},
  };
}



struct DiameterScanSenseWireVariant {
  double diameter_um;
  std::string tag;
  std::string short_label;
};

std::vector<DiameterScanSenseWireVariant> DiameterScanSenseWireVariants() {
  return {
      {5.0, "diam_5um", "5 um effective sense diameter"},
      {7.5, "diam_7p5um", "7.5 um effective sense diameter"},
      {10.0, "diam_10um", "10 um effective sense diameter"},
      {12.5, "diam_12p5um", "12.5 um effective sense diameter"},
      {15.0, "diam_15um", "15 um effective sense diameter"},
      {17.5, "diam_17p5um", "17.5 um effective sense diameter"},
      {20.0, "diam_20um", "20 um effective sense diameter"},
      {22.5, "diam_22p5um", "22.5 um effective sense diameter"},
      {25.0, "diam_25um", "25 um effective sense diameter"},
      {27.5, "diam_27p5um", "27.5 um effective sense diameter"},
      {30.0, "diam_30um", "30 um effective sense diameter"},
      {35.0, "diam_35um", "35 um effective sense diameter"},
      {40.0, "diam_40um", "40 um effective sense diameter"},
      {45.0, "diam_45um", "45 um effective sense diameter"},
      {50.0, "diam_50um", "50 um effective sense diameter"},
  };
}

std::string DiameterScanWirePresetName(const DiameterScanSenseWireVariant& variant) {
  return variant.tag + "_sense";
}

std::string DiameterScanSingleWireGeometryName(
    const DiameterScanSenseWireVariant& variant) {
  return "single_wire_centered_" + variant.tag;
}

WirePreset MakeDiameterScanSenseWirePreset(
    const DiameterScanSenseWireVariant& variant) {
  if (variant.diameter_um <= 0.0) {
    throw std::runtime_error(
        "Diameter-scan sense-wire preset requires positive diameter.");
  }

  const double radius_um = 0.5 * variant.diameter_um;

  WirePreset wire;
  wire.name = DiameterScanWirePresetName(variant);
  wire.short_label = variant.short_label;
  wire.core_material = "synthetic_conductor";
  wire.coating_material = "";
  wire.core_diameter_um = variant.diameter_um;
  wire.coating_thickness_um = 0.0;
  wire.effective_outer_diameter_um = variant.diameter_um;
  wire.density_core_g_per_cm3 = 1.0;
  wire.density_coating_g_per_cm3 = 0.0;
  wire.nominal_resistivity_ohm_m = 5.0e-8;
  wire.nominal_work_function_eV = 5.0;
  wire.has_conductive_coating = true;
  wire.treat_as_perfect_conductor_for_field = true;

  wire.radial_layers = {
      MaterialLayer{
          "core",
          "synthetic_conductor",
          radius_um * kMicronToCm,
          radius_um * kMicronToCm,
          1.0},
  };

  wire.metadata["notes"] =
      "Synthetic effective-diameter sense wire for Garfield diameter-scaling "
      "studies. Material identity is intentionally non-physical; use this "
      "preset to isolate effective conductor radius at fixed voltage/gas.";
  wire.metadata["field_model"] = "analytic cylindrical conductor approximation";
  wire.metadata["mechanical_role"] = "single sense wire";
  wire.metadata["scan_family"] = "effective_diameter_scan";
  wire.metadata["material_interpretation"] =
      "synthetic perfect-conductor radius scan; material properties are metadata";
  wire.metadata["effective_outer_diameter_um"] =
      ToCompactDecimalString(variant.diameter_um);
  wire.metadata["effective_outer_radius_um"] =
      ToCompactDecimalString(radius_um);
  wire.metadata["diameter_scan_tag"] = variant.tag;

  return wire;
}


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
    WirePreset wire = MakeDiameterAddedGoldCoatedSenseWirePreset(
        "20um_tungsten_0p3um_gold_diamadd",
        "20 um tungsten + 0.3 um gold diameter-added",
        "tungsten",
        20.0,
        0.3,
        19.25,
        5.6e-8,
        5.1,
        "Tungsten sense wire with 0.3 um total diameter added as gold coating. "
        "This is the diameter-added convention: outer diameter = 20.3 um, "
        "radial coating thickness = 0.15 um.");
    wire.metadata["alias_physics_variant"] = "W20_Au0p3_defaultlike";
    presets.emplace(wire.name, wire);
  }

  {
    WirePreset wire = MakeDiameterAddedGoldCoatedSenseWirePreset(
        "25um_carbon_0p3um_gold_diamadd",
        "25 um carbon + 0.3 um gold diameter-added",
        "carbon_fiber",
        25.0,
        0.3,
        1.75,
        5.0e-8,
        5.1,
        "Carbon-fiber sense wire with 0.3 um total diameter added as gold coating. "
        "This is the diameter-added convention: outer diameter = 25.3 um, "
        "radial coating thickness = 0.15 um.");
    wire.metadata["alias_physics_variant"] = "CF25_Au0p3";
    presets.emplace(wire.name, wire);
  }

  {
    WirePreset wire = MakeDiameterAddedGoldCoatedSenseWirePreset(
        "25um_carbon_1p0um_gold_diamadd",
        "25 um carbon + 1.0 um gold diameter-added",
        "carbon_fiber",
        25.0,
        1.0,
        1.75,
        5.0e-8,
        5.1,
        "Carbon-fiber sense wire with 1.0 um total diameter added as gold coating. "
        "This is the diameter-added convention: outer diameter = 26.0 um, "
        "radial coating thickness = 0.5 um.");
    wire.metadata["alias_physics_variant"] = "CF25_Au1p0";
    presets.emplace(wire.name, wire);
  }

  {
    WirePreset wire = MakeDiameterAddedGoldCoatedSenseWirePreset(
        "25um_carbon_2p227um_gold_diamadd",
        "25 um carbon + 2.227 um gold diameter-added",
        "carbon_fiber",
        25.0,
        2.227,
        1.75,
        5.0e-8,
        5.1,
        "Carbon-fiber sense wire with 2.227 um total diameter added as gold coating. "
        "This is the diameter-added convention: outer diameter = 27.227 um, "
        "radial coating thickness = 1.1135 um.");
    wire.metadata["alias_physics_variant"] = "CF25_Au2p227matched";
    presets.emplace(wire.name, wire);
  }




  for (const auto& variant : DiameterScanSenseWireVariants()) {
    WirePreset wire = MakeDiameterScanSenseWirePreset(variant);
    presets.emplace(wire.name, wire);
  }


  {
    WirePreset wire;
    wire.name = "40um_al_ag_idea_field";
    wire.short_label = "40 um Al(Ag) IDEA field wire";
    wire.core_material = "aluminum";
    wire.coating_material = "silver_plated_surface_model";
    wire.core_diameter_um = 40.0;
    wire.coating_thickness_um = 0.0;
    wire.effective_outer_diameter_um = 40.0;
    wire.density_core_g_per_cm3 = 2.70;
    wire.density_coating_g_per_cm3 = 0.0;
    wire.nominal_resistivity_ohm_m = 2.8e-8;
    wire.nominal_work_function_eV = 4.3;
    wire.has_conductive_coating = true;
    wire.treat_as_perfect_conductor_for_field = true;
    wire.radial_layers = {
        MaterialLayer{"core", "aluminum", 20.0 * kMicronToCm, 20.0 * kMicronToCm, 2.70},
    };
    wire.metadata["notes"] =
        "IDEA-reference effective 40 um Al(Ag) field-wire model. "
        "Silver plating thickness is not explicitly modeled; use as an "
        "electrostatic/reference conductor preset.";
    wire.metadata["idea_role"] = "field";
    wire.metadata["idea_reference"] = "1";
    wire.metadata["field_model"] = "analytic cylindrical conductor approximation";
    wire.metadata["mechanical_role"] = "field wire";
    presets.emplace(wire.name, wire);
  }

  {
    WirePreset wire;
    wire.name = "50um_al_ag_idea_guard";
    wire.short_label = "50 um Al(Ag) IDEA guard wire";
    wire.core_material = "aluminum";
    wire.coating_material = "silver_plated_surface_model";
    wire.core_diameter_um = 50.0;
    wire.coating_thickness_um = 0.0;
    wire.effective_outer_diameter_um = 50.0;
    wire.density_core_g_per_cm3 = 2.70;
    wire.density_coating_g_per_cm3 = 0.0;
    wire.nominal_resistivity_ohm_m = 2.8e-8;
    wire.nominal_work_function_eV = 4.3;
    wire.has_conductive_coating = true;
    wire.treat_as_perfect_conductor_for_field = true;
    wire.radial_layers = {
        MaterialLayer{"core", "aluminum", 25.0 * kMicronToCm, 25.0 * kMicronToCm, 2.70},
    };
    wire.metadata["notes"] =
        "IDEA-reference effective 50 um Al(Ag) guard-wire model. "
        "Silver plating thickness is not explicitly modeled; use as an "
        "electrostatic/reference conductor preset.";
    wire.metadata["idea_role"] = "guard";
    wire.metadata["idea_reference"] = "1";
    wire.metadata["field_model"] = "analytic cylindrical conductor approximation";
    wire.metadata["mechanical_role"] = "guard wire";
    presets.emplace(wire.name, wire);
  }


  {
    WirePreset wire;
    wire.name = "80um_stainless_steel";
    wire.short_label = "80 um stainless steel";
    wire.core_material = "stainless_steel";
    wire.coating_material = "";
    wire.core_diameter_um = 80.0;
    wire.coating_thickness_um = 0.0;
    wire.effective_outer_diameter_um = 80.0;
    wire.density_core_g_per_cm3 = 8.0;
    wire.density_coating_g_per_cm3 = 0.0;
    wire.nominal_resistivity_ohm_m = 7.2e-7;
    wire.nominal_work_function_eV = 4.4;
    wire.has_conductive_coating = false;
    wire.treat_as_perfect_conductor_for_field = true;
    wire.radial_layers = {
        MaterialLayer{"core", "stainless_steel", 40.0 * kMicronToCm, 40.0 * kMicronToCm, 8.0},
    };
    wire.metadata["notes"] = "Nominal 80 micron stainless-steel wire preset.";
    wire.metadata["field_model"] = "analytic cylindrical conductor approximation";
    wire.metadata["mechanical_role"] = "field wire";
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

GasPreset BuildArCO2RuntimePreset(const std::string& name,
                                  const std::string& short_label,
                                  const double ar_fraction,
                                  const double co2_fraction,
                                  const std::string& w_value_eV) {
  GasPreset gas;
  gas.name = name;
  gas.short_label = short_label;
  gas.components = {
      GasComponent{"Ar", ar_fraction},
      GasComponent{"CO2", co2_fraction},
  };
  gas.temperature_K = 293.15;
  gas.pressure_Torr = 760.0;
  gas.enable_penning = false;
  gas.penning_fraction = 0.0;
  gas.penning_lambda_cm = 0.0;
  gas.metadata["notes"] = short_label + " mixture for Garfield++ MediumMagboltz setup.";
  gas.metadata["w_value_eV"] = w_value_eV;
  gas.metadata["dedx_keV_per_cm_mip"] = "2.1";
  gas.metadata["mc_field_min_V_per_cm"] = "0.1";
  gas.metadata["mc_field_max_V_per_cm"] = "5.0e5";
  gas.metadata["mc_field_bins"] = "120";
  gas.metadata["mc_ncoll"] = "10";
  gas.metadata["mc_log_field_grid"] = "1";
  gas.metadata["mc_use_cache"] = "1";
  return gas;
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
    gas.metadata["mc_field_min_V_per_cm"] = "0.1";
    gas.metadata["mc_field_max_V_per_cm"] = "2.0e5";
    gas.metadata["mc_field_bins"] = "100";
    gas.metadata["mc_ncoll"] = "10";
    gas.metadata["mc_log_field_grid"] = "1";
    gas.metadata["mc_use_cache"] = "1";
    presets.emplace(gas.name, gas);
  }

  {
    GasPreset gas = BuildArCO2RuntimePreset(
        "arco2_80_20", "Ar/CO2 80/20", 0.80, 0.20, "26.8");
    presets.emplace(gas.name, gas);
  }

  {
    GasPreset gas = BuildArCO2RuntimePreset(
        "arco2_85_15", "Ar/CO2 85/15", 0.85, 0.15, "26.5");
    presets.emplace(gas.name, gas);
  }

  {
    GasPreset gas = BuildArCO2RuntimePreset(
        "arco2_90_10", "Ar/CO2 90/10", 0.90, 0.10, "26.2");
    presets.emplace(gas.name, gas);
  }

  {
    GasPreset gas = BuildArCO2RuntimePreset(
        "arco2_92_8", "Ar/CO2 92/8", 0.92, 0.08, "26.0");
    presets.emplace(gas.name, gas);
  }

  {
    GasPreset gas = BuildArCO2RuntimePreset(
        "arco2_93_7", "Ar/CO2 93/7", 0.93, 0.07, "25.9");
    presets.emplace(gas.name, gas);
  }

  {
    GasPreset gas = BuildArCO2RuntimePreset(
        "arco2_95_5", "Ar/CO2 95/5", 0.95, 0.05, "25.7");
    presets.emplace(gas.name, gas);
  }

  {
    GasPreset gas = BuildArCO2RuntimePreset(
        "arco2_97_3", "Ar/CO2 97/3", 0.97, 0.03, "25.5");
    presets.emplace(gas.name, gas);
  }

  {
    GasPreset gas = BuildArCO2RuntimePreset(
        "arco2_98_2", "Ar/CO2 98/2", 0.98, 0.02, "25.4");
    presets.emplace(gas.name, gas);
  }

  {
    GasPreset gas;
    gas.name = "air_debugcache";
    gas.short_label = "Air (debug cache)";
    gas.components = {
        GasComponent{"N2", 0.7808},
        GasComponent{"O2", 0.2095},
        GasComponent{"Ar", 0.0093},
    };
    gas.temperature_K = 293.15;
    gas.pressure_Torr = 760.0;
    gas.enable_penning = false;
    gas.penning_fraction = 0.0;
    gas.penning_lambda_cm = 0.0;
    gas.metadata["notes"] =
        "Debug-cache variant of air with intentionally coarse "
        "MediumMagboltz transport-table settings for faster standalone "
        "gas-file generation and macroscopic smoke tests only.";
    gas.metadata["alias_of"] = "air";
    gas.metadata["debug_only"] = "1";
    gas.metadata["w_value_eV"] = "34.0";
    gas.metadata["dedx_keV_per_cm_mip"] = "2.0";
    gas.metadata["mc_field_min_V_per_cm"] = "1.0";
    gas.metadata["mc_field_max_V_per_cm"] = "5.0e4";
    gas.metadata["mc_field_bins"] = "24";
    gas.metadata["mc_ncoll"] = "2";
    gas.metadata["mc_log_field_grid"] = "1";
    gas.metadata["mc_use_cache"] = "1";
    presets.emplace(gas.name, gas);
  }

  {
    GasPreset gas;
    gas.name = "air_debug";
    gas.short_label = "Air (debug cache)";
    gas.components = {
        GasComponent{"N2", 0.7808},
        GasComponent{"O2", 0.2095},
        GasComponent{"Ar", 0.0093},
    };
    gas.temperature_K = 293.15;
    gas.pressure_Torr = 760.0;
    gas.enable_penning = false;
    gas.penning_fraction = 0.0;
    gas.penning_lambda_cm = 0.0;
    gas.metadata["notes"] = "Alias of air_debugcache.";
    gas.metadata["alias_of"] = "air_debugcache";
    gas.metadata["debug_only"] = "1";
    gas.metadata["w_value_eV"] = "34.0";
    gas.metadata["dedx_keV_per_cm_mip"] = "2.0";
    gas.metadata["mc_field_min_V_per_cm"] = "1.0";
    gas.metadata["mc_field_max_V_per_cm"] = "5.0e4";
    gas.metadata["mc_field_bins"] = "24";
    gas.metadata["mc_ncoll"] = "2";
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
    gas.name = "arco2_70_30_debugcache";
    gas.short_label = "Ar/CO2 70/30 (debug cache)";
    gas.components = {
        GasComponent{"Ar", 0.70},
        GasComponent{"CO2", 0.30},
    };
    gas.temperature_K = 293.15;
    gas.pressure_Torr = 760.0;
    gas.enable_penning = false;
    gas.penning_fraction = 0.0;
    gas.penning_lambda_cm = 0.0;
    gas.metadata["notes"] =
        "Debug-cache variant of arco2_70_30 with intentionally coarse "
        "MediumMagboltz transport-table settings for faster standalone "
        "gas-file generation and macroscopic smoke tests only.";
    gas.metadata["alias_of"] = "arco2_70_30";
    gas.metadata["debug_only"] = "1";
    gas.metadata["w_value_eV"] = "27.5";
    gas.metadata["dedx_keV_per_cm_mip"] = "2.1";
    gas.metadata["mc_field_min_V_per_cm"] = "1.0";
    gas.metadata["mc_field_max_V_per_cm"] = "1.0e5";
    gas.metadata["mc_field_bins"] = "24";
    gas.metadata["mc_ncoll"] = "2";
    gas.metadata["mc_log_field_grid"] = "1";
    gas.metadata["mc_use_cache"] = "1";
    presets.emplace(gas.name, gas);
  }

  {
    GasPreset gas;
    gas.name = "arco2_70_30_debug";
    gas.short_label = "Ar/CO2 70/30 (debug cache)";
    gas.components = {
        GasComponent{"Ar", 0.70},
        GasComponent{"CO2", 0.30},
    };
    gas.temperature_K = 293.15;
    gas.pressure_Torr = 760.0;
    gas.enable_penning = false;
    gas.penning_fraction = 0.0;
    gas.penning_lambda_cm = 0.0;
    gas.metadata["notes"] = "Alias of arco2_70_30_debugcache.";
    gas.metadata["alias_of"] = "arco2_70_30_debugcache";
    gas.metadata["debug_only"] = "1";
    gas.metadata["w_value_eV"] = "27.5";
    gas.metadata["dedx_keV_per_cm_mip"] = "2.1";
    gas.metadata["mc_field_min_V_per_cm"] = "1.0";
    gas.metadata["mc_field_max_V_per_cm"] = "1.0e5";
    gas.metadata["mc_field_bins"] = "24";
    gas.metadata["mc_ncoll"] = "2";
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
    gas.name = "arco2_75_25_debugcache";
    gas.short_label = "Ar/CO2 75/25 (debug cache)";
    gas.components = {
        GasComponent{"Ar", 0.75},
        GasComponent{"CO2", 0.25},
    };
    gas.temperature_K = 293.15;
    gas.pressure_Torr = 760.0;
    gas.enable_penning = false;
    gas.penning_fraction = 0.0;
    gas.penning_lambda_cm = 0.0;
    gas.metadata["notes"] =
        "Debug-cache variant of arco2_75_25 with intentionally coarse "
        "MediumMagboltz transport-table settings for faster standalone "
        "gas-file generation and macroscopic smoke tests only.";
    gas.metadata["alias_of"] = "arco2_75_25";
    gas.metadata["debug_only"] = "1";
    gas.metadata["w_value_eV"] = "27.0";
    gas.metadata["dedx_keV_per_cm_mip"] = "2.1";
    gas.metadata["mc_field_min_V_per_cm"] = "1.0";
    gas.metadata["mc_field_max_V_per_cm"] = "1.0e5";
    gas.metadata["mc_field_bins"] = "24";
    gas.metadata["mc_ncoll"] = "2";
    gas.metadata["mc_log_field_grid"] = "1";
    gas.metadata["mc_use_cache"] = "1";
    presets.emplace(gas.name, gas);
  }

  {
    GasPreset gas;
    gas.name = "arco2_75_25_debug";
    gas.short_label = "Ar/CO2 75/25 (debug cache)";
    gas.components = {
        GasComponent{"Ar", 0.75},
        GasComponent{"CO2", 0.25},
    };
    gas.temperature_K = 293.15;
    gas.pressure_Torr = 760.0;
    gas.enable_penning = false;
    gas.penning_fraction = 0.0;
    gas.penning_lambda_cm = 0.0;
    gas.metadata["notes"] = "Alias of arco2_75_25_debugcache.";
    gas.metadata["alias_of"] = "arco2_75_25_debugcache";
    gas.metadata["debug_only"] = "1";
    gas.metadata["w_value_eV"] = "27.0";
    gas.metadata["dedx_keV_per_cm_mip"] = "2.1";
    gas.metadata["mc_field_min_V_per_cm"] = "1.0";
    gas.metadata["mc_field_max_V_per_cm"] = "1.0e5";
    gas.metadata["mc_field_bins"] = "24";
    gas.metadata["mc_ncoll"] = "2";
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

std::string ToCompactDecimalString(const double value) {
  std::ostringstream os;
  os << std::fixed << std::setprecision(3) << value;
  std::string s = os.str();
  while (!s.empty() && s.back() == '0') s.pop_back();
  if (!s.empty() && s.back() == '.') s.pop_back();
  return s.empty() ? "0" : s;
}

std::string MakeSenseVariantExplicitName(const std::string& base_name,
                                         const std::string& sense_preset_name) {
  return base_name + "_" + sense_preset_name + "_sense";
}

std::string MakeSenseVariantShortLabel(const std::string& base_short_label,
                                       const std::string& sense_short_label) {
  return base_short_label + " (" + sense_short_label + " sense)";
}



std::string TrimCopy(const std::string& s) {
  std::size_t begin = 0;
  while (begin < s.size() &&
         std::isspace(static_cast<unsigned char>(s[begin])) != 0) {
    ++begin;
  }

  std::size_t end = s.size();
  while (end > begin &&
         std::isspace(static_cast<unsigned char>(s[end - 1])) != 0) {
    --end;
  }

  return s.substr(begin, end - begin);
}

std::vector<std::string> SplitCommaSeparated(const std::string& s) {
  std::vector<std::string> out;
  std::size_t start = 0;

  while (start <= s.size()) {
    const std::size_t comma = s.find(',', start);
    const std::size_t stop = (comma == std::string::npos) ? s.size() : comma;
    const std::string token = TrimCopy(s.substr(start, stop - start));
    if (!token.empty()) out.push_back(token);
    if (comma == std::string::npos) break;
    start = comma + 1;
  }

  return out;
}

std::string JoinCommaSeparated(const std::vector<std::string>& items) {
  std::ostringstream os;
  for (std::size_t i = 0; i < items.size(); ++i) {
    if (i > 0) os << ",";
    os << items[i];
  }
  return os.str();
}

std::string MakeGridIndexedWireName(const std::string& prefix,
                                    const std::size_t row,
                                    const std::size_t col) {
  std::ostringstream os;
  os << prefix << "_r" << row << "_c" << col;
  return os.str();
}

double FieldGridCoordinateCm(const std::size_t index,
                             const std::size_t n_cells,
                             const double cell_width_cm) {
  return (static_cast<double>(index) - 0.5 * static_cast<double>(n_cells)) *
         cell_width_cm;
}

double SenseGridCoordinateCm(const std::size_t index,
                             const std::size_t n_cells,
                             const double cell_width_cm) {
  return (static_cast<double>(index) + 0.5 - 0.5 * static_cast<double>(n_cells)) *
         cell_width_cm;
}



std::string IdeaDefaultSensePresetName() {
  return "20um_tungsten_0p3um_gold";
}

std::string IdeaFieldPresetForLayerRole(const std::string& layer_role_key) {
  if (layer_role_key == "guard_reference") {
    return "50um_al_ag_idea_guard";
  }
  return "40um_al_ag_idea_field";
}

std::string IdeaStereoSignForLayerRole(const std::string& layer_role_key) {
  if (layer_role_key == "stereo_plus") return "+";
  if (layer_role_key == "stereo_minus") return "-";
  if (layer_role_key == "guarded_reference") return "metadata_only";
  if (layer_role_key == "guard_reference") return "0";
  return "metadata_only";
}

std::string IdeaLayerRoleLabel(const std::string& layer_role_key) {
  if (layer_role_key == "stereo_plus") {
    return "IDEA stereo-angle-plus metadata-only transverse layer patch";
  }
  if (layer_role_key == "stereo_minus") {
    return "IDEA stereo-angle-minus metadata-only transverse layer patch";
  }
  if (layer_role_key == "guarded_reference") {
    return "IDEA guarded 2D transverse layer patch";
  }
  if (layer_role_key == "guard_reference") {
    return "IDEA guard-reference patch";
  }
  return "IDEA reference 2D transverse layer patch";
}

std::string IdeaImplementedPatchRatioString(const std::size_t n_cells_x,
                                            const std::size_t n_cells_y) {
  std::ostringstream os;
  os << (n_cells_x + 1u) * (n_cells_y + 1u)
     << ":" << (n_cells_x * n_cells_y);
  return os.str();
}

std::string MakeIdeaLayerGridIndexedWireName(const std::string& family,
                                             const std::string& layer_tag,
                                             const std::size_t row,
                                             const std::size_t col) {
  std::ostringstream os;
  os << family << "_" << layer_tag << "_r" << row << "_c" << col;
  return os.str();
}

double IdeaStereoProjectionShiftCm(const double stereo_angle_mrad,
                                   const double z_reference_cm) {
  return z_reference_cm * std::tan(1.0e-3 * stereo_angle_mrad);
}

void SetIdeaProjectedLayerMetadata(WireInstance* wire,
                                   const std::string& layer_tag,
                                   const std::string& layer_role_key,
                                   const std::string& stereo_sign,
                                   const double x_offset_cm,
                                   const double y_offset_cm,
                                   const bool is_readout_layer) {
  if (wire == nullptr) return;

  wire->metadata["idea_overlay_layer"] = layer_tag;
  wire->metadata["idea_layer_role"] = layer_role_key;
  wire->metadata["idea_stereo_sign"] = stereo_sign;
  wire->metadata["idea_projected_x_offset_cm"] = ToCompactDecimalString(x_offset_cm);
  wire->metadata["idea_projected_y_offset_cm"] = ToCompactDecimalString(y_offset_cm);
  wire->metadata["idea_projection_model"] = "transverse_2d_projected_stereo_overlay";
  wire->metadata["idea_overlay_layer_is_readout"] = is_readout_layer ? "1" : "0";
}

void AppendIdeaProjectedCellGridLayer(
    GeometryPreset* geometry,
    std::vector<std::string>* readout_wire_names,
    const std::string& layer_tag,
    const std::string& layer_role_key,
    const std::string& stereo_sign,
    const std::string& sense_preset_name,
    const std::string& field_preset_name,
    const std::size_t n_cells_x,
    const std::size_t n_cells_y,
    const double cell_width_cm,
    const double x_offset_cm,
    const double y_offset_cm,
    const std::size_t primary_readout_row,
    const std::size_t primary_readout_col,
    const bool is_readout_layer,
    const bool put_primary_readout_first) {
  if (geometry == nullptr) {
    throw std::runtime_error("AppendIdeaProjectedCellGridLayer received null geometry.");
  }
  if (is_readout_layer && readout_wire_names == nullptr) {
    throw std::runtime_error(
        "AppendIdeaProjectedCellGridLayer requires readout_wire_names for readout layers.");
  }

  const std::size_t primary_row = std::min(primary_readout_row, n_cells_y - 1u);
  const std::size_t primary_col = std::min(primary_readout_col, n_cells_x - 1u);

  auto build_sense_wire = [&](const std::size_t row,
                              const std::size_t col) -> WireInstance {
    WireInstance wire{
        MakeIdeaLayerGridIndexedWireName("sense", layer_tag, row, col),
        sense_preset_name,
        "sense",
        x_offset_cm + SenseGridCoordinateCm(col, n_cells_x, cell_width_cm),
        y_offset_cm + SenseGridCoordinateCm(row, n_cells_y, cell_width_cm),
        0.0,
        {},
    };

    // Always give every explicit wire a unique electrode label. Only the
    // intended target-layer labels are inserted into geometry readout metadata.
    wire.readout_label = wire.name;

    wire.metadata["idea_cell_row"] = std::to_string(row);
    wire.metadata["idea_cell_col"] = std::to_string(col);
    wire.metadata["idea_wire_family"] = "sense";
    SetIdeaProjectedLayerMetadata(
        &wire, layer_tag, layer_role_key, stereo_sign,
        x_offset_cm, y_offset_cm, is_readout_layer);

    return wire;
  };

  if (is_readout_layer && put_primary_readout_first) {
    geometry->wires.push_back(build_sense_wire(primary_row, primary_col));
    readout_wire_names->push_back(geometry->wires.back().name);
  }

  for (std::size_t row = 0; row < n_cells_y; ++row) {
    for (std::size_t col = 0; col < n_cells_x; ++col) {
      if (is_readout_layer && put_primary_readout_first &&
          row == primary_row && col == primary_col) {
        continue;
      }

      geometry->wires.push_back(build_sense_wire(row, col));
      if (is_readout_layer) {
        readout_wire_names->push_back(geometry->wires.back().name);
      }
    }
  }

  for (std::size_t row = 0; row <= n_cells_y; ++row) {
    for (std::size_t col = 0; col <= n_cells_x; ++col) {
      WireInstance wire{
          MakeIdeaLayerGridIndexedWireName("field", layer_tag, row, col),
          field_preset_name,
          "field",
          x_offset_cm + FieldGridCoordinateCm(col, n_cells_x, cell_width_cm),
          y_offset_cm + FieldGridCoordinateCm(row, n_cells_y, cell_width_cm),
          0.0,
          {},
      };

      wire.readout_label = wire.name;
      wire.metadata["idea_corner_row"] = std::to_string(row);
      wire.metadata["idea_corner_col"] = std::to_string(col);
      wire.metadata["idea_wire_family"] = "field";
      SetIdeaProjectedLayerMetadata(
          &wire, layer_tag, layer_role_key, stereo_sign,
          x_offset_cm, y_offset_cm, false);

      geometry->wires.push_back(wire);
    }
  }
}

double ComputeIdeaProjectedPatchOuterRadiusCm(const GeometryPreset& geometry,
                                              const double margin_cm) {
  double max_r_cm = 0.0;
  for (const auto& wire : geometry.wires) {
    const double r_cm = std::sqrt(wire.x_cm * wire.x_cm + wire.y_cm * wire.y_cm);
    if (r_cm > max_r_cm) max_r_cm = r_cm;
  }

  const double candidate = max_r_cm + std::max(0.0, margin_cm);
  return std::max(5.0, candidate);
}

GeometryPreset MakeIdeaCellGridGeometryPreset(
    const std::string& name,
    const std::string& short_label,
    const std::string& layer_role_key,
    const std::string& layer_role_label,
    const std::string& sense_preset_name,
    const std::size_t n_cells_x,
    const std::size_t n_cells_y,
    const double cell_width_cm,
    const std::size_t primary_readout_row,
    const std::size_t primary_readout_col) {
  if (n_cells_x == 0u || n_cells_y == 0u) {
    throw std::runtime_error(
        "IDEA cell-grid geometry requires n_cells_x >= 1 and n_cells_y >= 1.");
  }
  if (cell_width_cm <= 0.0) {
    throw std::runtime_error("IDEA cell-grid geometry requires cell_width_cm > 0.");
  }
  if (!HasWirePreset(sense_preset_name)) {
    throw std::runtime_error(
        "Unknown IDEA sense preset '" + sense_preset_name + "'.");
  }

  const std::string field_preset_name = IdeaFieldPresetForLayerRole(layer_role_key);

  GeometryPreset geometry;
  geometry.name = name;
  geometry.short_label = short_label;
  geometry.outer_radius_cm = 5.0;
  geometry.half_length_cm = 5.0;
  geometry.sensor_radius_cm = 5.0;
  geometry.enable_explicit_drift_tube = true;
  geometry.enable_weighting_field = true;

  const std::size_t primary_row = std::min(primary_readout_row, n_cells_y - 1u);
  const std::size_t primary_col = std::min(primary_readout_col, n_cells_x - 1u);

  std::vector<std::string> readout_wire_names;

  auto build_sense_wire = [&](const std::size_t row,
                              const std::size_t col) -> WireInstance {
    WireInstance wire{
        MakeGridIndexedWireName("sense", row, col),
        sense_preset_name,
        "sense",
        SenseGridCoordinateCm(col, n_cells_x, cell_width_cm),
        SenseGridCoordinateCm(row, n_cells_y, cell_width_cm),
        0.0,
        {},
    };
    wire.readout_label = wire.name;
    wire.metadata["idea_cell_row"] = std::to_string(row);
    wire.metadata["idea_cell_col"] = std::to_string(col);
    wire.metadata["idea_wire_family"] = "sense";
    return wire;
  };

  // Keep the designated primary readout first for backward compatibility.
  geometry.wires.push_back(build_sense_wire(primary_row, primary_col));
  readout_wire_names.push_back(geometry.wires.back().name);

  for (std::size_t row = 0; row < n_cells_y; ++row) {
    for (std::size_t col = 0; col < n_cells_x; ++col) {
      if (row == primary_row && col == primary_col) continue;
      geometry.wires.push_back(build_sense_wire(row, col));
      readout_wire_names.push_back(geometry.wires.back().name);
    }
  }

  for (std::size_t row = 0; row <= n_cells_y; ++row) {
    for (std::size_t col = 0; col <= n_cells_x; ++col) {
      WireInstance wire{
          MakeGridIndexedWireName("field", row, col),
          field_preset_name,
          "field",
          FieldGridCoordinateCm(col, n_cells_x, cell_width_cm),
          FieldGridCoordinateCm(row, n_cells_y, cell_width_cm),
          0.0,
          {},
      };
      wire.metadata["idea_corner_row"] = std::to_string(row);
      wire.metadata["idea_corner_col"] = std::to_string(col);
      wire.metadata["idea_wire_family"] = "field";
      geometry.wires.push_back(wire);
    }
  }

  geometry.metadata["notes"] =
      layer_role_label + " represented as a 2D Garfield transverse square-cell "
      "patch with one sense wire per cell and shared corner cathode wires.";
  geometry.metadata["topology"] = "idea_reference_transverse_layer_patch";
  geometry.metadata["layout_model"] = "idea_square_cell_grid";
  geometry.metadata["idea_reference"] = "1";
  geometry.metadata["idea_model_scope"] = "transverse_2d_layer_patch";
  geometry.metadata["idea_layer_role"] = layer_role_key;
  geometry.metadata["idea_stereo_sign"] = IdeaStereoSignForLayerRole(layer_role_key);
  geometry.metadata["idea_hinging_layers_implemented"] = "0";
  geometry.metadata["idea_guard_layers_geometrically_implemented"] = "0";

  geometry.metadata["cell_grid_nx"] = std::to_string(n_cells_x);
  geometry.metadata["cell_grid_ny"] = std::to_string(n_cells_y);
  geometry.metadata["n_cells_total"] = std::to_string(n_cells_x * n_cells_y);
  geometry.metadata["cell_width_cm_nominal"] = ToCompactDecimalString(cell_width_cm);
  geometry.metadata["cell_width_reference_cm"] = "1.2-1.45";

  geometry.metadata["sense_preset_name"] = sense_preset_name;
  geometry.metadata["field_preset_name"] = field_preset_name;

  geometry.metadata["n_sense_wires"] = std::to_string(n_cells_x * n_cells_y);
  geometry.metadata["n_field_wires"] =
      std::to_string((n_cells_x + 1u) * (n_cells_y + 1u));
  geometry.metadata["n_wires_total"] = std::to_string(geometry.wires.size());

  geometry.metadata["primary_readout_wire_label"] = readout_wire_names.front();
  geometry.metadata["readout_wire_labels"] = JoinCommaSeparated(readout_wire_names);
  geometry.metadata["n_readout_wires"] = std::to_string(readout_wire_names.size());
  geometry.metadata["readout_model"] = "independent_sense_channels";
  geometry.metadata["primary_readout_selection_policy"] = "explicit_builder_argument";

  geometry.metadata["idea_chamber_field_to_sense_ratio_reference"] = "5:1";
  geometry.metadata["implemented_patch_field_to_sense_ratio"] =
      IdeaImplementedPatchRatioString(n_cells_x, n_cells_y);
  geometry.metadata["approximation_note"] =
      "This preset is an IDEA-reference transverse layer patch, not a full "
      "112-layer stereo chamber realization. Alternating stereo sign and "
      "guard-layer logic are encoded in metadata only; the Garfield 2D patch "
      "retains shared-corner cathode wires for local square-cell electrostatics.";

  return geometry;
}




GeometryPreset MakeIdeaGuardedCellGridGeometryPreset(
    const std::string& name,
    const std::string& short_label,
    const std::string& sense_preset_name,
    const std::size_t n_cells_x,
    const std::size_t n_cells_y,
    const double cell_width_cm,
    const std::size_t primary_readout_row,
    const std::size_t primary_readout_col) {
  GeometryPreset geometry = MakeIdeaCellGridGeometryPreset(
      name,
      short_label,
      "guarded_reference",
      "IDEA guarded 2D transverse layer patch",
      sense_preset_name,
      n_cells_x,
      n_cells_y,
      cell_width_cm,
      primary_readout_row,
      primary_readout_col);

  const std::string guard_preset_name = "50um_al_ag_idea_guard";

  const double xmin = FieldGridCoordinateCm(0u, n_cells_x, cell_width_cm);
  const double xmax = FieldGridCoordinateCm(n_cells_x, n_cells_x, cell_width_cm);
  const double ymin = FieldGridCoordinateCm(0u, n_cells_y, cell_width_cm);
  const double ymax = FieldGridCoordinateCm(n_cells_y, n_cells_y, cell_width_cm);

  const double x_guard_min = xmin - 0.5 * cell_width_cm;
  const double x_guard_max = xmax + 0.5 * cell_width_cm;
  const double y_guard_min = ymin - 0.5 * cell_width_cm;
  const double y_guard_max = ymax + 0.5 * cell_width_cm;

  std::size_t n_guard_boundary_wires = 0u;

  auto add_guard_field_wire = [&](const std::string& wire_name,
                                  const double x_cm,
                                  const double y_cm,
                                  const std::string& side,
                                  const std::size_t index) {
    WireInstance wire{
        wire_name,
        guard_preset_name,
        "field",
        x_cm,
        y_cm,
        0.0,
        {},
    };

    wire.readout_label = wire.name;
    wire.metadata["idea_wire_family"] = "guard_boundary";
    wire.metadata["idea_boundary_role"] = "guard";
    wire.metadata["idea_boundary_side"] = side;
    wire.metadata["idea_boundary_index"] = std::to_string(index);
    wire.metadata["idea_guard_model"] =
        "2d_active_boundary_guard_field_wire_at_field_voltage";
    wire.metadata["idea_context_only"] = "0";

    geometry.wires.push_back(wire);
    ++n_guard_boundary_wires;
  };

  // Bottom/top guard rows. Use the existing field-grid x coordinates so the
  // guard row follows the same periodicity as the corner field-wire lattice.
  for (std::size_t col = 0; col <= n_cells_x; ++col) {
    const double x = FieldGridCoordinateCm(col, n_cells_x, cell_width_cm);

    add_guard_field_wire(
        MakeGridIndexedWireName("guard_bottom", 0u, col),
        x,
        y_guard_min,
        "bottom",
        col);

    add_guard_field_wire(
        MakeGridIndexedWireName("guard_top", 0u, col),
        x,
        y_guard_max,
        "top",
        col);
  }

  // Left/right guard columns. Skip endpoints already covered by top/bottom rows.
  for (std::size_t row = 1; row < n_cells_y; ++row) {
    const double y = FieldGridCoordinateCm(row, n_cells_y, cell_width_cm);

    add_guard_field_wire(
        MakeGridIndexedWireName("guard_left", row, 0u),
        x_guard_min,
        y,
        "left",
        row);

    add_guard_field_wire(
        MakeGridIndexedWireName("guard_right", row, 0u),
        x_guard_max,
        y,
        "right",
        row);
  }

  double max_r_cm = 0.0;
  for (const auto& wire : geometry.wires) {
    const double r_cm = std::sqrt(wire.x_cm * wire.x_cm + wire.y_cm * wire.y_cm);
    if (r_cm > max_r_cm) max_r_cm = r_cm;
  }

  geometry.outer_radius_cm = std::max(5.0, max_r_cm + 0.75 * cell_width_cm);
  geometry.sensor_radius_cm = geometry.outer_radius_cm;

  geometry.metadata["notes"] =
      "IDEA guarded 2D transverse layer patch. This is the recommended "
      "finite-boundary IDEA-like 2D analytic-field preset: one active local "
      "layer plus an active guard/boundary field-wire ring. It does not include "
      "projected neighboring stereo layers in the 2D electrostatic field.";
  geometry.metadata["topology"] = "idea_guarded_reference_transverse_layer_patch";
  geometry.metadata["layout_model"] = "idea_square_cell_grid_with_guard_boundary";
  geometry.metadata["idea_model_scope"] = "transverse_2d_layer_patch_with_guard_boundary";
  geometry.metadata["idea_true_3d_stereo_electrostatics"] = "0";
  geometry.metadata["idea_layer_role"] = "guarded_reference";
  geometry.metadata["idea_stereo_sign"] = "metadata_only";
  geometry.metadata["idea_guard_layers_geometrically_implemented"] = "2d_boundary_ring_only";
  geometry.metadata["guard_preset_name"] = guard_preset_name;
  geometry.metadata["n_guard_boundary_wires"] = std::to_string(n_guard_boundary_wires);
  geometry.metadata["n_wires_total"] = std::to_string(geometry.wires.size());
  geometry.metadata["readout_model"] = "independent_sense_channels";
  geometry.metadata["approximation_note"] =
      "This preset improves the finite 2D local IDEA-like patch boundary without "
      "collapsing real stereo layers into the analytic 2D electrostatic field. "
      "Stereo should be applied later as metadata/coordinate transformation in "
      "digitization/reconstruction, not as projected neighboring active wires.";

  return geometry;
}





GeometryPreset MakeIdeaStereoOverlayCellGridGeometryPreset(
    const std::string& name,
    const std::string& short_label,
    const std::string& sense_preset_name,
    const std::size_t n_cells_x,
    const std::size_t n_cells_y,
    const double cell_width_cm,
    const std::size_t primary_readout_row,
    const std::size_t primary_readout_col,
    const double stereo_angle_mrad,
    const double z_reference_cm) {
  if (n_cells_x == 0u || n_cells_y == 0u) {
    throw std::runtime_error(
        "IDEA stereo-overlay geometry requires n_cells_x >= 1 and n_cells_y >= 1.");
  }
  if (cell_width_cm <= 0.0) {
    throw std::runtime_error("IDEA stereo-overlay geometry requires cell_width_cm > 0.");
  }
  if (!HasWirePreset(sense_preset_name)) {
    throw std::runtime_error(
        "Unknown IDEA stereo-overlay sense preset '" + sense_preset_name + "'.");
  }
  if (stereo_angle_mrad < 0.0) {
    throw std::runtime_error("IDEA stereo-overlay geometry requires stereo_angle_mrad >= 0.");
  }

  const std::string field_preset_name = IdeaFieldPresetForLayerRole("stereo_overlay");
  const double shift_cm = IdeaStereoProjectionShiftCm(stereo_angle_mrad, z_reference_cm);

  GeometryPreset geometry;
  geometry.name = name;
  geometry.short_label = short_label;
  geometry.outer_radius_cm = 5.0;
  geometry.half_length_cm = 5.0;
  geometry.sensor_radius_cm = 5.0;
  geometry.enable_explicit_drift_tube = true;
  geometry.enable_weighting_field = true;

  const std::size_t primary_row = std::min(primary_readout_row, n_cells_y - 1u);
  const std::size_t primary_col = std::min(primary_readout_col, n_cells_x - 1u);

  std::vector<std::string> readout_wire_names;

  // Target/reference layer: read out this layer only. Keep its primary wire first.
  AppendIdeaProjectedCellGridLayer(
      &geometry,
      &readout_wire_names,
      "L0",
      "stereo_reference",
      "0",
      sense_preset_name,
      field_preset_name,
      n_cells_x,
      n_cells_y,
      cell_width_cm,
      0.0,
      0.0,
      primary_row,
      primary_col,
      true,
      true);

  // Projected neighboring stereo layers. These wires are physical/electrostatic
  // perturbing wires in the 2D projected proxy, but are intentionally not in the
  // readout-wire list for the first robust target-layer response study.
  AppendIdeaProjectedCellGridLayer(
      &geometry,
      nullptr,
      "Lp",
      "stereo_plus",
      "+",
      sense_preset_name,
      field_preset_name,
      n_cells_x,
      n_cells_y,
      cell_width_cm,
      +shift_cm,
      0.0,
      primary_row,
      primary_col,
      false,
      false);

  AppendIdeaProjectedCellGridLayer(
      &geometry,
      nullptr,
      "Lm",
      "stereo_minus",
      "-",
      sense_preset_name,
      field_preset_name,
      n_cells_x,
      n_cells_y,
      cell_width_cm,
      -shift_cm,
      0.0,
      primary_row,
      primary_col,
      false,
      false);

  geometry.outer_radius_cm =
      ComputeIdeaProjectedPatchOuterRadiusCm(geometry, 0.75 * cell_width_cm);
  geometry.sensor_radius_cm = geometry.outer_radius_cm;

  const std::size_t n_sense_per_layer = n_cells_x * n_cells_y;
  const std::size_t n_field_per_layer = (n_cells_x + 1u) * (n_cells_y + 1u);
  const std::size_t n_layers = 3u;

  geometry.metadata["notes"] =
    "IDEA collapsed projected stereo-overlay NxN local patch. This is a dense "
    "2D Garfield transverse stress-test proxy that overlays reference, "
    "stereo-plus, and stereo-minus cell projections at the same nominal layer "
    "position, separated only by their projected stereo x offsets. It is not "
    "the recommended realistic IDEA layer-stack proxy.";
  geometry.metadata["topology"] = "idea_collapsed_projected_stereo_overlay_patch";
  geometry.metadata["layout_model"] = "idea_square_cell_grid_collapsed_projected_stereo_overlay";
  geometry.metadata["idea_reference"] = "1";
  geometry.metadata["idea_model_scope"] = "collapsed_projected_stereo_overlay_2d_stress_test_proxy";
  geometry.metadata["idea_true_3d_stereo_electrostatics"] = "0";
  geometry.metadata["idea_layer_role"] = "stereo_overlay";
  geometry.metadata["idea_stereo_sign"] = "0,+,- collapsed_projected";
  geometry.metadata["idea_overlay_layers"] = "L0,Lp,Lm";
  geometry.metadata["idea_overlay_layer_roles"] =
      "L0:stereo_reference,Lp:stereo_plus,Lm:stereo_minus";
  geometry.metadata["idea_overlay_interpretation"] =
      "stress_test_not_realistic_layer_stack";
  geometry.metadata["recommended_realistic_preset_family"] =
      "idea_stereo_layerstack_cells_<Nx>x<Ny>";
  geometry.metadata["idea_projection_axis"] = "x";
  geometry.metadata["idea_projection_model"] =
      "x_offset_cm = z_reference_cm * tan(stereo_angle_mrad * 1e-3)";
  geometry.metadata["stereo_angle_mrad"] = ToCompactDecimalString(stereo_angle_mrad);
  geometry.metadata["stereo_projection_z_reference_cm"] =
      ToCompactDecimalString(z_reference_cm);
  geometry.metadata["stereo_projection_shift_cm"] = ToCompactDecimalString(shift_cm);

  geometry.metadata["cell_grid_nx"] = std::to_string(n_cells_x);
  geometry.metadata["cell_grid_ny"] = std::to_string(n_cells_y);
  geometry.metadata["n_cells_total_per_layer"] = std::to_string(n_cells_x * n_cells_y);
  geometry.metadata["n_overlay_layers"] = std::to_string(n_layers);
  geometry.metadata["cell_width_cm_nominal"] = ToCompactDecimalString(cell_width_cm);
  geometry.metadata["cell_width_reference_cm"] = "1.2-1.45";

  geometry.metadata["sense_preset_name"] = sense_preset_name;
  geometry.metadata["field_preset_name"] = field_preset_name;

  geometry.metadata["n_sense_wires_per_layer"] = std::to_string(n_sense_per_layer);
  geometry.metadata["n_field_wires_per_layer"] = std::to_string(n_field_per_layer);
  geometry.metadata["n_sense_wires"] = std::to_string(n_layers * n_sense_per_layer);
  geometry.metadata["n_field_wires"] = std::to_string(n_layers * n_field_per_layer);
  geometry.metadata["n_wires_total"] = std::to_string(geometry.wires.size());

  geometry.metadata["primary_readout_wire_label"] = readout_wire_names.front();
  geometry.metadata["readout_wire_labels"] = JoinCommaSeparated(readout_wire_names);
  geometry.metadata["n_readout_wires"] = std::to_string(readout_wire_names.size());
  geometry.metadata["readout_model"] = "central_reference_layer_only";
  geometry.metadata["readout_layer"] = "L0";
  geometry.metadata["nonreadout_overlay_layers"] = "Lp,Lm";
  geometry.metadata["primary_readout_selection_policy"] = "explicit_builder_argument";

  geometry.metadata["idea_chamber_field_to_sense_ratio_reference"] = "5:1";
  geometry.metadata["implemented_patch_field_to_sense_ratio_per_layer"] =
      IdeaImplementedPatchRatioString(n_cells_x, n_cells_y);
  geometry.metadata["implemented_patch_overlay_warning"] =
      "Field/sense ratio is not directly comparable to the full chamber because "
      "three projected layers are overlaid in one 2D analytic-field patch.";

  geometry.metadata["approximation_note"] =
      "This collapsed overlay preset intentionally places reference, stereo-plus, "
      "and stereo-minus projections into one 2D analytic-field patch. It is useful "
      "as a maximum projected-neighbor perturbation stress test. For a more "
      "IDEA-like local projected layer arrangement, use "
      "idea_stereo_layerstack_cells_<Nx>x<Ny>.";

  return geometry;
}



GeometryPreset MakeIdeaStereoLayerStackCellGridGeometryPreset(
    const std::string& name,
    const std::string& short_label,
    const std::string& sense_preset_name,
    const std::size_t n_cells_x,
    const std::size_t n_cells_y,
    const double cell_width_cm,
    const std::size_t primary_readout_row,
    const std::size_t primary_readout_col,
    const double stereo_angle_mrad,
    const double z_reference_cm,
    const double layer_pitch_cm,
    const bool include_guard_layer) {
  if (n_cells_x == 0u || n_cells_y == 0u) {
    throw std::runtime_error(
        "IDEA stereo-layerstack geometry requires n_cells_x >= 1 and n_cells_y >= 1.");
  }
  if (cell_width_cm <= 0.0) {
    throw std::runtime_error("IDEA stereo-layerstack geometry requires cell_width_cm > 0.");
  }
  if (layer_pitch_cm <= 0.0) {
    throw std::runtime_error("IDEA stereo-layerstack geometry requires layer_pitch_cm > 0.");
  }
  if (!HasWirePreset(sense_preset_name)) {
    throw std::runtime_error(
        "Unknown IDEA stereo-layerstack sense preset '" + sense_preset_name + "'.");
  }
  if (stereo_angle_mrad < 0.0) {
    throw std::runtime_error("IDEA stereo-layerstack geometry requires stereo_angle_mrad >= 0.");
  }

  const std::string field_preset_name = IdeaFieldPresetForLayerRole("stereo_layerstack");
  const std::string guard_preset_name = IdeaFieldPresetForLayerRole("guard_reference");
  const double shift_cm = IdeaStereoProjectionShiftCm(stereo_angle_mrad, z_reference_cm);

  GeometryPreset geometry;
  geometry.name = name;
  geometry.short_label = short_label;
  geometry.outer_radius_cm = 5.0;
  geometry.half_length_cm = 5.0;
  geometry.sensor_radius_cm = 5.0;
  geometry.enable_explicit_drift_tube = true;
  geometry.enable_weighting_field = true;

  const std::size_t primary_row = std::min(primary_readout_row, n_cells_y - 1u);
  const std::size_t primary_col = std::min(primary_readout_col, n_cells_x - 1u);

  std::vector<std::string> readout_wire_names;

  // More IDEA-like local projected stack:
  //
  //   Lp_top : stereo +, radially above target layer
  //   Lm_mid : stereo -, central target/readout layer
  //   Lp_bot : stereo +, radially below target layer
  //
  // The central layer is chosen as the readout layer so response studies still
  // have a well-defined target layer. The neighboring layers perturb the field
  // and can collect/compete, but are not in readout_wire_labels.
  AppendIdeaProjectedCellGridLayer(
      &geometry,
      nullptr,
      "LpT",
      "stereo_plus",
      "+",
      sense_preset_name,
      field_preset_name,
      n_cells_x,
      n_cells_y,
      cell_width_cm,
      +shift_cm,
      +layer_pitch_cm,
      primary_row,
      primary_col,
      false,
      false);

  AppendIdeaProjectedCellGridLayer(
      &geometry,
      &readout_wire_names,
      "LmC",
      "stereo_minus",
      "-",
      sense_preset_name,
      field_preset_name,
      n_cells_x,
      n_cells_y,
      cell_width_cm,
      -shift_cm,
      0.0,
      primary_row,
      primary_col,
      true,
      true);

  AppendIdeaProjectedCellGridLayer(
      &geometry,
      nullptr,
      "LpB",
      "stereo_plus",
      "+",
      sense_preset_name,
      field_preset_name,
      n_cells_x,
      n_cells_y,
      cell_width_cm,
      +shift_cm,
      -layer_pitch_cm,
      primary_row,
      primary_col,
      false,
      false);

  if (include_guard_layer) {
    // Guard/reference row/layer below the local stack. This is intentionally a
    // simplified projected guard layer, not a full IDEA guard implementation.
    AppendIdeaProjectedCellGridLayer(
        &geometry,
        nullptr,
        "G0",
        "guard_reference",
        "0",
        sense_preset_name,
        guard_preset_name,
        n_cells_x,
        n_cells_y,
        cell_width_cm,
        0.0,
        -2.0 * layer_pitch_cm,
        primary_row,
        primary_col,
        false,
        false);

    // Convert the guard-layer "sense" wires into guard-role wires so they do
    // not look like active sense channels in downstream counting/visualization.
    for (auto& wire : geometry.wires) {
      const auto it = wire.metadata.find("idea_overlay_layer");
      if (it != wire.metadata.end() && it->second == "G0" &&
          wire.role == "sense") {
        wire.role = "guard";
        wire.preset_name = guard_preset_name;
        wire.metadata["idea_wire_family"] = "guard";
      }
    }
  }

  geometry.outer_radius_cm =
      ComputeIdeaProjectedPatchOuterRadiusCm(geometry, 0.75 * cell_width_cm);
  geometry.sensor_radius_cm = geometry.outer_radius_cm;

  const std::size_t n_sense_per_layer = n_cells_x * n_cells_y;
  const std::size_t n_field_per_layer = (n_cells_x + 1u) * (n_cells_y + 1u);
  const std::size_t n_active_stereo_layers = 3u;
  const std::size_t n_total_projected_layers =
      include_guard_layer ? 4u : n_active_stereo_layers;

  geometry.metadata["notes"] =
      "IDEA projected stereo layer-stack NxN local patch. This is a 2D Garfield "
      "transverse proxy with alternating stereo-sign projected layers and radial "
      "layer offsets, intended to better resemble the local IDEA stereo-layer "
      "layout than the collapsed overlay stress-test preset.";
  geometry.metadata["topology"] = "idea_projected_stereo_layerstack_patch";
  geometry.metadata["layout_model"] = "idea_square_cell_grid_projected_stereo_layerstack";
  geometry.metadata["idea_reference"] = "1";
  geometry.metadata["idea_model_scope"] = "projected_stereo_layerstack_2d_proxy";
  geometry.metadata["idea_true_3d_stereo_electrostatics"] = "0";
  geometry.metadata["idea_layer_role"] = "stereo_layerstack";
  geometry.metadata["idea_stereo_sign"] = "+,-,+ projected";
  geometry.metadata["idea_overlay_layers"] = include_guard_layer ? "LpT,LmC,LpB,G0" : "LpT,LmC,LpB";
  geometry.metadata["idea_overlay_layer_roles"] =
      include_guard_layer
          ? "LpT:stereo_plus,LmC:stereo_minus,LpB:stereo_plus,G0:guard_reference"
          : "LpT:stereo_plus,LmC:stereo_minus,LpB:stereo_plus";
  geometry.metadata["idea_projection_axis"] = "x";
  geometry.metadata["idea_radial_layer_axis"] = "y";
  geometry.metadata["idea_projection_model"] =
      "x_offset_cm = stereo_sign * z_reference_cm * tan(stereo_angle_mrad * 1e-3); "
      "y_offset_cm = projected radial layer offset";
  geometry.metadata["stereo_angle_mrad"] = ToCompactDecimalString(stereo_angle_mrad);
  geometry.metadata["stereo_projection_z_reference_cm"] =
      ToCompactDecimalString(z_reference_cm);
  geometry.metadata["stereo_projection_shift_cm"] = ToCompactDecimalString(shift_cm);
  geometry.metadata["projected_layer_pitch_cm"] = ToCompactDecimalString(layer_pitch_cm);
  geometry.metadata["guard_layer_projected"] = include_guard_layer ? "1" : "0";

  geometry.metadata["cell_grid_nx"] = std::to_string(n_cells_x);
  geometry.metadata["cell_grid_ny"] = std::to_string(n_cells_y);
  geometry.metadata["n_cells_total_per_layer"] = std::to_string(n_cells_x * n_cells_y);
  geometry.metadata["n_overlay_layers"] = std::to_string(n_total_projected_layers);
  geometry.metadata["n_active_stereo_layers"] = std::to_string(n_active_stereo_layers);
  geometry.metadata["cell_width_cm_nominal"] = ToCompactDecimalString(cell_width_cm);
  geometry.metadata["cell_width_reference_cm"] = "1.2-1.45";

  geometry.metadata["sense_preset_name"] = sense_preset_name;
  geometry.metadata["field_preset_name"] = field_preset_name;
  geometry.metadata["guard_preset_name"] = guard_preset_name;

  geometry.metadata["n_sense_wires_per_active_layer"] =
      std::to_string(n_sense_per_layer);
  geometry.metadata["n_field_wires_per_layer"] = std::to_string(n_field_per_layer);
  geometry.metadata["n_sense_wires"] =
      std::to_string(n_active_stereo_layers * n_sense_per_layer);
  geometry.metadata["n_field_wires"] =
      std::to_string(n_total_projected_layers * n_field_per_layer);
  geometry.metadata["n_guard_wires"] =
      include_guard_layer ? std::to_string(n_sense_per_layer) : "0";
  geometry.metadata["n_wires_total"] = std::to_string(geometry.wires.size());

  geometry.metadata["primary_readout_wire_label"] = readout_wire_names.front();
  geometry.metadata["readout_wire_labels"] = JoinCommaSeparated(readout_wire_names);
  geometry.metadata["n_readout_wires"] = std::to_string(readout_wire_names.size());
  geometry.metadata["readout_model"] = "central_projected_layer_only";
  geometry.metadata["readout_layer"] = "LmC";
  geometry.metadata["nonreadout_overlay_layers"] =
      include_guard_layer ? "LpT,LpB,G0" : "LpT,LpB";
  geometry.metadata["primary_readout_selection_policy"] = "explicit_builder_argument";

  geometry.metadata["idea_chamber_field_to_sense_ratio_reference"] = "5:1";
  geometry.metadata["implemented_patch_field_to_sense_ratio_per_active_layer"] =
      IdeaImplementedPatchRatioString(n_cells_x, n_cells_y);
  geometry.metadata["implemented_patch_layerstack_warning"] =
      "This is a projected local 2D layer-stack proxy. It should be compared "
      "against the simpler idea_cells_NxN baseline and the collapsed "
      "idea_stereo_overlay_cells_NxN stress-test preset, not interpreted as a "
      "full 3D IDEA stereo electrostatic model.";

  geometry.metadata["approximation_note"] =
      "This preset uses fixed transverse projected wire positions in a 2D "
      "Garfield analytic-wire model. It approximates local alternating stereo "
      "layer projections and radial offsets, but does not model true tilted-wire "
      "3D electrostatics.";

  return geometry;
}


bool TryParsePositiveSizeT(const std::string& text, std::size_t* value) {
  if (value == nullptr) return false;
  if (text.empty()) return false;
  for (const char ch : text) {
    if (ch < '0' || ch > '9') return false;
  }

  try {
    const unsigned long parsed = std::stoul(text);
    if (parsed == 0ul) return false;
    *value = static_cast<std::size_t>(parsed);
    return true;
  } catch (...) {
    return false;
  }
}

bool TryParseGridDimensionsToken(const std::string& token,
                                 std::size_t* n_cells_x,
                                 std::size_t* n_cells_y) {
  if (n_cells_x == nullptr || n_cells_y == nullptr) return false;
  const std::size_t xpos = token.find('x');
  if (xpos == std::string::npos) return false;

  const std::string sx = token.substr(0, xpos);
  const std::string sy = token.substr(xpos + 1);
  std::size_t nx = 0;
  std::size_t ny = 0;
  if (!TryParsePositiveSizeT(sx, &nx)) return false;
  if (!TryParsePositiveSizeT(sy, &ny)) return false;

  *n_cells_x = nx;
  *n_cells_y = ny;
  return true;
}


struct IdeaDynamicPrefixParseResult {
  std::string layer_role_key;
  std::string layer_role_label;
  std::string remainder;
};

bool TryParseIdeaDynamicPrefix(const std::string& name,
                               IdeaDynamicPrefixParseResult* out) {
  if (out == nullptr) return false;

const std::vector<std::pair<std::string, std::string>> prefixes = {
    {"idea_guarded_cells_", "guarded_reference"},
    {"idea_stereo_plus_cells_", "stereo_plus"},
    {"idea_stereo_minus_cells_", "stereo_minus"},
    {"idea_cells_", "stereo_reference"},
};

  for (const auto& entry : prefixes) {
    const std::string& prefix = entry.first;
    if (name.compare(0, prefix.size(), prefix) != 0) continue;

    out->layer_role_key = entry.second;
    out->layer_role_label = IdeaLayerRoleLabel(entry.second);
    out->remainder = name.substr(prefix.size());
    return true;
  }

  return false;
}



bool TryBuildDynamicIdeaCellGridPreset(const std::string& name,
                                       GeometryPreset* geometry_out) {
  if (geometry_out == nullptr) return false;

  constexpr double kIdeaNominalCellWidthCm = 1.30;

  IdeaDynamicPrefixParseResult parsed_prefix;
  if (!TryParseIdeaDynamicPrefix(name, &parsed_prefix)) return false;

  const std::string& remainder = parsed_prefix.remainder;
  if (remainder.empty()) return false;

  const std::size_t first_underscore = remainder.find('_');
  const std::string grid_token =
      (first_underscore == std::string::npos)
          ? remainder
          : remainder.substr(0, first_underscore);

  std::size_t n_cells_x = 0;
  std::size_t n_cells_y = 0;
  if (!TryParseGridDimensionsToken(grid_token, &n_cells_x, &n_cells_y)) {
    return false;
  }

  std::string sense_preset_name = IdeaDefaultSensePresetName();
  if (first_underscore != std::string::npos) {
    const std::string suffix = remainder.substr(first_underscore + 1);
    const std::string tail = "_sense";
    if (suffix.size() <= tail.size()) return false;
    if (suffix.compare(suffix.size() - tail.size(), tail.size(), tail) != 0) {
      return false;
    }
    sense_preset_name = suffix.substr(0, suffix.size() - tail.size());
  }

  if (!HasWirePreset(sense_preset_name)) return false;
  const WirePreset& sense_preset = GetWirePreset(sense_preset_name);

  const std::size_t primary_row = (n_cells_y - 1u) / 2u;
  const std::size_t primary_col = (n_cells_x - 1u) / 2u;

  const std::string explicit_name = name;
  const std::string explicit_short_label =
      parsed_prefix.layer_role_label + " " + grid_token +
      " (" + sense_preset.short_label + " sense)";
  
  GeometryPreset geometry;

  if (parsed_prefix.layer_role_key == "guarded_reference") {
    geometry = MakeIdeaGuardedCellGridGeometryPreset(
        explicit_name,
        explicit_short_label,
        sense_preset_name,
        n_cells_x,
        n_cells_y,
        kIdeaNominalCellWidthCm,
        primary_row,
        primary_col);
  } else {
    geometry = MakeIdeaCellGridGeometryPreset(
        explicit_name,
        explicit_short_label,
        parsed_prefix.layer_role_key,
        parsed_prefix.layer_role_label,
        sense_preset_name,
        n_cells_x,
        n_cells_y,
        kIdeaNominalCellWidthCm,
        primary_row,
        primary_col);
  }
  
  geometry.metadata["dynamic_geometry_pattern"] =
    "idea_cells_<Nx>x<Ny>[_<sense_preset_name>_sense], "
    "idea_guarded_cells_<Nx>x<Ny>[_<sense_preset_name>_sense], "
    "idea_stereo_plus_cells_<Nx>x<Ny>[_<sense_preset_name>_sense], "
    "idea_stereo_minus_cells_<Nx>x<Ny>[_<sense_preset_name>_sense]";
  geometry.metadata["archived_dynamic_geometry_patterns"] =
    "idea_stereo_overlay_cells_<Nx>x<Ny>, "
    "idea_stereo_layerstack_cells_<Nx>x<Ny>";
  geometry.metadata["archived_geometry_reason"] =
    "Projected stereo overlay/layer-stack active electrostatic presets were "
    "retired from the public dynamic interface because they collapse physically "
    "separate stereo layers into one 2D analytic-field problem.";
  geometry.metadata["even_grid_primary_readout_note"] =
      "For even Nx or Ny, the primary readout wire is chosen by floor-center indexing.";
  
  *geometry_out = geometry;
  return true;
}

std::map<std::string, GeometryPreset>& DynamicGeometryPresetCache() {
  static std::map<std::string, GeometryPreset> cache;
  return cache;
}

void AddIdeaCompatibilityAliases(std::map<std::string, GeometryPreset>& presets) {
  constexpr double kIdeaNominalCellWidthCm = 1.30;

  const std::vector<std::pair<std::string, std::string>> sense_variants =
      GarfieldSenseWireStudyVariants();

  for (const auto& variant : sense_variants) {
    const std::string& sense_preset_name = variant.first;
    const std::string& sense_short_label = variant.second;

    const std::string explicit_name =
        "idea_single_cell_" + sense_preset_name + "_sense";
    const std::string explicit_short_label =
        "IDEA-like single square-cell reference patch (" +
        sense_short_label + " sense)";

    GeometryPreset geometry = MakeIdeaCellGridGeometryPreset(
        explicit_name,
        explicit_short_label,
        "stereo_reference",
        "IDEA stereo-reference layer patch",
        sense_preset_name,
        1u,
        1u,
        kIdeaNominalCellWidthCm,
        0u,
        0u);

    geometry.metadata["alias_of_dynamic"] =
        "idea_cells_1x1_" + sense_preset_name + "_sense";
    geometry.metadata["approximation_note"] =
        "Backward-compatible 1x1 alias built on the IDEA-reference transverse "
        "layer-patch builder.";

    presets.emplace(geometry.name, geometry);

    if (sense_preset_name == IdeaDefaultSensePresetName()) {
      GeometryPreset alias_geometry = geometry;
      alias_geometry.name = "idea_single_cell";
      alias_geometry.short_label = "IDEA-like single square-cell reference patch";
      alias_geometry.metadata["alias_of"] = explicit_name;
      presets.emplace(alias_geometry.name, alias_geometry);
    }
  }
}





GeometryPreset MakeSymmetricLinearWireGeometryPreset(
    const std::string& name,
    const std::string& short_label,
    const std::string& topology_key,
    const std::string& topology_label,
    const std::string& sense_preset_name,
    const std::size_t n_field_pairs,
    const double gap_cm) {
  GeometryPreset geometry;
  geometry.name = name;
  geometry.short_label = short_label;
  geometry.outer_radius_cm = 5.0;
  geometry.half_length_cm = 5.0;
  geometry.sensor_radius_cm = 5.0;
  geometry.enable_explicit_drift_tube = true;
  geometry.enable_weighting_field = true;

  for (int i = static_cast<int>(n_field_pairs); i >= 1; --i) {
    geometry.wires.push_back(
        WireInstance{
            "field_left_" + std::to_string(i),
            "80um_stainless_steel",
            "field",
            -gap_cm * static_cast<double>(i),
            0.0,
            0.0,
            {},
        });
  }

  geometry.wires.push_back(
      WireInstance{
          "sense",
          sense_preset_name,
          "sense",
          0.0,
          0.0,
          0.0,
          {},
      });

  for (std::size_t i = 1; i <= n_field_pairs; ++i) {
    geometry.wires.push_back(
        WireInstance{
            "field_right_" + std::to_string(i),
            "80um_stainless_steel",
            "field",
            +gap_cm * static_cast<double>(i),
            0.0,
            0.0,
            {},
        });
  }

  const std::size_t n_total_wires = 2 * n_field_pairs + 1;
  geometry.metadata["notes"] =
      topology_label + " symmetric linear geometry with " +
      std::to_string(n_total_wires) + " total wires, " +
      std::to_string(n_field_pairs) + " field-wire pair(s), " +
      sense_preset_name + " as the central sense wire, and stainless steel field wires.";
  geometry.metadata["topology"] = topology_key;
  geometry.metadata["nominal_gap_cm"] = ToCompactDecimalString(gap_cm);
  geometry.metadata["field_pair_count"] = std::to_string(n_field_pairs);
  geometry.metadata["n_wires_total"] = std::to_string(n_total_wires);
  geometry.metadata["sense_preset_name"] = sense_preset_name;
  geometry.metadata["field_preset_name"] = "80um_stainless_steel";
  geometry.metadata["layout_model"] = "symmetric_linear";
  geometry.metadata["symmetric_about_center"] = "1";

  return geometry;
}

GeometryPreset MakeFiveWireSquareGeometryPreset(
    const std::string& name,
    const std::string& short_label,
    const std::string& topology_key,
    const std::string& topology_label,
    const std::string& sense_preset_name,
    const double gap_cm) {
  GeometryPreset geometry;
  geometry.name = name;
  geometry.short_label = short_label;
  geometry.outer_radius_cm = 5.0;
  geometry.half_length_cm = 5.0;
  geometry.sensor_radius_cm = 5.0;
  geometry.enable_explicit_drift_tube = true;
  geometry.enable_weighting_field = true;

  geometry.wires = {
      WireInstance{"field_left_bottom",  "80um_stainless_steel", "field", -gap_cm, -gap_cm, 0.0, {}},
      WireInstance{"field_left_top",     "80um_stainless_steel", "field", -gap_cm, +gap_cm, 0.0, {}},
      WireInstance{"sense",              sense_preset_name,          "sense",  0.0,     0.0,     0.0, {}},
      WireInstance{"field_right_bottom", "80um_stainless_steel", "field", +gap_cm, -gap_cm, 0.0, {}},
      WireInstance{"field_right_top",    "80um_stainless_steel", "field", +gap_cm, +gap_cm, 0.0, {}},
  };

  geometry.metadata["notes"] =
      topology_label + " square layout with 4 field wires around a central sense wire.";
  geometry.metadata["topology"] = topology_key;
  geometry.metadata["nominal_gap_cm"] = ToCompactDecimalString(gap_cm);
  geometry.metadata["n_wires_total"] = "5";
  geometry.metadata["n_field_wires"] = "4";
  geometry.metadata["sense_preset_name"] = sense_preset_name;
  geometry.metadata["field_preset_name"] = "80um_stainless_steel";
  geometry.metadata["layout_model"] = "square_corners";
  geometry.metadata["symmetric_about_center"] = "1";

  return geometry;
}

GeometryPreset MakeSevenWireColumnGeometryPreset(
    const std::string& name,
    const std::string& short_label,
    const std::string& topology_key,
    const std::string& topology_label,
    const std::string& sense_preset_name,
    const double gap_cm) {
  GeometryPreset geometry;
  geometry.name = name;
  geometry.short_label = short_label;
  geometry.outer_radius_cm = 5.0;
  geometry.half_length_cm = 5.0;
  geometry.sensor_radius_cm = 5.0;
  geometry.enable_explicit_drift_tube = true;
  geometry.enable_weighting_field = true;

  geometry.wires = {
      WireInstance{"field_left_bottom",  "80um_stainless_steel", "field", -gap_cm, -gap_cm, 0.0, {}},
      WireInstance{"field_left_middle",  "80um_stainless_steel", "field", -gap_cm,  0.0,    0.0, {}},
      WireInstance{"field_left_top",     "80um_stainless_steel", "field", -gap_cm, +gap_cm, 0.0, {}},
      WireInstance{"sense",              sense_preset_name,          "sense",  0.0,     0.0,     0.0, {}},
      WireInstance{"field_right_bottom", "80um_stainless_steel", "field", +gap_cm, -gap_cm, 0.0, {}},
      WireInstance{"field_right_middle", "80um_stainless_steel", "field", +gap_cm,  0.0,    0.0, {}},
      WireInstance{"field_right_top",    "80um_stainless_steel", "field", +gap_cm, +gap_cm, 0.0, {}},
  };

  geometry.metadata["notes"] =
      topology_label + " two-column layout with 3 field wires on each side of a central sense wire.";
  geometry.metadata["topology"] = topology_key;
  geometry.metadata["nominal_gap_cm"] = ToCompactDecimalString(gap_cm);
  geometry.metadata["n_wires_total"] = "7";
  geometry.metadata["n_field_wires"] = "6";
  geometry.metadata["sense_preset_name"] = sense_preset_name;
  geometry.metadata["field_preset_name"] = "80um_stainless_steel";
  geometry.metadata["layout_model"] = "two_columns_three_each";
  geometry.metadata["symmetric_about_center"] = "1";

  return geometry;
}

GeometryPreset MakeNineWireGridGeometryPreset(
    const std::string& name,
    const std::string& short_label,
    const std::string& topology_key,
    const std::string& topology_label,
    const std::string& sense_preset_name,
    const double gap_cm) {
  GeometryPreset geometry;
  geometry.name = name;
  geometry.short_label = short_label;
  geometry.outer_radius_cm = 5.0;
  geometry.half_length_cm = 5.0;
  geometry.sensor_radius_cm = 5.0;
  geometry.enable_explicit_drift_tube = true;
  geometry.enable_weighting_field = true;

  for (const double x : {-gap_cm, 0.0, +gap_cm}) {
    for (const double y : {-gap_cm, 0.0, +gap_cm}) {
      if (std::abs(x) < 1.0e-12 && std::abs(y) < 1.0e-12) {
        geometry.wires.push_back(
            WireInstance{"sense", sense_preset_name, "sense", 0.0, 0.0, 0.0, {}});
      } else {
        std::ostringstream name_builder;
        name_builder << "field_x" << (x < 0.0 ? "m" : (x > 0.0 ? "p" : "0"))
                     << (std::abs(x) > 0.0 ? ToCompactDecimalString(std::abs(x)) : "")
                     << "_y" << (y < 0.0 ? "m" : (y > 0.0 ? "p" : "0"))
                     << (std::abs(y) > 0.0 ? ToCompactDecimalString(std::abs(y)) : "");
        geometry.wires.push_back(
            WireInstance{name_builder.str(),
                         "80um_stainless_steel",
                         "field",
                         x,
                         y,
                         0.0,
                         {}});
      }
    }
  }

  geometry.metadata["notes"] =
      topology_label + " full 3x3 grid with the sense wire at the center.";
  geometry.metadata["topology"] = topology_key;
  geometry.metadata["nominal_gap_cm"] = ToCompactDecimalString(gap_cm);
  geometry.metadata["n_wires_total"] = "9";
  geometry.metadata["n_field_wires"] = "8";
  geometry.metadata["sense_preset_name"] = sense_preset_name;
  geometry.metadata["field_preset_name"] = "80um_stainless_steel";
  geometry.metadata["layout_model"] = "three_by_three_grid";
  geometry.metadata["symmetric_about_center"] = "1";

  return geometry;
}

void AddSymmetricLinearFamily(
    std::map<std::string, GeometryPreset>& presets,
    const std::string& base_name,
    const std::string& base_short_label,
    const std::string& topology_key,
    const std::string& topology_label,
    const std::size_t n_field_pairs,
    const double gap_cm,
    const bool add_unsuffixed_alias_for_25um_carbon) {
  const std::vector<std::pair<std::string, std::string>> sense_variants =
      GarfieldSenseWireStudyVariants();

  for (const auto& variant : sense_variants) {
    const std::string& sense_preset_name = variant.first;
    const std::string& sense_short_label = variant.second;

    const std::string explicit_name =
        base_name + "_" + sense_preset_name + "_sense";
    const std::string explicit_short_label =
        base_short_label + " (" + sense_short_label + " sense)";

    GeometryPreset explicit_geometry = MakeSymmetricLinearWireGeometryPreset(
        explicit_name,
        explicit_short_label,
        topology_key,
        topology_label,
        sense_preset_name,
        n_field_pairs,
        gap_cm);
    presets.emplace(explicit_geometry.name, explicit_geometry);

    if (add_unsuffixed_alias_for_25um_carbon &&
        sense_preset_name == "25um_carbon") {
      GeometryPreset alias_geometry = explicit_geometry;
      alias_geometry.name = base_name;
      alias_geometry.short_label = base_short_label;
      alias_geometry.metadata["alias_of"] = explicit_name;
      presets.emplace(alias_geometry.name, alias_geometry);
    }
  }
}

template <typename GeometryBuilderFn>
void AddGeometryFamilyBySenseVariant(
    std::map<std::string, GeometryPreset>& presets,
    const std::string& base_name,
    const std::string& base_short_label,
    const std::string& topology_key,
    const std::string& topology_label,
    const double gap_cm,
    const bool add_unsuffixed_alias_for_25um_carbon,
    GeometryBuilderFn builder) {
  const std::vector<std::pair<std::string, std::string>> sense_variants =
      GarfieldSenseWireStudyVariants();

  for (const auto& variant : sense_variants) {
    const std::string& sense_preset_name = variant.first;
    const std::string& sense_short_label = variant.second;

    const std::string explicit_name =
        MakeSenseVariantExplicitName(base_name, sense_preset_name);
    const std::string explicit_short_label =
        MakeSenseVariantShortLabel(base_short_label, sense_short_label);

    GeometryPreset explicit_geometry = builder(
        explicit_name,
        explicit_short_label,
        topology_key,
        topology_label,
        sense_preset_name,
        gap_cm);
    presets.emplace(explicit_geometry.name, explicit_geometry);

    if (add_unsuffixed_alias_for_25um_carbon &&
        sense_preset_name == "25um_carbon") {
      GeometryPreset alias_geometry = explicit_geometry;
      alias_geometry.name = base_name;
      alias_geometry.short_label = base_short_label;
      alias_geometry.metadata["alias_of"] = explicit_name;
      presets.emplace(alias_geometry.name, alias_geometry);
    }
  }
}








std::map<std::string, GeometryPreset> BuildGeometryPresetMap() {
  std::map<std::string, GeometryPreset> presets;

  {
    GeometryPreset geometry;
    geometry.name = "single_wire_centered_25um_carbon_fiber";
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
    geometry.name = "single_wire_centered_20um_tungsten_0p3um_gold";
    geometry.short_label = "Single centered 20 um tungsten + 0.3 um gold";
    geometry.outer_radius_cm = 5.0;
    geometry.half_length_cm = 5.0;
    geometry.sensor_radius_cm = 5.0;
    geometry.enable_explicit_drift_tube = true;
    geometry.enable_weighting_field = true;
    geometry.wires = {
        WireInstance{
            "sense",
            "20um_tungsten_0p3um_gold",
            "sense",
            0.0,
            0.0,
            0.0,
            {},
        },
    };
    geometry.metadata["notes"] =
        "Single-wire centered geometry using the 20 um tungsten wire with 0.3 um gold coating.";
    geometry.metadata["topology"] = "single_wire";
    presets.emplace(geometry.name, geometry);
  }

  {
    GeometryPreset geometry;
    geometry.name = "single_wire_centered_7p7um_carbon_0p3um_nickel";
    geometry.short_label = "Single centered 7.7 um carbon + 0.3 um nickel";
    geometry.outer_radius_cm = 5.0;
    geometry.half_length_cm = 5.0;
    geometry.sensor_radius_cm = 5.0;
    geometry.enable_explicit_drift_tube = true;
    geometry.enable_weighting_field = true;
    geometry.wires = {
        WireInstance{
            "sense",
            "7p7um_carbon_0p3um_nickel",
            "sense",
            0.0,
            0.0,
            0.0,
            {},
        },
    };
    geometry.metadata["notes"] =
        "Single-wire centered geometry using the 7.7 um carbon wire with 0.3 um nickel coating.";
    geometry.metadata["topology"] = "single_wire";
    presets.emplace(geometry.name, geometry);
  }


  {
    const std::vector<std::pair<std::string, std::string>> sense_variants =
        GarfieldSenseWireStudyVariants();

    for (const auto& variant : sense_variants) {
      const std::string& sense_preset_name = variant.first;
      const std::string& sense_short_label = variant.second;

      const std::string geometry_name =
          "single_wire_centered_" + sense_preset_name;

      if (presets.find(geometry_name) != presets.end()) {
        continue;
      }

      GeometryPreset geometry;
      geometry.name = geometry_name;
      geometry.short_label = "Single centered " + sense_short_label;
      geometry.outer_radius_cm = 5.0;
      geometry.half_length_cm = 5.0;
      geometry.sensor_radius_cm = 5.0;
      geometry.enable_explicit_drift_tube = true;
      geometry.enable_weighting_field = true;
      geometry.wires = {
          WireInstance{
              "sense",
              sense_preset_name,
              "sense",
              0.0,
              0.0,
              0.0,
              {},
          },
      };
      geometry.metadata["notes"] =
          "Single-wire centered geometry generated for Garfield sense-wire "
          "diameter/coating campaign.";
      geometry.metadata["topology"] = "single_wire";
      geometry.metadata["sense_preset_name"] = sense_preset_name;
      geometry.metadata["layout_model"] = "single_centered";
      presets.emplace(geometry.name, geometry);
    }
  }

  {
    for (const auto& variant : DiameterScanSenseWireVariants()) {
      const std::string wire_preset_name = DiameterScanWirePresetName(variant);
      const std::string geometry_name = DiameterScanSingleWireGeometryName(variant);

      if (presets.find(geometry_name) != presets.end()) {
        continue;
      }

      GeometryPreset geometry;
      geometry.name = geometry_name;
      geometry.short_label = "Single centered " + variant.short_label;
      geometry.outer_radius_cm = 5.0;
      geometry.half_length_cm = 5.0;
      geometry.sensor_radius_cm = 5.0;
      geometry.enable_explicit_drift_tube = true;
      geometry.enable_weighting_field = true;
      geometry.wires = {
          WireInstance{
              "sense",
              wire_preset_name,
              "sense",
              0.0,
              0.0,
              0.0,
              {},
          },
      };
      geometry.metadata["notes"] =
          "Single-wire centered geometry generated for effective conductor "
          "diameter-scaling studies.";
      geometry.metadata["topology"] = "single_wire";
      geometry.metadata["layout_model"] = "single_centered";
      geometry.metadata["scan_family"] = "effective_diameter_scan";
      geometry.metadata["sense_preset_name"] = wire_preset_name;
      geometry.metadata["effective_sense_diameter_um"] =
          ToCompactDecimalString(variant.diameter_um);
      geometry.metadata["diameter_scan_tag"] = variant.tag;

      presets.emplace(geometry.name, geometry);
    }
  }


  // Backward-compatible fixed 1x1 IDEA-like aliases:
  //   idea_single_cell
  //   idea_single_cell_20um_tungsten_0p3um_gold_sense
  //   idea_single_cell_25um_carbon_sense
  //   idea_single_cell_7p7um_carbon_0p3um_nickel_sense
  //
  // Arbitrary IDEA-reference transverse layer-patch geometries are handled
  // dynamically by:
  //   GetGeometryPreset(...)
  //   HasGeometryPreset(...)
  //
  // Supported active dynamic name patterns:
  //   idea_cells_<Nx>x<Ny>
  //   idea_cells_<Nx>x<Ny>_<sense_preset_name>_sense
  //   idea_guarded_cells_<Nx>x<Ny>
  //   idea_guarded_cells_<Nx>x<Ny>_<sense_preset_name>_sense
  //   idea_stereo_plus_cells_<Nx>x<Ny>
  //   idea_stereo_plus_cells_<Nx>x<Ny>_<sense_preset_name>_sense
  //   idea_stereo_minus_cells_<Nx>x<Ny>
  //   idea_stereo_minus_cells_<Nx>x<Ny>_<sense_preset_name>_sense
  //
  // Retired/archived projected active-field patterns:
  //   idea_stereo_overlay_cells_<Nx>x<Ny>
  //   idea_stereo_layerstack_cells_<Nx>x<Ny>
  //
  // The archived projected stereo patterns collapsed physically distinct stereo
  // layers into one 2D analytic-field problem and produced non-realistic drift
  // behavior. Use idea_cells_NxN or idea_guarded_cells_NxN for 2D Garfield scans.



  AddIdeaCompatibilityAliases(presets);

  {
    GeometryPreset geometry = MakeIdeaCellGridGeometryPreset(
        "idea_cells_3x3_reference",
        "IDEA 3x3 stereo-reference layer patch",
        "stereo_reference",
        "IDEA stereo-reference layer patch",
        IdeaDefaultSensePresetName(),
        3u,
        3u,
        1.30,
        1u,
        1u);
    presets.emplace(geometry.name, geometry);
  }


  {
    GeometryPreset geometry = MakeIdeaCellGridGeometryPreset(
        "idea_cells_5x5_reference",
        "IDEA 5x5 reference 2D transverse layer patch",
        "stereo_reference",
        "IDEA reference 2D transverse layer patch",
        IdeaDefaultSensePresetName(),
        5u,
        5u,
        1.30,
        2u,
        2u);
    geometry.metadata["alias_of_dynamic"] = "idea_cells_5x5";
    presets.emplace(geometry.name, geometry);
  }
  
  {
    GeometryPreset geometry = MakeIdeaCellGridGeometryPreset(
        "idea_cells_7x7_reference",
        "IDEA 7x7 reference 2D transverse layer patch",
        "stereo_reference",
        "IDEA reference 2D transverse layer patch",
        IdeaDefaultSensePresetName(),
        7u,
        7u,
        1.30,
        3u,
        3u);
    geometry.metadata["alias_of_dynamic"] = "idea_cells_7x7";
    presets.emplace(geometry.name, geometry);
  }
  
  {
    GeometryPreset geometry = MakeIdeaGuardedCellGridGeometryPreset(
        "idea_guarded_cells_5x5_reference",
        "IDEA 5x5 guarded 2D transverse layer patch",
        IdeaDefaultSensePresetName(),
        5u,
        5u,
        1.30,
        2u,
        2u);
    geometry.metadata["alias_of_dynamic"] = "idea_guarded_cells_5x5";
    presets.emplace(geometry.name, geometry);
  }
  
  {
    GeometryPreset geometry = MakeIdeaGuardedCellGridGeometryPreset(
        "idea_guarded_cells_7x7_reference",
        "IDEA 7x7 guarded 2D transverse layer patch",
        IdeaDefaultSensePresetName(),
        7u,
        7u,
        1.30,
        3u,
        3u);
    geometry.metadata["alias_of_dynamic"] = "idea_guarded_cells_7x7";
    presets.emplace(geometry.name, geometry);
  }

  // Three-wire families remain linear.
  AddSymmetricLinearFamily(
      presets,
      "three_wire_basic",
      "Three-wire symmetric basic cell",
      "three_wire",
      "Three-wire",
      1,
      1.5,
      true);

  AddSymmetricLinearFamily(
      presets,
      "three_wire_tight",
      "Three-wire tight spacing",
      "three_wire",
      "Three-wire",
      1,
      0.4,
      true);

  // Five-wire families: square around the central sense wire.
  AddGeometryFamilyBySenseVariant(
      presets,
      "five_wire_basic",
      "Five-wire square basic cell",
      "five_wire",
      "Five-wire",
      1.5,
      true,
      MakeFiveWireSquareGeometryPreset);

  AddGeometryFamilyBySenseVariant(
      presets,
      "five_wire_tight",
      "Five-wire square tight cell",
      "five_wire",
      "Five-wire",
      0.4,
      true,
      MakeFiveWireSquareGeometryPreset);

  // Seven-wire families: two columns of three field wires on each side.
  AddGeometryFamilyBySenseVariant(
      presets,
      "seven_wire_basic",
      "Seven-wire two-column basic cell",
      "seven_wire",
      "Seven-wire",
      1.5,
      true,
      MakeSevenWireColumnGeometryPreset);

  AddGeometryFamilyBySenseVariant(
      presets,
      "seven_wire_tight",
      "Seven-wire two-column tight cell",
      "seven_wire",
      "Seven-wire",
      0.4,
      true,
      MakeSevenWireColumnGeometryPreset);

  // Nine-wire families: full 3x3 grid with sense wire at center.
  AddGeometryFamilyBySenseVariant(
      presets,
      "nine_wire_basic",
      "Nine-wire 3x3 grid basic cell",
      "nine_wire",
      "Nine-wire",
      1.5,
      true,
      MakeNineWireGridGeometryPreset);

  AddGeometryFamilyBySenseVariant(
      presets,
      "nine_wire_tight",
      "Nine-wire 3x3 grid tight cell",
      "nine_wire",
      "Nine-wire",
      0.4,
      true,
      MakeNineWireGridGeometryPreset);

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

double GetFieldVoltageOrDefault(const GeometryPreset& geometry, const double fallback = 0.0) {
  const WireInstance* field = FindFirstWireWithRole(geometry, "field");
  if (field == nullptr) return fallback;
  return field->voltage_V;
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
  if (it != presets.end()) {
    return it->second;
  }

  auto& dynamic_cache = DynamicGeometryPresetCache();
  const auto cache_it = dynamic_cache.find(name);
  if (cache_it != dynamic_cache.end()) {
    return cache_it->second;
  }

  GeometryPreset dynamic_geometry;
  if (TryBuildDynamicIdeaCellGridPreset(name, &dynamic_geometry)) {
    dynamic_cache.emplace(name, dynamic_geometry);
    return dynamic_cache.find(name)->second;
  }

  std::ostringstream os;
  os << "Unknown geometry preset '" << name << "'. Available static presets:";
  for (const auto& entry : presets) {
    os << ' ' << entry.first;
  }
  os << " | Supported active dynamic patterns: "
    << "idea_cells_<Nx>x<Ny>[_<sense_preset_name>_sense], "
    << "idea_guarded_cells_<Nx>x<Ny>[_<sense_preset_name>_sense], "
    << "idea_stereo_plus_cells_<Nx>x<Ny>[_<sense_preset_name>_sense], "
    << "idea_stereo_minus_cells_<Nx>x<Ny>[_<sense_preset_name>_sense]"
    << " | Archived/non-active patterns: "
    << "idea_stereo_overlay_cells_<Nx>x<Ny>, "
    << "idea_stereo_layerstack_cells_<Nx>x<Ny>";
  throw std::runtime_error(os.str());
}

bool HasWirePreset(const std::string& name) {
  return WirePresetMap().find(name) != WirePresetMap().end();
}

bool HasGasPreset(const std::string& name) {
  return GasPresetMap().find(name) != GasPresetMap().end();
}

bool HasGeometryPreset(const std::string& name) {
  if (GeometryPresetMap().find(name) != GeometryPresetMap().end()) {
    return true;
  }
  if (DynamicGeometryPresetCache().find(name) != DynamicGeometryPresetCache().end()) {
    return true;
  }

  GeometryPreset dynamic_geometry;
  return TryBuildDynamicIdeaCellGridPreset(name, &dynamic_geometry);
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

std::vector<const WireInstance*> FindAllWiresWithRole(
    const GeometryPreset& geometry,
    const std::string& role) {
  std::vector<const WireInstance*> wires;
  for (const auto& wire : geometry.wires) {
    if (wire.role == role) wires.push_back(&wire);
  }
  return wires;
}

const WireInstance* FindWireByLabel(const GeometryPreset& geometry,
                                    const std::string& label) {
  const auto it = std::find_if(
      geometry.wires.begin(),
      geometry.wires.end(),
      [&label](const WireInstance& wire) { return wire.name == label; });
  if (it == geometry.wires.end()) return nullptr;
  return &(*it);
}

bool HasWireLabel(const GeometryPreset& geometry,
                  const std::string& label) {
  return FindWireByLabel(geometry, label) != nullptr;
}

std::vector<const WireInstance*> GetSenseWires(const GeometryPreset& geometry) {
  return FindAllWiresWithRole(geometry, "sense");
}

std::size_t CountSenseWires(const GeometryPreset& geometry) {
  return GetSenseWires(geometry).size();
}

bool HasPrimaryReadoutWireLabel(const GeometryPreset& geometry) {
  const auto it = geometry.metadata.find("primary_readout_wire_label");
  return it != geometry.metadata.end() && !TrimCopy(it->second).empty();
}

std::string GetPrimaryReadoutWireLabelOrDefault(
    const GeometryPreset& geometry,
    const std::string& fallback) {
  if (HasPrimaryReadoutWireLabel(geometry)) {
    return TrimCopy(geometry.metadata.at("primary_readout_wire_label"));
  }

  const std::vector<const WireInstance*> readout_wires = GetReadoutWires(geometry);
  if (!readout_wires.empty()) {
    return readout_wires.front()->name;
  }
  return fallback;
}

std::string GetPrimaryReadoutWireLabelOrThrow(const GeometryPreset& geometry) {
  const std::string label = GetPrimaryReadoutWireLabelOrDefault(geometry, "");
  if (!label.empty()) return label;

  throw std::runtime_error(
      "Geometry '" + geometry.name +
      "' has no primary readout wire label and no readout-capable sense wires.");
}

std::vector<std::string> GetReadoutWireLabels(const GeometryPreset& geometry) {
  const auto it = geometry.metadata.find("readout_wire_labels");
  if (it != geometry.metadata.end()) {
    const std::vector<std::string> parsed = SplitCommaSeparated(it->second);
    if (!parsed.empty()) return parsed;
  }

  std::vector<std::string> labels;
  for (const auto* wire : GetSenseWires(geometry)) {
    if (wire != nullptr) labels.push_back(wire->name);
  }
  return labels;
}

std::vector<const WireInstance*> GetReadoutWires(const GeometryPreset& geometry) {
  std::vector<const WireInstance*> wires;
  const std::vector<std::string> labels = GetReadoutWireLabels(geometry);
  for (const auto& label : labels) {
    const WireInstance* wire = FindWireByLabel(geometry, label);
    if (wire != nullptr) wires.push_back(wire);
  }
  return wires;
}

std::size_t CountReadoutWires(const GeometryPreset& geometry) {
  return GetReadoutWires(geometry).size();
}

const WireInstance* FindPrimaryReadoutWire(const GeometryPreset& geometry) {
  const std::string label = GetPrimaryReadoutWireLabelOrDefault(geometry, "");
  if (label.empty()) return nullptr;
  return FindWireByLabel(geometry, label);
}

const WireInstance& GetPrimaryReadoutWireOrThrow(const GeometryPreset& geometry) {
  const WireInstance* wire = FindPrimaryReadoutWire(geometry);
  if (wire == nullptr) {
    throw std::runtime_error(
        "Geometry '" + geometry.name +
        "' primary readout wire could not be resolved.");
  }
  return *wire;
}

const WirePreset& GetPrimaryReadoutWirePresetOrThrow(
    const GeometryPreset& geometry) {
  const WireInstance& wire = GetPrimaryReadoutWireOrThrow(geometry);
  return GetWirePreset(wire.preset_name);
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

  const WireInstance& readout = GetPrimaryReadoutWireOrThrow(config.geometry);

  os << config.geometry.name
     << "__" << config.gas.name
     << "__sense_" << readout.preset_name
     << "__sense_" << CanonicalVoltageTag(readout.voltage_V);

  if (CountReadoutWires(config.geometry) > 1u) {
    os << "__readout_" << readout.name;
  }

  if (CountWiresWithRole(config.geometry, "field") > 0u) {
    os << "__field_"
       << CanonicalVoltageTag(GetFieldVoltageOrDefault(config.geometry, 0.0));
  }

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