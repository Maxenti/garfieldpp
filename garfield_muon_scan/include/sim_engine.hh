#ifndef GARFIELD_COSMIC_SCOPE_SCAN_SIM_ENGINE_HH
#define GARFIELD_COSMIC_SCOPE_SCAN_SIM_ENGINE_HH

#include <vector>

#include "types.hh"

namespace gcss {

TrackWindow ComputeSafeTrackWindow(const GeometryPreset& geometry,
                                   const TrackConfig& track);

double EstimateCreatedPairsAnalytic(const GasPreset& gas,
                                    double deposited_energy_eV);

double EstimateCreatedChargeAnalytic(const GasPreset& gas,
                                     double deposited_energy_eV);

double ComputeDepositedEnergyEstimateEV(const GasPreset& gas,
                                        double track_length_cm);

RunSummary RunSingleSimulation(const RunConfig& config,
                               std::vector<WaveformPoint>* waveform);

void FinalizeDerivedQuantities(RunSummary* summary);
void FinalizeOutputPaths(RunSummary* summary);
void FinalizeMetricsAndVisibility(RunSummary* summary,
                                  const std::vector<WaveformPoint>& waveform);

std::vector<WaveformPoint> BuildEmptyWaveform(const SignalConfig& signal);

}  // namespace gcss

#endif  // GARFIELD_COSMIC_SCOPE_SCAN_SIM_ENGINE_HH