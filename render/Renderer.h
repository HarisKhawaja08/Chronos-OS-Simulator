// render/Renderer.h — terminal views: live dashboard, Gantt chart, tables.
#pragma once

#include <vector>

#include "../metrics/MetricsEngine.h"

namespace Renderer
{
void clearScreen();
void banner();                                    // block-art logo + tagline
void dashboard(const SimulationEngine& engine);   // full live view
void report(const SimulationEngine& engine);      // end-of-run summary
void processTable(const SimulationEngine& engine);
void gantt(const SimulationEngine& engine, int from, int to);
void metrics(const Metrics& m);
void comparison(const std::vector<CompareRow>& rows);
void quantumSweep(const std::vector<QuantumRow>& rows, int currentQuantum, int contextSwitchCost);
void policyComparison(const std::vector<PolicyRow>& rows, int frames);  // one table at `frames`
void frameSweep(const std::vector<PolicyRow>& rows);                    // faults vs. frame count, flags Belady's anomaly
void workloadTable(const std::vector<ProcessSpec>& workload);
void config(const Config& cfg);
}  // namespace Renderer
