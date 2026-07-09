// FILE: include/muon_scan_types.hh
#ifndef MUON_SCAN_TYPES_HH
#define MUON_SCAN_TYPES_HH

#include <string>
#include <vector>

namespace MuonScan {

struct WirePreset {
  std::string name;
  double core_diameter_um = 0.0;
  double coating_thickness_um = 0.0;  // radial coating thickness
  std::string material_note;
};

struct GasPreset {
  std::string name;
  double density_g_per_cm3 = 0.0;
  double w_eV_per_pair = 0.0;
  double muon_mass_stopping_power_MeV_cm2_per_g = 0.0;
  double primary_cluster_density_per_cm = 0.0;
  std::string gas_note;
};

struct SweepConfig {
  std::string output_root = "sweep_outputs";
  double effective_outer_radius_mm = 5.0;
  double muon_closest_approach_mm = 1.0;
  double muon_path_length_cm = 1.0;
  double outer_reference_voltage_V = 0.0;
  double termination_ohm = 50.0;
  double muon_beta = 0.998;

  int voltage_min_V = 0;
  int voltage_max_V = 3000;
  int voltage_step_V = 50;

  double t_min_ns = -0.05;
  double t_max_ns = +0.05;
  double t_step_ns = 0.0005;  // 0.5 ps
};

struct WaveformPoint {
  double t_ns = 0.0;
  double i_A = 0.0;
  double v_term_V = 0.0;
};

struct RunSummary {
  // Metadata
  std::string tag;
  std::string wire_name;
  std::string gas_name;

  // Inputs
  double wire_core_diameter_um = 0.0;
  double coating_thickness_um = 0.0;
  double effective_wire_diameter_um = 0.0;
  double effective_outer_radius_mm = 0.0;
  double muon_closest_approach_mm = 0.0;
  double muon_path_length_cm = 0.0;
  double wire_voltage_V = 0.0;
  double outer_reference_voltage_V = 0.0;
  double termination_ohm = 0.0;
  double muon_beta = 0.0;

  double gas_density_g_per_cm3 = 0.0;
  double w_eV_per_pair = 0.0;
  double muon_mass_stopping_power_MeV_cm2_per_g = 0.0;
  double primary_cluster_density_per_cm = 0.0;

  // Derived geometry/electrostatics
  double wire_radius_um = 0.0;
  double ln_b_over_a = 0.0;
  double delta_v_V = 0.0;
  double wire_surface_field_V_per_m = 0.0;
  double wire_surface_field_kV_per_cm = 0.0;

  // Muon ionization
  double deposited_energy_MeV = 0.0;
  double primary_clusters_mean = 0.0;
  double ion_pairs_created_mean = 0.0;
  double electrons_created_mean = 0.0;
  double created_charge_C = 0.0;
  double created_charge_fC = 0.0;

  // Direct muon image pulse
  double peak_current_A = 0.0;
  double peak_current_nA = 0.0;
  double timescale_s = 0.0;
  double timescale_ps = 0.0;
  double peak_voltage_into_termination_V = 0.0;
  double peak_voltage_into_termination_uV = 0.0;
  double minimum_scope_bandwidth_Hz = 0.0;
  double minimum_scope_bandwidth_GHz = 0.0;

  // Interpretation
  double collected_gas_charge_C = 0.0;
  double collected_gas_charge_fC = 0.0;
  double rough_voltage_into_termination_V = 0.0;
  double rough_voltage_into_termination_uV = 0.0;
  std::string gas_signal_note;
  std::string practical_reason;
};

double UmToM(double x_um);
double MmToM(double x_mm);
double CmToM(double x_cm);
double EffectiveWireDiameterUm(const WirePreset& wire);
double EffectiveWireRadiusM(const WirePreset& wire);
double SafeLogRatio(double b_m, double a_m);

double DepositedEnergyMeV(const GasPreset& gas, double path_length_cm);
double IonPairsCreated(const GasPreset& gas, double path_length_cm);
double CreatedChargeC(double n_pairs);

double SurfaceFieldVPerM(double delta_v_V, double wire_radius_m, double ln_b_over_a);
double DirectMuonPeakCurrentA(double muon_beta, double closest_approach_m, double ln_b_over_a);
double DirectMuonTimescaleS(double muon_beta, double closest_approach_m);
double ScopeBandwidthHzFromTimescale(double timescale_s);

std::vector<WaveformPoint> BuildDirectMuonWaveform(
    double muon_beta,
    double closest_approach_m,
    double ln_b_over_a,
    double termination_ohm,
    double t_min_ns,
    double t_max_ns,
    double t_step_ns);

RunSummary BuildRunSummary(
    const WirePreset& wire,
    const GasPreset& gas,
    const SweepConfig& cfg,
    double wire_voltage_V);

}  // namespace MuonScan

#endif