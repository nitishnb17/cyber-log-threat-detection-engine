# Demonstration Script (about 10 minutes)

Prepare once: `make clean && make && make test` (the test run should end with `1597 checks passed, 0 failed`).
Open a terminal in the project root. All numbers below are from the recorded run in `docs/demo_output.txt`;
the values that depend on randomness are fixed by seeds, only the timings differ from machine to machine.

## 0. Introduce (30 s)

"This is a single C17 program: a command-line security analytics engine plus a library of every algorithm in
the syllabus. It finds suspicious login activity with explainable alerts, and it compares algorithmic strategies
on three realistic operations scenarios."

```sh
./build/engine list
```

Point out: 43 algorithms in 12 families, one consistent interface.

## 1. Explainable alerts from a log file (2 min)

```sh
./build/engine detect data/sample_events_small.csv
```

Expected: 1 021 events loaded, 4 alerts. Show the `SUCCESS_AFTER_FAILS` alert (CRITICAL, 9 failures then a
success from 203.0.113.1) and say how to read it: rule, severity, reason, time window, evidence event ids.
Mention the design choice: the file was in arrival order, so the engine sorted it with merge sort first.

```sh
./build/engine detect data/sample_events_invalid.csv
./build/engine detect data/sample_events_invalid.csv --strict; echo "exit code $?"
```

Expected: 1 valid row, 4 rejected rows with line numbers and reasons; with `--strict` the exit code is 3.

```sh
./build/engine detect data/sample_events_medium.csv --csv alerts.csv --json alerts.json
```

Expected: 35 alerts (9 brute force, 4 success-after-failures, 21 signature, 1 burst); exports written.

## 2. Menu-driven use (1 min)

```sh
./build/engine
```

Choose `2` (generate 20000 events), `3` (detection), `4` (run `kmp_search`, size blank, adversarial `n`), `9`
(list), `0`. Say: loading data, selecting algorithms, running scenarios and exporting CSV/JSON are all in this menu.

## 3. Scenario 1: normal operation (1.5 min)

```sh
./build/engine scenario 1
```

Highlights to read from the table:

* merge sort and quick sort give the same order; merge sort uses extra memory, quick sort sorts in place;
* four string matchers find the same 5 matches in 300 000 characters; on ordinary text naive and KMP are equally fast
  and Rabin-Karp is slowest (modular arithmetic): the real difference only appears on adversarial text in scenario 3;
* action selection: greedy 1748 against the optimum 1755 (gap 0.4%), DP exact, branch and bound exact with 69 nodes;
* Dijkstra and Bellman-Ford return the same attack-path cost; Prim and Kruskal the same tree weight;
* Kuhn matching, Ford-Fulkerson and Edmonds-Karp match all 12 alerts to analyst slots.

## 4. Scenario 2: capacity / constraint shock (2 min)

```sh
./build/engine scenario 2
```

Narrative: budget falls from 60% to 25%, analysts from 6 to 2, link capacities are halved.

* branch and bound strategies reach the same optimum, but the node counts differ: least-cost 40, FIFO 1 330,
  LIFO 4 383;
* "spend exactly the budget": backtracking subset sum and the DP agree (this is the Subset Sum to Knapsack
  reduction from the complexity report);
* matching: 24 alerts against 18 slots leaves a backlog of 7; against 6 slots the backlog is 18;
* maximum flow drops from 119 to 44 when capacities are halved, with min-cut equal to the flow in both cases;
* with 2 analysts left, activity selection twice handles 33 of 80 tasks and first-come-first-served 29.

## 5. Scenario 3: large-data stress (2 min)

```sh
./build/engine scenario 3
```

It generates about 1 000 000 events (a few seconds). Highlights:

* sorting 1 million records: merge sort and quick sort agree; on already-sorted data the classic first-pivot quick
  sort is about 100 times slower than the randomised version (20 000 records);
* detection: about 1.0 million events analysed in about half a second (roughly 1.8 million events per second);
* adversarial text `a^n` against `a^(m-1)b`: naive is about 100 times slower than KMP or the automaton;
* Floyd-Warshall against 300 runs of Dijkstra produce identical distance matrices;
* Strassen against classical multiplication: same result (error about 1e-13), no speed gain at 256 x 256 and
  more memory (an honest result, explained in the report);
* exact knapsack on correlated items: FIFO, LIFO and least-cost return the same value with very different node
  counts and memory;
* Ford-Fulkerson against Edmonds-Karp with capacities up to 10^6: same flow, about 168 000 augmentations
  against 24.

The last line of each scenario reports `0 failed verification`; the exit code is 0.

## 6. Benchmarks and exports (45 s)

```sh
./build/engine bench strings adversarial
./build/engine bench merge_sort large --csv merge.csv
```

Say: every library algorithm runs on small, medium, large and adversarial inputs; the full run
(`bench all all`) is saved in `docs/benchmark_results.csv` (172 rows, all verified).

## 7. Tests and report (45 s)

```sh
make test          # 1597 checks
make asan          # same suite under AddressSanitizer and UBSan
```

Open `docs/complexity_report.md`: recurrences and Master theorem, asymptotic table, measured against predicted
growth, adversarial comparisons, the reduction mapping and the recommended production strategy.

## 8. Desktop interface (optional, 3 minutes)

Double-click `bin/engine_gui.exe` (on Windows).

1. *Detection tab*: **Generate** (20 000 events) then **Run detection**. Click a red CRITICAL alert and read the
   reason and evidence in the lower panel. Say: "the same engine, with colour-coded, explainable alerts".
2. *Scenarios tab*: choose "2 - Capacity / constraint shock", **Run scenario**. Click the row
   "action selection (AFTER: 25% budget)": the chart compares greedy, DP and the three branch-and-bound
   strategies by time and memory. Click "network max flow (AFTER: halved)" to compare Ford-Fulkerson and Edmonds-Karp.
3. *Algorithms and Benchmarks tab*: family `strings`, class `adversarial`, **Run benchmark**; click a row:
   naive is far slower than KMP, the automaton uses the most memory. **Export...** saves the table as CSV.

Say that the GUI is only a front-end: the algorithms, tests and benchmarks are the same C code as the command line.

## Likely questions

* *Why is Strassen not faster?* The recurrence 7T(n/2)+n^2 only wins when the saved multiplication outweighs the
  extra additions and memory traffic, which happens at much larger sizes than 256; the cutoff and padding are in
  `src/algos/divide.c`.
* *How do you know the algorithms are correct?* Each one is checked against an independent oracle on every run
  (list in report section 5) plus known textbook answers and edge cases in `tests/test_main.c`.
* *Which alerts does the rule engine miss?* Slow attackers (one failure every 25 s); the tests document it and the
  thresholds are configurable in `DetectConfig`.
* *Why three branch-and-bound strategies?* Same pruning rule, different node selection: best-first explores far
  fewer nodes; FIFO needs the most memory.
* *Where is the reduction used in code?* Scenario 2, "spend exactly the budget" (subset sum checked through the
  knapsack DP), and `matching_via_flow` for matching to flow.
