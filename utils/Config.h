// utils/Config.h — every tunable knob of a simulation, as a plain value type.
#pragma once

#include <algorithm>

enum class SchedulerType { FCFS, RR, SRTF, PRIORITY, MLFQ };
enum class ReplacementType { FIFO, LRU, CLOCK };

constexpr SchedulerType kAllSchedulers[] = {SchedulerType::FCFS, SchedulerType::RR, SchedulerType::SRTF,
                                            SchedulerType::PRIORITY, SchedulerType::MLFQ};

inline const char* toString(SchedulerType t)
{
    switch (t)
    {
        case SchedulerType::FCFS: return "First-Come First-Served";
        case SchedulerType::RR: return "Round Robin";
        case SchedulerType::SRTF: return "Shortest Remaining Time First";
        case SchedulerType::PRIORITY: return "Priority";
        case SchedulerType::MLFQ: return "Multi-Level Feedback Queue";
    }
    return "?";
}

inline const char* shortName(SchedulerType t)
{
    switch (t)
    {
        case SchedulerType::FCFS: return "FCFS";
        case SchedulerType::RR: return "RR";
        case SchedulerType::SRTF: return "SRTF";
        case SchedulerType::PRIORITY: return "PRIORITY";
        case SchedulerType::MLFQ: return "MLFQ";
    }
    return "?";
}

inline const char* toString(ReplacementType r)
{
    switch (r)
    {
        case ReplacementType::FIFO: return "FIFO";
        case ReplacementType::LRU: return "LRU";
        case ReplacementType::CLOCK: return "CLOCK";
    }
    return "?";
}

struct Config
{
    // CPU scheduling
    SchedulerType scheduler = SchedulerType::RR;
    int quantum = 4;                 // Round Robin time slice
    bool preemptivePriority = true;  // Priority: preempt when a better process is ready
    bool aging = true;               // Priority: waiting improves effective priority
    int agingInterval = 5;           // ticks waited per priority level gained
    int mlfqLevels = 3;
    int mlfqBaseQuantum = 2;         // level N gets base << N ticks
    int mlfqBoostInterval = 40;      // periodic anti-starvation boost to level 0
    int cores = 1;
    int contextSwitchCost = 0;       // ticks of pure overhead per dispatch of a different process

    // Memory (demand paging, global replacement)
    int frames = 8;
    ReplacementType replacement = ReplacementType::LRU;
    int faultPenalty = 1;            // ticks a process blocks on the disk after a page fault

    // I/O
    int ioDevices = 1;

    // Clamp everything into a range the engine is guaranteed to handle.
    void sanitize()
    {
        quantum = std::clamp(quantum, 1, 64);
        agingInterval = std::clamp(agingInterval, 1, 100);
        mlfqLevels = std::clamp(mlfqLevels, 1, 6);
        mlfqBaseQuantum = std::clamp(mlfqBaseQuantum, 1, 32);
        mlfqBoostInterval = std::clamp(mlfqBoostInterval, 5, 1000);
        cores = std::clamp(cores, 1, 8);
        contextSwitchCost = std::clamp(contextSwitchCost, 0, 5);
        frames = std::clamp(frames, 1, 64);
        faultPenalty = std::clamp(faultPenalty, 0, 10);
        ioDevices = std::clamp(ioDevices, 1, 4);
    }
};
