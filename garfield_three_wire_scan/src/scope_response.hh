// FILE: src/scope_response.hh
#pragma once
#include <vector>
#include <cmath>
#include <algorithm>

namespace scope {

// Convert induced current I(t) [A] to voltage across a resistive termination R [ohm].
// V_R(t) = I(t) * R.
inline void current_to_resistive_voltage(
    const std::vector<double>& I_A,
    double R_ohm,
    std::vector<double>& V_V
) {
  V_V.resize(I_A.size());
  for (size_t i = 0; i < I_A.size(); ++i) V_V[i] = I_A[i] * R_ohm;
}

// Convert induced current I(t) [A] to voltage on a capacitive load C [F] with optional leak R [ohm].
// Model: C dV/dt + V/R = I(t).
// Discrete (forward Euler):
//   V[n] = V[n-1] + (dt/C)*(I[n] - V[n-1]/R)   if R>0
//   V[n] = V[n-1] + (dt/C)*I[n]               if R<=0 (pure integrator)
inline void current_to_capacitive_voltage(
    const std::vector<double>& I_A,
    double dt_s,
    double C_F,
    double R_leak_ohm,
    std::vector<double>& V_V
) {
  V_V.assign(I_A.size(), 0.0);
  if (I_A.empty()) return;
  if (C_F <= 0) return;

  const bool use_leak = (R_leak_ohm > 0.0 && std::isfinite(R_leak_ohm));
  for (size_t n = 1; n < I_A.size(); ++n) {
    const double vprev = V_V[n - 1];
    double dv = (dt_s / C_F) * I_A[n];
    if (use_leak) dv += (dt_s / C_F) * (-(vprev / R_leak_ohm));
    V_V[n] = vprev + dv;
  }
}

// Single-pole low-pass filter with 3dB cutoff f3db_Hz.
// y[n] = y[n-1] + alpha*(x[n]-y[n-1]), alpha = dt/(tau+dt), tau = 1/(2*pi*f3db).
inline void lowpass_1pole(
    const std::vector<double>& x,
    double dt_s,
    double f3db_Hz,
    std::vector<double>& y
) {
  y = x;
  if (x.empty()) return;
  if (!(f3db_Hz > 0.0)) return;

  const double tau = 1.0 / (2.0 * M_PI * f3db_Hz);
  const double alpha = dt_s / (tau + dt_s);
  double acc = x[0];
  y[0] = acc;
  for (size_t n = 1; n < x.size(); ++n) {
    acc = acc + alpha * (x[n] - acc);
    y[n] = acc;
  }
}

inline double peak_abs(const std::vector<double>& v) {
  double m = 0.0;
  for (double x : v) m = std::max(m, std::abs(x));
  return m;
}

inline double peak_pos(const std::vector<double>& v) {
  double m = -1e300;
  for (double x : v) m = std::max(m, x);
  return m;
}

inline double peak_neg(const std::vector<double>& v) {
  double m = +1e300;
  for (double x : v) m = std::min(m, x);
  return m;
}

} // namespace scope