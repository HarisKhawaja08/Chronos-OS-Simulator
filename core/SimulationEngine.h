// core/SimulationEngine.h — deterministic tick-based multi-core CPU/memory/I-O simulator.
//
// An engine is built from a (Config, workload) pair and then only ever moves
// forward. To change settings or the workload, build a new engine — this keeps
// the state machine free of "what if the config changes mid-run" edge cases.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "../io/IOSystem.h"
#include "../memory/MemoryManager.h"
#include "../process/PCB.h"
#include "../scheduler/Scheduler.h"
#include "../utils/Config.h"

struct CoreState
{
    PCB* running = nullptr;
    int switchLeft = 0;  // remaining context-switch overhead ticks
    int lastPid = -1;
};

struct Event
{
    int time;
    std::string text;
};

class SimulationEngine
{
public:
    static constexpr int kIdle = -1;    // gantt marker: core idle
    static constexpr int kSwitch = -2;  // gantt marker: context-switch overhead

    SimulationEngine(Config cfg, const std::vector<ProcessSpec>& specs);
    SimulationEngine(const SimulationEngine&) = delete;
    SimulationEngine& operator=(const SimulationEngine&) = delete;

    void tick();
    bool run(int maxTicks);  // true if the workload finished within maxTicks
    bool completed() const { return terminated_ == processes_.size(); }

    int now() const { return now_; }
    const Config& config() const { return cfg_; }
    std::vector<const PCB*> processes() const;
    const std::vector<CoreState>& cores() const { return cores_; }
    const Scheduler& scheduler() const { return *sched_; }
    const MemoryManager& memory() const { return memory_; }
    const IOSystem& io() const { return io_; }
    const std::vector<std::vector<int>>& gantt() const { return gantt_; }
    const std::vector<Event>& events() const { return events_; }
    long contextSwitches() const { return contextSwitches_; }
    long busyTicks() const { return busyTicks_; }
    long overheadTicks() const { return overheadTicks_; }

private:
    void admitArrivals();
    void advanceIO();
    void handlePreemption();
    void dispatchIdleCores();
    void executeCores();
    void block(CoreState& core, PCB* p, int duration, bool pageFault);
    int pageFor(const PCB& p) const;
    void log(const std::string& text);

    Config cfg_;
    std::vector<std::unique_ptr<PCB>> processes_;
    std::unique_ptr<Scheduler> sched_;
    MemoryManager memory_;
    IOSystem io_;
    std::vector<CoreState> cores_;
    std::vector<std::vector<int>> gantt_;
    std::vector<Event> events_;

    int now_ = 0;
    std::size_t terminated_ = 0;
    long contextSwitches_ = 0;
    long busyTicks_ = 0;
    long overheadTicks_ = 0;
};
