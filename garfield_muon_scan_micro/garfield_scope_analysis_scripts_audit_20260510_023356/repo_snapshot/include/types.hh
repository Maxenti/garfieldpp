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

  // Optional explicit per-wire readout/electrode label.
  // Empty means downstream code may use `name` as the electrode label.
  std::string readout_label;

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

enum class ReadoutMode {
  Primary,
  All
};

struct ReadoutConfig {
  // Readout-channel contract for the run.
  //
  // Primary:
  //   simulate/report one designated primary readout channel as the headline
  //   output while preserving geometry-level multisense information.
  //
  // All:
  //   treat all readout-capable channels as active output channels and allow
  //   downstream code to produce per-channel summaries/waveforms.
  ReadoutMode mode = ReadoutMode::Primary;

  // Optional explicit override for the primary readout wire label.
  // Empty means "use geometry.metadata[primary_readout_wire_label]" or the
  // geometry/preset default.
  std::string primary_readout_wire_label;

  // Optional explicit active readout labels. When empty, downstream code may
  // use geometry.metadata["readout_wire_labels"] or infer from sense wires.
  std::vector<std::string> active_readout_wire_labels;
};

struct ParallelConfig {
  bool enable_multithreading = false;

  // Number of worker threads used inside one RunSingleSimulation call.
  // Values <= 1 imply serial execution.
  int n_threads = 1;

  // Number of statistically independent TrackHeed events to run inside one
  // simulation call. When > 1, the implementation may average waveform and
  // count-like outputs across events.
  int n_events = 1;

  // Scheduling chunk size for internal work partitioning.
  int chunk_size = 8;

  // If true, multi-event mode stores event-averaged waveform/count-like outputs
  // while also allowing event-distribution summary metrics to be reported.
  bool average_events = true;
};

struct SeedCatalogConfig {
  // Seed-catalog mode for reproducible cosmic-scope signal studies.
  //
  // Normal mode:
  //   write_catalog=false, replay_from_catalog=false, catalog_only=false
  //   TrackHeed primary electrons are generated internally and transported.
  //
  // Catalog generation:
  //   write_catalog=true, catalog_output_path=<path>
  //   TrackHeed primary-electron seeds are written to a JSONL catalog.
  //
  // Catalog-only generation:
  //   write_catalog=true, catalog_only=true
  //   TrackHeed primary-electron seeds are written and the run returns before
  //   avalanche/signal transport. This is intended for the first stage of
  //   catalog/replay workflows.
  //
  // Catalog replay:
  //   replay_from_catalog=true, catalog_input_path=<path>
  //   TrackHeed primary generation is skipped. Primary-electron seeds are read
  //   from the catalog and transported. seed_start_idx / seed_count may be used
  //   to split replay across Condor shards.
  //
  // Intended JSONL record compatibility:
  //   Keep fields compatible with field_debug_visualizer seed catalogs where
  //   practical, while allowing cosmic-scope-specific metadata.
  bool write_catalog = false;
  bool replay_from_catalog = false;
  bool catalog_only = false;

  std::string catalog_output_path;
  std::string catalog_input_path;

  // Flattened seed slicing for replay.
  //
  // seed_start_idx:
  //   first flattened seed index to replay.
  //
  // seed_count:
  //   number of seeds to replay. Negative means "all remaining".
  int seed_start_idx = 0;
  int seed_count = -1;

  // Optional bookkeeping flags. The engine can set/use these to make output
  // metadata explicit without changing the CLI again.
  bool preserve_catalog_event_indices = true;
  bool preserve_catalog_seed_indices = true;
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
  ReadoutConfig readout;
  ParallelConfig parallel;
  SeedCatalogConfig seed_catalog;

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

struct ChannelPulseSummary {
  std::string wire_label;
  std::string wire_role;
  std::string wire_preset_name;

  PulseMetrics gas_current_metrics;
  PulseMetrics total_current_metrics;
  PulseMetrics raw_voltage_metrics;
  PulseMetrics shaped_voltage_metrics;
  PulseMetrics noisy_shaped_voltage_metrics;
};

struct ChannelVisibilitySummary {
  std::string wire_label;

  double signal_peak_V = 0.0;
  double signal_abs_peak_V = 0.0;
  double noise_rms_V = 0.0;
  double snr = 0.0;

  bool passes_peak_threshold = false;
  bool passes_snr_threshold = false;
  bool visible = false;
};

struct ChannelDerivedQuantities {
  std::string wire_label;
  std::string wire_preset_name;
  double wire_voltage_V = 0.0;

  double wire_radius_cm = 0.0;
  double wire_surface_field_V_per_cm = 0.0;
  double wire_surface_field_kV_per_cm = 0.0;

  double max_raw_voltage_V = 0.0;
  double min_raw_voltage_V = 0.0;
  double max_shaped_voltage_V = 0.0;
  double min_shaped_voltage_V = 0.0;
};

struct ChannelAggregateMetrics {
  bool available = false;

  std::size_t n_events_total = 0;
  std::size_t n_events_visible = 0;
  double visible_fraction = 0.0;

  double peak_mean_V = 0.0;
  double peak_median_V = 0.0;
  double peak_stddev_V = 0.0;
  double peak_min_V = 0.0;
  double peak_p10_V = 0.0;
  double peak_p25_V = 0.0;
  double peak_p75_V = 0.0;
  double peak_p90_V = 0.0;
  double peak_max_V = 0.0;

  double snr_mean = 0.0;
  double snr_median = 0.0;
  double snr_stddev = 0.0;
  double snr_min = 0.0;
  double snr_p10 = 0.0;
  double snr_p25 = 0.0;
  double snr_p75 = 0.0;
  double snr_p90 = 0.0;
  double snr_max = 0.0;

  double gain_mean = 0.0;
  double gain_median = 0.0;
  double gain_stddev = 0.0;
  double gain_min = 0.0;
  double gain_p10 = 0.0;
  double gain_p25 = 0.0;
  double gain_p75 = 0.0;
  double gain_p90 = 0.0;
  double gain_max = 0.0;

  double collected_charge_mean_C = 0.0;
  double collected_charge_median_C = 0.0;
  double collected_charge_stddev_C = 0.0;
  double collected_charge_min_C = 0.0;
  double collected_charge_p10_C = 0.0;
  double collected_charge_p25_C = 0.0;
  double collected_charge_p75_C = 0.0;
  double collected_charge_p90_C = 0.0;
  double collected_charge_max_C = 0.0;
};

struct ReadoutChannelSummary {
  std::string wire_label;
  std::string wire_role;
  std::string wire_preset_name;

  bool is_primary = false;
  bool is_active_readout = false;

  ChannelPulseSummary pulse;
  ChannelVisibilitySummary visibility;
  ChannelDerivedQuantities derived;
  ChannelAggregateMetrics event_aggregates;

  std::string waveform_csv_path;
  std::string event_stats_csv_path;
};

struct DerivedQuantities {
  // Backward-compatible headline channel fields.
  // These should now be interpreted as referring to the PRIMARY readout wire.
  std::string sense_wire_name;
  std::string sense_wire_preset_name;
  double sense_wire_voltage_V = 0.0;

  double wire_radius_cm = 0.0;
  double wire_surface_field_V_per_cm = 0.0;
  double wire_surface_field_kV_per_cm = 0.0;

  // Explicit primary-readout naming for multisense geometries.
  std::string primary_readout_wire_label;
  std::string primary_readout_wire_preset_name;
  double primary_readout_wire_voltage_V = 0.0;

  double primary_readout_wire_radius_cm = 0.0;
  double primary_readout_wire_surface_field_V_per_cm = 0.0;
  double primary_readout_wire_surface_field_kV_per_cm = 0.0;

  double termination_ohm = 0.0;
  double bandwidth_Hz = 0.0;

  double max_raw_voltage_V = 0.0;
  double min_raw_voltage_V = 0.0;
  double max_shaped_voltage_V = 0.0;
  double min_shaped_voltage_V = 0.0;

  std::size_t n_wires_total = 0;
  std::size_t n_sense_wires = 0;
  std::size_t n_field_wires = 0;

  std::size_t n_active_readout_wires = 0;
};

struct EventAggregateMetrics {
  // Whether these fields were filled from a multi-event run.
  bool available = false;

  // Count information.
  std::size_t n_events_total = 0;
  std::size_t n_events_visible = 0;
  double visible_fraction = 0.0;

  // Peak-voltage distribution summaries [V].
  double peak_mean_V = 0.0;
  double peak_median_V = 0.0;
  double peak_stddev_V = 0.0;
  double peak_min_V = 0.0;
  double peak_p10_V = 0.0;
  double peak_p25_V = 0.0;
  double peak_p75_V = 0.0;
  double peak_p90_V = 0.0;
  double peak_max_V = 0.0;

  // SNR distribution summaries.
  double snr_mean = 0.0;
  double snr_median = 0.0;
  double snr_stddev = 0.0;
  double snr_min = 0.0;
  double snr_p10 = 0.0;
  double snr_p25 = 0.0;
  double snr_p75 = 0.0;
  double snr_p90 = 0.0;
  double snr_max = 0.0;

  // Gain distribution summaries.
  double gain_mean = 0.0;
  double gain_median = 0.0;
  double gain_stddev = 0.0;
  double gain_min = 0.0;
  double gain_p10 = 0.0;
  double gain_p25 = 0.0;
  double gain_p75 = 0.0;
  double gain_p90 = 0.0;
  double gain_max = 0.0;

  // Collected-charge distribution summaries [C].
  double collected_charge_mean_C = 0.0;
  double collected_charge_median_C = 0.0;
  double collected_charge_stddev_C = 0.0;
  double collected_charge_min_C = 0.0;
  double collected_charge_p10_C = 0.0;
  double collected_charge_p25_C = 0.0;
  double collected_charge_p75_C = 0.0;
  double collected_charge_p90_C = 0.0;
  double collected_charge_max_C = 0.0;
};

struct MultiReadoutSummary {
  bool available = false;

  ReadoutMode readout_mode = ReadoutMode::Primary;

  std::size_t n_sense_wires_total = 0;
  std::size_t n_active_readout_wires = 0;

  std::string primary_readout_wire_label;
  std::vector<std::string> active_readout_wire_labels;

  // Run-level reductions over the active readout channels.
  //
  // "primary_*" refers to the explicitly selected primary readout channel.
  // "max_*" refers to the channel with the largest absolute signal for this run.
  // "any_visible" answers whether any active readout passed visibility.
  double primary_signal_peak_V = 0.0;
  double primary_signal_abs_peak_V = 0.0;
  double primary_snr = 0.0;
  bool primary_visible = false;

  std::string max_signal_wire_label;
  double max_signal_peak_V = 0.0;
  double max_signal_abs_peak_V = 0.0;
  double max_signal_snr = 0.0;
  bool max_signal_visible = false;

  bool any_visible = false;
  std::size_t n_visible_channels = 0;
};

struct SummaryObservableMode {
  // These make the meaning of the saved summary explicit.
  bool waveform_metrics_from_saved_waveform = true;
  bool event_distribution_metrics_available = false;

  // True when legacy headline fields such as noisy_shaped_peak_V, scope_snr,
  // effective_gain, collected_charge_C, and visible were overwritten from
  // per-event aggregate statistics instead of left as saved-waveform metrics.
  bool legacy_fields_replaced_by_event_aggregates = false;

  // Free-form label for downstream collectors/plots.
  // Suggested values:
  // - "saved_waveform"
  // - "event_median_majority"
  // - "mixed"
  std::string mode_label = "saved_waveform";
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

struct SeedCatalogSummary {
  bool available = false;

  bool wrote_catalog = false;
  bool replayed_catalog = false;
  bool catalog_only = false;

  std::string catalog_output_path;
  std::string catalog_input_path;

  int seed_start_idx = 0;
  int seed_count = -1;

  std::size_t n_catalog_records_total = 0;
  std::size_t n_catalog_records_selected = 0;

  std::size_t n_catalog_events_total = 0;
  std::size_t n_catalog_events_selected = 0;

  std::size_t n_catalog_primary_electrons_total = 0;
  std::size_t n_catalog_primary_electrons_selected = 0;
};

struct RunSummary {
  std::string run_id;
  std::string timestamp_utc;

  std::string output_directory;
  std::string json_path;
  std::string summary_csv_path;

  // Backward-compatible headline file paths.
  // These should be interpreted as the PRIMARY readout channel outputs unless
  // otherwise documented by summary_observable_mode / multi_readout.
  std::string waveform_csv_path;
  std::string event_stats_csv_path;

  RunConfig config;
  TrackWindow track_window;
  IonizationSummary ionization;
  AvalancheSummary avalanche;

  // Backward-compatible headline pulse metrics.
  // These should be interpreted as PRIMARY readout channel metrics.
  PulseMetrics gas_current_metrics;
  PulseMetrics total_current_metrics;
  PulseMetrics raw_voltage_metrics;
  PulseMetrics shaped_voltage_metrics;
  PulseMetrics noisy_shaped_voltage_metrics;

  // Backward-compatible headline visibility / derived metrics.
  // These should be interpreted as PRIMARY readout channel summaries.
  VisibilitySummary visibility;
  DerivedQuantities derived;

  // Backward-compatible event-aggregate schema for the PRIMARY readout channel.
  EventAggregateMetrics event_aggregates;
  SummaryObservableMode summary_observable_mode;

  // Seed-catalog / replay bookkeeping for reproducible cosmic-scope studies.
  SeedCatalogSummary seed_catalog;

  // New first-class multi-readout outputs.
  MultiReadoutSummary multi_readout;
  std::vector<ReadoutChannelSummary> channels;

  RunStatus status;
};

struct ManifestRow {
  std::string run_id;
  std::string timestamp_utc;

  std::string geometry_name;
  std::string gas_name;

  // Backward-compatible headline sense-wire fields.
  // These should now refer to the PRIMARY readout channel.
  std::string sense_wire_name;
  std::string sense_wire_preset_name;

  // Explicit multisense/readout identifiers.
  std::string primary_readout_wire_label;
  std::string primary_readout_wire_preset_name;
  std::string readout_mode;

  std::string electron_transport_mode;

  double high_voltage_V = 0.0;
  double field_voltage_V = 0.0;
  double wire_surface_field_kV_per_cm = 0.0;

  std::size_t n_clusters = 0;
  std::size_t n_primary_electrons = 0;
  std::size_t n_avalanche_electrons = 0;
  std::size_t n_avalanche_ions = 0;

  std::size_t n_sense_wires_total = 0;
  std::size_t n_active_readout_wires = 0;

  // Legacy / headline scalar outputs retained for backward compatibility.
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

  // Multi-readout reductions across active channels.
  bool any_visible = false;
  std::size_t n_visible_channels = 0;

  std::string max_signal_wire_label;
  double max_signal_peak_V = 0.0;
  double max_signal_abs_peak_V = 0.0;
  double max_signal_snr = 0.0;
  bool max_signal_visible = false;

  bool parallel_enable_multithreading = false;
  int parallel_n_threads = 1;
  int parallel_n_events = 1;
  int parallel_chunk_size = 8;
  bool parallel_average_events = true;

  // Seed-catalog / replay metadata.
  bool seed_catalog_available = false;
  bool seed_catalog_wrote_catalog = false;
  bool seed_catalog_replayed_catalog = false;
  bool seed_catalog_only = false;

  std::string seed_catalog_output_path;
  std::string seed_catalog_input_path;

  int seed_catalog_start_idx = 0;
  int seed_catalog_count = -1;

  std::size_t seed_catalog_records_total = 0;
  std::size_t seed_catalog_records_selected = 0;
  std::size_t seed_catalog_events_total = 0;
  std::size_t seed_catalog_events_selected = 0;
  std::size_t seed_catalog_primary_electrons_total = 0;
  std::size_t seed_catalog_primary_electrons_selected = 0;

  // New typed event-aggregate outputs.
  bool event_aggregates_available = false;
  std::size_t event_n_total = 0;
  std::size_t event_n_visible = 0;
  double event_visible_fraction = 0.0;

  double event_peak_mean_V = 0.0;
  double event_peak_median_V = 0.0;
  double event_peak_stddev_V = 0.0;
  double event_peak_min_V = 0.0;
  double event_peak_p10_V = 0.0;
  double event_peak_p25_V = 0.0;
  double event_peak_p75_V = 0.0;
  double event_peak_p90_V = 0.0;
  double event_peak_max_V = 0.0;

  double event_snr_mean = 0.0;
  double event_snr_median = 0.0;
  double event_snr_stddev = 0.0;
  double event_snr_min = 0.0;
  double event_snr_p10 = 0.0;
  double event_snr_p25 = 0.0;
  double event_snr_p75 = 0.0;
  double event_snr_p90 = 0.0;
  double event_snr_max = 0.0;

  double event_gain_mean = 0.0;
  double event_gain_median = 0.0;
  double event_gain_stddev = 0.0;
  double event_gain_min = 0.0;
  double event_gain_p10 = 0.0;
  double event_gain_p25 = 0.0;
  double event_gain_p75 = 0.0;
  double event_gain_p90 = 0.0;
  double event_gain_max = 0.0;

  double event_collected_charge_mean_C = 0.0;
  double event_collected_charge_median_C = 0.0;
  double event_collected_charge_stddev_C = 0.0;
  double event_collected_charge_min_C = 0.0;
  double event_collected_charge_p10_C = 0.0;
  double event_collected_charge_p25_C = 0.0;
  double event_collected_charge_p75_C = 0.0;
  double event_collected_charge_p90_C = 0.0;
  double event_collected_charge_max_C = 0.0;

  // Explicit semantics for downstream collectors/plotters.
  bool waveform_metrics_from_saved_waveform = true;
  bool event_distribution_metrics_available = false;
  bool legacy_fields_replaced_by_event_aggregates = false;
  std::string summary_observable_mode = "saved_waveform";

  // Optional future per-channel artifact bookkeeping.
  std::size_t n_channel_summaries = 0;
  std::string json_path;
  std::string waveform_csv_path;
  std::string event_stats_csv_path;
};

inline std::string ToString(const ReadoutMode mode) {
  switch (mode) {
    case ReadoutMode::Primary:
      return "primary";
    case ReadoutMode::All:
      return "all";
  }
  return "unknown";
}

inline constexpr double kMicronToCm = 1.0e-4;
inline constexpr double kCmToMicron = 1.0e4;
inline constexpr double kNsToS = 1.0e-9;
inline constexpr double kSPerNs = 1.0e9;
inline constexpr double kElementaryCharge_C = 1.602176634e-19;
inline constexpr double kPi = 3.141592653589793238462643383279502884;

}  // namespace gcss

#endif  // GARFIELD_COSMIC_SCOPE_SCAN_TYPES_HH