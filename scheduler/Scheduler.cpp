// scheduler/Scheduler.cpp — base queue operations plus FCFS, RR, SRTF, Priority and MLFQ.
#include "Scheduler.h"

#include <algorithm>

void Scheduler::add(PCB* p, int now)
{
    p->readyAt = now;
    p->seq = nextSeq_++;
    ready_.push_back(p);
}

PCB* Scheduler::next(int now)
{
    if (ready_.empty()) return nullptr;
    std::size_t best = 0;
    for (std::size_t i = 1; i < ready_.size(); ++i)
        if (better(ready_[i], ready_[best], now)) best = i;
    PCB* chosen = ready_[best];
    ready_.erase(ready_.begin() + static_cast<std::ptrdiff_t>(best));
    onDispatch(chosen, now);
    return chosen;
}

void Scheduler::remove(PCB* p)
{
    ready_.erase(std::remove(ready_.begin(), ready_.end(), p), ready_.end());
}

std::vector<PCB*> Scheduler::ordered(int now) const
{
    std::vector<PCB*> sorted = ready_;
    std::sort(sorted.begin(), sorted.end(), [&](const PCB* a, const PCB* b) { return better(a, b, now); });
    return sorted;
}

namespace
{

class FCFS : public Scheduler
{
public:
    using Scheduler::Scheduler;
    const char* name() const override { return toString(SchedulerType::FCFS); }
};

class RR : public Scheduler
{
public:
    using Scheduler::Scheduler;
    const char* name() const override { return toString(SchedulerType::RR); }
    int quantumFor(const PCB*) const override { return cfg_.quantum; }
    bool checkPreempt(PCB* running, int) override
    {
        return running->ticksOnCpu >= cfg_.quantum && !ready_.empty();
    }
};

class SRTF : public Scheduler
{
public:
    using Scheduler::Scheduler;
    const char* name() const override { return toString(SchedulerType::SRTF); }
    bool checkPreempt(PCB* running, int) override
    {
        return std::any_of(ready_.begin(), ready_.end(),
                           [&](const PCB* r) { return r->remaining < running->remaining; });
    }

protected:
    bool better(const PCB* a, const PCB* b, int) const override
    {
        if (a->remaining != b->remaining) return a->remaining < b->remaining;
        return a->seq < b->seq;
    }
};

class PriorityScheduler : public Scheduler
{
public:
    using Scheduler::Scheduler;
    const char* name() const override { return toString(SchedulerType::PRIORITY); }
    // A process keeps the (aged) priority it was dispatched with, and only a ready process whose
    // *base* priority beats that preempts it. Aging therefore decides who is picked at dispatch time
    // without making equal-priority processes swap every few ticks.
    bool checkPreempt(PCB* running, int) override
    {
        if (!cfg_.preemptivePriority) return false;
        return std::any_of(ready_.begin(), ready_.end(),
                           [&](const PCB* r) { return r->spec.priority < running->dispatchPriority; });
    }

protected:
    void onDispatch(PCB* p, int now) override { p->dispatchPriority = effective(p, now); }

    // Lower number = more important. Aging promotes long-waiting ready processes.
    int effective(const PCB* p, int now) const
    {
        if (!cfg_.aging || p->state != State::READY) return p->spec.priority;
        return std::max(0, p->spec.priority - (now - p->readyAt) / cfg_.agingInterval);
    }
    bool better(const PCB* a, const PCB* b, int now) const override
    {
        const int ea = effective(a, now), eb = effective(b, now);
        if (ea != eb) return ea < eb;
        return a->seq < b->seq;
    }
};

class MLFQ : public Scheduler
{
public:
    using Scheduler::Scheduler;
    const char* name() const override { return toString(SchedulerType::MLFQ); }
    int quantumFor(const PCB* p) const override { return cfg_.mlfqBaseQuantum << std::min(p->level, 16); }

    bool checkPreempt(PCB* running, int) override
    {
        if (running->ticksOnCpu >= quantumFor(running))
        {
            // Burned its whole slice without blocking: demote one level.
            running->level = std::min(running->level + 1, cfg_.mlfqLevels - 1);
            running->ticksOnCpu = 0;
            return !ready_.empty();
        }
        return std::any_of(ready_.begin(), ready_.end(),
                           [&](const PCB* r) { return r->level < running->level; });
    }

    void onTick(int now) override
    {
        // Periodic boost: everything waiting returns to the top level so CPU hogs can't starve others.
        if (now > 0 && now % cfg_.mlfqBoostInterval == 0)
            for (PCB* p : ready_) p->level = 0;
    }

protected:
    bool better(const PCB* a, const PCB* b, int) const override
    {
        if (a->level != b->level) return a->level < b->level;
        return a->seq < b->seq;
    }
};

}  // namespace

std::unique_ptr<Scheduler> makeScheduler(const Config& cfg)
{
    switch (cfg.scheduler)
    {
        case SchedulerType::FCFS: return std::make_unique<FCFS>(cfg);
        case SchedulerType::RR: return std::make_unique<RR>(cfg);
        case SchedulerType::SRTF: return std::make_unique<SRTF>(cfg);
        case SchedulerType::PRIORITY: return std::make_unique<PriorityScheduler>(cfg);
        case SchedulerType::MLFQ: return std::make_unique<MLFQ>(cfg);
    }
    return std::make_unique<FCFS>(cfg);
}
