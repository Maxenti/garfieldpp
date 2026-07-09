#ifndef GARFIELD_COSMIC_SCOPE_SCAN_PRESETS_HH
#define GARFIELD_COSMIC_SCOPE_SCAN_PRESETS_HH

#include <cstddef>
#include <string>
#include <vector>

#include "types.hh"

namespace gcss {

// Preset registry construction / access.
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

// Scan helpers.
std::vector<double> BuildVoltageGrid(const ScanConfig& scan);

// Wire geometry / field helpers.
double ComputeWireCoreRadiusCm(const WirePreset& wire);
double ComputeWireOuterRadiusCm(const WirePreset& wire);
double ComputeWireSurfaceFieldVPerCm(const WirePreset& wire,
                                     double voltage_V,
                                     double outer_radius_cm);
double ComputeWireSurfaceFieldKVPerCm(const WirePreset& wire,
                                      double voltage_V,
                                      double outer_radius_cm);

// Geometry wire-role helpers.
std::size_t CountWiresWithRole(const GeometryPreset& geometry,
                               const std::string& role);
const WireInstance* FindFirstWireWithRole(const GeometryPreset& geometry,
                                          const std::string& role);
std::vector<const WireInstance*> FindAllWiresWithRole(
    const GeometryPreset& geometry,
    const std::string& role);

// Direct wire lookup helpers.
const WireInstance* FindWireByLabel(const GeometryPreset& geometry,
                                    const std::string& label);
bool HasWireLabel(const GeometryPreset& geometry,
                  const std::string& label);

// Sense-wire helpers.
//
// Backward-compatible single-sense helpers are kept as-is.
// For multisense geometries, prefer GetSenseWires(...) and the
// primary-readout helpers below.
std::vector<const WireInstance*> GetSenseWires(const GeometryPreset& geometry);
std::size_t CountSenseWires(const GeometryPreset& geometry);
const WireInstance& GetSenseWireOrThrow(const GeometryPreset& geometry);
const WirePreset& GetSenseWirePresetOrThrow(const GeometryPreset& geometry);

// Readout-channel helpers.
//
// These are intended to support geometries with multiple sense wires that may
// all be physically present, while still allowing one designated "primary"
// readout for backward compatibility.
//
// Expected conventions:
// - geometry.metadata["primary_readout_wire_label"] may name one preferred
//   readout channel.
// - geometry.metadata["readout_wire_labels"] may contain a comma-separated
//   list of readout-capable wire labels.
// - if neither metadata entry is present, callers may fall back to the set of
//   wires with role == "sense", depending on policy implemented in presets.cc.
bool HasPrimaryReadoutWireLabel(const GeometryPreset& geometry);
std::string GetPrimaryReadoutWireLabelOrThrow(const GeometryPreset& geometry);
std::string GetPrimaryReadoutWireLabelOrDefault(
    const GeometryPreset& geometry,
    const std::string& fallback = "");

const WireInstance* FindPrimaryReadoutWire(const GeometryPreset& geometry);
const WireInstance& GetPrimaryReadoutWireOrThrow(const GeometryPreset& geometry);
const WirePreset& GetPrimaryReadoutWirePresetOrThrow(
    const GeometryPreset& geometry);

std::vector<std::string> GetReadoutWireLabels(const GeometryPreset& geometry);
std::vector<const WireInstance*> GetReadoutWires(const GeometryPreset& geometry);
std::size_t CountReadoutWires(const GeometryPreset& geometry);

// Transport-mode helpers.
std::string ToString(ElectronTransportMode mode);
bool IsValidElectronTransportModeName(const std::string& name);
ElectronTransportMode ParseElectronTransportMode(const std::string& name);

// Naming helpers.
std::string CanonicalVoltageTag(double voltage_V);
std::string CanonicalRunId(const RunConfig& config);

}  // namespace gcss

#endif  // GARFIELD_COSMIC_SCOPE_SCAN_PRESETS_HH