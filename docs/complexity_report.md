# Complexity Report

Project 03 - Cybersecurity Log Threat Detection Engine (DAA, CSEG3053)

This report covers the brief's point 10: recurrence solutions, asymptotic analysis, empirical results,
correctness evidence, complexity classes, a reduction mapping and the recommended production strategy.
All empirical numbers come from `docs/benchmark_results.csv` (produced by `./build/engine bench all all`) and
`docs/demo_results.csv` (produced by `./build/engine scenario all`). They were measured on the development
machine (Ubuntu 24.04, gcc 13.3, `-O2`, one core). Absolute times will differ on other machines; ratios and
orderings are what matter. Re-run `make bench` / `make demo` to regenerate them.

## 1. How things are measured

* **Time**: wall clock around the algorithm call only (`timespec_get`), instance generation and verification
  excluded. The benchmark runner repeats a run up to three times and reports the median (a single run when it
  takes more than 300 ms).
* **Memory**: every allocation goes through a counting allocator (`xmalloc`/`xfree`). "peak" is the highest
  number of extra heap bytes alive during the measured call. In-place algorithms therefore show 0 KB.
* **Quality**: an objective value or result size (for example knapsack value, flow value, number of matches).
  For optimisation problems the note column also states the gap to the optimum.
* **Correctness**: every run is verified against an independent oracle (see section 5); a row only shows `ok`
  when its check passed.
* **Dataset classes**: small, medium, large and adversarial (see `docs/design_guide.md`, section 6).

## 2. Recurrence solutions

| algorithm | recurrence | solution | method |
|---|---|---|---|
| merge sort | T(n) = 2T(n/2) + Theta(n) | Theta(n log n) | Master theorem, case 2 (a=2, b=2, f(n)=n=n^log_2(2)) |
| binary search | T(n) = T(n/2) + Theta(1) | Theta(log n) | Master theorem, case 2 (a=1, b=2, f=1) |
| maximum subarray (D&C) | T(n) = 2T(n/2) + Theta(n) | Theta(n log n) | Master theorem, case 2 (crossing sum is linear) |
| fast powering | T(e) = T(e/2) + Theta(1) multiplications | Theta(log e) | Master theorem, case 2; each step is one modular multiplication |
| Strassen | T(n) = 7T(n/2) + Theta(n^2) | Theta(n^log_2(7)) = Theta(n^2.807) | Master theorem, case 1 (log_2 7 > 2) |
| classical matrix product | T(n) = 8T(n/2) + Theta(n^2) | Theta(n^3) | Master theorem, case 1 |
| quick sort, balanced split | T(n) = 2T(n/2) + Theta(n) | Theta(n log n) | Master theorem, case 2 |
| quick sort, first pivot on sorted input | T(n) = T(n-1) + Theta(n) | Theta(n^2) | recursion tree / telescoping sum n + (n-1) + ... + 1 |
| quick sort, random pivot | E[T(n)] = (1/n) sum_k (T(k) + T(n-1-k)) + Theta(n) | Theta(n log n) expected | indicator-variable analysis (expected comparisons about 2 n ln n) |
| KMP failure function | amortised: k only decreases as often as it increases | Theta(m) | potential argument; search is Theta(n) |
| Held-Karp TSP | 2^n n states x n transitions | Theta(n^2 2^n) | counting states |
| N-Queens (backtracking) | no closed form; search tree pruned by attacked squares | O(n!) bound, far less in practice | counted: 92 solutions for n=8 and 2680 for n=11 (verified by the tests and the benchmark runner) |

## 3. Asymptotic analysis (time and space)

n is the input size; for graphs n = vertices, m = edges; W = knapsack capacity; k = distinct symbols;
f = max-flow value; |M| = matching size.

| algorithm | best | average | worst | extra space |
|---|---|---|---|---|
| merge sort | n log n | n log n | n log n | n/2 |
| quick sort, random pivot, 3-way | n (all equal keys) | n log n | n^2 (probability negligible) | log n stack |
| quick sort, first pivot | n log n | n log n | n^2 (sorted input) | n stack (worst) |
| binary search (iterative / recursive) | 1 | log n | log n | 1 / log n stack |
| max subarray D&C / Kadane | n log n / n | n log n / n | n log n / n | log n / 1 |
| fast powering | log e | log e | log e | 1 |
| celebrity discovery | n | n | n (matrix reads), brute force n^2 | 1 |
| Strassen / classical | n^2.81 / n^3 | n^2.81 / n^3 | n^2.81 / n^3 | n^2 (extra blocks) / 1 |
| activity selection | n log n | n log n | n log n | n |
| interval partitioning | n log n | n log n | n log n | n |
| Huffman coding | n + k log k | n + k log k | n + k log k | k |
| Dijkstra (binary heap) | m log n | m log n | m log n | n + m |
| Bellman-Ford | m (early exit) | n m | n m | n |
| Floyd-Warshall | n^3 | n^3 | n^3 | n^2 |
| Prim (heap) / Kruskal | m log n / m log m | same | same | n + m |
| 0/1 knapsack DP | n W | n W | n W | W (+ n W bits to reconstruct) |
| matrix chain / optimal BST | n^3 | n^3 | n^3 | n^2 |
| LCS | n m | n m | n m | n m |
| Held-Karp TSP | n^2 2^n | n^2 2^n | n^2 2^n | n 2^n |
| subset sum / N-Queens backtracking | pruned | pruned | exponential | n (recursion) |
| branch and bound (FIFO / LIFO / least-cost) | few nodes | instance dependent | exponential | frontier size |
| Ford-Fulkerson (DFS) | f augmentations x O(m) | O(f m) | O(f m) (depends on capacities) | n + m |
| Edmonds-Karp (BFS) | O(m) per path | O(n m^2) bound | O(n m^2), independent of capacities | n + m |
| bipartite matching (augmenting paths) | m | O(n m) | O(n m) | n |
| Chinese Remainder Theorem | k log M | k log M | k log M | 1 |
| naive search | n (mismatch at first char) | n | n m | 1 |
| Rabin-Karp | n | n | n m (hash collisions) | 1 |
| finite automaton | n + 256 m preprocessing | n | n | 256 m |
| KMP | n + m | n + m | n + m | m |

## 4. Empirical results

### 4.1 Growth against theory (medium -> large input)

The "predicted ratio" is f(n_large)/f(n_medium) for the theoretical cost f. A measured ratio close to the
predicted one means the implementation follows its analysis.

| algorithm | theory | n (medium -> large) | time medium (ms) | time large (ms) | measured ratio | predicted ratio |
|---|---|---|---|---|---|---|
| merge_sort | O(n log n) | 100,000 -> 1,000,000 | 17.802 | 219.588 | 12.3x | 12.0x |
| quick_sort | O(n log n) expected | 100,000 -> 1,000,000 | 29.205 | 356.379 | 12.2x | 12.0x |
| max_subarray_dc | O(n log n) | 100,000 -> 1,000,000 | 4.332 | 49.982 | 11.5x | 12.0x |
| max_subarray_kadane | O(n) | 100,000 -> 1,000,000 | 0.233 | 1.400 | 6.0x | 10.0x |
| kmp_search | O(n) | 100,000 -> 1,000,000 | 0.529 | 5.104 | 9.7x | 10.0x |
| huffman | O(n) | 100,000 -> 1,000,000 | 3.487 | 42.586 | 12.2x | 10.0x |
| activity_selection | O(n log n) | 10,000 -> 200,000 | 1.636 | 44.308 | 27.1x | 26.5x |
| dijkstra | O(m log n), m=5n | 5,000 -> 100,000 | 0.896 | 83.722 | 93.4x | 27.0x |
| prim | O(m log n), m=5n | 10,000 -> 100,000 | 9.917 | 291.553 | 29.4x | 12.5x |
| kruskal | O(m log m), m=5n | 10,000 -> 100,000 | 14.016 | 168.285 | 12.0x | 12.5x |
| floyd_warshall | O(n^3) | 150 -> 400 | 3.643 | 94.950 | 26.1x | 19.0x |
| knapsack_dp | O(n W), W=10n | 200 -> 1,000 | 0.666 | 21.002 | 31.5x | 25.0x |
| lcs | O(n^2) | 1,000 -> 3,000 | 1.481 | 26.127 | 17.6x | 9.0x |
| matrix_chain | O(n^3) | 100 -> 300 | 0.309 | 6.116 | 19.8x | 27.0x |
| optimal_bst | O(n^3) | 100 -> 250 | 0.190 | 2.841 | 14.9x | 15.6x |
| matmul_classical | O(n^3) | 128 -> 256 | 1.652 | 15.117 | 9.2x | 8.0x |
| matmul_strassen | O(n^2.81) | 128 -> 256 | 1.766 | 15.357 | 8.7x | 7.0x |

Reading the table: the O(n log n) and linear algorithms (merge sort, quick sort, D&C maximum subarray, KMP,
Huffman, activity selection, Kruskal) track their predictions within about 25%. The quadratic and cubic
algorithms (LCS, matrix chain, optimal BST, Floyd-Warshall, the matrix products) are within a factor of 2.
Where the measured ratio is clearly larger (Dijkstra, Prim: 93x and 29x against 27x and 12.5x) the extra growth is
memory behaviour, not extra operations: the large graphs (100 000 vertices, 500 000 edges) no longer fit in
cache, so every heap and adjacency access gets slower. Kruskal sorts once and then scans edges, so it suffers
less (12x against 12.5x). Kadane (6x against 10x) is faster than predicted because 100 000 elements already
took only 0.23 ms, near the timer resolution.

### 4.2 Adversarial inputs: where the asymptotics bite

| task | strategy A | A (ms) | strategy B | B (ms) | B / A |
|---|---|---|---|---|---|
| a^n text, pattern a^(m-1)b (n=200000, m=500) | naive_search | 54.823 | kmp_search | 0.496 | 111x |
| same input | naive_search | 54.823 | automaton_search | 0.478 | 115x |
| same input | naive_search | 54.823 | rabin_karp | 1.515 | 36x |
| max flow, capacities up to 1e6 (n=200) | ford_fulkerson | 186.975 | edmonds_karp | 0.141 | 1,322x |
| exact knapsack, correlated items (n=30) | knapsack_bnb_fifo | 6.311 | knapsack_bnb_lc | 0.012 | 526x |
| exact knapsack, correlated items (n=30) | knapsack_bnb_lifo | 2.484 | knapsack_bnb_lc | 0.012 | 207x |

* **Naive vs KMP / automaton / Rabin-Karp** on `a^n` against `a^(m-1)b`: naive does about n m comparisons
  (about 100 million here) while the others stay linear. Rabin-Karp is slower than KMP because of its modular
  arithmetic, but it also stays linear.
* **Ford-Fulkerson vs Edmonds-Karp** with capacities up to 10^6: DFS augmentation needed 48 191 augmenting paths
  (a bound that depends on the capacities) while BFS needed 29, because Edmonds-Karp's bound O(n m^2) does not
  depend on capacities. In the scenario 3 network (n=200) the same effect is 167 956 against 24 augmentations.
  Both algorithms returned the same flow, which also equalled the minimum-cut capacity.
* **Branch and bound node selection**: on strongly correlated knapsack items (n=30) least-cost (best-first)
  search expanded 77 nodes, LIFO 110 180 nodes and FIFO 183 234 nodes, and FIFO needed about 9 MB for its queue
  against 3.8 KB for LIFO and for least-cost. All three returned the same optimum as dynamic programming.
* **Quick sort pivot choice** (scenario 3, 20 000 already sorted records): the first-element pivot version is
  about two orders of magnitude slower than the randomised 3-way version, and on all-equal keys the 3-way
  version finishes in a fraction of a millisecond.
* **Strassen**: at 256x256 Strassen is not faster than the classical i-k-j loop (both about 15 ms) and it uses
  about 2.8 MB of extra memory against none. The asymptotic advantage appears only for much larger matrices;
  at these sizes the extra additions and memory traffic cancel it. Sizes that are not a power of two are padded,
  which costs real time: for n=130 (padded to 256) Strassen took about 11.4 ms and 4.5 MB against about 2.1 ms and no extra memory for the classical product (`bench-adversarial`).
* **Quick sort vs merge sort on random 1 000 000 records**: merge sort was faster here (about 220 ms against
  about 356 ms) because the generic, `memcpy`-based swap of the in-place quick sort costs more than merging.
  Merge sort pays for this with n/2 extra memory (3.9 MB) and is stable.
* **TSP branch and bound on equal distances**: the nearest-neighbour starting bound is already optimal, so
  all three strategies expand a single node. The informative TSP comparison is the random 11-city instance in
  scenario 3 (FIFO about 37 000 nodes, LIFO about 1 700, least-cost about 4 200).

## 5. Correctness evidence

* **1 597 automated checks** in `tests/test_main.c`, all passing (`make test`), also under AddressSanitizer
  and UndefinedBehaviorSanitizer (`make asan`): no memory error, no undefined behaviour, no leak.
* **Oracles**: sorting against the C library `qsort`; knapsack DP against exhaustive 2^n enumeration (n=12 to
  18) and against branch and bound; matrix chain against memoised recursion and brute force; LCS against an
  independent rolling-row DP and a subsequence check; optimal BST against brute force (n up to 8) and against
  the cost of a balanced tree; TSP DP against permutation enumeration and branch and bound; Dijkstra against
  Bellman-Ford and against Johnson reweighting; Floyd-Warshall against repeated Dijkstra; Prim against Kruskal;
  max flow against its minimum-cut certificate and against the other flow algorithm; matching against max flow;
  string matchers against each other; CRT by substitution; Huffman by decoding; Strassen against the classical
  product; subset sum against a boolean DP.
* **Known answers**: CLRS examples (activity selection = 4, matrix chain = 15125, Dijkstra distances, max flow
  = 23), N-Queens counts for n = 1..10, "abracadabra" Huffman length of 23 bits, TSP on a 4-city instance = 80.
* **Edge cases**: empty input, single element, duplicates, all-equal keys, zero and negative capacities,
  disconnected graphs, negative cycles, sink unreachable, pattern longer than text, empty pattern.
* **Invalid inputs**: malformed CSV rows (11 different defects), wrong header, empty file, unreadable file,
  negative items for subset sum, too many items for the branch-and-bound mask, TSP above 16 cities, zero modulus.
* **Regression data**: golden alert lists for a generated log and for `data/sample_events_small.csv`
  (`tests/regression/`).
* **Registry sweep**: all 43 library entries are run on a small normal and a small adversarial instance, each
  verified and checked for memory leaks with the counting allocator.
* **Benchmark and scenario rows**: all 172 benchmark rows and all 75 scenario rows in the shipped result files
  carry `correct = 1`.

## 6. Complexity classes and reduction mapping

| problem in the engine | class | note |
|---|---|---|
| sorting, searching, string matching, shortest paths, MST, max flow, bipartite matching, Huffman, activity selection, interval partitioning, LCS, matrix chain, optimal BST | P | polynomial algorithms above |
| 0/1 knapsack (action selection) | NP-hard (weakly) | DP is O(n W): pseudo-polynomial, polynomial only when W is small |
| subset sum (spend exactly the budget) | NP-complete (decision) | backtracking is exponential in the worst case |
| bounded TSP (inspection route) | NP-hard | Held-Karp is exponential; the engine limits n to 16 |
| N-Queens counting / placement | backtracking benchmark | exponential search |

**Reductions used.**

1. *Subset Sum <=p 0/1 Knapsack.* Given items a_1..a_n and target T, build a knapsack with weight w_i = a_i,
   value v_i = a_i and capacity T. A subset sums to exactly T if and only if the optimal knapsack value is T.
   The engine uses exactly this reduction in scenario 2 ("spend exactly the budget"): the backtracking subset
   sum answer is checked against the knapsack DP answer on the same cost list, and the two always agree.
2. *Hamiltonian Cycle <=p TSP (decision).* Give every edge of the graph weight 1 and every non-edge weight 2;
   a tour of length n exists if and only if the graph has a Hamiltonian cycle. Hence an exact polynomial
   algorithm for the TSP decision problem would decide Hamiltonian cycle, which is NP-complete.
3. *Maximum bipartite matching <=p maximum flow.* Add a source with unit edges to the left vertices and a
   sink with unit edges from the right vertices; the maximum flow equals the matching size. The engine
   implements both directions (`bipartite_matching` and `matching_via_flow`) and cross-checks them.

**Consequence for the product.** Selecting containment actions exactly is NP-hard in general, so a production
system must either keep W small (DP), bound the search (branch and bound with a node limit, which the engine
implements and reports as TRUNCATED) or accept a heuristic (greedy by value/cost, whose measured gap to the
optimum was between 0.0% and 1.6% on the scenario instances).

## 7. Recommended production strategy

| task | recommended algorithm | evidence |
|---|---|---|
| order events by time | merge sort (stable, predictable O(n log n)); use randomised 3-way quick sort when extra memory matters | 1 000 000 records sorted in about 0.2 s; the first-pivot variant is unsafe on sorted input |
| time-range queries | sorted array or timestamp index with binary search (iterative) | iterative and recursive are equally fast; iterative avoids stack use |
| signature search in event text | KMP (or the automaton when the same pattern is run over very large text) | about 100x faster than naive on adversarial text; naive is acceptable only for trusted short text |
| per-source login monitoring | IP index (stable merge sort) plus sliding window | 1 009 529 events analysed in about 0.5 s (about 1.8 million events per second) |
| burst detection | maximum subarray over bucket counts | single linear pass possible with Kadane (about 35x faster than the D&C version at 10^6) |
| containment action selection | DP when n x budget is moderate; least-cost branch and bound for exact answers on larger budgets; greedy only as a fast approximation | DP exact in about 20 ms for n=1000; least-cost expanded between 1.5x and more than 2000x fewer nodes than FIFO/LIFO depending on the instance (77 against 110 180 and 183 234 on the adversarial instance) |
| exact budget spend | DP on reachable cost (or backtracking with the suffix-sum prune) | both agree; backtracking can blow up on unreachable targets |
| max flow / capacity analysis | Edmonds-Karp | runtime independent of capacities; Ford-Fulkerson (DFS) degraded by 3 orders of magnitude on large capacities |
| attack paths | Dijkstra from the entry host; Bellman-Ford only when negative weights or cycle detection are needed; Floyd-Warshall only for all-pairs queries on a few hundred hosts | Floyd-Warshall about 95 ms for 400 nodes |
| network design | Kruskal (sparse graphs) or Prim | Kruskal was about 1.7x faster at 100 000 nodes here |
| analyst assignment | augmenting-path matching | as fast as flow and simpler |
| host-to-host matrix products | classical loop for the sizes met here | Strassen showed no gain at 256 x 256 and costs memory; revisit above about 1 000 |
| inspection route | Held-Karp up to about 15 hosts; least-cost branch and bound as an alternative | exact in under a millisecond for 11 hosts |
| log compression | Huffman | 46.9% of original size on skewed event text |

The production recommendation is therefore a *hybrid*: use the polynomial algorithms directly, and for the
three NP-hard decisions (action selection, exact spend, routes) use the exact method when the instance is small
and a time- or node-bounded method otherwise.

## 8. Known limitations

* Detection is per source IP with fixed thresholds; a slow attacker (one failure every 25 s) is not caught by the
  60-second rule (the generated data contains such attackers on purpose and the tests assert this behaviour).
  The thresholds are configuration values (`DetectConfig`) and were tuned on the synthetic data only.
* The burst rule reports at most one interval per run (the maximum-sum interval).
* Timing numbers below about 1 ms are close to timer resolution and should be read as order of magnitude.
* Results are from one machine and one compiler; run `make bench` to reproduce them on yours.
