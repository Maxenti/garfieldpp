#include "scope_model.hh"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <random>
#include <stdexcept>
#include <vector>

namespace gcss {
namespace {

std::vector<double> ExtractChannel(
    const std::vector<WaveformPoint>& waveform,
    const double WaveformPoint::*member_ptr) {
  std::vector<double> values;
  values.reserve(waveform.size());
  for (const auto& point : waveform) {
    values.push_back(point.*member_ptr);
  }
  return values;
}

std::size_t ChooseBaselineSamples(const std::vector<double>& samples,
                                  std::size_t requested) {
  if (samples.empty()) return 0;
  if (requested == 0) {
    const std::size_t automatic =
        std::max<std::size_t>(1, std::min<std::size_t>(samples.size() / 10, 50));
    return std::min(automatic, samples.size());
  }
  return std::min(requested, samples.size());
}

double ComputeMean(const std::vector<double>& values, std::size_t n) {
  if (n == 0) return 0.0;
  const double sum =
      std::accumulate(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(n), 0.0);
  return sum / static_cast<double>(n);
}

double ComputeRms(const std::vector<double>& values, std::size_t n, double mean) {
  if (n == 0) return 0.0;
  double accum = 0.0;
  for (std::size_t i = 0; i < n; ++i) {
    const double delta = values[i] - mean;
    accum += delta * delta;
  }
  return std::sqrt(accum / static_cast<double>(n));
}

double InterpolateCrossingTime(double x1, double y1, double x2, double y2, double threshold) {
  const double dy = y2 - y1;
  if (std::abs(dy) < 1.0e-30) return x1;
  const double frac = (threshold - y1) / dy;
  return x1 + frac * (x2 - x1);
}

double FindHalfHeightCrossingLeft(const std::vector<double>& time_ns,
                                  const std::vector<double>& centered_samples,
                                  std::size_t peak_index,
                                  double half_height) {
  if (peak_index == 0) return time_ns.front();
  for (std::size_t i = peak_index; i > 0; --i) {
    const double y2 = centered_samples[i];
    const double y1 = centered_samples[i - 1];
    if ((y1 - half_height) * (y2 - half_height) <= 0.0) {
      return InterpolateCrossingTime(time_ns[i - 1], y1, time_ns[i], y2, half_height);
    }
  }
  return time_ns.front();
}

double FindHalfHeightCrossingRight(const std::vector<double>& time_ns,
                                   const std::vector<double>& centered_samples,
                                   std::size_t peak_index,
                                   double half_height) {
  if (peak_index + 1 >= centered_samples.size()) return time_ns.back();
  for (std::size_t i = peak_index; i + 1 < centered_samples.size(); ++i) {
    const double y1 = centered_samples[i];
    const double y2 = centered_samples[i + 1];
    if ((y1 - half_height) * (y2 - half_height) <= 0.0) {
      return InterpolateCrossingTime(time_ns[i], y1, time_ns[i + 1], y2, half_height);
    }
  }
  return time_ns.back();
}

double FindLevelCrossingOnRise(const std::vector<double>& time_ns,
                               const std::vector<double>& centered_samples,
                               std::size_t peak_index,
                               double level) {
  if (peak_index == 0) return time_ns.front();
  for (std::size_t i = peak_index; i > 0; --i) {
    const double y2 = centered_samples[i];
    const double y1 = centered_samples[i - 1];
    if ((y1 - level) * (y2 - level) <= 0.0) {
      return InterpolateCrossingTime(time_ns[i - 1], y1, time_ns[i], y2, level);
    }
  }
  return time_ns.front();
}

double FindLevelCrossingOnFall(const std::vector<double>& time_ns,
                               const std::vector<double>& centered_samples,
                               std::size_t peak_index,
                               double level) {
  if (peak_index + 1 >= centered_samples.size()) return time_ns.back();
  for (std::size_t i = peak_index; i + 1 < centered_samples.size(); ++i) {
    const double y1 = centered_samples[i];
    const double y2 = centered_samples[i + 1];
    if ((y1 - level) * (y2 - level) <= 0.0) {
      return InterpolateCrossingTime(time_ns[i], y1, time_ns[i + 1], y2, level);
    }
  }
  return time_ns.back();
}

}  // namespace

double ComputeSamplingDtNs(const std::vector<WaveformPoint>& waveform) {
  if (waveform.size() < 2) return 0.0;
  const double dt = waveform[1].time_ns - waveform[0].time_ns;
  return dt > 0.0 ? dt : 0.0;
}

std::vector<double> ExtractTimeAxisNs(const std::vector<WaveformPoint>& waveform) {
  return ExtractChannel(waveform, &WaveformPoint::time_ns);
}

std::vector<double> ExtractGasInducedCurrentA(const std::vector<WaveformPoint>& waveform) {
  return ExtractChannel(waveform, &WaveformPoint::gas_induced_current_A);
}

std::vector<double> ExtractDirectMuonImageCurrentA(const std::vector<WaveformPoint>& waveform) {
  return ExtractChannel(waveform, &WaveformPoint::direct_muon_image_current_A);
}

std::vector<double> ExtractTotalCurrentA(const std::vector<WaveformPoint>& waveform) {
  return ExtractChannel(waveform, &WaveformPoint::total_current_A);
}

std::vector<double> ExtractRawVoltageV(const std::vector<WaveformPoint>& waveform) {
  return ExtractChannel(waveform, &WaveformPoint::raw_voltage_V);
}

std::vector<double> ExtractShapedVoltageV(const std::vector<WaveformPoint>& waveform) {
  return ExtractChannel(waveform, &WaveformPoint::shaped_voltage_V);
}

std::vector<double> ExtractNoisyShapedVoltageV(const std::vector<WaveformPoint>& waveform) {
  return ExtractChannel(waveform, &WaveformPoint::noisy_shaped_voltage_V);
}

double ComputeBaselineMean(const std::vector<double>& samples, std::size_t n_baseline) {
  const std::size_t n = ChooseBaselineSamples(samples, n_baseline);
  return ComputeMean(samples, n);
}

double ComputeBaselineRms(const std::vector<double>& samples, std::size_t n_baseline,
                          double baseline_mean) {
  const std::size_t n = ChooseBaselineSamples(samples, n_baseline);
  return ComputeRms(samples, n, baseline_mean);
}

PulseMetrics ComputePulseMetrics(const std::vector<double>& time_ns,
                                 const std::vector<double>& samples,
                                 std::size_t baseline_samples) {
  PulseMetrics metrics{};
  if (time_ns.size() != samples.size()) {
    throw std::runtime_error("Time and sample vectors must have the same length.");
  }
  if (samples.empty()) {
    return metrics;
  }

  const std::size_t n_baseline = ChooseBaselineSamples(samples, baseline_samples);
  metrics.baseline_mean = ComputeMean(samples, n_baseline);
  metrics.baseline_rms = ComputeRms(samples, n_baseline, metrics.baseline_mean);

  auto max_it = std::max_element(samples.begin(), samples.end());
  auto min_it = std::min_element(samples.begin(), samples.end());
  const std::size_t max_index = static_cast<std::size_t>(std::distance(samples.begin(), max_it));
  const std::size_t min_index = static_cast<std::size_t>(std::distance(samples.begin(), min_it));

  metrics.peak_value = *max_it;
  metrics.peak_time_ns = time_ns[max_index];
  metrics.trough_value = *min_it;
  metrics.trough_time_ns = time_ns[min_index];

  const double peak_above_baseline = metrics.peak_value - metrics.baseline_mean;
  const double trough_below_baseline = metrics.trough_value - metrics.baseline_mean;

  const bool positive_pulse = std::abs(peak_above_baseline) >= std::abs(trough_below_baseline);
  const std::size_t abs_peak_index = positive_pulse ? max_index : min_index;
  const double signed_amplitude = positive_pulse ? peak_above_baseline : -trough_below_baseline;

  metrics.absolute_peak_value = std::abs(signed_amplitude);
  metrics.found_peak = metrics.absolute_peak_value > 0.0;

  double integral = 0.0;
  if (samples.size() >= 2) {
    for (std::size_t i = 0; i + 1 < samples.size(); ++i) {
      const double y1 = samples[i] - metrics.baseline_mean;
      const double y2 = samples[i + 1] - metrics.baseline_mean;
      integral += 0.5 * (y1 + y2) * (time_ns[i + 1] - time_ns[i]);
    }
  }
  metrics.integral_value = integral;

  if (!metrics.found_peak) {
    return metrics;
  }

  std::vector<double> centered(samples.size(), 0.0);
  for (std::size_t i = 0; i < samples.size(); ++i) {
    const double delta = samples[i] - metrics.baseline_mean;
    centered[i] = positive_pulse ? delta : -delta;
  }

  const double half_height = 0.5 * metrics.absolute_peak_value;
  const double t_left = FindHalfHeightCrossingLeft(time_ns, centered, abs_peak_index, half_height);
  const double t_right =
      FindHalfHeightCrossingRight(time_ns, centered, abs_peak_index, half_height);
  metrics.fwhm_ns = std::max(0.0, t_right - t_left);
  metrics.found_fwhm = metrics.fwhm_ns > 0.0;

  const double t10_rise =
      FindLevelCrossingOnRise(time_ns, centered, abs_peak_index, 0.1 * metrics.absolute_peak_value);
  const double t90_rise =
      FindLevelCrossingOnRise(time_ns, centered, abs_peak_index, 0.9 * metrics.absolute_peak_value);
  metrics.rise_time_10_90_ns = std::max(0.0, t90_rise - t10_rise);

  const double t90_fall =
      FindLevelCrossingOnFall(time_ns, centered, abs_peak_index, 0.9 * metrics.absolute_peak_value);
  const double t10_fall =
      FindLevelCrossingOnFall(time_ns, centered, abs_peak_index, 0.1 * metrics.absolute_peak_value);
  metrics.fall_time_90_10_ns = std::max(0.0, t10_fall - t90_fall);

  return metrics;
}

VisibilitySummary ClassifyVisibility(const PulseMetrics& metrics,
                                     const ScopeConfig& scope) {
  VisibilitySummary visibility{};
  visibility.signal_peak_V = metrics.peak_value;
  visibility.signal_abs_peak_V = metrics.absolute_peak_value;
  visibility.noise_rms_V = scope.noise_rms_V;
  visibility.snr = (scope.noise_rms_V > 0.0)
                       ? (metrics.absolute_peak_value / scope.noise_rms_V)
                       : (metrics.absolute_peak_value > 0.0
                              ? std::numeric_limits<double>::infinity()
                              : 0.0);
  visibility.passes_peak_threshold =
      metrics.absolute_peak_value >= scope.minimum_visible_peak_V;
  visibility.passes_snr_threshold = visibility.snr >= scope.minimum_visible_snr;
  visibility.visible =
      visibility.passes_peak_threshold && visibility.passes_snr_threshold;
  return visibility;
}

std::vector<double> ConvertCurrentToVoltage(const std::vector<double>& current_A,
                                            double termination_ohm) {
  std::vector<double> voltage;
  voltage.reserve(current_A.size());
  for (const double value : current_A) {
    voltage.push_back(value * termination_ohm);
  }
  return voltage;
}

std::vector<double> ApplySinglePoleLowPass(const std::vector<double>& input_samples,
                                           double dt_ns,
                                           double bandwidth_Hz) {
  if (input_samples.empty()) return {};
  if (dt_ns <= 0.0 || bandwidth_Hz <= 0.0) return input_samples;

  const double dt_s = dt_ns * kNsToS;
  const double tau_s = 1.0 / (2.0 * kPi * bandwidth_Hz);
  const double alpha = dt_s / (tau_s + dt_s);

  std::vector<double> output(input_samples.size(), 0.0);
  output.front() = input_samples.front();
  for (std::size_t i = 1; i < input_samples.size(); ++i) {
    output[i] = output[i - 1] + alpha * (input_samples[i] - output[i - 1]);
  }
  return output;
}

std::vector<double> AddDeterministicGaussianNoise(const std::vector<double>& input_samples,
                                                  double noise_rms_V,
                                                  std::uint64_t seed) {
  if (input_samples.empty()) return {};
  if (noise_rms_V <= 0.0) return input_samples;

  std::mt19937_64 rng(seed);
  std::normal_distribution<double> gauss(0.0, noise_rms_V);

  std::vector<double> noisy;
  noisy.reserve(input_samples.size());
  for (const double value : input_samples) {
    noisy.push_back(value + gauss(rng));
  }
  return noisy;
}

std::vector<double> BuildDirectMuonImageCurrentEstimate(
    const std::vector<double>& time_ns,
    double peak_current_A,
    double sigma_ns,
    double center_ns) {
  std::vector<double> current;
  current.reserve(time_ns.size());

  if (sigma_ns <= 0.0) {
    current.assign(time_ns.size(), 0.0);
    return current;
  }

  const double inv_two_sigma2 = 1.0 / (2.0 * sigma_ns * sigma_ns);
  for (const double t_ns : time_ns) {
    const double dt = t_ns - center_ns;
    current.push_back(peak_current_A * std::exp(-dt * dt * inv_two_sigma2));
  }
  return current;
}

void PopulateScopeWaveform(const ScopeConfig& scope,
                           std::vector<WaveformPoint>* waveform,
                           std::uint64_t noise_seed) {
  if (waveform == nullptr) {
    throw std::runtime_error("PopulateScopeWaveform received null waveform pointer.");
  }
  if (waveform->empty()) return;

  const std::vector<double> total_current = ExtractTotalCurrentA(*waveform);
  const std::vector<double> raw_voltage =
      ConvertCurrentToVoltage(total_current, scope.termination_ohm);
  const double dt_ns = ComputeSamplingDtNs(*waveform);

  const std::vector<double> shaped_voltage =
      scope.use_single_pole_lowpass
          ? ApplySinglePoleLowPass(raw_voltage, dt_ns, scope.analog_bandwidth_Hz)
          : raw_voltage;

  const std::vector<double> noisy_voltage =
      scope.add_noise_for_waveform_output
          ? AddDeterministicGaussianNoise(shaped_voltage, scope.noise_rms_V, noise_seed)
          : shaped_voltage;

  for (std::size_t i = 0; i < waveform->size(); ++i) {
    (*waveform)[i].raw_voltage_V = raw_voltage[i];
    (*waveform)[i].shaped_voltage_V = shaped_voltage[i];
    (*waveform)[i].noisy_shaped_voltage_V = noisy_voltage[i];
  }
}

PulseMetrics ComputeGasCurrentMetrics(const std::vector<WaveformPoint>& waveform) {
  return ComputePulseMetrics(ExtractTimeAxisNs(waveform), ExtractGasInducedCurrentA(waveform));
}

PulseMetrics ComputeTotalCurrentMetrics(const std::vector<WaveformPoint>& waveform) {
  return ComputePulseMetrics(ExtractTimeAxisNs(waveform), ExtractTotalCurrentA(waveform));
}

PulseMetrics ComputeRawVoltageMetrics(const std::vector<WaveformPoint>& waveform) {
  return ComputePulseMetrics(ExtractTimeAxisNs(waveform), ExtractRawVoltageV(waveform));
}

PulseMetrics ComputeShapedVoltageMetrics(const std::vector<WaveformPoint>& waveform) {
  return ComputePulseMetrics(ExtractTimeAxisNs(waveform), ExtractShapedVoltageV(waveform));
}

PulseMetrics ComputeNoisyShapedVoltageMetrics(const std::vector<WaveformPoint>& waveform) {
  return ComputePulseMetrics(ExtractTimeAxisNs(waveform), ExtractNoisyShapedVoltageV(waveform));
}

VisibilitySummary ComputeVisibilityFromWaveform(const std::vector<WaveformPoint>& waveform,
                                                const ScopeConfig& scope) {
  const PulseMetrics shaped_metrics = scope.classify_on_shaped_waveform
                                          ? ComputeNoisyShapedVoltageMetrics(waveform)
                                          : ComputeRawVoltageMetrics(waveform);
  return ClassifyVisibility(shaped_metrics, scope);
}

}  // namespace gcss