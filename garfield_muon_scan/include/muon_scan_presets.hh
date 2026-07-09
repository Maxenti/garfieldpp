// FILE: include/muon_scan_presets.hh
#ifndef MUON_SCAN_PRESETS_HH
#define MUON_SCAN_PRESETS_HH

#include "muon_scan_types.hh"

namespace MuonScan {

std::vector<WirePreset> GetWirePresets();
std::vector<GasPreset> GetGasPresets();

}  // namespace MuonScan

#endif