// tests/engine_tests.cpp — dependency-free test suite. Run with `make test`.
// Expected values are textbook results worked out by hand.
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#include "../metrics/MetricsEngine.h"
#include "../utils/Exporter.h"
#include "../utils/Workloads.h"

namespace
{
int g_failed = 0, g_checks = 0;

#define CHECK(cond)                                                                \
    do {                                                                           \
        ++g_checks;                                                                \
        if (!(cond)) { ++g_failed; std::printf("    FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)
#define CHECK_NEAR(a, b) CHECK(std::fabs((a) - (b)) < 1e-6)

ProcessSpec mk(int pid, int arr, int burst, int pri = 5, int pages = 1, std::vector<IOEvent> io = {})
{
    return ProcessSpec{pid, arr, burst, pri, pages, std::move(io)};
}

Config quiet(SchedulerType t)
{
    Config c;
    c.scheduler = t;
    c.contextSwitchCost = 0;
    c.faultPenalty = 0;   // isolate CPU scheduling from paging effects
    c.frames = 64;
    return c;
}

SimulationEngine& runIt(std::unique_ptr<SimulationEngine>& holder, Config c, const std::vector<ProcessSpec>& w)
{
    holder = std::make_unique<SimulationEngine>(c, w);
    CHECK(holder->run(100000));
    return *holder;
}

const PCB* find(const SimulationEngine& e, int pid)
{
    for (const PCB* p : e.processes()) if (p->pid() == pid) return p;
    return nullptr;
}

void fcfs()
{
    std::unique_ptr<SimulationEngine> h;
    auto& e = runIt(h, quiet(SchedulerType::FCFS), {mk(1, 0, 24), mk(2, 0, 3), mk(3, 0, 3)});
    CHECK(find(e, 1)->waiting == 0 && find(e, 2)->waiting == 24 && find(e, 3)->waiting == 27);
    CHECK_NEAR(computeMetrics(e).avgWaiting, 17.0);
    CHECK(e.now() == 30);
}

void roundRobin()
{
    std::unique_ptr<SimulationEngine> h;
    Config c = quiet(SchedulerType::RR);
    c.quantum = 4;
    auto& e = runIt(h, c, {mk(1, 0, 24), mk(2, 0, 3), mk(3, 0, 3)});
    CHECK(find(e, 1)->waiting == 6 && find(e, 2)->waiting == 4 && find(e, 3)->waiting == 7);
    CHECK(find(e, 2)->completion == 7 && find(e, 3)->completion == 10 && find(e, 1)->completion == 30);
}

void srtf()
{
    std::unique_ptr<SimulationEngine> h;
    auto& e = runIt(h, quiet(SchedulerType::SRTF), {mk(1, 0, 8), mk(2, 1, 4), mk(3, 2, 9), mk(4, 3, 5)});
    CHECK(find(e, 1)->waiting == 9 && find(e, 2)->waiting == 0 && find(e, 3)->waiting == 15 && find(e, 4)->waiting == 2);
    CHECK_NEAR(computeMetrics(e).avgWaiting, 6.5);
}

void priority()
{
    std::unique_ptr<SimulationEngine> h;
    Config c = quiet(SchedulerType::PRIORITY);
    c.preemptivePriority = false;
    c.aging = false;
    auto& e = runIt(h, c, {mk(1, 0, 5, 3), mk(2, 0, 3, 1), mk(3, 0, 2, 2)});
    CHECK(find(e, 2)->completion == 3 && find(e, 3)->completion == 5 && find(e, 1)->completion == 10);
}

void priorityPreemptionAndAging()
{
    std::unique_ptr<SimulationEngine> h;
    Config c = quiet(SchedulerType::PRIORITY);
    c.preemptivePriority = true;
    c.aging = false;
    auto& e = runIt(h, c, {mk(1, 0, 10, 5), mk(2, 2, 2, 1)});
    CHECK(find(e, 2)->completion == 4);  // preempts P1 immediately on arrival

    // Starvation: with a constant stream of urgent work, only aging lets the victim in early.
    std::vector<ProcessSpec> w = Workloads::preset(2);
    Config noAge = quiet(SchedulerType::PRIORITY);
    noAge.aging = false;
    Config age = noAge;
    age.aging = true;
    age.agingInterval = 2;
    SimulationEngine a(noAge, w), b(age, w);
    CHECK(a.run(10000) && b.run(10000));
    CHECK(find(b, 5)->completion < find(a, 5)->completion);
}

void mlfq()
{
    std::unique_ptr<SimulationEngine> h;
    Config c = quiet(SchedulerType::MLFQ);
    c.mlfqLevels = 3;
    c.mlfqBaseQuantum = 2;
    c.mlfqBoostInterval = 1000;
    // CPU hog + short interactive job arriving later: the short job must beat the hog's completion.
    auto& e = runIt(h, c, {mk(1, 0, 30), mk(2, 10, 2)});
    CHECK(find(e, 1)->level == 2);                       // hog sank to the bottom level
    CHECK(find(e, 2)->completion < find(e, 1)->completion);
    CHECK(find(e, 2)->response <= 2);                    // arrives at top level -> served quickly
}

void multiCoreAndContextSwitch()
{
    std::unique_ptr<SimulationEngine> h;
    Config c = quiet(SchedulerType::FCFS);
    c.cores = 2;
    auto& e = runIt(h, c, {mk(1, 0, 4), mk(2, 0, 4)});
    CHECK(e.now() == 4);

    std::unique_ptr<SimulationEngine> h1, h2;
    Config c0 = quiet(SchedulerType::RR), c2 = c0;
    c2.contextSwitchCost = 2;
    c0.quantum = c2.quantum = 3;
    auto w = std::vector<ProcessSpec>{mk(1, 0, 9), mk(2, 0, 9)};
    auto& e0 = runIt(h1, c0, w);
    auto& e2 = runIt(h2, c2, w);
    CHECK(e2.now() > e0.now());
    CHECK(e2.overheadTicks() == e2.contextSwitches() * 2);
    CHECK(computeMetrics(e2).cpuUtilization < 1.0);
}

void ioBlocking()
{
    std::unique_ptr<SimulationEngine> h;
    // Runs ticks 0-1, blocked ticks 2-4, runs ticks 5-6 => completes at 7.
    auto& e = runIt(h, quiet(SchedulerType::FCFS), {mk(1, 0, 4, 5, 1, {{2, 3}})});
    CHECK(find(e, 1)->completion == 7);

    // Single device serialises two simultaneous requests; two devices overlap them.
    auto w = std::vector<ProcessSpec>{mk(1, 0, 3, 5, 1, {{1, 4}}), mk(2, 0, 3, 5, 1, {{1, 4}})};
    Config one = quiet(SchedulerType::FCFS), two = one;
    two.ioDevices = 2;
    std::unique_ptr<SimulationEngine> a, b;
    CHECK(runIt(a, one, w).now() > runIt(b, two, w).now());
}

void pagingPolicies()
{
    const int ref[] = {1, 2, 3, 4, 1, 2, 5, 1, 2, 3, 4, 5};  // Belady's classic reference string
    auto faults = [&](int frames, ReplacementType r) {
        MemoryManager m(frames, r);
        int t = 0;
        for (int page : ref) m.access(1, page, t++);
        return m.faults();
    };
    CHECK(faults(3, ReplacementType::FIFO) == 9);
    CHECK(faults(4, ReplacementType::FIFO) == 10);  // Belady's anomaly
    CHECK(faults(3, ReplacementType::LRU) == 10);
    CHECK(faults(4, ReplacementType::LRU) == 8);
    CHECK(faults(3, ReplacementType::CLOCK) > 0 && faults(12, ReplacementType::CLOCK) == 5);

    MemoryManager m(2, ReplacementType::LRU);
    m.access(1, 0, 0); m.access(2, 0, 1);
    m.release(1);
    int used = 0;
    for (const Frame& f : m.frames()) used += f.used();
    CHECK(used == 1);
}

void memoryPressureAlwaysFinishes()
{
    for (auto policy : {ReplacementType::FIFO, ReplacementType::LRU, ReplacementType::CLOCK})
        for (SchedulerType t : kAllSchedulers)
        {
            Config c;
            c.scheduler = t;
            c.frames = 4;
            c.replacement = policy;
            c.faultPenalty = 3;
            c.cores = 2;
            SimulationEngine e(c, Workloads::preset(4));
            CHECK(e.run(100000));
        }
}

void everyPresetEverySchedulerFinishes()
{
    for (int id = 0; id < Workloads::kPresetCount; ++id)
        for (SchedulerType t : kAllSchedulers)
        {
            Config c;
            c.scheduler = t;
            SimulationEngine e(c, Workloads::preset(id));
            CHECK(e.run(100000));
            const Metrics m = computeMetrics(e);
            CHECK(m.completed == m.total && m.cpuUtilization <= 1.0 + 1e-9);
            for (const PCB* p : e.processes())  // fundamental accounting identity
                CHECK(p->turnaround() >= p->spec.burst && p->waiting >= 0 && p->response >= 0);
        }
}

void determinismAndRandom()
{
    Config c;
    SimulationEngine a(c, Workloads::random(12, 7)), b(c, Workloads::random(12, 7));
    a.run(100000);
    b.run(100000);
    CHECK(Exporter::toJson(a) == Exporter::toJson(b));
    CHECK(Workloads::validateAll(Workloads::random(40, 1)).empty());
}

void csvAndValidation()
{
    const std::string path = "/tmp/chronos_test.csv";
    auto w = Workloads::preset(3);
    CHECK(Workloads::saveCsv(path, w).empty());
    std::vector<ProcessSpec> back;
    CHECK(Workloads::loadCsv(path, back).empty());
    CHECK(back.size() == w.size() && back[0].io.size() == w[0].io.size() && back[0].io[0].duration == 3);

    auto bad = [&](const std::string& body) {
        std::ofstream(path) << body;
        std::vector<ProcessSpec> out;
        return Workloads::loadCsv(path, out);
    };
    CHECK(!bad("1,0,5,5,2\n1,1,5,5,2\n").empty());      // duplicate pid
    CHECK(!bad("1,0,0,5,2\n").empty());                   // zero burst
    CHECK(!bad("1,0,5,5,2,9:1\n").empty());               // I/O after process ends
    CHECK(!bad("1,0,abc,5,2\n").empty());                 // non-numeric
    CHECK(!bad("").empty());                              // empty file
    CHECK(bad("# c\npid,arrival,burst,priority,pages,io\n1,0,5,5,2,\n").empty());
    CHECK(!Workloads::loadCsv("/nonexistent/file.csv", back).empty());
}

void jsonShape()
{
    Config c;
    SimulationEngine e(c, Workloads::preset(0));
    e.run(100000);
    const std::string j = Exporter::toJson(e);
    CHECK(j.find("\"metrics\"") != std::string::npos && j.find("\"gantt\"") != std::string::npos);
    int depth = 0;
    for (char ch : j) { if (ch == '{' || ch == '[') ++depth; if (ch == '}' || ch == ']') --depth; CHECK(depth >= 0); }
    CHECK(depth == 0);
}

void edgeCases()
{
    SimulationEngine empty(Config{}, {});
    CHECK(empty.completed());
    CHECK(computeMetrics(empty).total == 0);

    std::unique_ptr<SimulationEngine> h;
    auto& late = runIt(h, quiet(SchedulerType::FCFS), {mk(1, 50, 2)});  // long idle gap before arrival
    CHECK(find(late, 1)->completion == 52);

    Config wild;
    wild.cores = 99; wild.quantum = -3; wild.frames = 0; wild.ioDevices = 0;
    SimulationEngine clamped(wild, Workloads::preset(0));
    CHECK(clamped.config().cores == 8 && clamped.config().quantum == 1 && clamped.config().frames == 1);
    CHECK(clamped.run(100000));
}

}  // namespace

void tuningSweeps()
{
    // Textbook RR workload (bursts 24/3/3, no overhead): quantum 4 gives avg wait 17/3, a huge quantum degenerates to FCFS (17).
    const std::vector<ProcessSpec> w = {mk(1, 0, 24), mk(2, 0, 3), mk(3, 0, 3)};
    Config c = quiet(SchedulerType::FCFS);  // scheduler field must be ignored: the sweep always runs RR
    const auto rows = sweepQuantum(c, w, 100000);

    CHECK(!rows.empty());
    for (std::size_t i = 1; i < rows.size(); ++i) CHECK(rows[i].quantum > rows[i - 1].quantum);
    for (const QuantumRow& r : rows) CHECK(r.finished && r.metrics.completed == 3);

    const QuantumRow* q4 = nullptr;
    for (const QuantumRow& r : rows) if (r.quantum == 4) q4 = &r;
    CHECK(q4 != nullptr);
    if (q4) CHECK_NEAR(q4->metrics.avgWaiting, 17.0 / 3.0);
    CHECK_NEAR(rows.back().metrics.avgWaiting, 17.0);  // quantum >= longest burst == FCFS
    CHECK(rows.back().quantum >= 24 && rows.back().quantum < 64);

    // Context-switch overhead can only grow as the quantum shrinks.
    c.contextSwitchCost = 1;
    const auto costly = sweepQuantum(c, w, 100000);
    for (std::size_t i = 1; i < costly.size(); ++i) CHECK(costly[i].metrics.contextSwitches <= costly[i - 1].metrics.contextSwitches);

    // A non-standard configured quantum is always present so the UI can mark it.
    c.quantum = 7;
    bool has7 = false;
    for (const QuantumRow& r : sweepQuantum(c, w, 100000)) has7 = has7 || r.quantum == 7;
    CHECK(has7);

    // Policy comparison: three policies per frame count, ascending frames, cfg.frames included, live config untouched.
    Config m = quiet(SchedulerType::RR);
    m.frames = 6;
    m.replacement = ReplacementType::CLOCK;
    m.faultPenalty = 1;
    const auto pr = comparePolicies(m, Workloads::preset(4), 200000);
    CHECK(pr.size() % 3 == 0 && !pr.empty());
    bool hasCurrent = false;
    for (std::size_t i = 0; i < pr.size(); i += 3)
    {
        CHECK(pr[i].policy == ReplacementType::FIFO && pr[i + 1].policy == ReplacementType::LRU && pr[i + 2].policy == ReplacementType::CLOCK);
        CHECK(pr[i].frames == pr[i + 1].frames && pr[i].frames == pr[i + 2].frames);
        if (i >= 3) CHECK(pr[i].frames > pr[i - 3].frames);
        hasCurrent = hasCurrent || pr[i].frames == 6;
    }
    for (const PolicyRow& r : pr) CHECK(r.finished);
    CHECK(hasCurrent);
    CHECK(m.replacement == ReplacementType::CLOCK && m.frames == 6);

    // The row for (6 frames, CLOCK) must equal a direct run of the same configuration.
    SimulationEngine direct(m, Workloads::preset(4));
    CHECK(direct.run(200000));
    for (const PolicyRow& r : pr)
        if (r.frames == 6 && r.policy == ReplacementType::CLOCK) CHECK(r.metrics.pageFaults == computeMetrics(direct).pageFaults);

    // More memory never hurts under LRU (a stack algorithm) for a fixed reference string; with one process, timing can't reorder it.
    Config one = quiet(SchedulerType::FCFS);
    one.faultPenalty = 0;
    one.replacement = ReplacementType::LRU;
    const auto lone = comparePolicies(one, {mk(1, 0, 40, 5, 12)}, 100000);
    int prev = 1 << 30;
    for (const PolicyRow& r : lone)
        if (r.policy == ReplacementType::LRU)
        {
            CHECK(r.metrics.pageFaults <= prev);
            prev = r.metrics.pageFaults;
        }
}

int main()
{
    struct T { const char* name; void (*fn)(); };
    const T tests[] = {
        {"FCFS textbook example", fcfs},
        {"Round Robin textbook example", roundRobin},
        {"SRTF textbook example", srtf},
        {"Priority (non-preemptive)", priority},
        {"Priority preemption + aging", priorityPreemptionAndAging},
        {"MLFQ demotion & responsiveness", mlfq},
        {"Multi-core & context-switch cost", multiCoreAndContextSwitch},
        {"I/O blocking & devices", ioBlocking},
        {"Page replacement (Belady)", pagingPolicies},
        {"Thrashing always terminates", memoryPressureAlwaysFinishes},
        {"All presets x all schedulers", everyPresetEverySchedulerFinishes},
        {"Determinism & random workloads", determinismAndRandom},
        {"CSV round-trip & validation", csvAndValidation},
        {"JSON export shape", jsonShape},
        {"Edge cases", edgeCases},
        {"Quantum & policy sweeps", tuningSweeps},
    };
    for (const T& t : tests)
    {
        const int before = g_failed;
        t.fn();
        std::printf("  [%s] %s\n", g_failed == before ? " ok " : "FAIL", t.name);
    }
    std::printf("\n%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
