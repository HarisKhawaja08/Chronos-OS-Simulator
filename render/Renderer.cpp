#include "Renderer.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "AnsiColors.h"

namespace Renderer
{

namespace
{

std::string pad(const std::string& s, std::size_t w, bool right = false)
{
    if (s.size() >= w) return s;
    return right ? std::string(w - s.size(), ' ') + s : s + std::string(w - s.size(), ' ');
}

// Repeat a (possibly multi-byte UTF-8) glyph n times.
std::string rep(const std::string& unit, std::size_t n)
{
    std::string out;
    out.reserve(unit.size() * n);
    for (std::size_t i = 0; i < n; ++i) out += unit;
    return out;
}

std::string num(double v, int prec = 2)
{
    std::ostringstream os;
    os << std::fixed << std::setprecision(prec) << v;
    return os.str();
}

// Count printable columns in a string that may contain ANSI escapes and UTF-8.
std::size_t visibleLen(const std::string& s)
{
    std::size_t n = 0;
    for (std::size_t i = 0; i < s.size();)
    {
        if (s[i] == '\033')
        {
            ++i;
            if (i < s.size() && s[i] == '[')
            {
                ++i;
                while (i < s.size() && !(s[i] >= '@' && s[i] <= '~')) ++i;
                if (i < s.size()) ++i;
            }
            else if (i < s.size())
            {
                ++i;
            }
            continue;
        }
        const unsigned char c = static_cast<unsigned char>(s[i++]);
        if ((c & 0xC0) == 0x80) continue;  // UTF-8 continuation byte
        ++n;
    }
    return n;
}

std::string padVisible(const std::string& s, std::size_t w)
{
    const std::size_t len = visibleLen(s);
    return len >= w ? s : s + std::string(w - len, ' ');
}

std::string pidTag(int pid, std::size_t width = 0)
{
    const std::string plain = "P" + std::to_string(pid);
    return Ansi::pidFg(pid, plain) + std::string(width > plain.size() ? width - plain.size() : 0, ' ');
}

std::string stateTag(State s, std::size_t width)
{
    const std::string t = pad(toString(s), width);
    switch (s)
    {
        case State::RUNNING: return Ansi::green(t);
        case State::READY: return Ansi::yellow(t);
        case State::BLOCKED: return Ansi::red(t);
        case State::TERMINATED: return Ansi::cyan(t);
        default: return Ansi::dim(t);
    }
}

std::string stateGlyph(State s)
{
    switch (s)
    {
        case State::RUNNING: return Ansi::green("▶");
        case State::READY: return Ansi::yellow("●");
        case State::BLOCKED: return Ansi::red("⏸");
        case State::TERMINATED: return Ansi::cyan("✔");
        default: return Ansi::dim("·");
    }
}

void heading(const std::string& title)
{
    const std::string dot = Ansi::gradient("◆", 90, 200, 255, 220, 120, 255);
    std::cout << "\n  " << dot << " " << Ansi::gradient(title, 120, 210, 255, 200, 130, 255) << " ";
    const int used = 5 + static_cast<int>(title.size());
    std::cout << Ansi::dim(rep("─", static_cast<std::size_t>(std::max<int>(0, 74 - used)))) << "\n";
}

// Solid gradient gauge: filled blocks in the process colour, empty blocks dim.
std::string blockGauge(double frac, int width, int pid)
{
    frac = std::clamp(frac, 0.0, 1.0);
    int filled = static_cast<int>(std::lround(frac * width));
    filled = std::clamp(filled, 0, width);
    return Ansi::pidFg(pid, rep("█", static_cast<std::size_t>(filled))) +
           Ansi::dim(rep("░", static_cast<std::size_t>(width - filled)));
}

std::string greenGauge(double frac, int width)
{
    frac = std::clamp(frac, 0.0, 1.0);
    int filled = static_cast<int>(std::lround(frac * width));
    filled = std::clamp(filled, 0, width);
    return Ansi::green(rep("█", static_cast<std::size_t>(filled))) +
           Ansi::dim(rep("░", static_cast<std::size_t>(width - filled)));
}

// Sparkline from a 0..1 series using partial block characters, coloured by load.
std::string sparkline(const std::vector<double>& vals)
{
    static const char* blocks[] = {"▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
    std::string out;
    for (double v : vals)
    {
        v = std::clamp(v, 0.0, 1.0);
        const int idx = std::min(7, static_cast<int>(std::floor(v * 7.999)));
        const int col = v < 0.4 ? 45 : (v < 0.75 ? 51 : 46);  // blue -> cyan -> green
        out += Ansi::fg256(col, blocks[idx]);
    }
    return out;
}

// Fraction of cores busy per tick over the most recent `window` ticks.
std::vector<double> recentUtil(const SimulationEngine& e, int window)
{
    const auto& g = e.gantt();
    const int cores = static_cast<int>(g.size());
    const int end = e.now();
    const int start = std::max(0, end - window);
    std::vector<double> v;
    for (int t = start; t < end; ++t)
    {
        int busy = 0;
        for (const auto& lane : g)
            if (t < static_cast<int>(lane.size()))
            {
                const int m = lane[static_cast<std::size_t>(t)];
                if (m == SimulationEngine::kSwitch || m >= 0) ++busy;
            }
        v.push_back(cores > 0 ? static_cast<double>(busy) / cores : 0.0);
    }
    return v;
}

std::string eventColor(const std::string& t)
{
    auto has = [&](const char* k) { return t.find(k) != std::string::npos; };
    if (has("page fault") || has("disk")) return Ansi::red(t);
    if (has("I/O")) return Ansi::cyan(t);
    if (has("preempted")) return Ansi::yellow(t);
    if (has("CPU")) return Ansi::yellow(t);
    if (has("finished")) return Ansi::green(t);
    if (has("arrived")) return Ansi::magenta(t);
    return Ansi::white(t);
}

std::string ganttCell(int v)
{
    if (v == SimulationEngine::kIdle) return Ansi::dim("· ");
    if (v == SimulationEngine::kSwitch) return Ansi::yellow("▒▒");
    return Ansi::pidBg(v, pad(std::to_string(v % 100), 2, true));
}

}  // namespace

void clearScreen()
{
    if (Ansi::enabled()) std::cout << "\033[2J\033[H";
}

void banner()
{
    static const char* logo[] = {
        " ██████╗██╗  ██╗██████╗  ██████╗ ███╗   ██╗ ██████╗ ███████╗",
        "██╔════╝██║  ██║██╔══██╗██╔═══██╗████╗  ██║██╔═══██╗██╔════╝",
        "██║     ███████║██████╔╝██║   ██║██╔██╗ ██║██║   ██║███████╗",
        "██║     ██╔══██║██╔══██╗██║   ██║██║╚██╗██║██║   ██║╚════██║",
        "╚██████╗██║  ██║██║  ██║╚██████╔╝██║ ╚████║╚██████╔╝███████║",
        " ╚═════╝╚═╝  ╚═╝╚═╝  ╚═╝ ╚═════╝ ╚═╝  ╚═══╝ ╚═════╝ ╚══════╝",
    };
    constexpr int kLines = 6;
    std::cout << "\n";
    for (int i = 0; i < kLines; ++i)
    {
        if (Ansi::enabled()) std::cout << Ansi::lineGradient(i, kLines) << logo[i] << "\033[0m\n";
        else std::cout << logo[i] << "\n";
    }
    std::cout << "  " << Ansi::gradient("deterministic  ·  CPU  ·  memory  ·  I/O  simulator", 120, 200, 255, 220, 120, 255)
              << "   " << Ansi::dim("v1.0") << "\n";
}

void config(const Config& c)
{
    std::cout << "  Scheduler : " << Ansi::bold(toString(c.scheduler));
    if (c.scheduler == SchedulerType::RR) std::cout << "  (quantum " << c.quantum << ")";
    if (c.scheduler == SchedulerType::PRIORITY)
        std::cout << "  (" << (c.preemptivePriority ? "preemptive" : "non-preemptive") << ", aging "
                  << (c.aging ? "every " + std::to_string(c.agingInterval) + " ticks" : "off") << ")";
    if (c.scheduler == SchedulerType::MLFQ)
        std::cout << "  (" << c.mlfqLevels << " levels, base quantum " << c.mlfqBaseQuantum << ", boost every "
                  << c.mlfqBoostInterval << ")";
    std::cout << "\n  CPU       : " << c.cores << " core(s), context-switch cost " << c.contextSwitchCost << "\n";
    std::cout << "  Memory    : " << c.frames << " frames, " << toString(c.replacement) << " replacement, fault penalty "
              << c.faultPenalty << "\n";
    std::cout << "  I/O       : " << c.ioDevices << " device(s)\n";
}

void quantumSweep(const std::vector<QuantumRow>& rows, int currentQuantum, int contextSwitchCost)
{
    const QuantumRow* bestWait = nullptr;
    const QuantumRow* bestResp = nullptr;
    for (const QuantumRow& r : rows)
    {
        if (!r.finished) continue;
        if (!bestWait || r.metrics.avgWaiting < bestWait->metrics.avgWaiting - 1e-9) bestWait = &r;
        if (!bestResp || r.metrics.avgResponse < bestResp->metrics.avgResponse - 1e-9) bestResp = &r;
    }
    auto cell = [](double v, const QuantumRow* best, double bestVal, std::size_t w) {
        const std::string s = pad(num(v), w);
        return best && std::fabs(v - bestVal) < 1e-9 ? Ansi::green(s) : s;
    };
    const double wMin = bestWait ? bestWait->metrics.avgWaiting : 0, rMin = bestResp ? bestResp->metrics.avgResponse : 0;
    double tMin = 1e18;
    for (const QuantumRow& r : rows)
        if (r.finished) tMin = std::min(tMin, r.metrics.avgTurnaround);

    std::cout << Ansi::bold("  QUANTUM   WAIT    TAT     RESP    CTX    OVERHEAD  MAKESPAN  CPU%") << "\n";
    for (const QuantumRow& r : rows)
    {
        const Metrics& m = r.metrics;
        std::cout << "  " << pad(std::to_string(r.quantum), 10);
        if (!r.finished)
        {
            std::cout << Ansi::red("did not finish within the tick limit") << "\n";
            continue;
        }
        std::cout << cell(m.avgWaiting, bestWait, wMin, 8) << cell(m.avgTurnaround, bestWait, tMin, 8)
                  << cell(m.avgResponse, bestResp, rMin, 8) << pad(std::to_string(m.contextSwitches), 7)
                  << pad(std::to_string(m.overheadTicks), 10) << pad(std::to_string(m.makespan), 10) << num(m.cpuUtilization * 100, 1)
                  << (r.quantum == currentQuantum ? Ansi::cyan("   < current") : "") << "\n";
    }
    std::cout << Ansi::dim("  green = best in column (lower is better)") << "\n\n";

    if (bestWait) std::cout << "  Lowest avg waiting : " << Ansi::bold("q = " + std::to_string(bestWait->quantum)) << "  (" << num(bestWait->metrics.avgWaiting) << ")\n";
    if (bestResp) std::cout << "  Lowest avg response: " << Ansi::bold("q = " + std::to_string(bestResp->quantum)) << "  (" << num(bestResp->metrics.avgResponse) << ")\n";
    if (contextSwitchCost == 0)
        std::cout << Ansi::dim("  Context-switch cost is 0, so tiny quanta look free. Raise it in Settings to see the overhead trade-off.") << "\n";
}

void policyComparison(const std::vector<PolicyRow>& rows, int frames)
{
    std::vector<const PolicyRow*> sel;
    for (const PolicyRow& r : rows)
        if (r.frames == frames && r.finished) sel.push_back(&r);

    int minFaults = 1 << 30, minSpan = 1 << 30;
    for (const PolicyRow* r : sel)
    {
        minFaults = std::min(minFaults, r->metrics.pageFaults);
        minSpan = std::min(minSpan, r->metrics.makespan);
    }

    std::cout << Ansi::bold("  POLICY   FAULTS  HIT%    MAKESPAN  AVG WAIT  CPU%") << "\n";
    for (const PolicyRow* r : sel)
    {
        const Metrics& m = r->metrics;
        const std::string faults = pad(std::to_string(m.pageFaults), 8), span = pad(std::to_string(m.makespan), 10);
        std::cout << "  " << pad(toString(r->policy), 9) << (m.pageFaults == minFaults ? Ansi::green(faults) : faults)
                  << pad(num(m.hitRatio * 100, 1), 8) << (m.makespan == minSpan ? Ansi::green(span) : span)
                  << pad(num(m.avgWaiting), 10) << num(m.cpuUtilization * 100, 1) << "\n";
    }
    std::cout << Ansi::dim("  green = best in column") << "\n";
}

void frameSweep(const std::vector<PolicyRow>& rows)
{
    constexpr ReplacementType kPolicies[] = {ReplacementType::FIFO, ReplacementType::LRU, ReplacementType::CLOCK};
    constexpr std::size_t kCol = 9;

    std::cout << Ansi::bold("  FRAMES    ");
    for (ReplacementType p : kPolicies) std::cout << Ansi::bold(pad(toString(p), kCol));
    std::cout << "\n";

    int previous[3] = {-1, -1, -1};
    bool anomaly = false;
    for (std::size_t i = 0; i + 2 < rows.size(); i += 3)
    {
        int minFaults = 1 << 30;
        for (std::size_t k = 0; k < 3; ++k)
            if (rows[i + k].finished) minFaults = std::min(minFaults, rows[i + k].metrics.pageFaults);

        std::cout << "  " << pad(std::to_string(rows[i].frames), 10);
        for (std::size_t k = 0; k < 3; ++k)
        {
            const PolicyRow& r = rows[i + k];
            if (!r.finished)
            {
                std::cout << pad("--", kCol);
                continue;
            }
            const int f = r.metrics.pageFaults;
            const bool worse = previous[k] >= 0 && f > previous[k];  // more frames, yet more faults
            anomaly = anomaly || worse;
            previous[k] = f;
            const std::string txt = pad(std::to_string(f) + (worse ? "!" : ""), kCol);
            std::cout << (worse ? Ansi::red(txt) : f == minFaults ? Ansi::green(txt) : txt);
        }
        std::cout << "\n";
    }
    std::cout << Ansi::dim("  page faults per run; green = fewest at that frame count") << "\n";
    if (anomaly) std::cout << Ansi::red("  !") << Ansi::dim(" = more frames produced more faults (Belady's anomaly)") << "\n";
}

void workloadTable(const std::vector<ProcessSpec>& w)
{
    std::cout << Ansi::bold("  PID  ARR  BURST  PRI  PAGES  I/O (at:duration)") << "\n";
    for (const ProcessSpec& s : w)
    {
        std::string io;
        for (const IOEvent& e : s.io) io += (io.empty() ? "" : " ") + std::to_string(e.at) + ":" + std::to_string(e.duration);
        std::cout << "  " << pidTag(s.pid, 5) << pad(std::to_string(s.arrival), 5) << pad(std::to_string(s.burst), 7)
                  << pad(std::to_string(s.priority), 5) << pad(std::to_string(s.pages), 7) << (io.empty() ? "-" : io) << "\n";
    }
}

void processTable(const SimulationEngine& e)
{
    std::cout << Ansi::bold("     PID  STATE     ARR  BURST  LEFT  PRI  WAIT  RESP  DONE  TAT  FLT") << "\n";
    for (const PCB* p : e.processes())
    {
        const bool done = p->state == State::TERMINATED;
        std::cout << "  " << stateGlyph(p->state) << " " << pidTag(p->pid(), 5) << stateTag(p->state, 10)
                  << pad(std::to_string(p->spec.arrival), 5) << pad(std::to_string(p->spec.burst), 7)
                  << pad(std::to_string(p->remaining), 6) << pad(std::to_string(p->spec.priority), 5)
                  << pad(std::to_string(p->waiting), 6) << pad(p->response < 0 ? "-" : std::to_string(p->response), 6)
                  << pad(done ? std::to_string(p->completion) : "-", 6)
                  << pad(done ? std::to_string(p->turnaround()) : "-", 5) << p->faults << "\n";
    }
}

void gantt(const SimulationEngine& e, int from, int to)
{
    constexpr int kPerRow = 20;
    from = std::max(0, from - from % 5);
    to = std::min(to, e.now());
    if (to <= from)
    {
        std::cout << "  " << Ansi::dim("(nothing to show yet)") << "\n";
        return;
    }
    for (int row = from; row < to; row += kPerRow)
    {
        const int end = std::min(row + kPerRow, to);
        std::string ruler = "       ";
        for (int t = row; t < end; t += 5)
        {
            const std::string label = std::to_string(t);
            ruler += label + std::string(label.size() < 15 ? 15 - label.size() : 1, ' ');
        }
        std::cout << Ansi::dim(ruler) << "\n";
        for (std::size_t c = 0; c < e.gantt().size(); ++c)
        {
            std::cout << "  " << Ansi::bold(Ansi::cyan("CPU" + std::to_string(c))) << " ";
            for (int t = row; t < end; ++t) std::cout << ganttCell(e.gantt()[c][static_cast<std::size_t>(t)]);
            std::cout << "\n";
        }
    }
    std::cout << "  " << Ansi::dim("legend:") << " " << Ansi::pidBg(1, "01") << Ansi::dim(" = PID running ·")
              << " " << Ansi::dim("·") << Ansi::dim(" = idle · ") << Ansi::yellow("▒▒") << Ansi::dim(" = context switch") << "\n";
}

void metrics(const Metrics& m)
{
    std::cout << "  Finished         : " << m.completed << " / " << m.total << "   (makespan " << m.makespan << " ticks)\n";
    std::cout << "  Avg waiting      : " << Ansi::bold(num(m.avgWaiting)) << "\n";
    std::cout << "  Avg turnaround   : " << Ansi::bold(num(m.avgTurnaround)) << "   (slowdown " << num(m.avgNormTurnaround) << "x)\n";
    std::cout << "  Avg response     : " << Ansi::bold(num(m.avgResponse)) << "\n";
    std::cout << "  Throughput       : " << num(m.throughput, 3) << " proc/tick\n";
    std::cout << "  CPU utilisation  : " << Ansi::bold(num(m.cpuUtilization * 100, 1)) << "%  " << greenGauge(m.cpuUtilization, 24) << "\n";
    std::cout << "  Context switches : " << m.contextSwitches << "   (overhead " << m.overheadTicks << " ticks)\n";
    std::cout << "  Page faults      : " << m.pageFaults << "   (hit ratio " << num(m.hitRatio * 100, 1) << "%)\n";
}

void comparison(const std::vector<CompareRow>& rows)
{
    double bestWait = 1e18, bestTat = 1e18, bestResp = 1e18;
    for (const CompareRow& r : rows)
    {
        if (!r.finished) continue;
        bestWait = std::min(bestWait, r.metrics.avgWaiting);
        bestTat = std::min(bestTat, r.metrics.avgTurnaround);
        bestResp = std::min(bestResp, r.metrics.avgResponse);
    }
    auto cell = [](double v, double best, std::size_t w) {
        const std::string s = pad(num(v), w);
        return std::abs(v - best) < 1e-9 ? Ansi::green(s) : s;
    };

    std::cout << Ansi::bold("  ALGORITHM   WAIT    TAT     RESP    THRU   CPU%    CTX   FAULTS") << "\n";
    for (const CompareRow& r : rows)
    {
        const Metrics& m = r.metrics;
        std::cout << "  " << pad(shortName(r.type), 10) << "  ";
        if (!r.finished)
        {
            std::cout << Ansi::red("did not finish within the tick limit") << "\n";
            continue;
        }
        std::cout << cell(m.avgWaiting, bestWait, 8) << cell(m.avgTurnaround, bestTat, 8) << cell(m.avgResponse, bestResp, 8)
                  << pad(num(m.throughput, 3), 7) << pad(num(m.cpuUtilization * 100, 1), 8) << pad(std::to_string(m.contextSwitches), 6)
                  << m.pageFaults << "\n";
    }
    std::cout << Ansi::dim("  green = best in column (lower is better for WAIT / TAT / RESP)") << "\n";
}

void dashboard(const SimulationEngine& e)
{
    const Config& c = e.config();
    const bool done = e.completed();
    const int frame = e.now();

    const std::size_t W = 74;
    auto boxLine = [&](const std::string& content) {
        std::cout << "  " << Ansi::grey("│ ") << padVisible(content, W - 4) << Ansi::grey(" │") << "\n";
    };

    std::cout << "  " << Ansi::gradient("╭" + rep("─", W - 2) + "╮", 90, 200, 255, 220, 120, 255) << "\n";

    const std::string status = done ? Ansi::green(Ansi::bold("✔ COMPLETE"))
                                     : Ansi::yellow(Ansi::bold(std::string(Ansi::spinner(frame)) + " RUNNING "));
    std::string l1 = status;
    l1 += "  " + Ansi::bold(Ansi::cyan("t=" + std::to_string(e.now())));
    l1 += "   " + Ansi::gradient(std::string(e.scheduler().name()), 120, 210, 255, 200, 130, 255);
    if (c.scheduler == SchedulerType::RR) l1 += Ansi::dim(" (q=" + std::to_string(c.quantum) + ")");
    boxLine(l1);

    int total = 0, finished = 0;
    for (const PCB* p : e.processes())
    {
        ++total;
        if (p->state == State::TERMINATED) ++finished;
    }
    const double frac = total ? static_cast<double>(finished) / total : 0.0;
    std::string l2 = Ansi::bold(std::to_string(c.cores)) + " core" + (c.cores > 1 ? "s" : "");
    l2 += Ansi::grey(" · ") + Ansi::cyan(toString(c.replacement)) + " " + std::to_string(c.frames) + "f";
    l2 += Ansi::grey(" · ") + Ansi::bold(std::to_string(c.ioDevices)) + " I/O";
    l2 += Ansi::grey(" · done ") + greenGauge(frac, 10) + " " + std::to_string(finished) + "/" + std::to_string(total);
    boxLine(l2);

    std::cout << "  " << Ansi::gradient("╰" + rep("─", W - 2) + "╯", 220, 120, 255, 90, 200, 255) << "\n";

    heading("CPU");
    for (std::size_t i = 0; i < e.cores().size(); ++i)
    {
        const CoreState& core = e.cores()[i];
        std::cout << "  " << Ansi::bold(Ansi::cyan("CPU" + std::to_string(i))) << "  ";
        if (!core.running)
        {
            std::cout << Ansi::dim("· idle") << "\n";
            continue;
        }
        const PCB* p = core.running;
        const double frac = p->spec.burst ? static_cast<double>(p->executed) / p->spec.burst : 0.0;
        std::cout << Ansi::pidFg(p->pid(), Ansi::bold(" P" + std::to_string(p->pid()) + " ")) << " "
                  << blockGauge(frac, 22, p->pid()) << " " << Ansi::bold(num(frac * 100, 0) + "%")
                  << Ansi::dim("  " + std::to_string(p->executed) + "/" + std::to_string(p->spec.burst) + " · " +
                               std::to_string(p->remaining) + " left");
        if (core.switchLeft > 0)
            std::cout << "  " << Ansi::yellow(Ansi::blink("⇄ context switch"));
        else if (e.scheduler().quantumFor(p) > 0)
            std::cout << "  " << Ansi::dim("slice " + std::to_string(p->ticksOnCpu) + "/" +
                                           std::to_string(e.scheduler().quantumFor(p)));
        if (c.scheduler == SchedulerType::MLFQ) std::cout << Ansi::dim("  L" + std::to_string(p->level));
        std::cout << "\n";
    }

    const auto util = recentUtil(e, 48);
    if (!util.empty())
        std::cout << "  " << Ansi::grey("load ") << sparkline(util) << " " << Ansi::dim("last " + std::to_string(util.size()) + " ticks") << "\n";

    heading("QUEUES");
    std::cout << "  " << Ansi::bold("Ready ") << Ansi::grey("› ");
    const auto ready = e.scheduler().ordered(e.now());
    if (ready.empty()) std::cout << Ansi::dim("(empty)");
    for (const PCB* p : ready)
    {
        std::cout << Ansi::pidFg(p->pid(), "[" + std::string("P") + std::to_string(p->pid()) + "]");
        if (c.scheduler == SchedulerType::MLFQ) std::cout << Ansi::dim("L" + std::to_string(p->level) + " ");
        else if (c.scheduler == SchedulerType::SRTF) std::cout << Ansi::dim("r" + std::to_string(p->remaining) + " ");
        else if (c.scheduler == SchedulerType::PRIORITY) std::cout << Ansi::dim("p" + std::to_string(p->spec.priority) + " ");
        else std::cout << " ";
    }
    std::cout << "\n  " << Ansi::bold("Disk  ") << Ansi::grey("› ");
    if (e.io().empty()) std::cout << Ansi::dim("(idle)");
    for (const auto& r : e.io().active())
        std::cout << Ansi::pidFg(r.process->pid(), "[" + std::string(r.pageFault ? "pf " : "io ") + std::to_string(r.process->pid()) + "]")
                  << Ansi::dim("·" + std::to_string(r.remaining) + " ") << " ";
    for (const auto& r : e.io().waiting()) std::cout << Ansi::dim("wait:") << pidTag(r.process->pid()) << " ";
    std::cout << "\n";

    heading("PROCESSES");
    processTable(e);

    heading("MEMORY  " + std::string(toString(c.replacement)) + ", " + std::to_string(c.frames) + " frames");
    int used = 0;
    for (const Frame& f : e.memory().frames()) used += f.used() ? 1 : 0;
    std::cout << "  " << greenGauge(c.frames ? static_cast<double>(used) / c.frames : 0.0, 30) << " "
              << Ansi::bold(std::to_string(used) + "/" + std::to_string(c.frames)) << Ansi::dim(" frames") << "\n  ";
    for (const Frame& f : e.memory().frames())
        std::cout << (f.used() ? "[" + Ansi::pidFg(f.pid, "P" + std::to_string(f.pid)) + ":" + pad(std::to_string(f.page), 2) + "]"
                               : Ansi::dim("[ -- ]")) << " ";
    std::cout << "\n  " << Ansi::grey("faults ") << e.memory().faults() << " / " << e.memory().accesses() << Ansi::dim(" accesses  ·  hit ")
              << greenGauge(e.memory().hitRatio(), 16) << " " << num(e.memory().hitRatio() * 100, 1) << "%\n";

    heading("TIMELINE");
    gantt(e, e.now() - 20, e.now());

    heading("EVENTS");
    const auto& ev = e.events();
    if (ev.empty()) std::cout << "  " << Ansi::dim("(no events yet)") << "\n";
    for (std::size_t i = ev.size() > 7 ? ev.size() - 7 : 0; i < ev.size(); ++i)
        std::cout << "  " << Ansi::grey("t=" + pad(std::to_string(ev[i].time), 4)) << Ansi::grey("▸ ") << eventColor(ev[i].text) << "\n";

    if (done)
        std::cout << "\n  " << Ansi::green(Ansi::bold("✔ Simulation complete")) << "  "
                  << Ansi::gradient("── all processes terminated ──", 120, 210, 255, 200, 130, 255) << "\n";
    else
        std::cout << "\n  " << Ansi::dim("[space/enter] step   [1-9] N ticks   [a] autoplay   [r] run to end   [+/-] speed   [s] sound   [q] quit") << "\n";
}

void report(const SimulationEngine& e)
{
    banner();
    std::cout << "\n" << Ansi::gradient("═══ SIMULATION REPORT ═══", 120, 210, 255, 200, 130, 255) << "\n";
    config(e.config());
    heading("PROCESSES");
    processTable(e);
    heading("TIMELINE");
    gantt(e, 0, e.now());
    heading("METRICS");
    metrics(computeMetrics(e));
    std::cout << "\n";
}

}  // namespace Renderer
