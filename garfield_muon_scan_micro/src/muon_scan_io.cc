// FILE: src/muon_scan_io.cc
#include "muon_scan_io.hh"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace fs = std::filesystem;

namespace MuonScan {

namespace {
std::string EscapeJson(const std::string& s) {
  std::string out;
  out.reserve(s.size() + 8);
  for (const char c : s) {
    switch (c) {
      case '\\': out += "\\\\"; break;
      case '"': out += "\\\""; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default: out += c; break;
    }
  }
  return out;
}
}  // namespace

bool EnsureDirectory(const std::string& path) {
  std::error_code ec;
  fs::create_directories(path, ec);
  return !ec;
}

std::string JoinPath(const std::string& a, const std::string& b) {
  return (fs::path(a) / fs::path(b)).string();
}

bool WriteSummaryJson(const std::string& path, const RunSummary& s) {
  std::ofstream out(path);
  if (!out) return false;

  out << std::setprecision(17);
  out << "{\n";
  out << "  \"inputs\": {\n";
  out << "    \"tag\": \"" << EscapeJson(s.tag) << "\",\n";
  out << "    \"wire_name\": \"" << EscapeJson(s.wire_name) << "\",\n";
  out << "    \"gas_name\": \"" << EscapeJson(s.gas_name) << "\",\n";
  out << "    \"wire_core_diameter_um\": " << s.wire_core_diameter_um << ",\n";
  out << "    \"coating_thickness_um\": " << s.coating_thickness_um << ",\n";
  out << "    \"effective_wire_diameter_um\": " << s.effective_wire_diameter_um << ",\n";
  out << "    \"effective_outer_radius_mm\": " << s.effective_outer_radius_mm << ",\n";
  out << "    \"muon_closest_approach_mm\": " << s.muon_closest_approach_mm << ",\n";
  out << "    \"muon_path_length_cm\": " << s.muon_path_length_cm << ",\n";
  out << "    \"wire_voltage_V\": " << s.wire_voltage_V << ",\n";
  out << "    \"outer_reference_voltage_V\": " << s.outer_reference_voltage_V << ",\n";
  out << "    \"termination_ohm\": " << s.termination_ohm << ",\n";
  out << "    \"muon_beta\": " << s.muon_beta << ",\n";
  out << "    \"gas_density_g_per_cm3\": " << s.gas_density_g_per_cm3 << ",\n";
  out << "    \"w_eV_per_pair\": " << s.w_eV_per_pair << ",\n";
  out << "    \"muon_mass_stopping_power_MeV_cm2_per_g\": " << s.muon_mass_stopping_power_MeV_cm2_per_g << ",\n";
  out << "    \"primary_cluster_density_per_cm\": " << s.primary_cluster_density_per_cm << "\n";
  out << "  },\n";

  out << "  \"geometry\": {\n";
  out << "    \"wire_radius_um\": " << s.wire_radius_um << ",\n";
  out << "    \"ln_b_over_a\": " << s.ln_b_over_a << "\n";
  out << "  },\n";

  out << "  \"electrostatics\": {\n";
  out << "    \"delta_v_V\": " << s.delta_v_V << ",\n";
  out << "    \"wire_surface_field_V_per_m\": " << s.wire_surface_field_V_per_m << ",\n";
  out << "    \"wire_surface_field_kV_per_cm\": " << s.wire_surface_field_kV_per_cm << "\n";
  out << "  },\n";

  out << "  \"muon_ionization\": {\n";
  out << "    \"deposited_energy_MeV\": " << s.deposited_energy_MeV << ",\n";
  out << "    \"primary_clusters_mean\": " << s.primary_clusters_mean << ",\n";
  out << "    \"ion_pairs_created_mean\": " << s.ion_pairs_created_mean << ",\n";
  out << "    \"electrons_created_mean\": " << s.electrons_created_mean << ",\n";
  out << "    \"created_charge_C\": " << s.created_charge_C << ",\n";
  out << "    \"created_charge_fC\": " << s.created_charge_fC << "\n";
  out << "  },\n";

  out << "  \"direct_muon_image_pulse\": {\n";
  out << "    \"peak_current_A\": " << s.peak_current_A << ",\n";
  out << "    \"peak_current_nA\": " << s.peak_current_nA << ",\n";
  out << "    \"timescale_s\": " << s.timescale_s << ",\n";
  out << "    \"timescale_ps\": " << s.timescale_ps << ",\n";
  out << "    \"peak_voltage_into_termination_V\": " << s.peak_voltage_into_termination_V << ",\n";
  out << "    \"peak_voltage_into_termination_uV\": " << s.peak_voltage_into_termination_uV << ",\n";
  out << "    \"minimum_scope_bandwidth_Hz\": " << s.minimum_scope_bandwidth_Hz << ",\n";
  out << "    \"minimum_scope_bandwidth_GHz\": " << s.minimum_scope_bandwidth_GHz << "\n";
  out << "  },\n";

  out << "  \"ordinary_gas_signal_interpretation\": {\n";
  out << "    \"collected_gas_charge_C\": " << s.collected_gas_charge_C << ",\n";
  out << "    \"collected_gas_charge_fC\": " << s.collected_gas_charge_fC << ",\n";
  out << "    \"rough_voltage_into_termination_V\": " << s.rough_voltage_into_termination_V << ",\n";
  out << "    \"rough_voltage_into_termination_uV\": " << s.rough_voltage_into_termination_uV << ",\n";
  out << "    \"note\": \"" << EscapeJson(s.gas_signal_note) << "\"\n";
  out << "  },\n";

  out << "  \"practical_interpretation\": {\n";
  out << "    \"reason\": \"" << EscapeJson(s.practical_reason) << "\"\n";
  out << "  }\n";
  out << "}\n";

  return true;
}

bool WriteSummaryCsv(const std::string& path, const RunSummary& s) {
  std::ofstream out(path);
  if (!out) return false;

  out << std::setprecision(17);

  out << "tag,wire_name,gas_name,"
      << "wire_core_diameter_um,coating_thickness_um,effective_wire_diameter_um,"
      << "effective_outer_radius_mm,muon_closest_approach_mm,muon_path_length_cm,"
      << "wire_voltage_V,outer_reference_voltage_V,termination_ohm,muon_beta,"
      << "gas_density_g_per_cm3,w_eV_per_pair,muon_mass_stopping_power_MeV_cm2_per_g,primary_cluster_density_per_cm,"
      << "wire_radius_um,ln_b_over_a,delta_v_V,wire_surface_field_V_per_m,wire_surface_field_kV_per_cm,"
      << "deposited_energy_MeV,primary_clusters_mean,ion_pairs_created_mean,electrons_created_mean,created_charge_C,created_charge_fC,"
      << "peak_current_A,peak_current_nA,timescale_s,timescale_ps,peak_voltage_into_termination_V,peak_voltage_into_termination_uV,"
      << "minimum_scope_bandwidth_Hz,minimum_scope_bandwidth_GHz,"
      << "collected_gas_charge_C,collected_gas_charge_fC,rough_voltage_into_termination_V,rough_voltage_into_termination_uV\n";

  out << s.tag << ","
      << s.wire_name << ","
      << s.gas_name << ","
      << s.wire_core_diameter_um << ","
      << s.coating_thickness_um << ","
      << s.effective_wire_diameter_um << ","
      << s.effective_outer_radius_mm << ","
      << s.muon_closest_approach_mm << ","
      << s.muon_path_length_cm << ","
      << s.wire_voltage_V << ","
      << s.outer_reference_voltage_V << ","
      << s.termination_ohm << ","
      << s.muon_beta << ","
      << s.gas_density_g_per_cm3 << ","
      << s.w_eV_per_pair << ","
      << s.muon_mass_stopping_power_MeV_cm2_per_g << ","
      << s.primary_cluster_density_per_cm << ","
      << s.wire_radius_um << ","
      << s.ln_b_over_a << ","
      << s.delta_v_V << ","
      << s.wire_surface_field_V_per_m << ","
      << s.wire_surface_field_kV_per_cm << ","
      << s.deposited_energy_MeV << ","
      << s.primary_clusters_mean << ","
      << s.ion_pairs_created_mean << ","
      << s.electrons_created_mean << ","
      << s.created_charge_C << ","
      << s.created_charge_fC << ","
      << s.peak_current_A << ","
      << s.peak_current_nA << ","
      << s.timescale_s << ","
      << s.timescale_ps << ","
      << s.peak_voltage_into_termination_V << ","
      << s.peak_voltage_into_termination_uV << ","
      << s.minimum_scope_bandwidth_Hz << ","
      << s.minimum_scope_bandwidth_GHz << ","
      << s.collected_gas_charge_C << ","
      << s.collected_gas_charge_fC << ","
      << s.rough_voltage_into_termination_V << ","
      << s.rough_voltage_into_termination_uV << "\n";

  return true;
}

bool WriteWaveformCsv(const std::string& path, const std::vector<WaveformPoint>& wf) {
  std::ofstream out(path);
  if (!out) return false;

  out << std::setprecision(17);
  out << "t_ns,i_A,v_term_V\n";
  for (const auto& p : wf) {
    out << p.t_ns << "," << p.i_A << "," << p.v_term_V << "\n";
  }
  return true;
}

bool WriteManifestCsvHeader(const std::string& path) {
  const bool exists = fs::exists(path);
  if (exists) return true;

  std::ofstream out(path);
  if (!out) return false;
  out << "tag,wire_name,gas_name,wire_voltage_V,json_path,csv_path,waveform_csv_path\n";
  return true;
}

bool AppendManifestCsvRow(const std::string& path, const RunSummary& s,
                          const std::string& json_path,
                          const std::string& csv_path,
                          const std::string& waveform_csv_path) {
  std::ofstream out(path, std::ios::app);
  if (!out) return false;
  out << s.tag << ","
      << s.wire_name << ","
      << s.gas_name << ","
      << s.wire_voltage_V << ","
      << json_path << ","
      << csv_path << ","
      << waveform_csv_path << "\n";
  return true;
}

}  // namespace MuonScan