// core/MenuController.h — interactive terminal front-end.
#pragma once

#include <string>
#include <vector>

#include "../process/PCB.h"
#include "../utils/Config.h"

class MenuController
{
public:
    MenuController();
    void run();

private:
    void mainMenu();
    void simulate();
    void workloadMenu();
    void settingsMenu();
    void compare();
    void tuneQuantum();
    void comparePolicies();
    bool hasWorkload() const;
    void addProcess();
    void exportResults(const class SimulationEngine& engine);

    Config cfg_;
    std::vector<ProcessSpec> workload_;
    bool sound_ = true;   // terminal-bell sound effects
    int animMs_ = 120;    // autoplay delay between ticks (ms)
};
