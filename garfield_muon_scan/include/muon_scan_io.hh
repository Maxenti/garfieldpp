// FILE: include/muon_scan_io.hh
#ifndef MUON_SCAN_IO_HH
#define MUON_SCAN_IO_HH

#include <string>
#include <vector>

#include "muon_scan_types.hh"

namespace MuonScan {

bool EnsureDirectory(const std::string& path);
std::string JoinPath(const std::string& a, const std::string& b);

bool WriteSummaryJson(const std::string& path, const RunSummary& s);
bool WriteSummaryCsv(const std::string& path, const RunSummary& s);
bool WriteWaveformCsv(const std::string& path, const std::vector<WaveformPoint>& wf);
bool WriteManifestCsvHeader(const std::string& path);
bool AppendManifestCsvRow(const std::string& path, const RunSummary& s,
                          const std::string& json_path,
                          const std::string& csv_path,
                          const std::string& waveform_csv_path);

}  // namespace MuonScan

#endif