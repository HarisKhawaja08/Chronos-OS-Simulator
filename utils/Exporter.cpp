#include "Exporter.h"

#include <fstream>
#include <sstream>

#include "../metrics/MetricsEngine.h"
#include "Json.h"

namespace Exporter
{

std::string toJson(const SimulationEngine& e)
{
    const Config& c = e.config();
    const Metrics m = computeMetrics(e);
    JsonWriter j;
    j.beginObject();

    j.key("config").beginObject();
    j.field("scheduler", shortName(c.scheduler)).field("quantum", c.quantum);
    j.field("preemptivePriority", c.preemptivePriority).field("aging", c.aging);
    j.field("agingInterval", c.agingInterval).field("mlfqLevels", c.mlfqLevels);
    j.field("mlfqBaseQuantum", c.mlfqBaseQuantum).field("mlfqBoostInterval", c.mlfqBoostInterval);
    j.field("cores", c.cores).field("contextSwitchCost", c.contextSwitchCost);
    j.field("frames", c.frames).field("replacement", toString(c.replacement));
    j.field("faultPenalty", c.faultPenalty).field("ioDevices", c.ioDevices);
    j.endObject();

    j.field("time", e.now()).field("completed", e.completed());

    j.key("metrics").beginObject();
    j.field("avgWaiting", m.avgWaiting).field("avgTurnaround", m.avgTurnaround);
    j.field("avgResponse", m.avgResponse).field("avgNormalizedTurnaround", m.avgNormTurnaround);
    j.field("throughput", m.throughput).field("cpuUtilization", m.cpuUtilization);
    j.field("contextSwitches", m.contextSwitches).field("overheadTicks", m.overheadTicks);
    j.field("pageFaults", m.pageFaults).field("pageHitRatio", m.hitRatio);
    j.endObject();

    j.key("processes").beginArray();
    for (const PCB* p : e.processes())
    {
        j.beginObject();
        j.field("pid", p->pid()).field("arrival", p->spec.arrival).field("burst", p->spec.burst);
        j.field("priority", p->spec.priority).field("pages", p->spec.pages).field("state", toString(p->state));
        j.field("waiting", p->waiting).field("response", p->response).field("completion", p->completion);
        j.field("turnaround", p->turnaround()).field("pageFaults", p->faults);
        j.endObject();
    }
    j.endArray();

    j.key("gantt").beginArray();
    for (const auto& lane : e.gantt()) j.inlineInts(lane);
    j.endArray();

    j.key("events").beginArray();
    for (const Event& ev : e.events())
    {
        j.beginObject().field("t", ev.time).field("text", ev.text).endObject();
    }
    j.endArray();

    j.endObject();
    return j.str();
}

std::string processesCsv(const SimulationEngine& e)
{
    std::ostringstream os;
    os << "pid,arrival,burst,priority,pages,state,waiting,response,completion,turnaround,page_faults\n";
    for (const PCB* p : e.processes())
        os << p->pid() << ',' << p->spec.arrival << ',' << p->spec.burst << ',' << p->spec.priority << ','
           << p->spec.pages << ',' << toString(p->state) << ',' << p->waiting << ',' << p->response << ','
           << p->completion << ',' << p->turnaround() << ',' << p->faults << '\n';
    return os.str();
}

bool writeFile(const std::string& path, const std::string& content)
{
    std::ofstream out(path);
    if (!out) return false;
    out << content;
    return out.good();
}

}  // namespace Exporter
