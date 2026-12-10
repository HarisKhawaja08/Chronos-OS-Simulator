// utils/Exporter.h — serialise a finished (or in-progress) simulation.
#pragma once

#include <string>

#include "../core/SimulationEngine.h"

namespace Exporter
{
std::string toJson(const SimulationEngine& engine);
std::string processesCsv(const SimulationEngine& engine);
// Writes `content` to `path`, creating parent directory "reports/generated" is the caller's job.
bool writeFile(const std::string& path, const std::string& content);
}  // namespace Exporter
