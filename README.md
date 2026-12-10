# Chronos OS Simulator

A deterministic, tick-based operating-system simulator in dependency-free C++17. It models CPU
scheduling on one or many cores, demand-paged virtual memory, shared I/O devices and context-switch
overhead, and lets you watch it all happen in a live terminal dashboard or run it headless and
export JSON/CSV.

```
make            # build ./chronos
make test       # build and run the test suite (6,000+ checks)
make run        # interactive menu
make demo       # compare all five schedulers on the default workload
```

Requires any C++17 compiler (`g++`, `clang++`) and `make`. No third-party libraries.

## Features

| Area | What it does |
|------|--------------|
| **Schedulers** | FCFS, Round Robin, SRTF (preemptive SJF), Priority (preemptive or not, with aging), MLFQ (demotion on slice expiry, periodic boost) |
| **CPU** | 1-8 cores, configurable context-switch cost (counted as overhead, not useful work) |
| **Memory** | Demand paging with global FIFO / LRU / CLOCK replacement, a locality-based page-reference model, per-process fault counts |
| **I/O** | Per-process I/O bursts, 1-4 devices with a FIFO wait queue; page faults also queue on the disk, so paging and I/O contend realistically |
| **Metrics** | Avg waiting / turnaround / response, slowdown, throughput, CPU utilisation, context switches, overhead, page faults, hit ratio |
| **Views** | Live dashboard (cores, queues, process table, memory frames, Gantt, event log), colour auto-disabled for pipes / `NO_COLOR` |
| **Workloads** | 5 presets, seeded random generator, CSV import/export with line-numbered validation errors |
| **Compare** | Runs every scheduler on an independent copy of your workload and highlights the best in each column |
| **Tune quantum** | Sweeps the Round Robin quantum on your workload (wait / turnaround / response / context switches / overhead / makespan) and names the best quantum for waiting and for response time |
| **Compare paging** | Runs FIFO, LRU and CLOCK on your workload at the configured memory size, plus a faults-vs-frames table that flags Belady's anomaly |
| **Export** | Full JSON (config, metrics, per-process stats, Gantt lanes, event log) and CSV |

## Interactive mode

Run `./chronos`, then use the numbered menus: load a preset or CSV, tweak settings, and run. Main-menu items 4-6
are analysis screens (scheduler comparison, RR quantum tuning, page-replacement comparison); they run on a copy of
your workload and never disturb it.
During a run the live dashboard reacts to a **single keypress** (no Enter needed): `space`/`Enter` = one tick,
`1`-`9` = that many ticks, `a` = autoplay, `r` = run to the end, `+`/`-` = faster/slower animation, `s` = toggle
terminal-bell sound effects, `q` = quit. On non-interactive terminals (pipes) it falls back to line-based commands.
Sound effects (a BEL on page faults and a chime on completion) and animation speed are also in **Settings**.

## Headless mode

```
./chronos --run 1 --sched fcfs                  # convoy effect, final report
./chronos --run 2 --sched priority --no-aging   # watch the low-priority process starve
./chronos --run workloads/sample2.csv --compare --cores 2
./chronos --run random:20:42 --sched mlfq --json > run.json
./chronos --run 4 --policy clock --frames 6 --json
./chronos --run 0 --tune-quantum --ctx 1        # RR quantum sweep; context-switch cost makes the trade-off visible
./chronos --run 4 --compare-policies --frames 6 # FIFO vs LRU vs CLOCK, plus faults vs. memory size
```

Run `./chronos --help` for every flag. Exit codes: `0` ok, `1` simulation did not finish, `2` bad arguments.

### Presets

| # | Name | Shows |
|---|------|-------|
| 0 | Balanced Mix | general benchmark |
| 1 | Convoy Effect | FCFS vs. everything else |
| 2 | Priority Starvation | aging on/off |
| 3 | I/O Bound Mix | MLFQ / SRTF favouring interactive work |
| 4 | Memory Pressure | FIFO vs LRU vs CLOCK |

### CSV format

```
pid,arrival,burst,priority,pages,io
1,0,8,3,4,
3,2,9,4,6,4:2;7:1      # io = <cpu tick>:<duration> pairs; priority 0 is highest
```

## How the simulator works

Each tick: **admit arrivals -> finish I/O -> preempt -> dispatch idle cores -> execute -> account waiting time**.
Given the same config and workload the result is identical every run (the page-reference model is a
pure function of PID and progress), which is what makes the numbers comparable and testable.

* A process's I/O request fires after it has executed `at` CPU ticks and blocks it for exactly `duration` ticks.
* On a page fault the faulting tick still completes, then the process blocks for `faultPenalty` ticks on the disk,
  so even a thrashing system always makes progress.
* Priority aging picks who runs at the next dispatch; a running process keeps the priority it was dispatched
  with, so aging never causes equal-priority processes to swap endlessly.
* With several cores, preemption is budgeted so one better arrival displaces one process, not all of them.

## Layout

```
src/main.cpp            CLI entry point
core/                   SimulationEngine (the tick loop), MenuController (interactive UI)
scheduler/              Scheduler interface + all five algorithms
memory/                 MemoryManager (frames, FIFO/LRU/CLOCK)
io/                     IOSystem (devices + wait queue)
process/                PCB / ProcessSpec / validation
metrics/                statistics, scheduler comparison, quantum and replacement-policy sweeps
render/                 dashboard, Gantt chart, tables, ANSI helpers
utils/                  Config, workload presets/CSV, JSON writer, exporter
tests/                  engine_tests.cpp (textbook results, Belady's anomaly, fuzz-style invariants)
workloads/              sample CSV workloads
reports/generated/      JSON/CSV exports land here
```

## Tests

`make test` checks hand-computed textbook schedules (FCFS avg wait 17, RR 5.67, SRTF 6.5), Belady's
anomaly for FIFO, MLFQ demotion, multi-core, I/O timing, determinism, CSV validation, JSON well-formedness,
and that every preset finishes under every scheduler and replacement policy. The suite also passes under
`-fsanitize=address,undefined`.
