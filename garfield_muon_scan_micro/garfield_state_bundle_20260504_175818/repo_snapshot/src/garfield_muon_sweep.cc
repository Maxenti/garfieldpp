// FILE: src/garfield_muon_sweep.cc
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "Garfield/ComponentAnalyticField.hh"
#include "Garfield/Sensor.hh"

#include "muon_scan_io.hh"
#include "muon_scan_presets.hh"
#include "muon_scan_types.hh"

namespace MuonScan {

namespace {
constexpr double kEChargeC = 1.602176634e-19;
constexpr double kCLightMPerS = 299792458.0;

std::string VoltageStem(const int voltage_V) {
  std::ostringstream ss;
  ss << "voltage_" << std::setw(4) << std::setfill('0') << voltage_V << "V";
  return ss.str();
}

bool ParseArgValue(const std::string& arg, const std::string& key, std::string& value) {
  const std::string prefix = key + "=";
  if (arg.rfind(prefix, 0) == 0) {
    value = arg.substr(prefix.size());
    return true;
  }
  return false;
}

}  // namespace

double UmToM(const double x_um) { return x_um * 1.e-6; }
double MmToM(const double x_mm) { return x_mm * 1.e-3; }
double CmToM(const double x_cm) { return x_cm * 1.e-2; }

double EffectiveWireDiameterUm(const WirePreset& wire) {
  return wire.core_diameter_um + 2.0 * wire.coating_thickness_um;
}

double EffectiveWireRadiusM(const WirePreset& wire) {
  return 0.5 * UmToM(EffectiveWireDiameterUm(wire));
}

double SafeLogRatio(const double b_m, const double a_m) {
  if (a_m <= 0.0) {
    throw std::runtime_error("Effective wire radius must be > 0.");
  }
  if (b_m <= a_m) {
    throw std::runtime_error("Effective outer radius must be > wire radius.");
  }
  return std::log(b_m / a_m);
}

double DepositedEnergyMeV(const GasPreset& gas, const double path_length_cm) {
  return gas.muon_mass_stopping_power_MeV_cm2_per_g *
         gas.density_g_per_cm3 *
         path_length_cm;
}

double IonPairsCreated(const GasPreset& gas, const double path_length_cm) {
  if (gas.density_g_per_cm3 <= 0.0 || path_length_cm <= 0.0) return 0.0;
  return DepositedEnergyMeV(gas, path_length_cm) * 1.e6 / gas.w_eV_per_pair;
}

double CreatedChargeC(const double n_pairs) {
  return n_pairs * kEChargeC;
}

double SurfaceFieldVPerM(const double delta_v_V, const double wire_radius_m, const double ln_b_over_a) {
  if (wire_radius_m <= 0.0) throw std::runtime_error("Wire radius must be > 0.");
  return delta_v_V / (wire_radius_m * ln_b_over_a);
}

double DirectMuonPeakCurrentA(const double muon_beta, const double closest_approach_m, const double ln_b_over_a) {
  if (closest_approach_m <= 0.0) throw std::runtime_error("Closest approach must be > 0.");
  const double v = muon_beta * kCLightMPerS;
  return kEChargeC * v / (2.0 * closest_approach_m * ln_b_over_a);
}

double DirectMuonTimescaleS(const double muon_beta, const double closest_approach_m) {
  if (closest_approach_m <= 0.0) throw std::runtime_error("Closest approach must be > 0.");
  const double v = muon_beta * kCLightMPerS;
  return closest_approach_m / v;
}

double ScopeBandwidthHzFromTimescale(const double timescale_s) {
  if (timescale_s <= 0.0) return std::numeric_limits<double>::infinity();
  return 0.35 / timescale_s;
}

std::vector<WaveformPoint> BuildDirectMuonWaveform(
    const double muon_beta,
    const double closest_approach_m,
    const double ln_b_over_a,
    const double termination_ohm,
    const double t_min_ns,
    const double t_max_ns,
    const double t_step_ns) {
  if (t_step_ns <= 0.0) throw std::runtime_error("t_step_ns must be > 0.");

  const double v = muon_beta * kCLightMPerS;
  const double t_min_s = t_min_ns * 1.e-9;
  const double t_max_s = t_max_ns * 1.e-9;
  const double t_step_s = t_step_ns * 1.e-9;

  std::vector<WaveformPoint> wf;
  const int n_steps = static_cast<int>(std::floor((t_max_s - t_min_s) / t_step_s)) + 1;
  wf.reserve(std::max(n_steps, 0));

  for (int i = 0; i < n_steps; ++i) {
    const double t_s = t_min_s + i * t_step_s;
    const double denom = (closest_approach_m * closest_approach_m) + (v * v * t_s * t_s);
    const double i_A = -kEChargeC * v * v * t_s / (denom * ln_b_over_a);
    const double v_term_V = i_A * termination_ohm;
    wf.push_back(WaveformPoint{t_s * 1.e9, i_A, v_term_V});
  }

  return wf;
}

RunSummary BuildRunSummary(
    const WirePreset& wire,
    const GasPreset& gas,
    const SweepConfig& cfg,
    const double wire_voltage_V) {
  RunSummary s;
  s.tag = wire.name + "__" + gas.name + "__" + VoltageStem(static_cast<int>(wire_voltage_V));
  s.wire_name = wire.name;
  s.gas_name = gas.name;

  s.wire_core_diameter_um = wire.core_diameter_um;
  s.coating_thickness_um = wire.coating_thickness_um;
  s.effective_wire_diameter_um = EffectiveWireDiameterUm(wire);
  s.effective_outer_radius_mm = cfg.effective_outer_radius_mm;
  s.muon_closest_approach_mm = cfg.muon_closest_approach_mm;
  s.muon_path_length_cm = cfg.muon_path_length_cm;
  s.wire_voltage_V = wire_voltage_V;
  s.outer_reference_voltage_V = cfg.outer_reference_voltage_V;
  s.termination_ohm = cfg.termination_ohm;
  s.muon_beta = cfg.muon_beta;

  s.gas_density_g_per_cm3 = gas.density_g_per_cm3;
  s.w_eV_per_pair = gas.w_eV_per_pair;
  s.muon_mass_stopping_power_MeV_cm2_per_g = gas.muon_mass_stopping_power_MeV_cm2_per_g;
  s.primary_cluster_density_per_cm = gas.primary_cluster_density_per_cm;

  const double wire_radius_m = EffectiveWireRadiusM(wire);
  const double wire_radius_um = 0.5 * s.effective_wire_diameter_um;
  const double outer_radius_m = MmToM(cfg.effective_outer_radius_mm);
  const double closest_approach_m = MmToM(cfg.muon_closest_approach_mm);
  const double ln_b_over_a = SafeLogRatio(outer_radius_m, wire_radius_m);
  const double delta_v_V = wire_voltage_V - cfg.outer_reference_voltage_V;

  s.wire_radius_um = wire_radius_um;
  s.ln_b_over_a = ln_b_over_a;
  s.delta_v_V = delta_v_V;
  s.wire_surface_field_V_per_m = SurfaceFieldVPerM(delta_v_V, wire_radius_m, ln_b_over_a);
  s.wire_surface_field_kV_per_cm = s.wire_surface_field_V_per_m / 1.e5;

  s.deposited_energy_MeV = DepositedEnergyMeV(gas, cfg.muon_path_length_cm);
  s.primary_clusters_mean = gas.primary_cluster_density_per_cm * cfg.muon_path_length_cm;
  s.ion_pairs_created_mean = IonPairsCreated(gas, cfg.muon_path_length_cm);
  s.electrons_created_mean = s.ion_pairs_created_mean;
  s.created_charge_C = CreatedChargeC(s.ion_pairs_created_mean);
  s.created_charge_fC = s.created_charge_C * 1.e15;

  s.peak_current_A = DirectMuonPeakCurrentA(cfg.muon_beta, closest_approach_m, ln_b_over_a);
  s.peak_current_nA = s.peak_current_A * 1.e9;
  s.timescale_s = DirectMuonTimescaleS(cfg.muon_beta, closest_approach_m);
  s.timescale_ps = s.timescale_s * 1.e12;
  s.peak_voltage_into_termination_V = s.peak_current_A * cfg.termination_ohm;
  s.peak_voltage_into_termination_uV = s.peak_voltage_into_termination_V * 1.e6;
  s.minimum_scope_bandwidth_Hz = ScopeBandwidthHzFromTimescale(s.timescale_s);
  s.minimum_scope_bandwidth_GHz = s.minimum_scope_bandwidth_Hz / 1.e9;

  if (std::abs(delta_v_V) < 1.e-15) {
    s.collected_gas_charge_C = 0.0;
    s.collected_gas_charge_fC = 0.0;
    s.rough_voltage_into_termination_V = 0.0;
    s.rough_voltage_into_termination_uV = 0.0;
    s.gas_signal_note =
        "Zero field: ionization is created in gas, but no coherent drift/collection pulse is expected; "
        "ordinary collected gas signal treated as effectively zero.";
  } else {
    s.collected_gas_charge_C = 0.0;
    s.collected_gas_charge_fC = 0.0;
    s.rough_voltage_into_termination_V = 0.0;
    s.rough_voltage_into_termination_uV = 0.0;
    s.gas_signal_note =
        "Nonzero field requested, but this sweep reproduces the hand-calculation outputs only. "
        "It does not yet model gas drift collection or avalanche gain.";
  }

  s.practical_reason =
      "Direct image pulse is geometry-dominated and extremely fast; created gas charge depends on gas/path length, "
      "not on voltage in this hand-estimate scaffold.";

  return s;
}

}  // namespace MuonScan

int main(int argc, char* argv[]) {
  using namespace MuonScan;

  SweepConfig cfg;

  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    std::string value;

    if (ParseArgValue(arg, "--output-root", value)) cfg.output_root = value;
    else if (ParseArgValue(arg, "--effective-outer-radius-mm", value)) cfg.effective_outer_radius_mm = std::stod(value);
    else if (ParseArgValue(arg, "--muon-closest-approach-mm", value)) cfg.muon_closest_approach_mm = std::stod(value);
    else if (ParseArgValue(arg, "--muon-path-length-cm", value)) cfg.muon_path_length_cm = std::stod(value);
    else if (ParseArgValue(arg, "--outer-reference-voltage-V", value)) cfg.outer_reference_voltage_V = std::stod(value);
    else if (ParseArgValue(arg, "--termination-ohm", value)) cfg.termination_ohm = std::stod(value);
    else if (ParseArgValue(arg, "--muon-beta", value)) cfg.muon_beta = std::stod(value);
    else if (ParseArgValue(arg, "--voltage-min-V", value)) cfg.voltage_min_V = std::stoi(value);
    else if (ParseArgValue(arg, "--voltage-max-V", value)) cfg.voltage_max_V = std::stoi(value);
    else if (ParseArgValue(arg, "--voltage-step-V", value)) cfg.voltage_step_V = std::stoi(value);
    else if (ParseArgValue(arg, "--t-min-ns", value)) cfg.t_min_ns = std::stod(value);
    else if (ParseArgValue(arg, "--t-max-ns", value)) cfg.t_max_ns = std::stod(value);
    else if (ParseArgValue(arg, "--t-step-ns", value)) cfg.t_step_ns = std::stod(value);
    else {
      std::cerr << "Unknown argument: " << arg << "\n";
      return 1;
    }
  }

  if (cfg.voltage_step_V <= 0) {
    std::cerr << "voltage-step-V must be > 0\n";
    return 1;
  }
  if (cfg.voltage_max_V < cfg.voltage_min_V) {
    std::cerr << "voltage-max-V must be >= voltage-min-V\n";
    return 1;
  }

  if (!EnsureDirectory(cfg.output_root)) {
    std::cerr << "Failed to create output root: " << cfg.output_root << "\n";
    return 1;
  }

  const std::string manifest_path = JoinPath(cfg.output_root, "manifest.csv");
  if (!WriteManifestCsvHeader(manifest_path)) {
    std::cerr << "Failed to create manifest: " << manifest_path << "\n";
    return 1;
  }

  const auto wire_presets = GetWirePresets();
  const auto gas_presets = GetGasPresets();

  int n_runs = 0;

  for (const auto& wire : wire_presets) {
    for (const auto& gas : gas_presets) {
      const std::string combo_dir = JoinPath(JoinPath(cfg.output_root, wire.name), gas.name);
      if (!EnsureDirectory(combo_dir)) {
        std::cerr << "Failed to create directory: " << combo_dir << "\n";
        return 1;
      }

      // Garfield-linked geometry scaffold for future extension.
      // The direct pulse values written by this program are still the analytic hand-estimate outputs.
      Garfield::ComponentAnalyticField cmp;
      Garfield::Sensor sensor;
      const double wire_radius_cm = 0.5 * EffectiveWireDiameterUm(wire) * 1.e-4;
      const double outer_radius_cm = cfg.effective_outer_radius_mm * 0.1;
      cmp.AddWire(0.0, 0.0, 2.0 * wire_radius_cm, 0.0, "s");
      cmp.AddTube(outer_radius_cm, cfg.outer_reference_voltage_V, 0, "tube");
      sensor.AddComponent(&cmp);
      sensor.AddElectrode(&cmp, "s");
      sensor.SetTimeWindow(cfg.t_min_ns, cfg.t_step_ns,
                           static_cast<int>((cfg.t_max_ns - cfg.t_min_ns) / cfg.t_step_ns) + 1);

      for (int voltage_V = cfg.voltage_min_V; voltage_V <= cfg.voltage_max_V; voltage_V += cfg.voltage_step_V) {
        const auto summary = BuildRunSummary(wire, gas, cfg, static_cast<double>(voltage_V));
        const auto waveform = BuildDirectMuonWaveform(
            cfg.muon_beta,
            MmToM(cfg.muon_closest_approach_mm),
            summary.ln_b_over_a,
            cfg.termination_ohm,
            cfg.t_min_ns,
            cfg.t_max_ns,
            cfg.t_step_ns);

        const std::string stem = VoltageStem(voltage_V);
        const std::string json_path = JoinPath(combo_dir, stem + ".json");
        const std::string csv_path = JoinPath(combo_dir, stem + ".csv");
        const std::string waveform_csv_path = JoinPath(combo_dir, stem + "_waveform.csv");

        if (!WriteSummaryJson(json_path, summary)) {
          std::cerr << "Failed to write JSON: " << json_path << "\n";
          return 1;
        }
        if (!WriteSummaryCsv(csv_path, summary)) {
          std::cerr << "Failed to write CSV: " << csv_path << "\n";
          return 1;
        }
        if (!WriteWaveformCsv(waveform_csv_path, waveform)) {
          std::cerr << "Failed to write waveform CSV: " << waveform_csv_path << "\n";
          return 1;
        }
        if (!AppendManifestCsvRow(manifest_path, summary, json_path, csv_path, waveform_csv_path)) {
          std::cerr << "Failed to append manifest row.\n";
          return 1;
        }

        ++n_runs;
      }
    }
  }

  std::cout << "Done. Wrote " << n_runs << " runs under: " << cfg.output_root << "\n";
  std::cout << "Manifest: " << manifest_path << "\n";
  return 0;
}