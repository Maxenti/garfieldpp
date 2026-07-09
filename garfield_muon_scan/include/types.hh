#ifndef GARFIELD_COSMIC_SCOPE_SCAN_TYPES_HH
#define GARFIELD_COSMIC_SCOPE_SCAN_TYPES_HH

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace gcss {

struct MaterialLayer {
  std::string name;
  std::string material;
  double thickness_cm = 0.0;
  double outer_radius_cm = 0.0;
  double density_g_per_cm3 = 0.0;
};

struct WirePreset {
  std::string name;
  std::string short_label;
  std::string core_material;
  std::string coating_material;

  double core_diameter_um = 0.0;
  double coating_thickness_um = 0.0;
  double effective_outer_diameter_um = 0.0;

  double density_core_g_per_cm3 = 0.0;
  double density_coating_g_per_cm3 = 0.0;

  double nominal_resistivity_ohm_m = 0.0;
  double nominal_work_function_eV = 0.0;

  bool has_conductive_coating = false;
  bool treat_as_perfect_conductor_for_field = true;

  std::vector<MaterialLayer> radial_layers;
  std::map<std::string, std::string> metadata;
};

struct WireInstance {
  std::string name;
  std::string preset_name;
  std::string role = "field";

  double x_cm = 0.0;
  double y_cm = 0.0;
  double voltage_V = 0.0;

  std::map<std::string, std::string> metadata;
};

struct GasComponent {
  std::string name;
  double fraction = 0.0;
};

struct GasPreset {
  std::string name;
  std::string short_label;
  std::vector<GasComponent> components;

  double temperature_K = 293.15;
  double pressure_Torr = 760.0;

  bool enable_penning = false;
  double penning_fraction = 0.0;
  double penning_lambda_cm = 0.0;

  std::map<std::string, std::string> metadata;
};

struct GeometryPreset {
  std::string name;
  std::string short_label;

  double outer_radius_cm = 5.0;
  double half_length_cm = 5.0;
  double sensor_radius_cm = 5.0;

  bool enable_explicit_drift_tube = true;
  bool enable_weighting_field = true;

  std::vector<WireInstance> wires;
  std::map<std::string, std::string> metadata;
};

struct TrackConfig {
  double impact_parameter_cm = 0.5;
  double phi0_rad = 0.0;
  double x0_cm = 0.0;
  double y0_cm = 0.0;
  double z0_cm = 0.0;

  double dx = 1.0;
  double dy = 0.0;
  double dz = 0.0;

  double kinetic_energy_eV = 4.0e9;
  int pdg = 13;
  bool is_muon_minus = true;

  double user_requested_length_cm = 0.0;
  bool auto_compute_safe_length = true;

  std::uint64_t random_seed = 123456789ULL;
};

struct SignalConfig {
  double t_start_ns = 0.0;
  double t_end_ns = 2000.0;
  double t_step_ns = 0.5;

  bool enable_ion_signal = true;
  bool enable_electron_signal = true;
  bool enable_direct_muon_image_current_estimate = false;

  double direct_muon_image_current_peak_A = 0.0;
  double direct_muon_image_current_sigma_ns = 1.0;

  bool enable_signal_averaging = false;
};

struct ScopeConfig {
  double termination_ohm = 50.0;
  double analog_bandwidth_Hz = 5.0e8;
  double noise_rms_V = 1.0e-3;

  double minimum_visible_peak_V = 2.0e-3;
  double minimum_visible_snr = 5.0;

  bool add_noise_for_waveform_output = false;
  bool use_single_pole_lowpass = true;
  bool classify_on_shaped_waveform = true;
};

enum class ElectronTransportMode {
  None,
  Microscopic,
  Macroscopic
};

struct ScanConfig {
  std::vector<std::string> geometry_names;
  std::vector<std::string> gas_names;

  double voltage_start_V = 0.0;
  double voltage_stop_V = 3000.0;
  double voltage_step_V = 50.0;

  bool include_endpoint = true;
  std::string output_root = "results";

  bool stop_on_error = false;
  bool write_waveforms = true;
  bool write_json = true;
  bool write_summary_csv = true;
  bool append_manifest = true;
};

struct RunConfig {
  std::string run_tag = "default";
  std::string executable_name = "garfield_cosmic_scope_scan";
  std::string executable_version = "0.1.0";

  GeometryPreset geometry;
  GasPreset gas;
  TrackConfig track;
  SignalConfig signal;
  ScopeConfig scope;

  bool enable_trackheed = true;
  bool enable_ion_drift = true;
  bool enable_debug = false;

  ElectronTransportMode electron_transport_mode = ElectronTransportMode::Microscopic;

  std::string output_root = "results";
};

struct WaveformPoint {
  double time_ns = 0.0;

  double gas_induced_current_A = 0.0;
  double direct_muon_image_current_A = 0.0;
  double total_current_A = 0.0;

  double raw_voltage_V = 0.0;
  double shaped_voltage_V = 0.0;
  double noisy_shaped_voltage_V = 0.0;
};

struct TrackWindow {
  double entry_x_cm = 0.0;
  double entry_y_cm = 0.0;
  double entry_z_cm = 0.0;

  double exit_x_cm = 0.0;
  double exit_y_cm = 0.0;
  double exit_z_cm = 0.0;

  double safe_length_cm = 0.0;
  bool valid = false;
};

struct EndpointCollectionSummary {
  std::size_t n_endpoints_total = 0;
  std::size_t n_endpoints_missing_label = 0;
  std::size_t n_endpoints_on_sense = 0;
  std::size_t n_endpoints_on_field = 0;
  std::size_t n_endpoints_on_other = 0;
};

struct IonizationSummary {
  bool attempted_trackheed = false;
  bool trackheed_initialized = false;
  bool track_started_inside_gas = false;

  std::size_t n_clusters = 0;
  std::size_t n_primary_electrons = 0;

  double estimated_mean_w_eV = 0.0;
  double estimated_created_pairs = 0.0;
  double estimated_created_charge_C = 0.0;

  double deposited_energy_eV = 0.0;
  double track_length_cm = 0.0;
};

struct AvalancheSummary {
  bool attempted_avalanche = false;
  bool used_microscopic = false;
  bool used_macroscopic = false;

  std::size_t n_drifted_primary_electrons = 0;
  std::size_t n_avalanche_electrons = 0;
  std::size_t n_avalanche_ions = 0;

  double effective_gain = 0.0;
  double total_collected_charge_C = 0.0;

  EndpointCollectionSummary collection;
};

struct PulseMetrics {
  double peak_value = 0.0;
  double peak_time_ns = 0.0;

  double trough_value = 0.0;
  double trough_time_ns = 0.0;

  double absolute_peak_value = 0.0;
  double integral_value = 0.0;

  double fwhm_ns = 0.0;
  double rise_time_10_90_ns = 0.0;
  double fall_time_90_10_ns = 0.0;

  double baseline_mean = 0.0;
  double baseline_rms = 0.0;

  bool found_peak = false;
  bool found_fwhm = false;
};

struct VisibilitySummary {
  double signal_peak_V = 0.0;
  double signal_abs_peak_V = 0.0;
  double noise_rms_V = 0.0;
  double snr = 0.0;

  bool passes_peak_threshold = false;
  bool passes_snr_threshold = false;
  bool visible = false;
};

struct DerivedQuantities {
  std::string sense_wire_name;
  std::string sense_wire_preset_name;
  double sense_wire_voltage_V = 0.0;

  double wire_radius_cm = 0.0;
  double wire_surface_field_V_per_cm = 0.0;
  double wire_surface_field_kV_per_cm = 0.0;

  double termination_ohm = 0.0;
  double bandwidth_Hz = 0.0;

  double max_raw_voltage_V = 0.0;
  double min_raw_voltage_V = 0.0;
  double max_shaped_voltage_V = 0.0;
  double min_shaped_voltage_V = 0.0;

  std::size_t n_wires_total = 0;
  std::size_t n_sense_wires = 0;
  std::size_t n_field_wires = 0;
};

struct RunStatus {
  bool success = false;
  bool used_garfield_transport = false;
  bool used_scope_model = false;

  bool voltage_zero_case = false;
  bool skipped_avalanche_due_to_zero_voltage = false;

  std::string message;
  std::vector<std::string> warnings;
};

struct RunSummary {
  std::string run_id;
  std::string timestamp_utc;

  std::string output_directory;
  std::string json_path;
  std::string summary_csv_path;
  std::string waveform_csv_path;

  RunConfig config;
  TrackWindow track_window;
  IonizationSummary ionization;
  AvalancheSummary avalanche;

  PulseMetrics gas_current_metrics;
  PulseMetrics total_current_metrics;
  PulseMetrics raw_voltage_metrics;
  PulseMetrics shaped_voltage_metrics;
  PulseMetrics noisy_shaped_voltage_metrics;

  VisibilitySummary visibility;
  DerivedQuantities derived;
  RunStatus status;
};

struct ManifestRow {
  std::string run_id;
  std::string timestamp_utc;

  std::string geometry_name;
  std::string gas_name;
  std::string sense_wire_name;
  std::string sense_wire_preset_name;
  std::string electron_transport_mode;

  double high_voltage_V = 0.0;
  double wire_surface_field_kV_per_cm = 0.0;

  std::size_t n_clusters = 0;
  std::size_t n_primary_electrons = 0;
  std::size_t n_avalanche_electrons = 0;
  std::size_t n_avalanche_ions = 0;

  double effective_gain = 0.0;
  double created_charge_C = 0.0;
  double collected_charge_C = 0.0;

  double raw_peak_V = 0.0;
  double shaped_peak_V = 0.0;
  double noisy_shaped_peak_V = 0.0;

  double shaped_fwhm_ns = 0.0;
  double noisy_shaped_fwhm_ns = 0.0;

  double scope_noise_rms_V = 0.0;
  double scope_snr = 0.0;

  bool visible = false;
  bool success = false;

  std::string json_path;
  std::string waveform_csv_path;
};

inline constexpr double kMicronToCm = 1.0e-4;
inline constexpr double kCmToMicron = 1.0e4;
inline constexpr double kNsToS = 1.0e-9;
inline constexpr double kSPerNs = 1.0e9;
inline constexpr double kElementaryCharge_C = 1.602176634e-19;
inline constexpr double kPi = 3.141592653589793238462643383279502884;

}  // namespace gcss

#endif  // GARFIELD_COSMIC_SCOPE_SCAN_TYPES_HH