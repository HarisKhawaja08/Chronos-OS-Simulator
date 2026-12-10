#include "Workloads.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <random>
#include <set>
#include <sstream>

namespace Workloads
{

namespace
{
ProcessSpec mk(int pid, int arrival, int burst, int priority, int pages, std::vector<IOEvent> io = {})
{
    return ProcessSpec{pid, arrival, burst, priority, pages, std::move(io)};
}

std::string trim(const std::string& s)
{
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    return s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
}

bool parseInt(const std::string& s, int& out)
{
    if (s.empty()) return false;
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    if (*end != '\0' || v < -1000000 || v > 1000000) return false;
    out = static_cast<int>(v);
    return true;
}

std::vector<std::string> split(const std::string& s, char sep)
{
    std::vector<std::string> parts;
    std::string cur;
    std::istringstream in(s);
    while (std::getline(in, cur, sep)) parts.push_back(trim(cur));
    if (!s.empty() && s.back() == sep) parts.push_back("");
    return parts;
}
}  // namespace

const char* presetName(int id)
{
    static const char* names[] = {"Balanced Mix", "Convoy Effect", "Priority Starvation", "I/O Bound Mix",
                                  "Memory Pressure"};
    return (id >= 0 && id < kPresetCount) ? names[id] : "Unknown";
}

const char* presetBlurb(int id)
{
    static const char* blurbs[] = {
        "Mixed bursts, priorities and a couple of I/O pauses - a fair general benchmark.",
        "One long job arrives first and short jobs queue behind it - FCFS at its worst.",
        "A steady stream of high-priority work with one low-priority victim - try aging on/off.",
        "Interleaved CPU and I/O phases - shows why MLFQ and SRTF favour interactive work.",
        "Large working sets competing for few frames - compare FIFO / LRU / CLOCK (try 8 frames)."};
    return (id >= 0 && id < kPresetCount) ? blurbs[id] : "";
}

std::vector<ProcessSpec> preset(int id)
{
    switch (id)
    {
        case 1:
            return {mk(1, 0, 24, 3, 6), mk(2, 1, 3, 3, 2), mk(3, 2, 3, 3, 2), mk(4, 3, 2, 3, 2), mk(5, 4, 4, 3, 3)};
        case 2:
            return {mk(1, 0, 6, 1, 3), mk(2, 2, 6, 1, 3), mk(3, 4, 6, 1, 3), mk(4, 6, 6, 1, 3), mk(5, 0, 3, 9, 2),
                    mk(6, 8, 6, 1, 3)};
        case 3:
            return {mk(1, 0, 10, 3, 3, {{2, 3}, {5, 2}, {8, 2}}), mk(2, 0, 12, 2, 4, {{3, 4}, {7, 3}}),
                    mk(3, 1, 6, 4, 2, {{2, 2}, {4, 2}}), mk(4, 2, 14, 5, 5), mk(5, 3, 5, 1, 2, {{2, 3}})};
        case 4:
            return {mk(1, 0, 18, 3, 12), mk(2, 1, 16, 2, 10), mk(3, 2, 20, 4, 14), mk(4, 4, 14, 5, 9),
                    mk(5, 6, 12, 1, 11)};
        default:
            return {mk(1, 0, 8, 3, 4),  mk(2, 1, 4, 1, 3),  mk(3, 2, 9, 4, 6, {{4, 2}}), mk(4, 3, 5, 2, 3),
                    mk(5, 4, 2, 5, 2),  mk(6, 6, 6, 3, 5, {{3, 2}})};
    }
}

std::vector<ProcessSpec> random(int count, unsigned seed)
{
    std::mt19937 rng(seed);
    auto uni = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };

    std::vector<ProcessSpec> out;
    int arrival = 0;
    for (int pid = 1; pid <= std::clamp(count, 1, 40); ++pid)
    {
        ProcessSpec s = mk(pid, arrival, uni(2, 16), uni(0, 9), uni(2, 12));
        if (s.burst >= 4 && uni(0, 9) < 4)
        {
            int at = uni(1, s.burst - 2);
            s.io.push_back({at, uni(1, 4)});
            if (s.burst - at >= 4 && uni(0, 1)) s.io.push_back({at + uni(1, s.burst - at - 1), uni(1, 3)});
        }
        out.push_back(std::move(s));
        arrival += uni(0, 3);
    }
    return out;
}

std::string validateAll(const std::vector<ProcessSpec>& workload)
{
    std::set<int> seen;
    for (const ProcessSpec& s : workload)
    {
        const std::string err = validate(s);
        if (!err.empty()) return "P" + std::to_string(s.pid) + ": " + err;
        if (!seen.insert(s.pid).second) return "duplicate PID " + std::to_string(s.pid);
    }
    return "";
}

std::string loadCsv(const std::string& path, std::vector<ProcessSpec>& out)
{
    std::ifstream in(path);
    if (!in) return "cannot open '" + path + "'";

    std::vector<ProcessSpec> parsed;
    std::string line;
    int lineNo = 0;
    while (std::getline(in, line))
    {
        ++lineNo;
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;

        const auto f = split(line, ',');
        const std::string where = "line " + std::to_string(lineNo) + ": ";
        int probe;
        if (!f.empty() && !parseInt(f[0], probe) && parsed.empty()) continue;  // header row

        if (f.size() < 5 || f.size() > 6) return where + "expected pid,arrival,burst,priority,pages[,io]";

        ProcessSpec s;
        if (!parseInt(f[0], s.pid) || !parseInt(f[1], s.arrival) || !parseInt(f[2], s.burst) ||
            !parseInt(f[3], s.priority) || !parseInt(f[4], s.pages))
            return where + "non-numeric field";

        if (f.size() == 6 && !f[5].empty())
        {
            for (const std::string& pair : split(f[5], ';'))
            {
                const auto kv = split(pair, ':');
                IOEvent e;
                if (kv.size() != 2 || !parseInt(kv[0], e.at) || !parseInt(kv[1], e.duration))
                    return where + "bad I/O entry '" + pair + "' (use at:duration;at:duration)";
                s.io.push_back(e);
            }
        }
        const std::string err = validate(s);
        if (!err.empty()) return where + err;
        parsed.push_back(std::move(s));
    }

    if (parsed.empty()) return "no processes found in '" + path + "'";
    const std::string err = validateAll(parsed);
    if (!err.empty()) return err;
    out = std::move(parsed);
    return "";
}

std::string saveCsv(const std::string& path, const std::vector<ProcessSpec>& workload)
{
    std::ofstream out(path);
    if (!out) return "cannot write '" + path + "'";
    out << "pid,arrival,burst,priority,pages,io\n";
    for (const ProcessSpec& s : workload)
    {
        out << s.pid << ',' << s.arrival << ',' << s.burst << ',' << s.priority << ',' << s.pages << ',';
        for (std::size_t i = 0; i < s.io.size(); ++i) out << (i ? ";" : "") << s.io[i].at << ':' << s.io[i].duration;
        out << '\n';
    }
    return out.good() ? "" : "write failed";
}

}  // namespace Workloads
