#ifndef GARFIELD_COSMIC_SCOPE_SCAN_IO_HH
#define GARFIELD_COSMIC_SCOPE_SCAN_IO_HH

#include <filesystem>
#include <string>
#include <vector>

#include "types.hh"

namespace gcss {

std::string EscapeCsvField(const std::string& value);
std::string JsonEscape(const std::string& value);

std::string FormatDouble(double value, int precision = 10);
std::string FormatBool(bool value);

std::filesystem::path BuildRunDirectory(const RunConfig& config);
std::filesystem::path BuildJsonPath(const RunConfig& config);
std::filesystem::path BuildSummaryCsvPath(const RunConfig& config);
std::filesystem::path BuildWaveformCsvPath(const RunConfig& config);
std::filesystem::path BuildManifestPath(const std::string& output_root);

void EnsureDirectoryExists(const std::filesystem::path& directory);
void EnsureParentDirectoryExists(const std::filesystem::path& file_path);

ManifestRow BuildManifestRow(const RunSummary& summary);

std::string SerializeRunSummaryJson(const RunSummary& summary);
std::string SerializeWaveformCsv(const std::vector<WaveformPoint>& waveform);
std::string SerializeSingleRunSummaryCsv(const RunSummary& summary);
std::string SerializeManifestHeader();
std::string SerializeManifestRow(const ManifestRow& row);

void WriteTextFile(const std::filesystem::path& path, const std::string& content);

void WriteRunSummaryJson(const RunSummary& summary);
void WriteWaveformCsv(const RunSummary& summary,
                      const std::vector<WaveformPoint>& waveform);
void WriteSingleRunSummaryCsv(const RunSummary& summary);
void AppendManifestRow(const std::string& output_root, const ManifestRow& row);

void WriteRunOutputs(const RunSummary& summary,
                     const std::vector<WaveformPoint>& waveform,
                     bool write_json,
                     bool write_summary_csv,
                     bool write_waveform_csv,
                     bool append_manifest);

}  // namespace gcss

#endif  // GARFIELD_COSMIC_SCOPE_SCAN_IO_HH