#ifndef GARFIELD_COSMIC_SCOPE_SCAN_SIM_ENGINE_HH
#define GARFIELD_COSMIC_SCOPE_SCAN_SIM_ENGINE_HH

#include <string>
#include <utility>
#include <vector>

#include "types.hh"

namespace gcss {

// Compute the maximum safe in-gas segment for the configured track through the
// current detector volume.
TrackWindow ComputeSafeTrackWindow(const GeometryPreset& geometry,
                                   const TrackConfig& track);

// Simple analytic ionization estimates used for derived quantities / fallback
// reporting.
double EstimateCreatedPairsAnalytic(const GasPreset& gas,
                                    double deposited_energy_eV);

double EstimateCreatedChargeAnalytic(const GasPreset& gas,
                                     double deposited_energy_eV);

double ComputeDepositedEnergyEstimateEV(const GasPreset& gas,
                                        double track_length_cm);

// Resolve the active readout-capable wires for this run after applying the
// RunConfig::readout contract and any geometry metadata overrides.
std::vector<const WireInstance*> ResolveActiveReadoutWires(
    const RunConfig& config);

// Resolve the primary readout wire for this run after applying the
// RunConfig::readout contract and any geometry metadata overrides.
const WireInstance& ResolvePrimaryReadoutWire(const RunConfig& config);

// Main simulation entry point.
//
// The implementation may execute serially or use the parallel settings in
// RunConfig::parallel. The public API remains the same regardless of the
// internal execution model.
RunSummary RunSingleSimulation(const RunConfig& config,
                               std::vector<WaveformPoint>* waveform);

// Finalization helpers used by the simulation engine and output layer.

// Finalize primary/backward-compatible derived quantities. After multisense
// support, these headline fields should correspond to the PRIMARY readout.
void FinalizeDerivedQuantities(RunSummary* summary);

// Finalize output paths for backward-compatible headline outputs and any
// per-channel artifacts that are available.
void FinalizeOutputPaths(RunSummary* summary);

// Finalize primary/backward-compatible metrics and visibility from the
// headline waveform. After multisense support, these headline fields should
// correspond to the PRIMARY readout.
void FinalizeMetricsAndVisibility(RunSummary* summary,
                                  const std::vector<WaveformPoint>& waveform);

// Finalize per-channel summaries for active readout wires.
void FinalizeReadoutChannels(RunSummary* summary);

// Finalize run-level reductions across the active readout channels, including
// primary-channel headline values, any-visible, max-signal channel, and
// visible-channel counts.
void FinalizeMultiReadoutSummary(RunSummary* summary);

// Build a zero-initialized waveform on the requested time grid.
std::vector<WaveformPoint> BuildEmptyWaveform(const SignalConfig& signal);

// Build zero-initialized waveform grids for each requested active readout
// channel label using the same signal time grid.
std::vector<std::pair<std::string, std::vector<WaveformPoint>>>
BuildEmptyWaveformsByChannel(const SignalConfig& signal,
                             const std::vector<std::string>& channel_labels);

}  // namespace gcss

#endif  // GARFIELD_COSMIC_SCOPE_SCAN_SIM_ENGINE_HH