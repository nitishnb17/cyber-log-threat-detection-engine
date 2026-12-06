# Cybersecurity Log Threat Detection Engine

Project 03 - Design and Analysis of Algorithms (CSEG3053). A portable **C17 command-line security analytics
engine** with explainable alerts, a reusable library of every mandatory syllabus algorithm, a menu-driven CLI
with CSV/JSON export, a benchmark runner, a test suite and a complexity report.

No dependencies beyond a C compiler and `make`. Version **v1.1** (v1.0 plus the Windows desktop interface and Windows portability fixes).

## Quick start

```sh
make            # builds build/engine and build/datagen
make test       # 1597 checks: oracles, edge cases, invalid input, regression, scenarios
make demo       # runs the three demonstration scenarios (about 4 seconds)
./build/engine  # interactive menu
```

Windows: `bin/engine.exe`, `bin/engine_gui.exe` and `bin/datagen.exe` are ready-made static executables. To build from source use WSL (Ubuntu) or MSYS2/MinGW-w64 (`pacman -S make gcc`) and the same commands. The full test suite (1597 checks) was also run as a Windows executable (cross-compiled with MinGW-w64, run under Wine). gcc or clang is
needed (the code uses C17 and, optionally, `__int128` when available; a portable fallback is built in).

## Windows desktop interface (GUI)

`bin/engine_gui.exe` is a native Win32 application written in pure C (no libraries to install): double-click it.
It sits on top of the same engine and library as the command line.

* **Detection tab**: load a CSV or generate events, run detection, colour-coded alerts, click an alert to see its
  reason and evidence, export alerts to CSV/JSON.
* **Scenarios tab**: run scenario 1, 2, 3 or all; results table; click a row to see a bar chart that compares every
  strategy of that task by time and memory; export results.
* **Algorithms and Benchmarks tab**: pick any of the 43 algorithms, set size / adversarial, run and verify it, or run
  the benchmark runner by family and dataset class; chart and export.

Screenshots: `docs/screenshots/`. Build it yourself with `make gui` (MSYS2 / MinGW-w64 on Windows) or
`make win` (cross-compile on Linux). Details in `docs/user_guide.md` (section 7) and `docs/design_guide.md` (section 10).

## Try it

```sh
./build/engine detect data/sample_events_small.csv          # explainable alerts
./build/engine detect data/sample_events_medium.csv --csv alerts.csv --json alerts.json
./build/engine scenario all --csv results.csv --json results.json
./build/engine bench all medium --csv bench.csv
./build/engine algo kmp_search 100000 --adv                 # one algorithm, verified
./build/engine list                                         # all 43 library algorithms
./build/datagen 1000000 4 > data/sample_events_large.csv    # large dataset
```

## What is where

| brief requirement | where |
|---|---|
| CLI security analytics engine with explainable alerts | `src/detect.c`, `src/cli.c`; alerts carry rule, severity, reason, window and evidence ids |
| reusable library, every mandatory algorithm, consistent interfaces | `include/algos.h`, `src/algos/*.c`; uniform runners in `src/registry.c` |
| menu-driven CLI: load data, select algorithms, run scenarios, export CSV/JSON | `./build/engine` (menu) and sub-commands, see `docs/user_guide.md` |
| benchmark runner: time, memory, quality, scalability on small/medium/large/adversarial data | `src/bench.c`, `./build/engine bench`, results in `docs/benchmark_results.csv` |
| test suite: oracles, unit, integration, edge cases, invalid input, regression | `tests/test_main.c`, `tests/regression/`; `make test`, `make asan` |
| desktop interface (optional in the brief) | `gui/gui_main.c`, `bin/engine_gui.exe`, screenshots in `docs/screenshots/` |
| Git repository, Makefile, sample data, guides, report, demo script, release tag | this repository; `Makefile`, `data/`, `docs/`, tags `v1.0`, `v1.1` |
| three scenarios (normal, capacity shock, large-data stress), 2+ strategies each | `src/scenarios.c`; `./build/engine scenario all`; output in `docs/demo_output.txt` |
| recurrences, asymptotics, empirical results, reductions, production strategy | `docs/complexity_report.md` |

## Algorithms (brief points 3 to 9)

* **3** merge sort, quick sort (random 3-way and classic first-pivot), iterative and recursive binary search, domain indices (timestamp / IP)
* **4** maximum subarray (divide and conquer + Kadane), fast powering, celebrity discovery, classical vs Strassen matrix multiplication
* **5** activity selection, interval partitioning, Huffman coding, Dijkstra, Prim, Kruskal
* **6** 0/1 knapsack (DP + greedy), matrix chain, LCS, optimal BST, Bellman-Ford, Floyd-Warshall, bounded TSP (Held-Karp)
* **7** N-Queens, subset sum, branch and bound with FIFO, LIFO and least-cost node selection (knapsack and TSP)
* **8** Ford-Fulkerson (+ Edmonds-Karp for comparison), maximum bipartite matching
* **9** Chinese Remainder Theorem (general moduli), naive, Rabin-Karp, finite automaton and KMP string matching

## Documents

* `docs/user_guide.md` - build, commands, CSV format, menu, exit codes, troubleshooting
* `docs/design_guide.md` - architecture, data structures, detection rules, extension points, design decisions
* `docs/complexity_report.md` - recurrences, asymptotics, measured results, complexity classes, reductions, recommended strategy
* `docs/demo_script.md` - step by step demonstration (about 10 minutes) with expected results
* `docs/demo_output.txt`, `docs/demo_results.csv|json`, `docs/benchmark_results.csv|json`, `docs/benchmark_output.txt` - recorded runs

## Layout

```
include/   public headers (algos.h is the library interface)
src/       engine: cli, detect, loader, model, scenarios, bench, registry, gen, common
src/algos/ one file per algorithm family
gui/       Win32 desktop interface (gui_main.c, app.rc, app.manifest)
bin/       ready-made Windows executables (engine_gui.exe, engine.exe, datagen.exe)
tools/     datagen.c (synthetic log generator)
tests/     test_main.c and regression/ golden files
data/      sample_events_small|medium|adversarial|invalid.csv
docs/      guides, report, recorded results, screenshots/
```
