#include "MetricsEngine.h"

#include <algorithm>
#include <set>

Metrics computeMetrics(const SimulationEngine& e)
{
    Metrics m;
    double wait = 0, tat = 0, resp = 0, norm = 0;
    int responded = 0;
    const auto procs = e.processes();
    m.total = static_cast<int>(procs.size());

    for (const PCB* p : procs)
    {
        if (p->response >= 0)
        {
            resp += p->response;
            ++responded;
        }
        if (p->state != State::TERMINATED) continue;
        ++m.completed;
        wait += p->waiting;
        tat += p->turnaround();
        norm += static_cast<double>(p->turnaround()) / p->spec.burst;
    }

    if (m.completed)
    {
        m.avgWaiting = wait / m.completed;
        m.avgTurnaround = tat / m.completed;
        m.avgNormTurnaround = norm / m.completed;
    }
    if (responded) m.avgResponse = resp / responded;

    m.makespan = e.now();
    if (e.now() > 0)
    {
        m.throughput = static_cast<double>(m.completed) / e.now();
        m.cpuUtilization = static_cast<double>(e.busyTicks()) / (static_cast<double>(e.cores().size()) * e.now());
    }
    m.contextSwitches = e.contextSwitches();
    m.overheadTicks = e.overheadTicks();
    m.pageFaults = e.memory().faults();
    m.hitRatio = e.memory().hitRatio();
    return m;
}

std::vector<CompareRow> compareAll(const Config& cfg, const std::vector<ProcessSpec>& workload, int maxTicks)
{
    std::vector<CompareRow> rows;
    for (SchedulerType t : kAllSchedulers)
    {
        Config c = cfg;
        c.scheduler = t;
        SimulationEngine engine(c, workload);
        const bool ok = engine.run(maxTicks);
        rows.push_back({t, computeMetrics(engine), ok});
    }
    return rows;
}

std::vector<QuantumRow> sweepQuantum(const Config& cfg, const std::vector<ProcessSpec>& workload, int maxTicks)
{
    // Past the longest burst nothing is ever preempted, so every larger quantum is just FCFS-like and adds no
    // information: the ladder stops at the first rung that covers the longest burst (cfg.quantum is always kept).
    int longestBurst = 1;
    for (const ProcessSpec& s : workload) longestBurst = std::max(longestBurst, s.burst);

    std::set<int> quanta;
    for (int q : {1, 2, 3, 4, 5, 6, 8, 10, 12, 16, 20, 32, 64})
    {
        quanta.insert(q);
        if (q >= longestBurst) break;
    }
    quanta.insert(cfg.quantum);

    std::vector<QuantumRow> rows;
    for (int q : quanta)
    {
        Config c = cfg;
        c.scheduler = SchedulerType::RR;
        c.quantum = q;
        SimulationEngine engine(c, workload);
        const bool ok = engine.run(maxTicks);
        rows.push_back({q, computeMetrics(engine), ok});
    }
    return rows;
}

std::vector<PolicyRow> comparePolicies(const Config& cfg, const std::vector<ProcessSpec>& workload, int maxTicks)
{
    std::set<int> frameCounts = {2, 3, 4, 5, 6, 8, 12, 16};
    frameCounts.insert(cfg.frames);

    std::vector<PolicyRow> rows;
    for (int f : frameCounts)
    {
        for (ReplacementType r : {ReplacementType::FIFO, ReplacementType::LRU, ReplacementType::CLOCK})
        {
            Config c = cfg;
            c.frames = f;
            c.replacement = r;
            SimulationEngine engine(c, workload);
            const bool ok = engine.run(maxTicks);
            rows.push_back({r, f, computeMetrics(engine), ok});
        }
    }
    return rows;
}
