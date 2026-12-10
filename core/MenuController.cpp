#include "MenuController.h"

#include <chrono>
#include <climits>
#include <cstdlib>
#include <iostream>
#include <thread>
#include <algorithm>

#include "../metrics/MetricsEngine.h"
#include "../render/AnsiColors.h"
#include "../render/Renderer.h"
#include "../render/Sound.h"
#include "../render/Terminal.h"
#include "../utils/Exporter.h"
#include "../utils/Workloads.h"
#include "SimulationEngine.h"

namespace
{

struct InputClosed
{
};

constexpr int kMaxTicks = 200000;

std::string trim(const std::string& s)
{
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    return s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
}

std::string ask(const std::string& prompt)
{
    std::cout << prompt << std::flush;
    std::string line;
    if (!std::getline(std::cin, line)) throw InputClosed{};
    return trim(line);
}

// Asks until the answer is an integer in [lo, hi]. Empty input keeps `def`.
int askInt(const std::string& label, int lo, int hi, int def)
{
    for (;;)
    {
        const std::string s = ask("  " + label + " [" + std::to_string(lo) + "-" + std::to_string(hi) + ", default " + std::to_string(def) + "]: ");
        if (s.empty()) return def;
        char* end = nullptr;
        const long v = std::strtol(s.c_str(), &end, 10);
        if (*end == '\0' && v >= lo && v <= hi) return static_cast<int>(v);
        std::cout << Ansi::red("  Please enter a whole number between " + std::to_string(lo) + " and " + std::to_string(hi) + ".") << "\n";
    }
}

bool askYesNo(const std::string& label, bool def)
{
    for (;;)
    {
        const std::string s = ask("  " + label + (def ? " [Y/n]: " : " [y/N]: "));
        if (s.empty()) return def;
        if (s[0] == 'y' || s[0] == 'Y') return true;
        if (s[0] == 'n' || s[0] == 'N') return false;
    }
}

int menuChoice(int max)
{
    for (;;)
    {
        const std::string s = ask("\n  > ");
        char* end = nullptr;
        const long v = std::strtol(s.c_str(), &end, 10);
        if (!s.empty() && *end == '\0' && v >= 0 && v <= max) return static_cast<int>(v);
        std::cout << Ansi::red("  Choose a number from the menu.") << "\n";
    }
}

void title(const std::string& t) { std::cout << "\n" << Ansi::bold(Ansi::cyan("═══ " + t + " ═══")) << "\n"; }

}  // namespace

MenuController::MenuController() : workload_(Workloads::preset(0)) {}

void MenuController::run()
{
    try
    {
        Renderer::banner();
        std::cout << "  " << Ansi::gradient("welcome — deterministic, tick-based, and a little bit alive",
                                            120, 210, 255, 200, 130, 255)
                  << "\n";
        if (sound_ && Sound::enabled()) Sound::blip();
        mainMenu();
    }
    catch (const InputClosed&)
    {
        std::cout << "\n";  // EOF / Ctrl-D: leave quietly
    }
}

void MenuController::mainMenu()
{
    for (;;)
    {
        title("CHRONOS OS SIMULATOR");
        std::cout << Ansi::dim("  " + std::to_string(workload_.size()) + " process(es) loaded  |  " + std::string(shortName(cfg_.scheduler)) +
                               "  |  " + std::to_string(cfg_.cores) + " core(s)") << "\n\n"
                  << "  1  Run simulation\n  2  Workload (presets, CSV, edit)\n  3  Settings\n"
                  << "  4  Compare all schedulers\n  5  Tune Round Robin quantum\n  6  Compare page replacement\n  0  Exit\n";
        switch (menuChoice(6))
        {
            case 1: simulate(); break;
            case 2: workloadMenu(); break;
            case 3: settingsMenu(); break;
            case 4: compare(); break;
            case 5: tuneQuantum(); break;
            case 6: comparePolicies(); break;
            default: std::cout << "  Goodbye.\n"; return;
        }
    }
}

void MenuController::simulate()
{
    if (workload_.empty())
    {
        std::cout << Ansi::red("  The workload is empty - add processes first.") << "\n";
        return;
    }
    SimulationEngine engine(cfg_, workload_);
    const bool tty = Ansi::enabled();
    const bool keyMode = Term::interactive();

    int lastFaults = engine.memory().faults();
    auto lastBlip = std::chrono::steady_clock::now();
    auto advance = [&]() {
        lastFaults = engine.memory().faults();
        engine.tick();
        if (sound_ && engine.memory().faults() > lastFaults)
        {
            const auto now = std::chrono::steady_clock::now();
            if (now - lastBlip > std::chrono::milliseconds(140))
            {
                Sound::blip();
                lastBlip = now;
            }
        }
    };

    if (keyMode)
    {
        // Single-keypress control — no Enter needed. Cursor hidden for smooth redraw.
        Term::RawMode raw;
        if (tty) std::cout << Ansi::hideCursor();
        int stepsLeft = 0;
        bool quit = false;

        while (!engine.completed() && !quit)
        {
            if (tty) Renderer::clearScreen();
            Renderer::dashboard(engine);
            std::cout.flush();

            if (stepsLeft > 0)
            {
                --stepsLeft;
                advance();
                const int delay = stepsLeft > 200 ? 0 : animMs_;
                if (tty && delay > 0) std::this_thread::sleep_for(std::chrono::milliseconds(delay));
                continue;
            }

            std::cout << Ansi::gradient("  ▸ press a key… ", 120, 210, 255, 200, 130, 255) << std::flush;
            const int k = Term::readKey();
            if (k < 0) { quit = true; break; }
            const char ch = static_cast<char>(k);

            if (ch == ' ' || ch == '\n' || ch == '\r') stepsLeft = 1;
            else if (ch >= '1' && ch <= '9') stepsLeft = ch - '0';
            else if (ch == 'a' || ch == 'A') { stepsLeft = kMaxTicks; if (sound_) Sound::blip(); }
            else if (ch == 'r' || ch == 'R')
            {
                if (!engine.run(kMaxTicks)) std::cout << Ansi::red("  Stopped at the tick limit.") << "\n";
            }
            else if (ch == 'q' || ch == 'Q') quit = true;
            else if (ch == '+' || ch == '=') animMs_ = std::max(0, animMs_ - 20);
            else if (ch == '-' || ch == '_') animMs_ = std::min(500, animMs_ + 20);
            else if (ch == 's' || ch == 'S') { sound_ = !sound_; if (sound_) Sound::blip(); }

            if (stepsLeft > 0) { --stepsLeft; advance(); }
        }
        if (tty) std::cout << Ansi::showCursor();
        if (quit && !engine.completed()) return;  // left early: no report
    }
    else
    {
        // Line-based fallback for pipes / non-interactive terminals.
        int stepsLeft = 0;
        for (;;)
        {
            if (tty) Renderer::clearScreen();
            Renderer::dashboard(engine);
            if (engine.completed()) break;

            if (stepsLeft > 0)
            {
                --stepsLeft;
                advance();
                if (tty) std::this_thread::sleep_for(std::chrono::milliseconds(animMs_));
                continue;
            }

            const std::string cmd = ask("\n  [Enter] step  [N] N ticks  [a] autoplay  [r] run to end  [q] quit: ");
            if (cmd.empty()) engine.tick();
            else if (cmd == "q" || cmd == "Q") return;
            else if (cmd == "r" || cmd == "R")
            {
                if (!engine.run(kMaxTicks)) std::cout << Ansi::red("  Stopped at the tick limit.") << "\n";
            }
            else if (cmd == "a" || cmd == "A") stepsLeft = kMaxTicks;
            else
            {
                char* end = nullptr;
                const long n = std::strtol(cmd.c_str(), &end, 10);
                if (*end == '\0' && n > 0) stepsLeft = static_cast<int>(std::min<long>(n, kMaxTicks));
                else std::cout << Ansi::red("  Unknown command.") << "\n";
            }
            if (stepsLeft > 0)
            {
                --stepsLeft;
                advance();
            }
        }
    }

    if (engine.completed() && sound_) Sound::fanfare();
    Renderer::report(engine);
    if (askYesNo("Export results to reports/generated/?", false)) exportResults(engine);
}

void MenuController::exportResults(const SimulationEngine& engine)
{
    const std::string base = "reports/generated/" + std::string(shortName(engine.config().scheduler));
    const bool ok = Exporter::writeFile(base + ".json", Exporter::toJson(engine)) &&
                    Exporter::writeFile(base + ".csv", Exporter::processesCsv(engine));
    if (ok) std::cout << Ansi::green("  Wrote " + base + ".json and " + base + ".csv") << "\n";
    else std::cout << Ansi::red("  Could not write to reports/generated/ (does the folder exist?)") << "\n";
}

bool MenuController::hasWorkload() const
{
    if (!workload_.empty()) return true;
    std::cout << Ansi::red("  The workload is empty - add processes first.") << "\n";
    return false;
}

void MenuController::compare()
{
    if (!hasWorkload()) return;
    title("ALGORITHM COMPARISON");
    Renderer::config(cfg_);
    std::cout << "\n";
    Renderer::comparison(compareAll(cfg_, workload_, kMaxTicks));
}

void MenuController::tuneQuantum()
{
    if (!hasWorkload()) return;
    title("ROUND ROBIN QUANTUM TUNING");
    std::cout << Ansi::dim("  " + std::to_string(workload_.size()) + " process(es), " + std::to_string(cfg_.cores) + " core(s), context-switch cost " +
                           std::to_string(cfg_.contextSwitchCost) + "  |  current quantum " + std::to_string(cfg_.quantum)) << "\n\n";
    Renderer::quantumSweep(sweepQuantum(cfg_, workload_, kMaxTicks), cfg_.quantum, cfg_.contextSwitchCost);
}

void MenuController::comparePolicies()
{
    if (!hasWorkload()) return;
    title("PAGE REPLACEMENT COMPARISON");
    std::cout << Ansi::dim("  " + std::to_string(workload_.size()) + " process(es)  |  " + std::string(shortName(cfg_.scheduler)) + " scheduling  |  fault penalty " +
                           std::to_string(cfg_.faultPenalty)) << "\n";

    const auto rows = ::comparePolicies(cfg_, workload_, kMaxTicks);
    std::cout << "\n" << Ansi::bold("  At " + std::to_string(cfg_.frames) + " frames (current setting)") << "\n";
    Renderer::policyComparison(rows, cfg_.frames);
    std::cout << "\n" << Ansi::bold("  Faults vs. memory size") << "\n";
    Renderer::frameSweep(rows);
}

void MenuController::addProcess()
{
    int nextPid = 1;
    for (const ProcessSpec& s : workload_) nextPid = std::max(nextPid, s.pid + 1);

    ProcessSpec s;
    s.pid = askInt("PID", 1, 9999, nextPid);
    s.arrival = askInt("Arrival time", 0, 100000, 0);
    s.burst = askInt("CPU burst", 1, 10000, 5);
    s.priority = askInt("Priority (0 = highest)", 0, 9, 5);
    s.pages = askInt("Memory pages", 1, 64, 4);
    const int ioCount = s.burst > 1 ? askInt("Number of I/O requests", 0, std::min(5, s.burst - 1), 0) : 0;
    int last = 0;
    for (int i = 0; i < ioCount; ++i)
    {
        const int remainingSlots = ioCount - i - 1;
        const int at = askInt("  I/O #" + std::to_string(i + 1) + " after CPU tick", last + 1, s.burst - 1 - remainingSlots, last + 1);
        const int dur = askInt("  I/O #" + std::to_string(i + 1) + " duration", 1, 100, 2);
        s.io.push_back({at, dur});
        last = at;
    }

    workload_.push_back(s);
    const std::string err = Workloads::validateAll(workload_);
    if (!err.empty())
    {
        workload_.pop_back();
        std::cout << Ansi::red("  Rejected: " + err) << "\n";
    }
    else std::cout << Ansi::green("  Added P" + std::to_string(s.pid)) << "\n";
}

void MenuController::workloadMenu()
{
    for (;;)
    {
        title("WORKLOAD");
        Renderer::workloadTable(workload_);
        std::cout << "\n  1  Load preset\n  2  Add process\n  3  Delete process\n  4  Generate random\n"
                  << "  5  Load CSV file\n  6  Save CSV file\n  7  Clear all\n  0  Back\n";
        switch (menuChoice(7))
        {
            case 1:
            {
                for (int i = 0; i < Workloads::kPresetCount; ++i)
                    std::cout << "  " << i << "  " << Ansi::bold(Workloads::presetName(i)) << Ansi::dim("  - " + std::string(Workloads::presetBlurb(i))) << "\n";
                workload_ = Workloads::preset(askInt("Preset", 0, Workloads::kPresetCount - 1, 0));
                break;
            }
            case 2: addProcess(); break;
            case 3:
            {
                if (workload_.empty()) break;
                const int pid = askInt("PID to delete", 1, 9999, workload_.back().pid);
                const auto before = workload_.size();
                workload_.erase(std::remove_if(workload_.begin(), workload_.end(), [&](const ProcessSpec& s) { return s.pid == pid; }), workload_.end());
                std::cout << (workload_.size() < before ? Ansi::green("  Deleted.") : Ansi::red("  No such PID.")) << "\n";
                break;
            }
            case 4:
            {
                const int n = askInt("How many processes", 1, 40, 8);
                const int seed = askInt("Seed (same seed = same workload)", 0, 1000000, 42);
                workload_ = Workloads::random(n, static_cast<unsigned>(seed));
                break;
            }
            case 5:
            {
                const std::string path = ask("  CSV path: ");
                std::vector<ProcessSpec> loaded;
                const std::string err = Workloads::loadCsv(path, loaded);
                if (err.empty())
                {
                    workload_ = std::move(loaded);
                    std::cout << Ansi::green("  Loaded " + std::to_string(workload_.size()) + " process(es).") << "\n";
                }
                else std::cout << Ansi::red("  " + err) << "\n";
                break;
            }
            case 6:
            {
                const std::string path = ask("  Save to [workloads/custom.csv]: ");
                const std::string err = Workloads::saveCsv(path.empty() ? "workloads/custom.csv" : path, workload_);
                std::cout << (err.empty() ? Ansi::green("  Saved.") : Ansi::red("  " + err)) << "\n";
                break;
            }
            case 7:
                if (askYesNo("Remove every process?", false)) workload_.clear();
                break;
            default: return;
        }
    }
}

void MenuController::settingsMenu()
{
    for (;;)
    {
        title("SETTINGS");
        Renderer::config(cfg_);
        std::cout << "  Display   : sound " << (sound_ ? Ansi::green("on") : Ansi::dim("off"))
                  << ", animation " << animMs_ << " ms/tick\n";
        std::cout << "\n  1  Scheduling algorithm\n  2  Round Robin quantum\n  3  Priority: preemption & aging\n"
                  << "  4  MLFQ parameters\n  5  CPU cores\n  6  Context-switch cost\n  7  Memory frames\n"
                  << "  8  Page replacement policy\n  9  Page-fault penalty\n 10  I/O devices\n"
                  << " 11  Sound effects\n 12  Animation speed\n 13  Reset to defaults\n  0  Back\n";
        switch (menuChoice(13))
        {
            case 1:
                for (int i = 0; i < 5; ++i) std::cout << "  " << i + 1 << "  " << toString(kAllSchedulers[i]) << "\n";
                cfg_.scheduler = kAllSchedulers[askInt("Algorithm", 1, 5, static_cast<int>(cfg_.scheduler) + 1) - 1];
                break;
            case 2: cfg_.quantum = askInt("Quantum", 1, 64, cfg_.quantum); break;
            case 3:
                cfg_.preemptivePriority = askYesNo("Preemptive priority?", cfg_.preemptivePriority);
                cfg_.aging = askYesNo("Enable aging (anti-starvation)?", cfg_.aging);
                if (cfg_.aging) cfg_.agingInterval = askInt("Ticks waited per priority level", 1, 100, cfg_.agingInterval);
                break;
            case 4:
                cfg_.mlfqLevels = askInt("Levels", 1, 6, cfg_.mlfqLevels);
                cfg_.mlfqBaseQuantum = askInt("Base quantum (doubles per level)", 1, 32, cfg_.mlfqBaseQuantum);
                cfg_.mlfqBoostInterval = askInt("Boost interval", 5, 1000, cfg_.mlfqBoostInterval);
                break;
            case 5: cfg_.cores = askInt("Cores", 1, 8, cfg_.cores); break;
            case 6: cfg_.contextSwitchCost = askInt("Context-switch cost (ticks)", 0, 5, cfg_.contextSwitchCost); break;
            case 7: cfg_.frames = askInt("Frames", 1, 64, cfg_.frames); break;
            case 8:
                std::cout << "  1  FIFO\n  2  LRU\n  3  CLOCK (second chance)\n";
                cfg_.replacement = static_cast<ReplacementType>(askInt("Policy", 1, 3, static_cast<int>(cfg_.replacement) + 1) - 1);
                break;
            case 9: cfg_.faultPenalty = askInt("Penalty (ticks)", 0, 10, cfg_.faultPenalty); break;
            case 10: cfg_.ioDevices = askInt("Devices", 1, 4, cfg_.ioDevices); break;
            case 11:
                sound_ = !sound_;
                if (sound_) Sound::blip();
                break;
            case 12: animMs_ = askInt("Animation delay (ms/tick)", 0, 500, animMs_); break;
            case 13: cfg_ = Config{}; break;
            default: return;
        }
        cfg_.sanitize();
    }
}
