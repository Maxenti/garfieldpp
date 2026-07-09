#include "gas_table_config.hh"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "Garfield/MediumMagboltz.hh"

namespace fs = std::filesystem;

namespace {

struct Options {
  std::string gas_name;
  fs::path out_dir = "gas_cache";
  std::string output_filename;
  bool debug = false;
  bool overwrite = false;
};

std::string JsonEscape(const std::string& s) {
  std::ostringstream out;
  for (const char c : s) {
    switch (c) {
      case '\"':
        out << "\\\"";
        break;
      case '\\':
        out << "\\\\";
        break;
      case '\n':
        out << "\\n";
        break;
      case '\r':
        out << "\\r";
        break;
      case '\t':
        out << "\\t";
        break;
      default:
        out << c;
        break;
    }
  }
  return out.str();
}

void PrintUsage(const char* argv0) {
  std::cerr
      << "Usage:\n"
      << "  " << argv0 << " --gas <air|arco2_70_30|arco2_75_25> [options]\n\n"
      << "Options:\n"
      << "  --out-dir <dir>         Output directory for .gas files (default: gas_cache)\n"
      << "  --output <filename>     Output .gas filename override\n"
      << "  --debug                 Enable Garfield MediumMagboltz debugging\n"
      << "  --overwrite             Overwrite existing output files\n"
      << "  --help                  Show this message\n";
}

Options ParseArgs(int argc, char* argv[]) {
  Options opt;

  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];

    if (arg == "--gas") {
      if (i + 1 >= argc) throw std::runtime_error("--gas requires a value");
      opt.gas_name = argv[++i];
    } else if (arg == "--out-dir") {
      if (i + 1 >= argc) throw std::runtime_error("--out-dir requires a value");
      opt.out_dir = argv[++i];
    } else if (arg == "--output") {
      if (i + 1 >= argc) throw std::runtime_error("--output requires a value");
      opt.output_filename = argv[++i];
    } else if (arg == "--debug") {
      opt.debug = true;
    } else if (arg == "--overwrite") {
      opt.overwrite = true;
    } else if (arg == "--help" || arg == "-h") {
      PrintUsage(argv[0]);
      std::exit(0);
    } else {
      throw std::runtime_error("Unknown argument: " + arg);
    }
  }

  if (opt.gas_name.empty()) {
    throw std::runtime_error("Missing required argument: --gas");
  }

  return opt;
}

void EnsureOutputWritable(const fs::path& gas_path, const fs::path& json_path, bool overwrite) {
  if (!overwrite) {
    if (fs::exists(gas_path)) {
      throw std::runtime_error("Refusing to overwrite existing gas file: " + gas_path.string() +
                               " (pass --overwrite to replace it)");
    }
    if (fs::exists(json_path)) {
      throw std::runtime_error("Refusing to overwrite existing metadata file: " + json_path.string() +
                               " (pass --overwrite to replace it)");
    }
  }
}

void ConfigureGas(Garfield::MediumMagboltz& gas, const gmsm::GasTableSpec& spec) {
  gas.SetTemperature(spec.temperature_kelvin);
  gas.SetPressure(spec.pressure_torr);

  if (spec.composition.empty()) {
    throw std::runtime_error("Gas composition is empty for " + spec.canonical_name);
  }

  if (spec.composition.size() == 1) {
    gas.SetComposition(spec.composition[0].name, spec.composition[0].fraction_percent);
  } else if (spec.composition.size() == 2) {
    gas.SetComposition(spec.composition[0].name, spec.composition[0].fraction_percent,
                       spec.composition[1].name, spec.composition[1].fraction_percent);
  } else if (spec.composition.size() == 3) {
    gas.SetComposition(spec.composition[0].name, spec.composition[0].fraction_percent,
                       spec.composition[1].name, spec.composition[1].fraction_percent,
                       spec.composition[2].name, spec.composition[2].fraction_percent);
  } else if (spec.composition.size() == 4) {
    gas.SetComposition(spec.composition[0].name, spec.composition[0].fraction_percent,
                       spec.composition[1].name, spec.composition[1].fraction_percent,
                       spec.composition[2].name, spec.composition[2].fraction_percent,
                       spec.composition[3].name, spec.composition[3].fraction_percent);
  } else {
    throw std::runtime_error("Unsupported number of gas components for " + spec.canonical_name +
                             ": " + std::to_string(spec.composition.size()));
  }

  gas.SetFieldGrid(spec.efield_min_v_per_cm, spec.efield_max_v_per_cm, spec.efield_bins,
                   spec.use_log_efield, spec.bfield_min_tesla, spec.bfield_max_tesla,
                   spec.bfield_bins, spec.angle_min_rad, spec.angle_max_rad, spec.angle_bins);
}

void WriteMetadataJson(const fs::path& path, const gmsm::GasTableSpec& spec,
                       const fs::path& gas_file_path) {
  std::ofstream os(path);
  if (!os) {
    throw std::runtime_error("Failed to open metadata file for writing: " + path.string());
  }

  os << "{\n";
  os << "  \"canonical_gas_name\": \"" << JsonEscape(spec.canonical_name) << "\",\n";
  os << "  \"gas_file\": \"" << JsonEscape(gas_file_path.filename().string()) << "\",\n";
  os << "  \"gas_file_path\": \"" << JsonEscape(gas_file_path.string()) << "\",\n";
  os << "  \"temperature_kelvin\": " << std::fixed << std::setprecision(6)
     << spec.temperature_kelvin << ",\n";
  os << "  \"pressure_torr\": " << std::fixed << std::setprecision(6) << spec.pressure_torr
     << ",\n";
  os << "  \"efield_min_v_per_cm\": " << std::fixed << std::setprecision(6)
     << spec.efield_min_v_per_cm << ",\n";
  os << "  \"efield_max_v_per_cm\": " << std::fixed << std::setprecision(6)
     << spec.efield_max_v_per_cm << ",\n";
  os << "  \"efield_bins\": " << spec.efield_bins << ",\n";
  os << "  \"use_log_efield\": " << (spec.use_log_efield ? "true" : "false") << ",\n";
  os << "  \"bfield_min_tesla\": " << std::fixed << std::setprecision(6) << spec.bfield_min_tesla
     << ",\n";
  os << "  \"bfield_max_tesla\": " << std::fixed << std::setprecision(6) << spec.bfield_max_tesla
     << ",\n";
  os << "  \"bfield_bins\": " << spec.bfield_bins << ",\n";
  os << "  \"angle_min_rad\": " << std::fixed << std::setprecision(12) << spec.angle_min_rad
     << ",\n";
  os << "  \"angle_max_rad\": " << std::fixed << std::setprecision(12) << spec.angle_max_rad
     << ",\n";
  os << "  \"angle_bins\": " << spec.angle_bins << ",\n";
  os << "  \"ncoll\": " << spec.ncoll << ",\n";
  os << "  \"composition\": [\n";
  for (std::size_t i = 0; i < spec.composition.size(); ++i) {
    const auto& c = spec.composition[i];
    os << "    {\"name\": \"" << JsonEscape(c.name) << "\", \"fraction_percent\": "
       << std::fixed << std::setprecision(6) << c.fraction_percent << "}";
    if (i + 1 < spec.composition.size()) os << ",";
    os << "\n";
  }
  os << "  ]\n";
  os << "}\n";
}

}  // namespace

int main(int argc, char* argv[]) {
  try {
    const Options opt = ParseArgs(argc, argv);
    const gmsm::GasTableSpec spec = gmsm::GetGasTableSpec(opt.gas_name);

    fs::create_directories(opt.out_dir);

    const std::string output_name =
        opt.output_filename.empty() ? gmsm::DefaultGasOutputFilename(spec) : opt.output_filename;

    const fs::path gas_path = opt.out_dir / output_name;
    const fs::path json_path = gas_path.string() + ".json";

    EnsureOutputWritable(gas_path, json_path, opt.overwrite);

    std::cout << "[build_gas_table] gas=" << spec.canonical_name << "\n";
    std::cout << "[build_gas_table] out_dir=" << opt.out_dir << "\n";
    std::cout << "[build_gas_table] gas_file=" << gas_path << "\n";
    std::cout << "[build_gas_table] metadata_file=" << json_path << "\n";
    std::cout << "[build_gas_table] efield grid: min=" << spec.efield_min_v_per_cm
              << " V/cm, max=" << spec.efield_max_v_per_cm << " V/cm, bins=" << spec.efield_bins
              << ", log=" << (spec.use_log_efield ? "true" : "false") << "\n";
    std::cout << "[build_gas_table] ncoll=" << spec.ncoll << "\n";

    Garfield::MediumMagboltz gas;
    if (opt.debug) {
      gas.EnableDebugging();
    }

    ConfigureGas(gas, spec);

    std::cout << "[build_gas_table] generating gas table..." << std::endl;
    gas.GenerateGasTable(spec.ncoll, true);

    std::cout << "[build_gas_table] writing gas file..." << std::endl;
    gas.WriteGasFile(gas_path.string());

    WriteMetadataJson(json_path, spec, gas_path);

    std::cout << "[build_gas_table] done" << std::endl;
    return 0;
  } catch (const std::exception& ex) {
    std::cerr << "[build_gas_table] ERROR: " << ex.what() << std::endl;
    return 1;
  }
}