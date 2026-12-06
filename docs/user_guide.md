# User Guide

## 1. Build and test

```sh
make          # engine + datagen into build/
make test     # run the whole test suite from the project root
make asan     # same suite with AddressSanitizer and UndefinedBehaviorSanitizer
make demo     # scenarios 1, 2, 3 -> docs/demo_results.csv|json
make bench    # benchmark (small class) -> docs/bench_small.csv|json
make data     # regenerate data/sample_events_*.csv
make clean
```

Requirements: gcc or clang with C17, GNU make, libm. Tested with gcc 13.3 on Ubuntu 24.04 and, for Windows, cross-compiled with MinGW-w64 and run under Wine. Windows users can use the ready-made executables in `bin/` or build with MSYS2/MinGW-w64.

## 2. Input format (events CSV)

```
ts,ip,host,user,type,status,message
1735689600,10.0.2.17,5,alice,LOGIN,SUCCESS,login ok
1735689601,203.0.113.4,12,admin,LOGIN,FAIL,login failed
```

| field | rule |
|---|---|
| `ts` | unix seconds, digits only, 0 or more |
| `ip` | dotted IPv4, each octet 0-255 |
| `host` | integer 0 to 32000 |
| `user` | 1 to 15 characters of letters, digits, `_ - .` |
| `type` | `LOGIN`, `WEB`, `FILE` or `SYS` |
| `status` | `SUCCESS` or `FAIL` |
| `message` | rest of the line (may contain commas), at most 47 characters |

Validation: the header must match exactly. Every invalid row is rejected with a reason and a line number
(the first five are printed, the total is counted); valid rows are still processed. Use `--strict` to make
any rejected row an error (exit code 3). Blank lines are skipped. The file may be in any order: the engine sorts
by timestamp with merge sort when needed. `-` as file name reads standard input.

The event `id` shown in alerts is the row number among valid rows in the input file.

## 3. Commands

| command | purpose |
|---|---|
| `engine` or `engine menu` | interactive menu |
| `engine list` | list all algorithms with family and description |
| `engine gen <n> [--seed S] [--mode normal\|shuffled\|reverse\|equal] [--out file]` | synthetic log (also `build/datagen`) |
| `engine detect <file\|-> [--strict] [--csv f] [--json f]` | detection with explainable alerts |
| `engine algo <name> [n] [--adv]` | run one library algorithm on a generated instance and verify it |
| `engine scenario <1\|2\|3\|all> [--size N] [--csv f] [--json f]` | demonstration scenarios |
| `engine bench [family\|name\|all] [small\|medium\|large\|adversarial\|all] [--csv f] [--json f]` | benchmark runner |

Families: `sorting searching divide-conquer matrix greedy graph dp backtracking branch-bound flow number-theory strings`.

Examples:

```sh
./build/engine detect data/sample_events_small.csv
cat data/sample_events_small.csv | ./build/engine detect -
./build/engine algo knapsack_bnb_lc 30 --adv
./build/engine scenario 3 --size 200000
./build/engine bench strings adversarial --csv strings_adv.csv
./build/engine bench merge_sort large
```

Exit codes: `0` ok, `1` usage error, `2` input or file error, `3` rejected rows with `--strict`,
`4` an algorithm result failed its verification.

## 4. Menu

```
1) Load events from CSV file        6) Run benchmarks
2) Generate synthetic events        7) Export last results (CSV/JSON)
3) Run detection (explainable)      8) Export last alerts (CSV/JSON)
4) Run one algorithm                9) List algorithms
5) Run a scenario (1 / 2 / 3)       0) Exit
```

Typical flow: `2` (or `1`) to get data, `3` to see alerts, `8` to export them, `5` for a scenario, `7` to export
the comparison table.

## 5. Reading the output

**Alerts**

```
ALERT #3  severity=HIGH  rule=BRUTE_FORCE  ip=203.0.113.1  host=16
  reason  : 5 failed logins from 203.0.113.1 within 15 s (threshold 5 in 60 s)
  window  : 1735691424 - 1735691439
  evidence: 280, 211, 16, 877, 961
```

Rules: `BRUTE_FORCE` (5 failures in 60 s from one IP), `SUCCESS_AFTER_FAILS` (a success after at least 4 failures in
60 s), `SIGNATURE` (known attack string in an event message), `BURST` (a time interval whose event volume is far
above the normal rate). Alerts are ordered by severity (CRITICAL, HIGH, MEDIUM, LOW) and then by time.

**Comparison tables** (scenarios and benchmarks)

| column | meaning |
|---|---|
| task / strategy | what is being solved and which algorithm solved it |
| time(ms) | wall time of the algorithm only |
| peak(KB) | peak extra heap memory measured by the counting allocator (0 = in place) |
| quality | objective value or result size (knapsack value, flow, matches, rooms, ...) |
| ok | `yes` when the result matched the oracle or the other strategies |
| note | instance size and a short explanation, for example the gap to the optimum |

CSV columns: `scenario,task,strategy,time_ms,peak_bytes,quality,correct,note`. JSON uses the same names.

## 6. Troubleshooting

* *`make: cc: command not found`* - install a compiler (`sudo apt install build-essential` on Ubuntu/WSL).
* *`error: BAD_FORMAT (line 1: header must be ...)`* - the first line of the CSV must be exactly
  `ts,ip,host,user,type,status,message`.
* *Scenario 3 is slow or uses much memory* - pass a smaller `--size` (default 1 000 000 events needs about 150 MB).
* *Tests cannot find `data/sample_events_small.csv`* - run `make test` from the project root.
* *Different timings from the report* - timings depend on the machine; compare ratios, not absolute values.

## 7. Windows desktop interface

Start `bin/engine_gui.exe` (double-click). Windows may show "Windows protected your PC" because the file is
not code-signed: choose *More info*, then *Run anyway*. To build it yourself: `make gui` in an MSYS2 MinGW-w64
shell (result: `build/engine_gui.exe`) or `make win` on Linux with `mingw-w64` installed (result: `bin/*.exe`).

![Detection tab](screenshots/gui_detection.png)

### Detection tab
1. **Load CSV file...** opens a file dialog (same format and validation as section 2; rejected rows are listed
   in a message box), or type a number and press **Generate** for synthetic events.
2. **Run detection**. Alerts appear colour-coded by severity (red CRITICAL, orange HIGH, yellow MEDIUM,
   blue LOW); the line above the table gives the totals.
3. Click an alert to read its reason, time window and evidence event ids in the panel below.
4. **Export alerts...** writes CSV or JSON (choose the type in the save dialog).

### Scenarios tab
![Scenarios tab](screenshots/gui_scenarios.png)

Choose a scenario (or all three), optionally enter the number of events, press **Run scenario**. The table shows
every comparison (time, peak memory, quality, verified). **Click any row**: the chart shows all strategies of that
task side by side for time and memory. Rows that failed verification would be shown in red. **Export results...**
saves CSV or JSON. Scenario 3 with the default 1 000 000 events takes a few seconds; the window stays responsive
(work runs on a background thread) and buttons are disabled until it finishes.

### Algorithms and Benchmarks tab
![Algorithms tab](screenshots/gui_algorithms.png)

* Select an algorithm in the list, set *Size n* (blank = default) and optionally *Adversarial*, press
  **Run selected algorithm**: the result is verified against its oracle and added to the table (run several to
  compare them). 
* Or choose a *Family* and a *Class* (small, medium, large, adversarial, all) and press **Run benchmark** (replaces
  the table). **Clear** empties it, **Export...** saves CSV/JSON.

### Notes
* The GUI never changes your input files. Windows paths are used as ANSI strings, so folder names with characters
  outside your Windows code page may not open; copy the CSV to a simple path in that case.
* CSV files saved by Excel as "CSV UTF-8" (with a byte order mark) and files with Windows line endings load fine.
* Automated check (used for development): `engine_gui.exe --selftest <folder>` drives all three tabs, writes
  screenshots as `.bmp` and a `selftest.txt` log into the folder, and exits with code 0 when everything passed.
