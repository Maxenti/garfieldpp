#pragma once

#include <string>
#include <vector>

namespace gmsm {

struct GasComponent {
  std::string name;
  double fraction_percent = 0.0;
};

struct GasTableSpec {
  std::string canonical_name;
  std::string output_basename;

  double temperature_kelvin = 293.15;
  double pressure_torr = 760.0;

  std::vector<GasComponent> composition;

  double efield_min_v_per_cm = 100.0;
  double efield_max_v_per_cm = 100000.0;
  int efield_bins = 20;
  bool use_log_efield = true;

  double bfield_min_tesla = 0.0;
  double bfield_max_tesla = 0.0;
  int bfield_bins = 1;

  double angle_min_rad = 0.0;
  double angle_max_rad = 1.5707963267948966;
  int angle_bins = 1;

  int ncoll = 10;
};

std::string NormalizeGasName(const std::string& gas_name);

bool IsSupportedCanonicalGas(const std::string& gas_name);

GasTableSpec GetGasTableSpec(const std::string& gas_name);

std::vector<std::string> SupportedCanonicalGasNames();

std::string DefaultGasOutputFilename(const GasTableSpec& spec);

}  // namespace gmsm