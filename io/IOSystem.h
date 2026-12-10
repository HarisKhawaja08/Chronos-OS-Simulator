// io/IOSystem.h — N identical devices, one FIFO wait queue. Also models the paging disk.
#pragma once

#include <deque>
#include <vector>

#include "../process/PCB.h"

class IOSystem
{
public:
    struct Request
    {
        PCB* process;
        int remaining;
        bool pageFault;
    };

    explicit IOSystem(int devices = 1) : devices_(devices < 1 ? 1 : devices) {}

    void request(PCB* p, int duration, bool pageFault);
    std::vector<PCB*> tick();  // advance one tick, return processes whose request just finished
    void forget(PCB* p);

    bool empty() const { return active_.empty() && waiting_.empty(); }
    int devices() const { return devices_; }
    const std::vector<Request>& active() const { return active_; }
    const std::deque<Request>& waiting() const { return waiting_; }

private:
    int devices_;
    std::vector<Request> active_;
    std::deque<Request> waiting_;
};
