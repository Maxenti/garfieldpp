#include "gas_table_config.hh"

#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <string>
#include <vector>

namespace gmsm {
namespace {

std::string ToLower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

GasTableSpec BuildAirSpec() {
  GasTableSpec spec;
  spec.canonical_name = "air";
  spec.output_basename = "air.gas";

  spec.temperature_kelvin = 293.15;
  spec.pressure_torr = 760.0;

  spec.composition = {
      {"n2", 78.08},
      {"o2", 20.95},
      {"ar", 0.93},
  };

  spec.efield_min_v_per_cm = 100.0;
  spec.efield_max_v_per_cm = 100000.0;
  spec.efield_bins = 20;
  spec.use_log_efield = true;

  spec.bfield_min_tesla = 0.0;
  spec.bfield_max_tesla = 0.0;
  spec.bfield_bins = 1;

  spec.angle_min_rad = 0.0;
  spec.angle_max_rad = 1.5707963267948966;
  spec.angle_bins = 1;

  spec.ncoll = 10;
  return spec;
}

GasTableSpec BuildAirDebugSpec() {
  GasTableSpec spec;
  spec.canonical_name = "air_debugcache";
  spec.output_basename = "air_debugcache.gas";

  spec.temperature_kelvin = 293.15;
  spec.pressure_torr = 760.0;

  spec.composition = {
      {"n2", 78.08},
      {"o2", 20.95},
      {"ar", 0.93},
  };

  spec.efield_min_v_per_cm = 1.0;
  spec.efield_max_v_per_cm = 5.0e4;
  spec.efield_bins = 24;
  spec.use_log_efield = true;

  spec.bfield_min_tesla = 0.0;
  spec.bfield_max_tesla = 0.0;
  spec.bfield_bins = 1;

  spec.angle_min_rad = 0.0;
  spec.angle_max_rad = 1.5707963267948966;
  spec.angle_bins = 1;

  spec.ncoll = 2;
  return spec;
}

GasTableSpec BuildArCO2Spec(const std::string& canonical_name,
                            const double ar_percent,
                            const double co2_percent) {
  GasTableSpec spec;
  spec.canonical_name = canonical_name;
  spec.output_basename = canonical_name + ".gas";

  spec.temperature_kelvin = 293.15;
  spec.pressure_torr = 760.0;

  spec.composition = {
      {"ar", ar_percent},
      {"co2", co2_percent},
  };

  spec.efield_min_v_per_cm = 100.0;
  spec.efield_max_v_per_cm = 100000.0;
  spec.efield_bins = 20;
  spec.use_log_efield = true;

  spec.bfield_min_tesla = 0.0;
  spec.bfield_max_tesla = 0.0;
  spec.bfield_bins = 1;

  spec.angle_min_rad = 0.0;
  spec.angle_max_rad = 1.5707963267948966;
  spec.angle_bins = 1;

  spec.ncoll = 10;
  return spec;
}

GasTableSpec BuildArCO27030Spec() {
  return BuildArCO2Spec("arco2_70_30", 70.0, 30.0);
}

GasTableSpec BuildArCO27525Spec() {
  return BuildArCO2Spec("arco2_75_25", 75.0, 25.0);
}

GasTableSpec BuildArCO28020Spec() {
  return BuildArCO2Spec("arco2_80_20", 80.0, 20.0);
}

GasTableSpec BuildArCO28515Spec() {
  return BuildArCO2Spec("arco2_85_15", 85.0, 15.0);
}


GasTableSpec BuildArCO28515ProdSpec() {
  GasTableSpec spec;
  spec.canonical_name = "arco2_85_15_prod";
  spec.output_basename =
      "arco2_85_15_prod_E0p1_1e6_B0_3T_A0_90_NE100_NB5_NA7_ncoll50.gas";

  spec.temperature_kelvin = 293.15;
  spec.pressure_torr = 760.0;

  spec.composition = {
      {"ar", 85.0},
      {"co2", 15.0},
  };

  // Production CFDCH/IDEA response-map table:
  // - lower E range covers weak-field drift regions
  // - upper E range gives margin for near-wire avalanche region
  // - B/angle grid supports B=0 and B-on response-map studies
  spec.efield_min_v_per_cm = 0.1;
  spec.efield_max_v_per_cm = 1.0e6;
  spec.efield_bins = 100;
  spec.use_log_efield = true;

  spec.bfield_min_tesla = 0.0;
  spec.bfield_max_tesla = 3.0;
  spec.bfield_bins = 5;

  spec.angle_min_rad = 0.0;
  spec.angle_max_rad = 1.5707963267948966;
  spec.angle_bins = 7;

  spec.ncoll = 50;
  return spec;
}



GasTableSpec BuildArCO29010Spec() {
  return BuildArCO2Spec("arco2_90_10", 90.0, 10.0);
}

GasTableSpec BuildArCO2928Spec() {
  return BuildArCO2Spec("arco2_92_8", 92.0, 8.0);
}

GasTableSpec BuildArCO2937Spec() {
  return BuildArCO2Spec("arco2_93_7", 93.0, 7.0);
}

GasTableSpec BuildArCO2955Spec() {
  return BuildArCO2Spec("arco2_95_5", 95.0, 5.0);
}

GasTableSpec BuildArCO2973Spec() {
  return BuildArCO2Spec("arco2_97_3", 97.0, 3.0);
}

GasTableSpec BuildArCO2982Spec() {
  return BuildArCO2Spec("arco2_98_2", 98.0, 2.0);
}

GasTableSpec BuildArCO2DebugSpec(const std::string& canonical_name,
                                 const double ar_percent,
                                 const double co2_percent) {
  GasTableSpec spec;
  spec.canonical_name = canonical_name;
  spec.output_basename = canonical_name + ".gas";

  spec.temperature_kelvin = 293.15;
  spec.pressure_torr = 760.0;

  spec.composition = {
      {"ar", ar_percent},
      {"co2", co2_percent},
  };

  spec.efield_min_v_per_cm = 1.0;
  spec.efield_max_v_per_cm = 1.0e5;
  spec.efield_bins = 24;
  spec.use_log_efield = true;

  spec.bfield_min_tesla = 0.0;
  spec.bfield_max_tesla = 0.0;
  spec.bfield_bins = 1;

  spec.angle_min_rad = 0.0;
  spec.angle_max_rad = 1.5707963267948966;
  spec.angle_bins = 1;

  spec.ncoll = 2;
  return spec;
}

GasTableSpec BuildArCO27030DebugSpec() {
  return BuildArCO2DebugSpec("arco2_70_30_debugcache", 70.0, 30.0);
}

GasTableSpec BuildArCO27525DebugSpec() {
  return BuildArCO2DebugSpec("arco2_75_25_debugcache", 75.0, 25.0);
}

}  // namespace

std::string NormalizeGasName(const std::string& gas_name) {
  const std::string g = ToLower(gas_name);

  if (g == "air") return "air";
  if (g == "air_debugcache" || g == "air_debug") return "air_debugcache";

  if (g == "arco2_70_30" || g == "arco2_70_30_1atm" || g == "ar_co2_70_30_1atm") {
    return "arco2_70_30";
  }

  if (g == "arco2_75_25" || g == "arco2_75_25_1atm" || g == "ar_co2_75_25_1atm") {
    return "arco2_75_25";
  }

  if (g == "arco2_80_20" || g == "arco2_80_20_1atm" || g == "ar_co2_80_20_1atm") {
    return "arco2_80_20";
  }

  if (g == "arco2_85_15" || g == "arco2_85_15_1atm" || g == "ar_co2_85_15_1atm") {
    return "arco2_85_15";
  }


  if (g == "arco2_85_15_prod" ||
    g == "arco2_85_15_production" ||
    g == "arco2_85_15_prod_e0p1_1e6_b0_3t") {
  return "arco2_85_15_prod";
}

  if (g == "arco2_90_10" || g == "arco2_90_10_1atm" || g == "ar_co2_90_10_1atm") {
    return "arco2_90_10";
  }

  if (g == "arco2_92_8" || g == "arco2_92_8_1atm" || g == "ar_co2_92_8_1atm") {
    return "arco2_92_8";
  }

  if (g == "arco2_93_7" || g == "arco2_93_7_1atm" || g == "ar_co2_93_7_1atm") {
    return "arco2_93_7";
  }

  if (g == "arco2_95_5" || g == "arco2_95_5_1atm" || g == "ar_co2_95_5_1atm") {
    return "arco2_95_5";
  }

  if (g == "arco2_97_3" || g == "arco2_97_3_1atm" || g == "ar_co2_97_3_1atm") {
    return "arco2_97_3";
  }

  if (g == "arco2_98_2" || g == "arco2_98_2_1atm" || g == "ar_co2_98_2_1atm") {
    return "arco2_98_2";
  }

  if (g == "arco2_70_30_debugcache" || g == "arco2_70_30_debug") {
    return "arco2_70_30_debugcache";
  }

  if (g == "arco2_75_25_debugcache" || g == "arco2_75_25_debug") {
    return "arco2_75_25_debugcache";
  }

  return g;
}

bool IsSupportedCanonicalGas(const std::string& gas_name) {
  const std::string g = NormalizeGasName(gas_name);
  return g == "air" ||
         g == "air_debugcache" ||
         g == "arco2_70_30" ||
         g == "arco2_75_25" ||
         g == "arco2_80_20" ||
         g == "arco2_85_15" ||
         g == "arco2_85_15_prod" ||
         g == "arco2_90_10" ||
         g == "arco2_92_8" ||
         g == "arco2_93_7" ||
         g == "arco2_95_5" ||
         g == "arco2_97_3" ||
         g == "arco2_98_2" ||
         g == "arco2_70_30_debugcache" ||
         g == "arco2_75_25_debugcache";
}

GasTableSpec GetGasTableSpec(const std::string& gas_name) {
  const std::string g = NormalizeGasName(gas_name);

  if (g == "air") return BuildAirSpec();
  if (g == "air_debugcache") return BuildAirDebugSpec();

  if (g == "arco2_70_30") return BuildArCO27030Spec();
  if (g == "arco2_75_25") return BuildArCO27525Spec();
  if (g == "arco2_80_20") return BuildArCO28020Spec();
  if (g == "arco2_85_15") return BuildArCO28515Spec();
  if (g == "arco2_85_15_prod") return BuildArCO28515ProdSpec();
  if (g == "arco2_90_10") return BuildArCO29010Spec();
  if (g == "arco2_92_8") return BuildArCO2928Spec();
  if (g == "arco2_93_7") return BuildArCO2937Spec();
  if (g == "arco2_95_5") return BuildArCO2955Spec();
  if (g == "arco2_97_3") return BuildArCO2973Spec();
  if (g == "arco2_98_2") return BuildArCO2982Spec();

  if (g == "arco2_70_30_debugcache") return BuildArCO27030DebugSpec();
  if (g == "arco2_75_25_debugcache") return BuildArCO27525DebugSpec();

  throw std::runtime_error("Unsupported gas name: " + gas_name);
}

std::vector<std::string> SupportedCanonicalGasNames() {
  return {
      "air",
      "air_debugcache",
      "arco2_70_30",
      "arco2_75_25",
      "arco2_80_20",
      "arco2_85_15",
      "arco2_85_15_prod",
      "arco2_90_10",
      "arco2_92_8",
      "arco2_93_7",
      "arco2_95_5",
      "arco2_97_3",
      "arco2_98_2",
      "arco2_70_30_debugcache",
      "arco2_75_25_debugcache",
  };
}

std::string DefaultGasOutputFilename(const GasTableSpec& spec) {
  return spec.output_basename;
}

}  // namespace gmsm