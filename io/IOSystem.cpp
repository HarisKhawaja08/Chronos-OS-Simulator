#include "IOSystem.h"

#include <algorithm>

void IOSystem::request(PCB* p, int duration, bool pageFault)
{
    waiting_.push_back({p, std::max(1, duration), pageFault});
}

std::vector<PCB*> IOSystem::tick()
{
    std::vector<PCB*> done;
    for (auto it = active_.begin(); it != active_.end();)
    {
        if (--it->remaining <= 0)
        {
            done.push_back(it->process);
            it = active_.erase(it);
        }
        else
            ++it;
    }
    while (static_cast<int>(active_.size()) < devices_ && !waiting_.empty())
    {
        active_.push_back(waiting_.front());
        waiting_.pop_front();
    }
    return done;
}

void IOSystem::forget(PCB* p)
{
    active_.erase(std::remove_if(active_.begin(), active_.end(), [&](const Request& r) { return r.process == p; }),
                  active_.end());
    waiting_.erase(std::remove_if(waiting_.begin(), waiting_.end(), [&](const Request& r) { return r.process == p; }),
                   waiting_.end());
}
