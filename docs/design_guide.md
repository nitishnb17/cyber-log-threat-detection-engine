# Design Guide

## 1. Goals and constraints

Taken from the project brief (Project 03): an industry-style cybersecurity operations system that represents
event logs, signatures, hosts, alerts and attack paths with typed records, arrays, trees and weighted or
capacitated graphs; finds malicious patterns; correlates events; prioritises containment actions under explicit
constraints; validates its input; and reports measurable results.

Constraints chosen for this implementation: pure C17, no third-party code, deterministic behaviour (every
generated input comes from a seed), every algorithm verified by an oracle, and one consistent interface for
all library algorithms.

## 2. Architecture

```
            +-------------------------------------------+
            |  CLI (cli.c): menu and sub-commands       |
            +-----+-----------+------------+------------+
                  |           |            |
        +---------v--+  +-----v------+  +--v-----------+
        | loader.c   |  | scenarios.c|  | bench.c      |
        | validate   |  | 3 scenarios|  | all classes  |
        +------+-----+  +-----+------+  +------+-------+
               |              |                |
        +------v-----+   +----v----------------v------+
        | model.c    |   | registry.c: 43 uniform      |
        | typed      |   | runners (generate, run,     |
        | records    |   | verify) + gen.c generators  |
        +------+-----+   +------------+----------------+
               |                      |
        +------v----------------------v----------------+
        | detect.c: rules, explainable alerts           |
        +------------------------+----------------------+
                                 |
        +------------------------v----------------------+
        | src/algos/*.c  reusable algorithm library      |
        | (include/algos.h)                              |
        +------------------------+----------------------+
                                 |
        +------------------------v----------------------+
        | common.c: tracked allocator, timer, RNG,       |
        | result tables, CSV/JSON export                 |
        +------------------------------------------------+
```

Dependencies point downwards only. The library (`src/algos`) depends on `common.h` and nothing else, so it can
be reused in another program by copying `include/algos.h`, `include/common.h` and `src/algos/*.c`, `src/common.c`.

## 3. Modules

| file | responsibility |
|---|---|
| `include/common.h`, `src/common.c` | counting allocator (`xmalloc` family), timing probe, splitmix64 RNG, `ResultSet` with CSV/JSON export |
| `include/model.h`, `src/model.c`, `src/loader.c` | `Event`, `Signature`, `Alert`, `Action`, error codes, IPv4 parsing, CSV loading with validation |
| `include/detect.h`, `src/detect.c` | detection rules and alert export |
| `include/algos.h`, `src/algos/` | library: sort, search, divide, greedy, graph, dp, backtrack, bnb, flow, match, numtheory, strmatch |
| `include/gen.h`, `src/gen.c` | deterministic synthetic data (events, actions, tasks, graphs, networks, bipartite graphs, knapsack, arrays) |
| `include/registry.h`, `src/registry.c` | one runner per algorithm with an oracle check; used by CLI, benchmarks and tests |
| `src/scenarios.c` | the three demonstration scenarios and shared comparison blocks |
| `src/bench.c` | benchmark runner (median of up to 3 runs per row) |
| `src/cli.c`, `src/main.c` | menu and sub-commands |
| `tools/datagen.c` | stand-alone log generator |
| `tests/test_main.c` | test suite |

## 4. Data structures

| structure | use |
|---|---|
| `Event` (88 bytes: id, ts, ip, host, type, status, user[16], msg[48]) | one log record; stored in a growable array (`EventList`) |
| `Index` (array of `{key, idx}`) | domain-specific index: stable merge sort by key, then binary search for range queries; built over timestamps or source IPs |
| `Graph` (arrays with head/next adjacency lists) | weighted directed graph for Dijkstra, Bellman-Ford, Floyd-Warshall and, with both directions added, Prim and Kruskal |
| `FlowNet` (paired residual edges, edge `e` and `e^1`) | capacitated network for Ford-Fulkerson, Edmonds-Karp and matching via flow |
| binary min-heaps | Dijkstra, Prim, Huffman, interval partitioning, least-cost branch and bound |
| union-find with path compression and rank | Kruskal |
| generic `Frontier` (queue / stack / heap over fixed-size nodes) | FIFO, LIFO and least-cost branch and bound share the same node code and differ only in how the next node is chosen |
| `HuffTable` (tree arrays + code strings) | Huffman encode and decode |
| `Alert` (rule, severity, reason, window, up to 8 evidence ids) | explainable detection result |

## 5. Detection rules

Events are sorted by timestamp (merge sort) and indexed by source IP (stable merge sort, so each IP's events
stay in time order). Then, for each IP group in one pass:

| rule | severity | logic |
|---|---|---|
| `BRUTE_FORCE` | HIGH | sliding window over failed logins: `fail_threshold` (5) failures within `window_s` (60 s). After an alert the window restarts, so one burst gives one alert per 5 failures |
| `SUCCESS_AFTER_FAILS` | CRITICAL | a successful login preceded by at least `saf_min_fails` (4) failures in the last 60 s |
| `SIGNATURE` | by signature | each event message is searched for every signature with KMP |
| `BURST` | MEDIUM | events per 60 s bucket, minus the mean (scaled to integers); the maximum subarray of that series (divide and conquer) is the most abnormal interval; flagged when its excess exceeds `burst_factor` (5) times the mean bucket volume; the evidence ids come from a binary search of the time range |

Alerts are then ordered by severity and time with merge sort and numbered. Every alert carries its reason as a
sentence and the ids of the events that caused it, which is what makes it explainable.

Thresholds live in `DetectConfig` (`detect_default`). They are examples that were tuned on the synthetic
data; the brief notes that not every repeated failure is an attack, which is why the generated logs contain
"forgetful users" (3 failures then a success: no alert) and "slow attackers" (one failure every 25 s: not caught
by the 60 s rule). The tests assert both behaviours.

**Limitations**: detection is per source IP (not per user), thresholds are fixed, at most one burst is reported
per run, and signature matching works on the 47-character message field only.

## 6. Datasets

| class | how it is built | where used |
|---|---|---|
| small | hand-checkable sizes (10 to about 1 000) | tests, `bench small`, `data/sample_events_small.csv` |
| medium | 10^4 to 10^5 | `bench medium`, `data/sample_events_medium.csv`, scenarios 1 and 2 |
| large | up to 10^6 elements (graphs up to 10^5 vertices) | `bench large`, scenario 3 |
| adversarial | sorted / reverse sorted / all-equal keys, `a^n` text, identical intervals, correlated knapsack items, large flow capacities, dense graphs, a planted negative cycle, unreachable subset-sum targets | `bench adversarial`, scenario 3 |

All generators take a seed, so every run is reproducible. `data/sample_events_invalid.csv` contains one valid
row and four defective rows (bad timestamp, bad IP, bad status, missing field) for demonstrating validation.

## 7. The three scenarios

| scenario | situation | strategies compared on the same input |
|---|---|---|
| 1 normal operation | a medium day of events | merge vs quick sort; iterative vs recursive binary search; naive vs Rabin-Karp vs automaton vs KMP; greedy vs DP vs branch and bound; Dijkstra vs Bellman-Ford; Kuhn vs Ford-Fulkerson vs Edmonds-Karp matching; Prim vs Kruskal; plus detection, partitioning, activity selection and Huffman |
| 2 capacity / constraint shock | budget 60% -> 25%, analysts 6 -> 2, link capacities halved | before and after: greedy vs DP vs FIFO/LIFO/least-cost B&B; backtracking vs DP for an exact spend; matching with 18 and 6 slots; max flow with full and halved capacities (FF vs EK); repeated activity selection vs first-come-first-served for 2 analysts |
| 3 large-data stress | about 10^6 events and adversarial inputs | merge vs quick sort on shuffled and sorted records; first-pivot quick sort on sorted input; detection throughput; 200 000 lookups; naive vs KMP/RK/automaton on `a^n`; Floyd-Warshall vs repeated Dijkstra; classical vs Strassen; FIFO vs LIFO vs least-cost B&B; Held-Karp; FF vs EK with capacities up to 10^6; Prim vs Kruskal on 50 000 nodes |

Each row records time, peak memory, solution quality and a correctness flag; the process exit code is non-zero
if any comparison disagrees.

## 8. Interfaces

Every library function validates its input and returns a documented value for invalid or degenerate input
(for example `-1` for "too many cities", `0` for "not solvable", empty input handled everywhere). The registry
wraps each algorithm in one function type:

```c
typedef int (*RunFn)(long n, int adv, uint64_t seed, AlgoStats *st, char *note);
```

It builds an instance of size `n` (adversarial when `adv` is 1), runs the algorithm inside a measurement probe,
and verifies the result with an oracle outside the measured region. The CLI, the benchmark runner and the test
suite all use this one interface.

### Adding an algorithm

1. Implement it in `src/algos/<family>.c` and declare it in `include/algos.h`.
2. Add a runner in `src/registry.c` (generate input, `TIMED(st, ...)`, verify with an oracle, fill `st->ok` and
   `st->quality`) and one line in the `TABLE` array with the four sizes (small, medium, large, adversarial).
3. Add edge-case and known-answer tests in `tests/test_main.c`. The registry sweep test then covers it
   automatically, including a leak check.

## 9. Design decisions

* **Counting allocator.** Memory is part of the required comparison, so all heap use goes through
  `xmalloc`/`xfree`. The same counters make the leak check in the tests trivial (`mem_current()` must return to its
  starting value).
* **Generic sort by element size.** `merge_sort` and `quick_sort` take `(base, n, size, cmp)` so the same code
  sorts longs, events, index entries and alerts. The quick sort uses a random pivot and a three-way partition and
  recurses on the smaller side, which avoids the quadratic cases the brief asks to expose; the classic first-pivot
  version is kept to demonstrate them.
* **Branch and bound frontier.** One frontier type serves the three node-selection strategies, so the comparison
  measures only the strategy. A node limit (3 000 000) stops runaway searches and the result is flagged TRUNCATED.
* **Strassen** pads to a power of two and switches to the classical product below 32.
* **No floating-point equality in oracles.** Real-valued results are compared with a relative tolerance.
* **Determinism.** One splitmix64 generator is seeded explicitly by every generator, so results can be reproduced
  and regression files stay valid.
* **Timestamps in `Event`.** Seconds since the epoch in a `long` (64-bit on Linux and macOS; on 64-bit Windows
  `long` is 32 bits, so timestamps after 2038 would overflow there; switch the type to `int64_t` if that matters).

## 10. Windows desktop interface (`gui/`)

`gui/gui_main.c` is a single-file native Win32 application in C (about 700 lines), linked statically with the same
sources as the command line. It adds no new algorithms: it is a front-end over `loader`, `detect`, `scenarios`,
`bench` and `registry`. `gui/app.manifest` (embedded by `gui/app.rc`) enables Common Controls 6 (modern look) and
DPI awareness; all pixel sizes go through the `S(x)` macro so the layout scales with the display.

| part | implementation |
|---|---|
| layout | one main window; a tab control and a status bar; every child control is positioned in `layout()` on `WM_SIZE` |
| tables | `SysListView32` in report mode; custom draw colours alert rows by severity and failed rows red |
| chart | a small custom window class (`CyberChart`) painted with GDI into a memory bitmap (no flicker): horizontal bars for time and for peak memory of every strategy of the selected task |
| file dialogs | `GetOpenFileName` / `GetSaveFileName`; export type chosen by file extension |
| background work | every long operation (load, generate, detect, scenario, algorithm, benchmark) is a *job* run on one worker thread; `WM_APP_JOB` tells the UI thread to refresh |

**Thread safety.** The engine uses global state (tracked allocator counters, random generator, result tables). The
GUI therefore guarantees that the engine is used by one thread at a time: while a job runs all action buttons are
disabled, the cursor shows "busy", and closing the window is refused. The UI thread only reads engine data after the
job has posted `WM_APP_JOB`.

**Verification of the Windows build.** The GUI and the whole test-suite were cross-compiled with MinGW-w64 and run
under Wine. `engine_gui.exe --selftest <dir>` loads 20 000 generated events, runs detection, runs scenario 2, runs
one algorithm, runs a benchmark, takes a screenshot of each tab and exits with code 0 only if every step produced the
expected result. This is how the screenshots in `docs/screenshots/` were produced (Wine uses classic control
rendering; on Windows the same program uses the system visual style). It has not been run on a physical Windows
machine in this project, so please run `engine_gui.exe --selftest %TEMP%` once and open the generated screenshots.

**Windows portability changes in the engine** (needed because `long` is 32 bits on 64-bit Windows and the Windows C
runtime lacks some C11 functions): the timer uses `QueryPerformanceCounter` on Windows, the maximum-subarray functions
use `int64_t`, the loader rejects timestamps that do not fit in `long`, the tests no longer use `tmpfile()` (which
needs administrator rights on Windows), `__USE_MINGW_ANSI_STDIO=1` provides `%zu`, and the CSV loader skips a UTF-8
byte order mark.
