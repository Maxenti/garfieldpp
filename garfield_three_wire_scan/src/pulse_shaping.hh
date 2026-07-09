// FILE: src/pulse_shaping.hh
#pragma once

#include <cmath>
#include <random>
#include <vector>

namespace threewire_pulse {

// Simple, robust “electronics shaping” to turn delta-like arrivals into visible pulses.
// This is intentionally not a physical induced-current model; it’s an electronics proxy.
//
// We build a shaped waveform by summing responses to “arrival impulses”:
//   y(t) = sum_i w_i * h(t - t_i),  for t >= t_i
//
// Default h(t): CR-RC (single-pole differentiator + integrator-like)
//   h(t) = (t/tau) * exp(-t/tau), t>=0
//
// This yields a clean, non-horizontal pulse for any non-empty arrival list.

struct ShapeConfig {
  bool enable = true;

  // CR-RC shaping time constant (ns)
  double tau_ns = 25.0;

  // If you want a gain-like weight per arrival:
  bool use_polya = false;
  // Polya parameter theta (>0); variance increases for smaller theta
  double polya_theta = 2.0;
  // Mean gain (arbitrary scale); only used when use_polya=true
  double mean_gain = 1.0;

  // Deterministic seed for reproducibility
  unsigned long seed = 12345;
};

inline double h_crrc(double dt_ns, double tau_ns) {
  if (dt_ns < 0.0 || tau_ns <= 0.0) return 0.0;
  const double x = dt_ns / tau_ns;
  return x * std::exp(-x);
}

// Gamma(k=theta+1, scale=mean_gain/(theta+1)) gives mean = mean_gain
inline double sample_polya(std::mt19937_64& rng, double theta, double mean_gain) {
  const double k = std::max(1e-6, theta + 1.0);
  const double scale = std::max(1e-12, mean_gain / k);
  std::gamma_distribution<double> gam(k, scale);
  return gam(rng);
}

// Fill shaped waveform array (size nbins) given arrival times in ns.
// - dt_ns: time bin width
// - t0_ns: waveform starts at this absolute time (usually 0)
// - weights: optional per-arrival weights; if empty, weight=1 or polya sample
inline void shape_from_arrivals(
    const std::vector<double>& arrival_times_ns,
    int nbins,
    double dt_ns,
    double t0_ns,
    std::vector<double>& out,
    const ShapeConfig& cfg,
    const std::vector<double>* weights = nullptr
) {
  out.assign(std::max(0, nbins), 0.0);
  if (!cfg.enable) return;
  if (nbins <= 0 || dt_ns <= 0.0) return;
  if (arrival_times_ns.empty()) return;

  std::mt19937_64 rng(cfg.seed);

  for (size_t i = 0; i < arrival_times_ns.size(); ++i) {
    const double ti = arrival_times_ns[i];
    double wi = 1.0;
    if (weights && i < weights->size()) {
      wi = (*weights)[i];
    } else if (cfg.use_polya) {
      wi = sample_polya(rng, cfg.polya_theta, cfg.mean_gain);
    }

    // Determine start bin
    const int ib0 = (int)std::floor((ti - t0_ns) / dt_ns);
    if (ib0 >= nbins) continue;

    // Add response to all later bins
    for (int ib = std::max(0, ib0); ib < nbins; ++ib) {
      const double tbin = t0_ns + (ib + 0.5) * dt_ns;
      const double dt = tbin - ti;
      out[ib] += wi * h_crrc(dt, cfg.tau_ns);
    }
  }
}

} // namespace threewire_pulse