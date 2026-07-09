#ifndef GARFIELD_COSMIC_SCOPE_SCAN_PRESETS_HH
#define GARFIELD_COSMIC_SCOPE_SCAN_PRESETS_HH

#include <string>
#include <vector>

#include "types.hh"

namespace gcss {

std::vector<WirePreset> BuildDefaultWirePresets();
std::vector<GasPreset> BuildDefaultGasPresets();
std::vector<GeometryPreset> BuildDefaultGeometryPresets();

const WirePreset& GetWirePreset(const std::string& name);
const GasPreset& GetGasPreset(const std::string& name);
const GeometryPreset& GetGeometryPreset(const std::string& name);

bool HasWirePreset(const std::string& name);
bool HasGasPreset(const std::string& name);
bool HasGeometryPreset(const std::string& name);

std::vector<std::string> ListWirePresetNames();
std::vector<std::string> ListGasPresetNames();
std::vector<std::string> ListGeometryPresetNames();

std::vector<double> BuildVoltageGrid(const ScanConfig& scan);

double ComputeWireCoreRadiusCm(const WirePreset& wire);
double ComputeWireOuterRadiusCm(const WirePreset& wire);
double ComputeWireSurfaceFieldVPerCm(const WirePreset& wire, double voltage_V,
                                     double outer_radius_cm);
double ComputeWireSurfaceFieldKVPerCm(const WirePreset& wire, double voltage_V,
                                      double outer_radius_cm);

std::size_t CountWiresWithRole(const GeometryPreset& geometry,
                               const std::string& role);
const WireInstance* FindFirstWireWithRole(const GeometryPreset& geometry,
                                          const std::string& role);
const WireInstance& GetSenseWireOrThrow(const GeometryPreset& geometry);
const WirePreset& GetSenseWirePresetOrThrow(const GeometryPreset& geometry);

std::string ToString(ElectronTransportMode mode);
bool IsValidElectronTransportModeName(const std::string& name);
ElectronTransportMode ParseElectronTransportMode(const std::string& name);

std::string CanonicalVoltageTag(double voltage_V);
std::string CanonicalRunId(const RunConfig& config);

}  // namespace gcss

#endif  // GARFIELD_COSMIC_SCOPE_SCAN_PRESETS_HH