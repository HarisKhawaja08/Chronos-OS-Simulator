// utils/Workloads.h — built-in presets, random generation and CSV import/export.
//
// CSV format (header optional, '#' comments allowed):
//   pid,arrival,burst,priority,pages,io
//   1,0,8,3,4,
//   3,2,9,4,6,4:2;7:1        <- io = "<cpu tick>:<duration>" pairs separated by ';'
#pragma once

#include <string>
#include <vector>

#include "../process/PCB.h"

namespace Workloads
{

constexpr int kPresetCount = 5;
const char* presetName(int id);
const char* presetBlurb(int id);
std::vector<ProcessSpec> preset(int id);
std::vector<ProcessSpec> random(int count, unsigned seed);

// Returns an empty string on success, otherwise an error message mentioning the line number.
std::string loadCsv(const std::string& path, std::vector<ProcessSpec>& out);
std::string saveCsv(const std::string& path, const std::vector<ProcessSpec>& workload);

// Validates the whole workload (individual specs + duplicate PIDs). Empty string = OK.
std::string validateAll(const std::vector<ProcessSpec>& workload);

}  // namespace Workloads
