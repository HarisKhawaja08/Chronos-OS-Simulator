// src/main.cpp — entry point: interactive menu by default, scriptable headless mode via flags.
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include "../core/MenuController.h"
#include "../metrics/MetricsEngine.h"
#include "../render/AnsiColors.h"
#include "../render/Renderer.h"
#include "../utils/Exporter.h"
#include "../utils/Workloads.h"

namespace
{

constexpr int kMaxTicks = 200000;

void usage()
{
    std::cout <<
R"(Chronos OS Simulator

Usage:
  chronos                          interactive menu
  chronos [options]                headless run (prints a report, JSON, or comparison)

Options:
  --run <src>        workload: preset id 0-4 | path/to/file.csv | random:COUNT[:SEED]   (default: 0)
  --sched <name>     fcfs | rr | srtf | priority | mlfq   (or 1-5)                     (default: rr)
  --quantum N        Round Robin time slice
  --cores N          CPU cores (1-8)
  --ctx N            context-switch cost in ticks
  --frames N         physical memory frames
  --policy <name>    fifo | lru | clock
  --io N             I/O devices
  --no-aging         disable priority aging
  --non-preemptive   non-preemptive priority scheduling
  --compare          compare all five schedulers on the workload
  --tune-quantum     sweep the Round Robin quantum and show wait/response/overhead trade-offs
  --compare-policies compare FIFO/LRU/CLOCK, plus faults across a range of frame counts
  --json             print the full run as JSON
  --save-workload F  write the selected workload to CSV file F and exit
  --no-color         disable ANSI colours
  -h, --help         show this help

Presets: 0 Balanced Mix, 1 Convoy Effect, 2 Priority Starvation, 3 I/O Bound Mix, 4 Memory Pressure
)";
}

bool toInt(const std::string& s, int& out)
{
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    if (s.empty() || *end != '\0' || v < -1000000 || v > 1000000) return false;
    out = static_cast<int>(v);
    return true;
}

bool parseScheduler(std::string s, SchedulerType& out)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (s == "fcfs" || s == "1") out = SchedulerType::FCFS;
    else if (s == "rr" || s == "2") out = SchedulerType::RR;
    else if (s == "srtf" || s == "3") out = SchedulerType::SRTF;
    else if (s == "priority" || s == "4") out = SchedulerType::PRIORITY;
    else if (s == "mlfq" || s == "5") out = SchedulerType::MLFQ;
    else return false;
    return true;
}

bool parsePolicy(std::string s, ReplacementType& out)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (s == "fifo") out = ReplacementType::FIFO;
    else if (s == "lru") out = ReplacementType::LRU;
    else if (s == "clock") out = ReplacementType::CLOCK;
    else return false;
    return true;
}

// Returns an error message, or "" on success.
std::string selectWorkload(const std::string& src, std::vector<ProcessSpec>& out)
{
    int id;
    if (toInt(src, id))
    {
        if (id < 0 || id >= Workloads::kPresetCount) return "preset must be 0-" + std::to_string(Workloads::kPresetCount - 1);
        out = Workloads::preset(id);
        return "";
    }
    if (src.rfind("random:", 0) == 0)
    {
        int count = 0, seed = 42;
        const std::string rest = src.substr(7);
        const auto colon = rest.find(':');
        if (!toInt(rest.substr(0, colon), count) || count < 1 || count > 40) return "random:COUNT needs COUNT in 1-40";
        if (colon != std::string::npos && !toInt(rest.substr(colon + 1), seed)) return "bad random seed";
        out = Workloads::random(count, static_cast<unsigned>(seed));
        return "";
    }
    return Workloads::loadCsv(src, out);
}

}  // namespace

int main(int argc, char** argv)
{
    const std::vector<std::string> args(argv + 1, argv + argc);
    Config cfg;
    std::string workloadSrc = "0", savePath;
    bool headless = false, json = false, doCompare = false, doTune = false, doPolicies = false;

    auto bad = [](const std::string& msg) {
        std::cerr << "chronos: " << msg << "\nTry 'chronos --help'.\n";
        return 2;
    };

    for (std::size_t i = 0; i < args.size(); ++i)
    {
        const std::string& a = args[i];
        auto next = [&](std::string& out) { if (i + 1 >= args.size()) return false; out = args[++i]; return true; };
        auto nextInt = [&](int& out) { std::string s; return next(s) && toInt(s, out); };
        std::string v;

        if (a == "-h" || a == "--help") { usage(); return 0; }
        else if (a == "--no-color") Ansi::enabled() = false;
        else if (a == "--json") headless = json = true;
        else if (a == "--compare") headless = doCompare = true;
        else if (a == "--tune-quantum") headless = doTune = true;
        else if (a == "--compare-policies") headless = doPolicies = true;
        else if (a == "--no-aging") cfg.aging = false;
        else if (a == "--non-preemptive") cfg.preemptivePriority = false;
        else if (a == "--run") { if (!next(workloadSrc)) return bad("--run needs a value"); headless = true; }
        else if (a == "--save-workload") { if (!next(savePath)) return bad("--save-workload needs a path"); }
        else if (a == "--sched") { if (!next(v) || !parseScheduler(v, cfg.scheduler)) return bad("--sched expects fcfs|rr|srtf|priority|mlfq"); headless = true; }
        else if (a == "--policy") { if (!next(v) || !parsePolicy(v, cfg.replacement)) return bad("--policy expects fifo|lru|clock"); }
        else if (a == "--quantum") { if (!nextInt(cfg.quantum)) return bad("--quantum expects an integer"); }
        else if (a == "--cores") { if (!nextInt(cfg.cores)) return bad("--cores expects an integer"); }
        else if (a == "--ctx") { if (!nextInt(cfg.contextSwitchCost)) return bad("--ctx expects an integer"); }
        else if (a == "--frames") { if (!nextInt(cfg.frames)) return bad("--frames expects an integer"); }
        else if (a == "--io") { if (!nextInt(cfg.ioDevices)) return bad("--io expects an integer"); }
        else return bad("unknown option '" + a + "'");
    }
    cfg.sanitize();

    try
    {
        if (!savePath.empty())
        {
            std::vector<ProcessSpec> w;
            std::string err = selectWorkload(workloadSrc, w);
            if (err.empty()) err = Workloads::saveCsv(savePath, w);
            if (!err.empty()) return bad(err);
            std::cout << "Saved " << w.size() << " process(es) to " << savePath << "\n";
            return 0;
        }

        if (!headless)
        {
            std::cout << Ansi::setTitle("Chronos OS Simulator");
            MenuController().run();
            return 0;
        }

        std::vector<ProcessSpec> workload;
        const std::string err = selectWorkload(workloadSrc, workload);
        if (!err.empty()) return bad(err);

        if (doCompare)
        {
            Renderer::config(cfg);
            std::cout << "\n";
            Renderer::comparison(compareAll(cfg, workload, kMaxTicks));
            return 0;
        }

        if (doTune)
        {
            std::cout << "Round Robin quantum sweep  (" << workload.size() << " processes, " << cfg.cores << " core(s), context-switch cost "
                      << cfg.contextSwitchCost << ")\n\n";
            Renderer::quantumSweep(sweepQuantum(cfg, workload, kMaxTicks), cfg.quantum, cfg.contextSwitchCost);
            return 0;
        }

        if (doPolicies)
        {
            const auto rows = comparePolicies(cfg, workload, kMaxTicks);
            std::cout << "Page replacement comparison  (" << shortName(cfg.scheduler) << " scheduling, fault penalty " << cfg.faultPenalty << ")\n\n"
                      << "At " << cfg.frames << " frames\n";
            Renderer::policyComparison(rows, cfg.frames);
            std::cout << "\nFaults vs. memory size\n";
            Renderer::frameSweep(rows);
            return 0;
        }

        SimulationEngine engine(cfg, workload);
        const bool finished = engine.run(kMaxTicks);
        if (json) std::cout << Exporter::toJson(engine);
        else Renderer::report(engine);
        if (!finished)
        {
            std::cerr << "chronos: simulation did not finish within " << kMaxTicks << " ticks\n";
            return 1;
        }
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << "chronos: fatal error: " << e.what() << "\n";
        return 1;
    }
}
