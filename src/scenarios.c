/* scenarios.c - the three demonstration scenarios.
   Every task gives the SAME input to two or more valid strategies and records time, peak memory,
   correctness (against the other strategies / an oracle) and solution quality. */
#include "scenarios.h"
#include "algos.h"
#include "detect.h"
#include "gen.h"
#include "model.h"
#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#if defined(__MINGW32__) && !defined(__clang__)
#define PRINTF_FMT __attribute__((format(gnu_printf, 6, 7)))
#elif defined(__GNUC__)
#define PRINTF_FMT __attribute__((format(printf, 6, 7)))
#else
#define PRINTF_FMT
#endif

static void row(ResultSet *rs, const char *sc, const char *task, const char *strat, const AlgoStats *st, const char *fmt, ...) PRINTF_FMT;
static void row(ResultSet *rs, const char *sc, const char *task, const char *strat, const AlgoStats *st, const char *fmt, ...) {
    char note[96];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(note, sizeof note, fmt, ap);
    va_end(ap);
    rs_add(rs, sc, task, strat, st, note);
}

typedef struct { long ts; long idx; } KeyTs;
static int cmp_ev_ts(const void *a, const void *b) {
    long x = ((const Event *)a)->ts, y = ((const Event *)b)->ts;
    return (x > y) - (x < y);
}
static int cmp_keyts(const void *a, const void *b) {
    long x = ((const KeyTs *)a)->ts, y = ((const KeyTs *)b)->ts;
    return (x > y) - (x < y);
}

/* ---------------- shared task blocks ---------------- */

/* Containment action selection: which actions to run within a budget (knapsack family). */
static void action_task(ResultSet *rs, const char *sc, const char *label, int n, double frac, uint64_t seed, int all_bnb) {
    Action *a = (Action *)xmalloc((size_t)n * sizeof(Action));
    int *w = (int *)xmalloc((size_t)n * sizeof(int)), *ch = (int *)xmalloc((size_t)n * sizeof(int));
    long *v = (long *)xmalloc((size_t)n * sizeof(long)), total = 0;
    gen_actions(a, n, seed);
    for (int i = 0; i < n; i++) { w[i] = a[i].cost; v[i] = a[i].value; total += a[i].cost; }
    int cap = (int)(frac * (double)total);
    long opt = knapsack_dp(w, v, n, cap, NULL);
    AlgoStats s; long r; BnbStats bs;
    char task[44]; snprintf(task, sizeof task, "action selection %s", label);

    TIMED(&s, r = knapsack_greedy(w, v, n, cap, ch));
    s.ok = r <= opt; s.quality = (double)r;
    row(rs, sc, task, "greedy (value/cost)", &s, "value %ld of optimum %ld (gap %.1f%%), budget %d/%ld", r, opt, opt ? 100.0 * (double)(opt - r) / (double)opt : 0.0, cap, total);
    TIMED(&s, r = knapsack_dp(w, v, n, cap, ch));
    s.ok = r == opt; s.quality = (double)r;
    row(rs, sc, task, "dynamic programming", &s, "exact optimum %ld", r);
    for (int m = BNB_LEAST_COST; m >= 0; m--) {
        if (!all_bnb && m != BNB_LEAST_COST) continue;
        TIMED(&s, r = knapsack_bnb(w, v, n, cap, (BnbMode)m, ch, &bs));
        s.ok = bs.truncated ? r <= opt : r == opt; s.quality = (double)r;
        row(rs, sc, task, m == BNB_LEAST_COST ? "branch&bound least-cost" : m == BNB_LIFO ? "branch&bound LIFO" : "branch&bound FIFO",
            &s, "%ld nodes expanded", bs.nodes);
    }
    xfree(a); xfree(w); xfree(ch); xfree(v);
}

static int matching_via_ek(int nl, int nr, const int *eu, const int *ev, int m) {
    FlowNet f; flow_init(&f, nl + nr + 2);
    int s = nl + nr, t = s + 1;
    for (int i = 0; i < nl; i++) flow_add_edge(&f, s, i, 1);
    for (int j = 0; j < nr; j++) flow_add_edge(&f, nl + j, t, 1);
    for (int i = 0; i < m; i++) flow_add_edge(&f, eu[i], nl + ev[i], 1);
    long r = edmonds_karp(&f, s, t);
    flow_free(&f);
    return (int)r;
}
/* Assign alerts to analyst slots (bipartite matching, three strategies on the same graph). */
static void match_task(ResultSet *rs, const char *sc, const char *label, int K, int slots, uint64_t seed) {
    int M = K * 4;
    int *eu = (int *)xmalloc((size_t)M * sizeof(int)), *ev = (int *)xmalloc((size_t)M * sizeof(int)), *ml = (int *)xmalloc((size_t)K * sizeof(int));
    gen_bipartite(K, slots, M, seed, eu, ev);
    AlgoStats s; int r1, r2, r3;
    char task[44]; snprintf(task, sizeof task, "analyst matching %s", label);
    r2 = matching_via_flow(K, slots, eu, ev, M); r3 = matching_via_ek(K, slots, eu, ev, M);
    TIMED(&s, r1 = bipartite_matching(K, slots, eu, ev, M, ml));
    s.ok = (r1 == r2) && (r2 == r3); s.quality = r1;
    row(rs, sc, task, "augmenting paths (Kuhn)", &s, "%d alerts, %d slots, backlog %d", K, slots, K - r1);
    TIMED(&s, r2 = matching_via_flow(K, slots, eu, ev, M));
    s.ok = (r1 == r2); s.quality = r2;
    row(rs, sc, task, "Ford-Fulkerson flow", &s, "matched %d", r2);
    TIMED(&s, r3 = matching_via_ek(K, slots, eu, ev, M));
    s.ok = (r1 == r3); s.quality = r3;
    row(rs, sc, task, "Edmonds-Karp flow", &s, "matched %d", r3);
    xfree(eu); xfree(ev); xfree(ml);
}

/* Maximum flow of the response/traffic network, two strategies. */
static long flow_task(ResultSet *rs, const char *sc, const char *label, int n, long maxcap, uint64_t seed) {
    FlowNet f, g;
    gen_flow_net(&f, n, 5 * n, maxcap, seed);
    gen_flow_net(&g, n, 5 * n, maxcap, seed);
    AlgoStats s; long a, b;
    char task[44]; snprintf(task, sizeof task, "network max flow %s", label);
    TIMED(&s, a = ford_fulkerson(&f, 0, n - 1));
    long cut = flow_mincut(&f, 0);
    s.ok = (a == cut); s.quality = (double)a;
    row(rs, sc, task, "Ford-Fulkerson (DFS)", &s, "flow %ld, %ld augmentations, min-cut %ld", a, f.augmentations, cut);
    TIMED(&s, b = edmonds_karp(&g, 0, n - 1));
    s.ok = (a == b); s.quality = (double)b;
    row(rs, sc, task, "Edmonds-Karp (BFS)", &s, "flow %ld, %ld augmentations", b, g.augmentations);
    flow_free(&f); flow_free(&g);
    return a;
}

/* Shortest attack path: Dijkstra vs Bellman-Ford. */
static void path_task(ResultSet *rs, const char *sc, int n, int m, uint64_t seed) {
    Graph g; gen_graph(&g, n, m, seed, 0);
    double *d1 = (double *)xmalloc((size_t)n * 8), *d2 = (double *)xmalloc((size_t)n * 8);
    int *prev = (int *)xmalloc((size_t)n * sizeof(int)), *path = (int *)xmalloc((size_t)n * sizeof(int));
    AlgoStats s;
    TIMED(&s, dijkstra(&g, 0, d1, prev));
    int hops = path_extract(prev, 0, n - 1, path);
    s.ok = hops > 0; s.quality = d1[n - 1];
    row(rs, sc, "attack path entry->critical", "Dijkstra (heap)", &s, "cost %.0f over %d hops", d1[n - 1], hops - 1);
    int rc; TIMED(&s, rc = bellman_ford(&g, 0, d2, NULL));
    s.ok = rc && d1[n - 1] == d2[n - 1]; s.quality = d2[n - 1];
    row(rs, sc, "attack path entry->critical", "Bellman-Ford", &s, "same cost expected");
    xfree(d1); xfree(d2); xfree(prev); xfree(path); graph_free(&g);
}

static void mst_task(ResultSet *rs, const char *sc, int n, uint64_t seed) {
    Graph g; gen_undirected(&g, n, 5 * n, seed, 0);
    AlgoStats s, sk; int c1, c2; double w1, w2;
    TIMED(&s, w1 = prim_mst(&g, &c1));
    TIMED(&sk, w2 = kruskal_mst(&g, &c2));
    s.ok = c1 && c2 && w1 == w2; s.quality = w1;
    sk.ok = s.ok; sk.quality = w2;
    row(rs, sc, "infrastructure spanning tree", "Prim (heap)", &s, "%d nodes, MST weight %.0f", n, w1);
    row(rs, sc, "infrastructure spanning tree", "Kruskal (union-find)", &sk, "same weight expected");
    graph_free(&g);
}

/* Pattern search over event text with four strategies. */
static void string_task(ResultSet *rs, const char *sc, const char *label, const char *t, size_t n, const char *p, int expect_zero) {
    size_t m = strlen(p);
    typedef long (*Fn)(const char *, size_t, const char *, size_t, long *, long);
    static const struct { const char *name; Fn f; } S[4] = {{"naive", naive_search}, {"Rabin-Karp", rabin_karp},
                                                               {"finite automaton", automaton_search}, {"KMP", kmp_search}};
    long ref = kmp_search(t, n, p, m, NULL, 0);
    char task[44]; snprintf(task, sizeof task, "signature search %s", label);
    for (int i = 0; i < 4; i++) {
        AlgoStats s; long c;
        TIMED(&s, c = S[i].f(t, n, p, m, NULL, 0));
        s.ok = (c == ref) && (!expect_zero || c == 0); s.quality = (double)c;
        row(rs, sc, task, S[i].name, &s, "%ld matches in %zu chars (pattern %zu)", c, n, m);
    }
}

static void sort_task(ResultSet *rs, const char *sc, const char *label, const KeyTs *src, size_t n, int with_first_pivot) {
    KeyTs *a = (KeyTs *)xmalloc(n * sizeof(KeyTs)), *b = (KeyTs *)xmalloc(n * sizeof(KeyTs));
    memcpy(a, src, n * sizeof(KeyTs)); memcpy(b, src, n * sizeof(KeyTs));
    AlgoStats s;
    char task[44]; snprintf(task, sizeof task, "sort %s", label);
    TIMED(&s, merge_sort(a, n, sizeof(KeyTs), cmp_keyts));
    s.ok = is_sorted_arr(a, n, sizeof(KeyTs), cmp_keyts); s.quality = (double)n;
    row(rs, sc, task, "merge sort", &s, "%zu records", n);
    TIMED(&s, quick_sort(b, n, sizeof(KeyTs), cmp_keyts));
    s.ok = is_sorted_arr(b, n, sizeof(KeyTs), cmp_keyts); s.quality = (double)n;
    for (size_t i = 0; i < n && s.ok; i++) if (a[i].ts != b[i].ts) s.ok = 0;
    row(rs, sc, task, "quick sort (random pivot)", &s, "3-way partition");
    if (with_first_pivot) {
        memcpy(b, src, n * sizeof(KeyTs));
        TIMED(&s, quick_sort_first_pivot(b, n, sizeof(KeyTs), cmp_keyts));
        s.ok = is_sorted_arr(b, n, sizeof(KeyTs), cmp_keyts); s.quality = (double)n;
        row(rs, sc, task, "quick sort (first pivot)", &s, "classic version, O(n^2) on sorted input");
    }
    xfree(a); xfree(b);
}

static void print_header(const char *t) { printf("\n==== %s ====\n", t); }

static void alert_summary(const AlertList *al, int show) {
    static const char *R[] = {"BRUTE_FORCE", "SUCCESS_AFTER_FAILS", "SIGNATURE", "BURST"};
    printf("alerts: %d total (", al->n);
    for (int i = 0; i < 4; i++) printf("%s%s=%d", i ? ", " : "", R[i], alerts_count_rule(al, R[i]));
    printf(")\n");
    for (int i = 0; i < al->n && i < show; i++) alert_print(&al->a[i], stdout);
    if (al->n > show) printf("... %d more alerts (see export)\n", al->n - show);
}

/* =============================== Scenario 1: normal operation =============================== */
static void scenario1(long size, ResultSet *rs) {
    const char *SC = "1-normal";
    print_header("Scenario 1: normal operation");
    EventList ev; gen_events(&ev, size, 1, GEN_SHUFFLED);
    size_t N = ev.n;
    printf("input: %zu events in arrival order (shuffled), 20 hosts, mixed attacks injected\n", N);
    Event *a = (Event *)xmalloc(N * sizeof(Event)), *b = (Event *)xmalloc(N * sizeof(Event));
    memcpy(a, ev.ev, N * sizeof(Event)); memcpy(b, ev.ev, N * sizeof(Event));
    AlgoStats s;
    TIMED(&s, merge_sort(a, N, sizeof(Event), cmp_ev_ts));
    s.ok = is_sorted_arr(a, N, sizeof(Event), cmp_ev_ts); s.quality = (double)N;
    row(rs, SC, "sort events by timestamp", "merge sort", &s, "stable, %zu events", N);
    TIMED(&s, quick_sort(b, N, sizeof(Event), cmp_ev_ts));
    s.ok = is_sorted_arr(b, N, sizeof(Event), cmp_ev_ts); s.quality = (double)N;
    for (size_t i = 0; i < N && s.ok; i++) if (a[i].ts != b[i].ts) s.ok = 0;
    row(rs, SC, "sort events by timestamp", "quick sort", &s, "random pivot, in place");
    xfree(b);
    EventList sorted = {a, N, N};

    SigList sigs = sig_default(); DetectConfig cfg; detect_default(&cfg);
    AlertList al; al_init(&al);
    int na; TIMED(&s, na = detect_run(&sorted, &sigs, &cfg, &al));
    s.ok = na > 0 && alerts_count_rule(&al, "BRUTE_FORCE") > 0; s.quality = na;
    row(rs, SC, "threat detection", "rules + index + KMP", &s, "%d alerts (brute force %d, signature %d)", na,
        alerts_count_rule(&al, "BRUTE_FORCE"), alerts_count_rule(&al, "SIGNATURE"));
    alert_summary(&al, 4);

    long *ts = (long *)xmalloc(N * sizeof(long));
    for (size_t i = 0; i < N; i++) ts[i] = a[i].ts;
    enum { Q = 20000 };
    long *keys = (long *)xmalloc(Q * sizeof(long)); long found;
    rng_seed(77);
    for (int q = 0; q < Q; q++) keys[q] = ts[rng_next() % N];
    TIMED(&s, { found = 0; for (int q = 0; q < Q; q++) if (binary_search_iter(ts, N, keys[q]) >= 0) found++; });
    s.ok = found == Q; s.quality = (double)found;
    row(rs, SC, "timestamp lookup (20000)", "binary search iterative", &s, "%ld found", found);
    TIMED(&s, { found = 0; for (int q = 0; q < Q; q++) if (binary_search_rec(ts, N, keys[q]) >= 0) found++; });
    s.ok = found == Q; s.quality = (double)found;
    row(rs, SC, "timestamp lookup (20000)", "binary search recursive", &s, "%ld found", found);
    xfree(keys); xfree(ts);

    size_t tl = 0; char *text = (char *)xmalloc(N * 49 + 1);                 /* all event messages joined */
    for (size_t i = 0; i < N; i++) { size_t l = strlen(a[i].msg); memcpy(text + tl, a[i].msg, l); tl += l; text[tl++] = '\n'; }
    text[tl] = 0;
    string_task(rs, SC, "(' OR 1=1)", text, tl, "' OR 1=1", 0);

    action_task(rs, SC, "(normal budget)", 30, 0.6, 5, 0);
    path_task(rs, SC, 200, 1200, 5);
    match_task(rs, SC, "(6x3 slots)", 12, 18, 5);

    int T = 40; long *st = (long *)xmalloc(T * 8), *fn = (long *)xmalloc(T * 8); int *sel = (int *)xmalloc(T * sizeof(int)), *room = (int *)xmalloc(T * sizeof(int));
    gen_tasks(st, fn, T, 5);
    int rooms, picked;
    TIMED(&s, rooms = interval_partition(st, fn, T, room));
    s.ok = rooms > 0; s.quality = rooms;
    row(rs, SC, "response task scheduling", "interval partitioning", &s, "%d tasks need %d analysts in parallel", T, rooms);
    TIMED(&s, picked = activity_selection(st, fn, T, sel));
    s.ok = picked > 0; s.quality = picked;
    row(rs, SC, "response task scheduling", "activity selection (1 analyst)", &s, "%d of %d tasks fit one analyst", picked, T);
    xfree(st); xfree(fn); xfree(sel); xfree(room);

    mst_task(rs, SC, 100, 5);

    HuffTable ht; size_t nb; char *bits;
    unsigned char *dec = (unsigned char *)xmalloc(tl + 1);
    Probe p; probe_start(&p);
    huffman_build(&ht, (const unsigned char *)text, tl);
    bits = huffman_encode(&ht, (const unsigned char *)text, tl, &nb);
    size_t dn = huffman_decode(&ht, bits, nb, dec);
    probe_stop(&p, &s);
    s.ok = dn == tl && memcmp(dec, text, tl) == 0; s.quality = (double)nb / (8.0 * (double)tl);
    row(rs, SC, "log compression", "Huffman coding", &s, "%.1f%% of original size", 100.0 * s.quality);
    xfree(bits); xfree(dec); huffman_free(&ht);

    xfree(text); al_free(&al); sig_free(&sigs); xfree(a); el_free(&ev);
}

/* =============================== Scenario 2: capacity / constraint shock =============================== */
static void scenario2(long size, ResultSet *rs) {
    const char *SC = "2-shock";
    print_header("Scenario 2: capacity / constraint shock");
    printf("shock: budget 60%% -> 25%%, analysts 6 -> 2 (18 -> 6 slots), network link capacities halved, %ld-event base load\n", size);
    EventList ev; gen_events(&ev, size, 2, GEN_NORMAL);
    SigList sigs = sig_default(); DetectConfig cfg; detect_default(&cfg);
    AlertList al; al_init(&al);
    AlgoStats s; int na;
    TIMED(&s, na = detect_run(&ev, &sigs, &cfg, &al));
    s.ok = na > 0; s.quality = na;
    row(rs, SC, "threat detection (incident load)", "rules + index + KMP", &s, "%d alerts must now be triaged with fewer resources", na);
    int K = na < 24 ? na : 24;
    if (K < 4) K = 4;

    action_task(rs, SC, "(60% budget)", 30, 0.60, 6, 0);
    action_task(rs, SC, "(AFTER: 25% budget)", 30, 0.25, 6, 1);

    {   /* exact budget: backtracking subset sum vs DP on the same cost list */
        int n = 30; Action *a = (Action *)xmalloc((size_t)n * sizeof(Action));
        gen_actions(a, n, 6);
        long *cost = (long *)xmalloc((size_t)n * 8); int *w = (int *)xmalloc((size_t)n * sizeof(int)); int *ch = (int *)xmalloc((size_t)n * sizeof(int));
        long total = 0;
        for (int i = 0; i < n; i++) { cost[i] = a[i].cost; w[i] = a[i].cost; total += a[i].cost; }
        long target = total / 4; int found; long best;
        TIMED(&s, found = subset_sum_bt(cost, n, target, ch));
        long chk = 0; for (int i = 0; i < n; i++) if (ch[i]) chk += cost[i];
        s.ok = !found || chk == target; s.quality = found;
        AlgoStats sb = s;
        row(rs, SC, "spend exactly the budget", "backtracking subset sum", &s, "target %ld: %s", target, found ? "exact subset found" : "no exact subset");
        TIMED(&sb, best = knapsack_dp(w, cost, n, (int)target, NULL));
        sb.ok = (best == target) == (found != 0); sb.quality = (double)(best == target);
        row(rs, SC, "spend exactly the budget", "DP (reachable cost)", &sb, "best reachable spend %ld of %ld", best, target);
        xfree(a); xfree(cost); xfree(w); xfree(ch);
    }

    match_task(rs, SC, "(before: 18 slots)", K, 18, 6);
    match_task(rs, SC, "(AFTER: 6 slots)", K, 6, 6);
    flow_task(rs, SC, "(before)", 60, 50, 6);
    flow_task(rs, SC, "(AFTER: halved)", 60, 25, 6);

    {   /* scheduling response tasks with only 2 analysts left */
        int T = 80; long *st = (long *)xmalloc((size_t)T * 8), *fn = (long *)xmalloc((size_t)T * 8);
        int *room = (int *)xmalloc((size_t)T * sizeof(int)), *sel = (int *)xmalloc((size_t)T * sizeof(int)), *alive = (int *)xmalloc((size_t)T * sizeof(int));
        gen_tasks(st, fn, T, 6);
        int need;
        TIMED(&s, need = interval_partition(st, fn, T, room));
        s.ok = need > 0; s.quality = need;
        row(rs, SC, "tasks vs available analysts", "interval partitioning", &s, "%d tasks need %d analysts; only 2 available", T, need);
        int handled = 0;
        long *s2 = (long *)xmalloc((size_t)T * 8), *f2 = (long *)xmalloc((size_t)T * 8); int *idx = (int *)xmalloc((size_t)T * sizeof(int));
        for (int i = 0; i < T; i++) alive[i] = 1;
        Probe p; probe_start(&p);
        for (int round = 0; round < 2; round++) {                         /* strategy A: repeated activity selection */
            int m = 0;
            for (int i = 0; i < T; i++) if (alive[i]) { s2[m] = st[i]; f2[m] = fn[i]; idx[m] = i; m++; }
            if (m == 0) break;
            handled += activity_selection(s2, f2, m, sel);
            for (int k = 0; k < m; k++) if (sel[k]) alive[idx[k]] = 0;
        }
        probe_stop(&p, &s);
        int handledA = handled;
        s.ok = handledA > 0 && handledA <= T; s.quality = handledA;
        row(rs, SC, "tasks vs available analysts", "activity selection x2 analysts", &s, "%d of %d tasks handled", handledA, T);
        int handledB = 0;
        probe_start(&p);                                                   /* strategy B: first come, first served */
        long free_at[2] = {-1, -1};
        int *order = (int *)xmalloc((size_t)T * sizeof(int));
        for (int i = 0; i < T; i++) order[i] = i;
        for (int i = 1; i < T; i++) { int k = order[i], j = i; while (j > 0 && st[order[j - 1]] > st[k]) { order[j] = order[j - 1]; j--; } order[j] = k; }
        for (int q = 0; q < T; q++) {
            int i = order[q];
            for (int an = 0; an < 2; an++) if (free_at[an] <= st[i]) { free_at[an] = fn[i]; handledB++; break; }
        }
        probe_stop(&p, &s);
        s.ok = handledB > 0 && handledB <= handledA; s.quality = handledB;
        row(rs, SC, "tasks vs available analysts", "first-come first-served", &s, "%d of %d handled (greedy-by-finish handles >= this)", handledB, T);
        xfree(order); xfree(s2); xfree(f2); xfree(idx); xfree(st); xfree(fn); xfree(room); xfree(sel); xfree(alive);
    }
    al_free(&al); sig_free(&sigs); el_free(&ev);
}

/* =============================== Scenario 3: large-data stress =============================== */
static void scenario3(long size, ResultSet *rs) {
    const char *SC = "3-stress";
    print_header("Scenario 3: large-data stress and adversarial inputs");
    printf("generating %ld base events (plus injected attacks)...\n", size);
    EventList ev; gen_events(&ev, size, 3, GEN_NORMAL);
    size_t N = ev.n;
    printf("generated %zu events\n", N);
    KeyTs *k = (KeyTs *)xmalloc(N * sizeof(KeyTs));
    for (size_t i = 0; i < N; i++) { k[i].ts = ev.ev[i].ts; k[i].idx = (long)i; }
    sort_task(rs, SC, "(already sorted: adversarial)", k, N, 0);
    rng_seed(31);
    for (size_t i = N; i > 1; i--) { size_t j = (size_t)(rng_next() % i); KeyTs t = k[i - 1]; k[i - 1] = k[j]; k[j] = t; }
    sort_task(rs, SC, "(shuffled)", k, N, 0);
    xfree(k);
    {   /* classic quick sort vs randomised, sorted input of moderate size */
        size_t m = N < 20000 ? N : 20000;
        KeyTs *srt = (KeyTs *)xmalloc(m * sizeof(KeyTs));
        for (size_t i = 0; i < m; i++) { srt[i].ts = (long)i; srt[i].idx = (long)i; }
        sort_task(rs, SC, "(sorted, 20k: pivot study)", srt, m, 1);
        xfree(srt);
    }

    SigList sigs = sig_default(); DetectConfig cfg; detect_default(&cfg);
    AlertList al; al_init(&al); AlgoStats s; int na;
    TIMED(&s, na = detect_run(&ev, &sigs, &cfg, &al));
    s.ok = na > 0; s.quality = na;
    row(rs, SC, "threat detection", "rules + index + KMP", &s, "%zu events -> %d alerts, %.0f events/s", N, na, s.time_ms > 0 ? (double)N / (s.time_ms / 1000.0) : 0.0);
    alert_summary(&al, 2);

    long *ts = (long *)xmalloc(N * sizeof(long));
    for (size_t i = 0; i < N; i++) ts[i] = ev.ev[i].ts;
    enum { Q = 200000 };
    long *keys = (long *)xmalloc(Q * sizeof(long)); long found;
    rng_seed(99);
    for (int q = 0; q < Q; q++) keys[q] = ts[rng_next() % N];
    TIMED(&s, { found = 0; for (int q = 0; q < Q; q++) if (binary_search_iter(ts, N, keys[q]) >= 0) found++; });
    s.ok = found == Q; s.quality = (double)found;
    row(rs, SC, "timestamp lookup (200000)", "binary search iterative", &s, "over %zu sorted timestamps", N);
    TIMED(&s, { found = 0; for (int q = 0; q < Q; q++) if (binary_search_rec(ts, N, keys[q]) >= 0) found++; });
    s.ok = found == Q; s.quality = (double)found;
    row(rs, SC, "timestamp lookup (200000)", "binary search recursive", &s, "over %zu sorted timestamps", N);
    xfree(keys); xfree(ts);

    {   /* adversarial text: a^n against a^(m-1)b */
        size_t n = 200000, m = 500;
        char *t = (char *)xmalloc(n + 1), p[501];
        memset(t, 'a', n); t[n] = 0;
        memset(p, 'a', m - 1); p[m - 1] = 'b'; p[m] = 0;
        string_task(rs, SC, "(adversarial a^n)", t, n, p, 1);
        xfree(t);
    }
    {   /* all-pairs shortest paths */
        int n = 300; Graph g; gen_graph(&g, n, 6000, 3, 0);
        double *d = (double *)xmalloc((size_t)n * n * 8), *d2 = (double *)xmalloc((size_t)n * n * 8), *row1 = (double *)xmalloc((size_t)n * 8);
        TIMED(&s, floyd_warshall(&g, d));
        s.quality = d[n - 1]; s.ok = 1;
        row(rs, SC, "all-pairs attack paths", "Floyd-Warshall", &s, "%d nodes, %d edges, O(n^3)", n, g.m);
        TIMED(&s, for (int u = 0; u < n; u++) { dijkstra(&g, u, row1, NULL); memcpy(d2 + (size_t)u * n, row1, (size_t)n * 8); });
        s.ok = 1; s.quality = d2[n - 1];
        for (int i = 0; i < n * n; i++) if (d[i] != d2[i] && (d[i] - d2[i] > 1e-6 || d2[i] - d[i] > 1e-6)) s.ok = 0;
        row(rs, SC, "all-pairs attack paths", "Dijkstra from every node", &s, "O(n (m log n))");
        xfree(d); xfree(d2); xfree(row1); graph_free(&g);
    }
    {   /* matrix products for multi-hop reachability */
        int n = 256; size_t sz = (size_t)n * n;
        double *A = (double *)xmalloc(sz * 8), *B = (double *)xmalloc(sz * 8), *C1 = (double *)xmalloc(sz * 8), *C2 = (double *)xmalloc(sz * 8);
        rng_seed(8);
        for (size_t i = 0; i < sz; i++) { A[i] = rng_unit(); B[i] = rng_unit(); }
        TIMED(&s, matmul_classical(A, B, C1, n));
        s.ok = 1; s.quality = C1[0];
        row(rs, SC, "host-to-host matrix product", "classical O(n^3)", &s, "%dx%d", n, n);
        TIMED(&s, matmul_strassen(A, B, C2, n));
        double err = 0; for (size_t i = 0; i < sz; i++) { double e = C1[i] - C2[i]; if (e < 0) e = -e; if (e > err) err = e; }
        s.ok = err < 1e-8 * n; s.quality = err;
        row(rs, SC, "host-to-host matrix product", "Strassen O(n^2.81)", &s, "max error vs classical %.2e (quality column)", err);
        xfree(A); xfree(B); xfree(C1); xfree(C2);
    }
    {   /* exact methods on hard instances: node-selection strategies */
        int n = 32; int *w = (int *)xmalloc((size_t)n * sizeof(int)); long *v = (long *)xmalloc((size_t)n * 8);
        gen_knapsack(w, v, n, 9, 1);
        int cap = n * 10; long opt = knapsack_dp(w, v, n, cap, NULL), r; BnbStats bs;
        for (int m = 0; m < 3; m++) {
            TIMED(&s, r = knapsack_bnb(w, v, n, cap, (BnbMode)m, NULL, &bs));
            s.ok = bs.truncated ? r <= opt : r == opt; s.quality = (double)r;
            row(rs, SC, "exact knapsack, correlated items", m == 0 ? "branch&bound FIFO" : m == 1 ? "branch&bound LIFO" : "branch&bound least-cost", &s, "%ld nodes%s", bs.nodes, bs.truncated ? " (TRUNCATED)" : "");
        }
        xfree(w); xfree(v);
        int c = 11; double *d = (double *)xmalloc((size_t)c * c * 8);
        rng_seed(10);
        double X[11], Y[11];
        for (int i = 0; i < c; i++) { X[i] = rng_unit() * 100; Y[i] = rng_unit() * 100; }
        for (int i = 0; i < c; i++) for (int j = 0; j < c; j++) { double dx = X[i] - X[j], dy = Y[i] - Y[j]; d[i * c + j] = i == j ? 0 : sqrt(dx * dx + dy * dy); }
        double best; int tour[16];
        TIMED(&s, best = tsp_dp(d, c, tour));
        s.ok = 1; s.quality = best;
        row(rs, SC, "inspection route (11 hosts)", "Held-Karp DP", &s, "optimal length %.2f", best);
        for (int m = 0; m < 3; m++) {
            TIMED(&s, r = (long)(tsp_bnb(d, c, (BnbMode)m, tour, &bs) * 1000));
            s.ok = bs.truncated ? 1 : (r / 1000.0 - best < 1e-3 && best - r / 1000.0 < 1e-3); s.quality = (double)r / 1000.0;
            row(rs, SC, "inspection route (11 hosts)", m == 0 ? "branch&bound FIFO" : m == 1 ? "branch&bound LIFO" : "branch&bound least-cost", &s, "%ld nodes%s", bs.nodes, bs.truncated ? " (TRUNCATED)" : "");
        }
        xfree(d);
    }
    flow_task(rs, SC, "(large capacities)", 200, 1000000, 11);
    mst_task(rs, SC, 50000, 11);
    al_free(&al); sig_free(&sigs); el_free(&ev);
}

int scenario_run(int which, long size, ResultSet *rs) {
    int start = rs->n;
    long small = size > 0 ? size : 20000, big = size > 0 ? size : 1000000;
    if (which == 1 || which == 0) scenario1(small, rs);
    if (which == 2 || which == 0) scenario2(small, rs);
    if (which == 3 || which == 0) scenario3(big, rs);
    printf("\n");
    rs_print(rs, start);
    int bad = 0;
    for (int i = start; i < rs->n; i++) if (!rs->rows[i].ok) bad++;
    printf("\n%d comparison rows, %d failed verification\n", rs->n - start, bad);
    return bad ? 1 : 0;
}
