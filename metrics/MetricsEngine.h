// metrics/MetricsEngine.h — aggregate statistics and cross-algorithm comparison.
#pragma once

#include <vector>

#include "../core/SimulationEngine.h"

struct Metrics
{
    int total = 0;
    int completed = 0;
    int makespan = 0;
    double avgWaiting = 0;
    double avgTurnaround = 0;
    double avgResponse = 0;
    double avgNormTurnaround = 0;  // turnaround / burst ("slowdown"), 1.0 is ideal
    double throughput = 0;         // completed processes per tick
    double cpuUtilization = 0;     // useful ticks / (cores * elapsed)
    long contextSwitches = 0;
    long overheadTicks = 0;
    int pageFaults = 0;
    double hitRatio = 1.0;
};

struct CompareRow
{
    SchedulerType type;
    Metrics metrics;
    bool finished;
};

Metrics computeMetrics(const SimulationEngine& engine);

// Runs every scheduler on an independent copy of the workload with otherwise identical settings.
std::vector<CompareRow> compareAll(const Config& cfg, const std::vector<ProcessSpec>& workload, int maxTicks);

// --- Tuning / analysis sweeps. Every run is an independent engine, so the live workload is never touched. ---

struct QuantumRow
{
    int quantum;
    Metrics metrics;
    bool finished;
};

// Runs Round Robin on the workload once per candidate quantum (a standard ladder plus cfg.quantum), ascending.
// Everything else in `cfg` (cores, context-switch cost, memory, I/O) is held fixed.
std::vector<QuantumRow> sweepQuantum(const Config& cfg, const std::vector<ProcessSpec>& workload, int maxTicks);

struct PolicyRow
{
    ReplacementType policy;
    int frames;
    Metrics metrics;
    bool finished;
};

// Runs every replacement policy at a ladder of frame counts (plus cfg.frames) with the configured scheduler.
// Rows are ordered by frames ascending, then FIFO, LRU, CLOCK. Faults feed back into timing via the fault
// penalty, so makespan reflects the real cost of a bad policy and not just a fault count.
std::vector<PolicyRow> comparePolicies(const Config& cfg, const std::vector<ProcessSpec>& workload, int maxTicks);
