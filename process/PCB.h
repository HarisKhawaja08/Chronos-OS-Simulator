// process/PCB.h — process specification (immutable input) and control block (live state).
#pragma once

#include <cstddef>
#include <set>
#include <string>
#include <vector>

enum class State { NEW, READY, RUNNING, BLOCKED, TERMINATED };

inline const char* toString(State s)
{
    switch (s)
    {
        case State::NEW: return "NEW";
        case State::READY: return "READY";
        case State::RUNNING: return "RUNNING";
        case State::BLOCKED: return "BLOCKED";
        case State::TERMINATED: return "DONE";
    }
    return "?";
}

// An I/O request issued once the process has executed `at` ticks of CPU time.
struct IOEvent
{
    int at;
    int duration;
};

struct ProcessSpec
{
    int pid = 0;
    int arrival = 0;
    int burst = 1;      // total CPU ticks required
    int priority = 5;   // 0 (highest) .. 9 (lowest)
    int pages = 1;      // virtual pages the process touches
    std::vector<IOEvent> io;
};

// Returns an empty string when the spec is valid, otherwise a human-readable reason.
inline std::string validate(const ProcessSpec& s)
{
    if (s.pid <= 0) return "PID must be positive";
    if (s.arrival < 0 || s.arrival > 100000) return "arrival must be in 0..100000";
    if (s.burst < 1 || s.burst > 10000) return "burst must be in 1..10000";
    if (s.priority < 0 || s.priority > 9) return "priority must be in 0..9";
    if (s.pages < 1 || s.pages > 64) return "pages must be in 1..64";
    int last = 0;
    for (const IOEvent& e : s.io)
    {
        if (e.at <= last) return "I/O trigger points must be strictly increasing and >= 1";
        if (e.at >= s.burst) return "I/O trigger point must be before the process finishes";
        if (e.duration < 1 || e.duration > 100) return "I/O duration must be in 1..100";
        last = e.at;
    }
    return "";
}

struct PCB
{
    explicit PCB(const ProcessSpec& s) : spec(s), remaining(s.burst) {}

    ProcessSpec spec;
    State state = State::NEW;

    int remaining;
    int executed = 0;
    int ticksOnCpu = 0;     // consecutive ticks since last dispatch (quantum accounting)
    int waiting = 0;        // ticks spent in the ready queue
    int response = -1;      // first dispatch - arrival
    int completion = -1;
    int core = -1;
    int level = 0;          // MLFQ level
    int dispatchPriority = 0;  // effective priority at last dispatch (aging-aware preemption)
    int readyAt = 0;        // when it last entered the ready queue (aging)
    long seq = 0;           // arrival order into the ready queue (FIFO tie-break)
    int faults = 0;
    std::size_t nextIo = 0;

    int pid() const { return spec.pid; }
    int turnaround() const { return completion < 0 ? 0 : completion - spec.arrival; }
};
