#include "SimulationEngine.h"

#include <algorithm>

namespace
{
constexpr std::size_t kMaxEvents = 5000;
std::string P(int pid) { return "P" + std::to_string(pid); }
}  // namespace

SimulationEngine::SimulationEngine(Config cfg, const std::vector<ProcessSpec>& specs)
    : cfg_((cfg.sanitize(), cfg)),
      sched_(makeScheduler(cfg_)),
      memory_(cfg_.frames, cfg_.replacement),
      io_(cfg_.ioDevices),
      cores_(static_cast<std::size_t>(cfg_.cores)),
      gantt_(static_cast<std::size_t>(cfg_.cores))
{
    for (const ProcessSpec& s : specs) processes_.push_back(std::make_unique<PCB>(s));
    // Stable order by arrival then pid so same-tick arrivals queue deterministically.
    std::stable_sort(processes_.begin(), processes_.end(), [](const auto& a, const auto& b) {
        if (a->spec.arrival != b->spec.arrival) return a->spec.arrival < b->spec.arrival;
        return a->spec.pid < b->spec.pid;
    });
}

std::vector<const PCB*> SimulationEngine::processes() const
{
    std::vector<const PCB*> out;
    out.reserve(processes_.size());
    for (const auto& p : processes_) out.push_back(p.get());
    std::sort(out.begin(), out.end(), [](const PCB* a, const PCB* b) { return a->pid() < b->pid(); });
    return out;
}

void SimulationEngine::log(const std::string& text)
{
    if (events_.size() < kMaxEvents) events_.push_back({now_, text});
}

void SimulationEngine::admitArrivals()
{
    for (auto& up : processes_)
    {
        PCB* p = up.get();
        if (p->state == State::NEW && p->spec.arrival <= now_)
        {
            p->state = State::READY;
            sched_->add(p, now_);
            log(P(p->pid()) + " arrived");
        }
    }
}

void SimulationEngine::advanceIO()
{
    for (PCB* p : io_.tick())
    {
        p->state = State::READY;
        sched_->add(p, now_);
        log(P(p->pid()) + " I/O complete");
    }
}

void SimulationEngine::handlePreemption()
{
    // Budget: never preempt more cores than there are surplus ready processes, otherwise
    // one better arrival would knock *every* core's process off (pure churn).
    int idle = 0;
    for (const CoreState& c : cores_)
        if (!c.running) ++idle;
    int budget = static_cast<int>(sched_->queue().size()) - idle;

    for (CoreState& core : cores_)
    {
        if (!core.running || core.switchLeft > 0) continue;
        // Always consult the scheduler (MLFQ demotes on slice expiry even with an empty queue),
        // but only act on the answer while there is surplus ready work.
        if (!sched_->checkPreempt(core.running, now_) || budget <= 0) continue;

        PCB* p = core.running;
        p->state = State::READY;
        p->core = -1;
        sched_->add(p, now_);
        core.running = nullptr;
        --budget;
        log(P(p->pid()) + " preempted");
    }
}

void SimulationEngine::dispatchIdleCores()
{
    for (std::size_t i = 0; i < cores_.size(); ++i)
    {
        CoreState& core = cores_[i];
        if (core.running) continue;
        PCB* next = sched_->next(now_);
        if (!next) break;  // nothing left for any other idle core either

        core.running = next;
        next->state = State::RUNNING;
        next->ticksOnCpu = 0;
        next->core = static_cast<int>(i);
        if (next->response < 0) next->response = now_ - next->spec.arrival;

        if (core.lastPid != next->pid())
        {
            ++contextSwitches_;
            core.switchLeft = cfg_.contextSwitchCost;
        }
        core.lastPid = next->pid();
        log(P(next->pid()) + " -> CPU" + std::to_string(i));
    }
}

int SimulationEngine::pageFor(const PCB& p) const
{
    // Deterministic locality model: ~70% sequential sweeps through the address space,
    // ~30% scattered references. Realistic enough to make LRU/FIFO/CLOCK behave differently.
    unsigned h = static_cast<unsigned>(p.pid()) * 2654435761u ^ (static_cast<unsigned>(p.executed) * 40503u + 12345u);
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    if (h % 10 < 7) return (p.executed / 8) % p.spec.pages;
    return static_cast<int>((h / 10) % static_cast<unsigned>(p.spec.pages));
}

void SimulationEngine::block(CoreState& core, PCB* p, int duration, bool pageFault)
{
    p->state = State::BLOCKED;
    p->core = -1;
    core.running = nullptr;
    io_.request(p, duration, pageFault);
}

void SimulationEngine::executeCores()
{
    for (std::size_t i = 0; i < cores_.size(); ++i)
    {
        CoreState& core = cores_[i];
        if (!core.running)
        {
            gantt_[i].push_back(kIdle);
            continue;
        }
        if (core.switchLeft > 0)
        {
            gantt_[i].push_back(kSwitch);
            --core.switchLeft;
            ++overheadTicks_;
            continue;
        }

        PCB* p = core.running;
        gantt_[i].push_back(p->pid());
        ++busyTicks_;

        const int page = pageFor(*p);
        const bool fault = memory_.access(p->pid(), page, now_);
        if (fault)
        {
            ++p->faults;
            const auto ev = memory_.lastEvicted();
            std::string msg = P(p->pid()) + " page fault on page " + std::to_string(page);
            if (ev.first >= 0) msg += " (evicts " + P(ev.first) + ":" + std::to_string(ev.second) + ")";
            log(msg);
        }

        --p->remaining;
        ++p->executed;
        ++p->ticksOnCpu;

        if (p->remaining <= 0)
        {
            p->state = State::TERMINATED;
            p->completion = now_ + 1;
            p->core = -1;
            memory_.release(p->pid());
            core.running = nullptr;
            ++terminated_;
            log(P(p->pid()) + " finished");
            continue;
        }

        if (p->nextIo < p->spec.io.size() && p->spec.io[p->nextIo].at == p->executed)
        {
            const IOEvent ev = p->spec.io[p->nextIo++];
            block(core, p, ev.duration, false);
            log(P(p->pid()) + " blocked on I/O for " + std::to_string(ev.duration));
        }
        else if (fault && cfg_.faultPenalty > 0)
        {
            // The faulting instruction completes once the page is paged in; the process then
            // waits for the disk. Progress is guaranteed even under heavy thrashing.
            block(core, p, cfg_.faultPenalty, true);
            log(P(p->pid()) + " waiting for disk (page fault)");
        }
    }
}

void SimulationEngine::tick()
{
    admitArrivals();
    advanceIO();
    handlePreemption();
    dispatchIdleCores();
    executeCores();
    for (PCB* p : sched_->queue()) ++p->waiting;
    sched_->onTick(now_);
    ++now_;
}

bool SimulationEngine::run(int maxTicks)
{
    for (int i = 0; i < maxTicks && !completed(); ++i) tick();
    return completed();
}
