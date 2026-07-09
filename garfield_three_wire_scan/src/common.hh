#pragma once
#include <string>
#include <stdexcept>

namespace units {
  // Garfield examples commonly use cm for length; enforce consistent conversions here.
  constexpr double cm = 1.0;
  constexpr double mm = 0.1 * cm;
  constexpr double um = 1e-4 * cm;
}

enum class FieldMode {
  Sense0_FieldNeg,   // sense = 0, fields = -V
  SensePos_Field0,   // sense = +V, fields = 0
  Sense0_FieldPos    // sense = 0, fields = +V
};

inline FieldMode ParseFieldMode(const std::string& s) {
  if (s == "sense0_fieldneg") return FieldMode::Sense0_FieldNeg;
  if (s == "sensepos_field0") return FieldMode::SensePos_Field0;
  if (s == "sense0_fieldpos") return FieldMode::Sense0_FieldPos;
  throw std::runtime_error("Unknown --field_mode='" + s + "'. Try sense0_fieldneg or sensepos_field0.");
}

struct GeometryConfig {
  double gap_cm = 7.0 * units::mm;        // sense to each field wire
  double sense_d_cm = 8.0 * units::um;    // diameter
  double field_d_cm = 2.0 * units::mm;    // diameter
  double chamber_half_cm = 5.0 * units::cm; // grounded walls at +/- this (x and y)

  double x_sense = 0.0;
  double y_sense = 0.0;
  double x_fieldL = 0.0;
  double x_fieldR = 0.0;
  double y_field = 0.0;

  void Finalize() {
    x_fieldL = -gap_cm;
    x_fieldR = +gap_cm;
    y_field  = 0.0;
  }
};

struct GasConfig {
  std::string name = "arco2_75_25";
  double temperature_K = 293.15;
  double pressure_Torr = 760.0;
};
