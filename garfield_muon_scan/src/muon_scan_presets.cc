// FILE: src/muon_scan_presets.cc
#include "muon_scan_presets.hh"

namespace MuonScan {

std::vector<WirePreset> GetWirePresets() {
  return {
      {
          "25um_carbon_fiber",
          25.0,
          0.0,
          "25 um carbon-fiber core, uncoated",
      },
      {
          "20um_tungsten_0p3um_gold",
          20.0,
          0.3,
          "20 um tungsten core with 0.3 um gold coating",
      },
      {
          "7p7um_carbon_fiber_0p3um_nickel",
          7.7,
          0.3,
          "7.7 um carbon-fiber core with 0.3 um nickel coating",
      },
  };
}

std::vector<GasPreset> GetGasPresets() {
  return {
      {
          "air",
          1.20479e-3,
          33.97,
          1.72,
          15.0,
          "Dry-air, conservative hand-estimate defaults",
      },
      {
          "75Ar25CO2",
          1.78e-3,
          27.0,
          1.75,
          25.0,
          "Engineering-default 75/25 Ar/CO2 placeholders for hand-estimate scans",
      },
  };
}

}  // namespace MuonScan