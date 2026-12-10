// scheduler/Scheduler.h — ready-queue abstraction shared by all algorithms.
//
// The ready queue is a flat vector scanned with a per-algorithm `better()`
// comparator. A heap would go stale as soon as aging changes priorities of
// already-queued processes; with a handful of processes, a scan is both
// simpler and always correct.
#pragma once

#include <memory>
#include <vector>

#include "../process/PCB.h"
#include "../utils/Config.h"

class Scheduler
{
public:
    explicit Scheduler(const Config& cfg) : cfg_(cfg) {}
    virtual ~Scheduler() = default;

    void add(PCB* p, int now);
    PCB* next(int now);
    void remove(PCB* p);
    bool empty() const { return ready_.empty(); }
    const std::vector<PCB*>& queue() const { return ready_; }
    std::vector<PCB*> ordered(int now) const;  // queue in the order it would be served

    // Should the process on a core be pulled off right now? May update scheduler
    // bookkeeping on `running` (MLFQ demotes on quantum expiry).
    virtual bool checkPreempt(PCB* running, int now)
    {
        (void)running;
        (void)now;
        return false;
    }
    virtual void onTick(int now) { (void)now; }
    virtual int quantumFor(const PCB* p) const
    {
        (void)p;
        return 0;  // 0 = no time slice
    }
    virtual const char* name() const = 0;

protected:
    virtual void onDispatch(PCB* p, int now) { (void)p; (void)now; }
    virtual bool better(const PCB* a, const PCB* b, int now) const
    {
        (void)now;
        return a->seq < b->seq;
    }

    Config cfg_;
    std::vector<PCB*> ready_;
    long nextSeq_ = 0;
};

std::unique_ptr<Scheduler> makeScheduler(const Config& cfg);
