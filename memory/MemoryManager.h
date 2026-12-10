// memory/MemoryManager.h — demand paging with global page replacement.
#pragma once

#include <cstddef>
#include <map>
#include <utility>
#include <vector>

#include "../utils/Config.h"

struct Frame
{
    int pid = -1;
    int page = -1;
    int loadedAt = 0;
    int lastUsed = 0;
    bool referenced = false;
    bool used() const { return pid >= 0; }
};

class MemoryManager
{
public:
    explicit MemoryManager(int frames = 8, ReplacementType policy = ReplacementType::LRU);

    // Touch (pid, page). Returns true on a page fault.
    bool access(int pid, int page, int now);
    void release(int pid);  // free every frame owned by pid

    const std::vector<Frame>& frames() const { return frames_; }
    ReplacementType policy() const { return policy_; }
    int accesses() const { return accesses_; }
    int faults() const { return faults_; }
    double hitRatio() const { return accesses_ ? 1.0 - static_cast<double>(faults_) / accesses_ : 1.0; }
    int faultsOf(int pid) const;
    std::pair<int, int> lastEvicted() const { return lastEvicted_; }  // (pid, page) or (-1, -1)

private:
    std::size_t pickVictim();

    std::vector<Frame> frames_;
    ReplacementType policy_;
    std::size_t hand_ = 0;
    int accesses_ = 0;
    int faults_ = 0;
    std::map<int, int> faultsByPid_;
    std::pair<int, int> lastEvicted_{-1, -1};
};
