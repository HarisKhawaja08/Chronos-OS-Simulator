#include "MemoryManager.h"

MemoryManager::MemoryManager(int frames, ReplacementType policy)
    : frames_(static_cast<std::size_t>(std::max(1, frames))), policy_(policy)
{
}

bool MemoryManager::access(int pid, int page, int now)
{
    ++accesses_;
    lastEvicted_ = {-1, -1};

    for (Frame& f : frames_)
    {
        if (f.pid == pid && f.page == page)
        {
            f.lastUsed = now;
            f.referenced = true;
            return false;
        }
    }

    ++faults_;
    ++faultsByPid_[pid];
    Frame& slot = frames_[pickVictim()];
    if (slot.used()) lastEvicted_ = {slot.pid, slot.page};
    slot = Frame{pid, page, now, now, true};
    return true;
}

void MemoryManager::release(int pid)
{
    for (Frame& f : frames_)
        if (f.pid == pid) f = Frame{};
}

int MemoryManager::faultsOf(int pid) const
{
    auto it = faultsByPid_.find(pid);
    return it == faultsByPid_.end() ? 0 : it->second;
}

std::size_t MemoryManager::pickVictim()
{
    for (std::size_t i = 0; i < frames_.size(); ++i)
        if (!frames_[i].used()) return i;

    switch (policy_)
    {
        case ReplacementType::FIFO:
        {
            std::size_t v = 0;
            for (std::size_t i = 1; i < frames_.size(); ++i)
                if (frames_[i].loadedAt < frames_[v].loadedAt) v = i;
            return v;
        }
        case ReplacementType::LRU:
        {
            std::size_t v = 0;
            for (std::size_t i = 1; i < frames_.size(); ++i)
                if (frames_[i].lastUsed < frames_[v].lastUsed) v = i;
            return v;
        }
        case ReplacementType::CLOCK:
        {
            // Second chance: sweep, clearing reference bits, until an unreferenced frame turns up.
            for (;;)
            {
                const std::size_t cur = hand_;
                hand_ = (hand_ + 1) % frames_.size();
                if (frames_[cur].referenced)
                    frames_[cur].referenced = false;
                else
                    return cur;
            }
        }
    }
    return 0;
}
