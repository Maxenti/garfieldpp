#ifndef GARFIELD_COSMIC_SCOPE_SCAN_SCOPE_MODEL_HH
#define GARFIELD_COSMIC_SCOPE_SCAN_SCOPE_MODEL_HH

#include <vector>

#include "types.hh"

namespace gcss {

double ComputeSamplingDtNs(const std::vector<WaveformPoint>& waveform);

std::vector<double> ExtractTimeAxisNs(const std::vector<WaveformPoint>& waveform);
std::vector<double> ExtractGasInducedCurrentA(const std::vector<WaveformPoint>& waveform);
std::vector<double> ExtractDirectMuonImageCurrentA(const std::vector<WaveformPoint>& waveform);
std::vector<double> ExtractTotalCurrentA(const std::vector<WaveformPoint>& waveform);
std::vector<double> ExtractRawVoltageV(const std::vector<WaveformPoint>& waveform);
std::vector<double> ExtractShapedVoltageV(const std::vector<WaveformPoint>& waveform);
std::vector<double> ExtractNoisyShapedVoltageV(const std::vector<WaveformPoint>& waveform);

double ComputeBaselineMean(const std::vector<double>& samples, std::size_t n_baseline);
double ComputeBaselineRms(const std::vector<double>& samples, std::size_t n_baseline,
                          double baseline_mean);

PulseMetrics ComputePulseMetrics(const std::vector<double>& time_ns,
                                 const std::vector<double>& samples,
                                 std::size_t baseline_samples = 0);

VisibilitySummary ClassifyVisibility(const PulseMetrics& metrics,
                                     const ScopeConfig& scope);

std::vector<double> ConvertCurrentToVoltage(const std::vector<double>& current_A,
                                            double termination_ohm);

std::vector<double> ApplySinglePoleLowPass(const std::vector<double>& input_samples,
                                           double dt_ns,
                                           double bandwidth_Hz);

std::vector<double> AddDeterministicGaussianNoise(const std::vector<double>& input_samples,
                                                  double noise_rms_V,
                                                  std::uint64_t seed);

std::vector<double> BuildDirectMuonImageCurrentEstimate(
    const std::vector<double>& time_ns,
    double peak_current_A,
    double sigma_ns,
    double center_ns);

void PopulateScopeWaveform(const ScopeConfig& scope,
                           std::vector<WaveformPoint>* waveform,
                           std::uint64_t noise_seed);

PulseMetrics ComputeGasCurrentMetrics(const std::vector<WaveformPoint>& waveform);
PulseMetrics ComputeTotalCurrentMetrics(const std::vector<WaveformPoint>& waveform);
PulseMetrics ComputeRawVoltageMetrics(const std::vector<WaveformPoint>& waveform);
PulseMetrics ComputeShapedVoltageMetrics(const std::vector<WaveformPoint>& waveform);
PulseMetrics ComputeNoisyShapedVoltageMetrics(const std::vector<WaveformPoint>& waveform);

VisibilitySummary ComputeVisibilityFromWaveform(const std::vector<WaveformPoint>& waveform,
                                                const ScopeConfig& scope);

}  // namespace gcss

#endif  // GARFIELD_COSMIC_SCOPE_SCAN_SCOPE_MODEL_HH