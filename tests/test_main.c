/* test_main.c - unit, oracle, edge-case, invalid-input, integration and regression tests.
   Run from the project root:  make test   (or ./build/test_runner)
   Set UPDATE_GOLDEN=1 to rewrite the regression expectations after an intentional change. */
#include "algos.h"
#include "common.h"
#include "detect.h"
#include "gen.h"
#include "model.h"
#include "registry.h"
#include "scenarios.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0, g_fail = 0;
#define CHECK(c) do { if (c) g_pass++; else { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b) (fabs((a) - (b)) < 1e-6)
#define SECTION(n) printf("[%s]\n", n)

static FILE *tmp_file(void) { return fopen("build/test_tmp.dat", "w+"); }
static int cmp_ev_ts(const void *a, const void *b) { long x = ((const Event *)a)->ts, y = ((const Event *)b)->ts; return (x > y) - (x < y); }
static int cmp_i(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
typedef struct { int key, seq; } Pair;
static int cmp_pair(const void *a, const void *b) { return ((const Pair *)a)->key - ((const Pair *)b)->key; }

/* ---------------------------------------------------------------- memory & utilities */
static void test_memory(void) {
    SECTION("tracked allocator");
    size_t base = mem_current();
    void *p = xmalloc(1000);
    CHECK(mem_current() == base + 1000);
    p = xrealloc(p, 5000);
    CHECK(mem_current() == base + 5000);
    xfree(p);
    CHECK(mem_current() == base);
    xfree(NULL);
    CHECK(mem_current() == base);
    rng_seed(5); uint64_t a = rng_next(); rng_seed(5);
    CHECK(a == rng_next());                                   /* deterministic */
    for (int i = 0; i < 1000; i++) { long r = rng_range(-3, 3); CHECK(r >= -3 && r <= 3); }
}

/* ---------------------------------------------------------------- point 3 */
static void test_sort_search(void) {
    SECTION("sorting (merge, quick, first-pivot)");
    for (int which = 0; which < 3; which++) {
        void (*f)(void *, size_t, size_t, CmpFn) = which == 0 ? merge_sort : which == 1 ? quick_sort : quick_sort_first_pivot;
        f(NULL, 0, sizeof(int), cmp_i);                                         /* empty */
        int one[1] = {7}; f(one, 1, sizeof(int), cmp_i); CHECK(one[0] == 7);
        int dup[8] = {5, 1, 5, 1, 5, 1, 5, 1}; f(dup, 8, sizeof(int), cmp_i); CHECK(is_sorted_arr(dup, 8, sizeof(int), cmp_i));
        int rev[6] = {6, 5, 4, 3, 2, 1}; f(rev, 6, sizeof(int), cmp_i); CHECK(rev[0] == 1 && rev[5] == 6);
        for (int round = 0; round < 20; round++) {                              /* oracle: C library qsort */
            int n = 1 + round * 37, *a = (int *)xmalloc((size_t)n * sizeof(int)), *b = (int *)xmalloc((size_t)n * sizeof(int));
            rng_seed((uint64_t)round);
            for (int i = 0; i < n; i++) a[i] = b[i] = (int)rng_range(-50, 50);
            f(a, (size_t)n, sizeof(int), cmp_i); qsort(b, (size_t)n, sizeof(int), cmp_i);
            CHECK(memcmp(a, b, (size_t)n * sizeof(int)) == 0);
            xfree(a); xfree(b);
        }
    }
    Pair pr[200];                                                                /* merge sort is stable */
    for (int i = 0; i < 200; i++) { pr[i].key = i % 5; pr[i].seq = i; }
    merge_sort(pr, 200, sizeof(Pair), cmp_pair);
    int stable = 1;
    for (int i = 1; i < 200; i++) if (pr[i].key == pr[i - 1].key && pr[i].seq < pr[i - 1].seq) stable = 0;
    CHECK(stable);
    long eq[500]; for (int i = 0; i < 500; i++) eq[i] = 9;                       /* all-equal keys, quick sort must be fast */
    quick_sort(eq, 500, sizeof(long), cmp_long); CHECK(is_sorted_arr(eq, 500, sizeof(long), cmp_long));

    SECTION("binary search, bounds, index");
    long a[] = {1, 3, 5, 7, 9, 11};
    CHECK(binary_search_iter(a, 6, 7) == 3 && binary_search_rec(a, 6, 7) == 3);
    CHECK(binary_search_iter(a, 6, 1) == 0 && binary_search_rec(a, 6, 11) == 5);
    CHECK(binary_search_iter(a, 6, 4) == -1 && binary_search_rec(a, 6, 100) == -1);
    CHECK(binary_search_iter(a, 0, 4) == -1 && binary_search_rec(a, 0, 4) == -1);            /* empty array */
    long d[] = {2, 2, 2, 4, 4, 6};
    CHECK(lower_bound_long(d, 6, 2) == 0 && upper_bound_long(d, 6, 2) == 3);
    CHECK(lower_bound_long(d, 6, 5) == 5 && upper_bound_long(d, 6, 9) == 6);
    long keys[] = {50, 10, 30, 10, 40}; Index ix; index_build(&ix, keys, 5);
    size_t first, c = index_range(&ix, 10, 30, &first);
    CHECK(c == 3 && ix.e[first].key == 10 && ix.e[first].idx == 1);                          /* stable index */
    CHECK(index_range(&ix, 60, 70, NULL) == 0 && index_range(&ix, 0, 5, NULL) == 0);
    index_free(&ix);
    Index e0; index_build(&e0, keys, 0); CHECK(index_range(&e0, 0, 100, NULL) == 0); index_free(&e0);
}

/* ---------------------------------------------------------------- point 4 */
static void test_divide(void) {
    SECTION("maximum subarray");
    int64_t a[] = {-2, 1, -3, 4, -1, 2, 1, -5, 4}; size_t lo, hi;
    CHECK(max_subarray_dc(a, 9, &lo, &hi) == 6 && lo == 3 && hi == 6);
    CHECK(max_subarray_kadane(a, 9, &lo, &hi) == 6 && lo == 3 && hi == 6);
    int64_t neg[] = {-5, -2, -9}; CHECK(max_subarray_dc(neg, 3, NULL, NULL) == -2 && max_subarray_kadane(neg, 3, NULL, NULL) == -2);
    CHECK(max_subarray_dc(a, 0, NULL, NULL) == 0 && max_subarray_kadane(a, 0, NULL, NULL) == 0);
    int64_t one[] = {4}; CHECK(max_subarray_dc(one, 1, NULL, NULL) == 4);
    for (int r = 0; r < 30; r++) {
        int64_t x[60]; rng_seed((uint64_t)r + 100);
        for (int i = 0; i < 60; i++) x[i] = rng_range(-20, 20);
        int64_t best = x[0];
        for (int i = 0; i < 60; i++) { int64_t s = 0; for (int j = i; j < 60; j++) { s += x[j]; if (s > best) best = s; } }
        CHECK(max_subarray_dc(x, 60, NULL, NULL) == best && max_subarray_kadane(x, 60, NULL, NULL) == best);
    }
    SECTION("fast powering");
    CHECK(pow_mod(2, 10, 1000) == 24);
    CHECK(pow_mod(3, 200, 13) == 9);
    CHECK(pow_mod(5, 0, 7) == 1 && pow_mod(0, 5, 7) == 0 && pow_mod(5, 5, 1) == 0);
    CHECK(pow_mod(2, 62, 1000000007ULL) == 4611686018427387904ULL % 1000000007ULL);
    CHECK(mul_mod(9223372036854775783ULL - 1, 9223372036854775783ULL - 1, 9223372036854775783ULL) == 1);
    SECTION("celebrity");
    unsigned char k[16] = {0, 1, 1, 0,   /* 0 knows 1,2 */
                           0, 0, 1, 0,   /* 1 knows 2   */
                           0, 0, 0, 0,   /* 2 knows nobody (celebrity) */
                           1, 0, 1, 0};  /* 3 knows 0,2 */
    CHECK(celebrity(k, 4) == 2 && celebrity_bruteforce(k, 4) == 2);
    k[3 * 4 + 2] = 0; CHECK(celebrity(k, 4) == -1 && celebrity_bruteforce(k, 4) == -1);      /* 3 no longer knows 2 */
    unsigned char single[1] = {0}; CHECK(celebrity(single, 1) == 0 && celebrity(single, 0) == -1);
    SECTION("matrix multiplication");
    for (int n = 1; n <= 70; n += 23) {
        size_t sz = (size_t)n * n; double *A = (double *)xmalloc(sz * 8), *B = (double *)xmalloc(sz * 8), *C1 = (double *)xmalloc(sz * 8), *C2 = (double *)xmalloc(sz * 8);
        rng_seed((uint64_t)n);
        for (size_t i = 0; i < sz; i++) { A[i] = rng_unit(); B[i] = rng_unit(); }
        matmul_classical(A, B, C1, n); matmul_strassen(A, B, C2, n);
        double err = 0; for (size_t i = 0; i < sz; i++) err = fmax(err, fabs(C1[i] - C2[i]));
        CHECK(err < 1e-9);
        xfree(A); xfree(B); xfree(C1); xfree(C2);
    }
    double I2[4] = {1, 0, 0, 1}, M2[4] = {1, 2, 3, 4}, R2[4];
    matmul_classical(M2, I2, R2, 2); CHECK(memcmp(R2, M2, sizeof R2) == 0);
}

/* ---------------------------------------------------------------- point 5 */
static void test_greedy(void) {
    SECTION("activity selection / interval partitioning");
    long s[] = {1, 3, 0, 5, 3, 5, 6, 8, 8, 2, 12}, f[] = {4, 5, 6, 7, 9, 9, 10, 11, 12, 14, 16};
    int sel[11];
    CHECK(activity_selection(s, f, 11, sel) == 4);                       /* CLRS example */
    CHECK(activity_selection(s, f, 0, sel) == 0);
    long s2[] = {1, 2, 3}, f2[] = {3, 4, 5}; int room[3];
    CHECK(interval_partition(s2, f2, 3, room) == 2);                      /* [1,3] and [3,5] share a room */
    CHECK(interval_partition(s2, f2, 0, room) == 0);
    long s3[] = {0, 0, 0, 0}, f3[] = {5, 5, 5, 5}; int r3[4];
    CHECK(interval_partition(s3, f3, 4, r3) == 4);
    SECTION("Huffman coding");
    const char *texts[] = {"abracadabra", "aaaa", "x", "the quick brown fox jumps over the lazy dog", ""};
    for (int i = 0; i < 5; i++) {
        HuffTable t; size_t n = strlen(texts[i]), nb; unsigned char out[128];
        int ns = huffman_build(&t, (const unsigned char *)texts[i], n);
        if (n == 0) { CHECK(ns == 0); huffman_free(&t); continue; }
        char *bits = huffman_encode(&t, (const unsigned char *)texts[i], n, &nb);
        size_t dn = huffman_decode(&t, bits, nb, out);
        CHECK(dn == n && memcmp(out, texts[i], n) == 0);
        if (i == 0) CHECK(nb == 23);                                      /* optimal for "abracadabra" */
        xfree(bits); huffman_free(&t);
    }
}

static Graph clrs_graph(void) {
    Graph g; graph_init(&g, 5);
    graph_add_edge(&g, 0, 1, 10); graph_add_edge(&g, 0, 3, 5); graph_add_edge(&g, 1, 2, 1); graph_add_edge(&g, 1, 3, 2);
    graph_add_edge(&g, 2, 4, 4); graph_add_edge(&g, 3, 1, 3); graph_add_edge(&g, 3, 2, 9); graph_add_edge(&g, 3, 4, 2);
    graph_add_edge(&g, 4, 0, 7); graph_add_edge(&g, 4, 2, 6);
    return g;
}
static void test_graphs(void) {
    SECTION("shortest paths");
    Graph g = clrs_graph();
    double d[5], b[5], fw[25]; int prev[5], path[5];
    CHECK(dijkstra(&g, 0, d, prev));
    CHECK(d[0] == 0 && d[1] == 8 && d[2] == 9 && d[3] == 5 && d[4] == 7);          /* CLRS Figure 24.6 */
    CHECK(path_extract(prev, 0, 2, path) == 4 && path[0] == 0 && path[3] == 2);   /* 0-3-1-2 */
    CHECK(bellman_ford(&g, 0, b, NULL));
    for (int i = 0; i < 5; i++) CHECK(d[i] == b[i]);
    floyd_warshall(&g, fw);
    for (int i = 0; i < 5; i++) CHECK(fw[0 * 5 + i] == d[i]);
    CHECK(fw[4 * 5 + 1] == 15);
    graph_free(&g);
    Graph dis; graph_init(&dis, 3); graph_add_edge(&dis, 0, 1, 1);                  /* disconnected */
    double dd[3]; dijkstra(&dis, 0, dd, NULL);
    CHECK(dd[1] == 1 && dd[2] >= INF_D / 2);
    CHECK(path_extract((int[]){-1, 0, -1}, 0, 2, path) == 0);
    graph_free(&dis);
    Graph neg; graph_init(&neg, 3);
    graph_add_edge(&neg, 0, 1, 4); graph_add_edge(&neg, 0, 2, 5); graph_add_edge(&neg, 1, 2, -3);
    double nd[3];
    CHECK(!dijkstra(&neg, 0, nd, NULL));                                             /* rejects negative edge */
    CHECK(bellman_ford(&neg, 0, nd, NULL) && nd[2] == 1);
    graph_add_edge(&neg, 2, 0, 1);                                                   /* cycle 0-1-2-0 = 4-3+1 = 2 > 0 */
    CHECK(bellman_ford(&neg, 0, nd, NULL));
    graph_add_edge(&neg, 2, 1, -2);                                                  /* cycle 1-2-1 = -5 */
    CHECK(!bellman_ford(&neg, 0, nd, NULL));
    graph_free(&neg);
    Graph one; graph_init(&one, 1); double d1[1]; CHECK(dijkstra(&one, 0, d1, NULL) && d1[0] == 0); graph_free(&one);

    SECTION("minimum spanning trees");
    Graph u; graph_init(&u, 4);
    graph_add_undirected(&u, 0, 1, 1); graph_add_undirected(&u, 1, 2, 2); graph_add_undirected(&u, 2, 3, 3);
    graph_add_undirected(&u, 0, 3, 4); graph_add_undirected(&u, 0, 2, 5);
    int c1, c2;
    CHECK(prim_mst(&u, &c1) == 6 && c1 && kruskal_mst(&u, &c2) == 6 && c2);
    graph_free(&u);
    Graph du; graph_init(&du, 4); graph_add_undirected(&du, 0, 1, 1); graph_add_undirected(&du, 2, 3, 1);
    prim_mst(&du, &c1); kruskal_mst(&du, &c2);
    CHECK(!c1 && !c2);                                                               /* disconnected forest */
    graph_free(&du);
    for (int r = 0; r < 10; r++) {                                                    /* random graphs: Prim == Kruskal */
        Graph g2; gen_undirected(&g2, 60, 300, (uint64_t)r, 0);
        CHECK(NEAR(prim_mst(&g2, &c1), kruskal_mst(&g2, &c2)) && c1 && c2);
        graph_free(&g2);
    }
    for (int r = 0; r < 10; r++) {                                                    /* Floyd-Warshall == repeated Dijkstra */
        Graph g3; gen_graph(&g3, 25, 120, (uint64_t)r, 0);
        double m[625], row[25]; floyd_warshall(&g3, m); int ok = 1;
        for (int s = 0; s < 25; s++) { dijkstra(&g3, s, row, NULL); for (int v = 0; v < 25; v++) if (!NEAR(row[v], m[s * 25 + v])) ok = 0; }
        CHECK(ok); graph_free(&g3);
    }
}

/* ---------------------------------------------------------------- point 6 */
static void test_dp(void) {
    SECTION("knapsack");
    int w[] = {1, 3, 4, 5}; long v[] = {1, 4, 5, 7}; int ch[4];
    CHECK(knapsack_dp(w, v, 4, 7, ch) == 9 && ch[1] && ch[2] && !ch[0] && !ch[3]);
    CHECK(knapsack_dp(w, v, 0, 7, NULL) == 0 && knapsack_dp(w, v, 4, 0, NULL) == 0);
    CHECK(knapsack_greedy(w, v, 4, 7, NULL) <= 9);
    for (int r = 0; r < 20; r++) {
        int ww[12]; long vv[12]; gen_knapsack(ww, vv, 12, (uint64_t)r, r & 1);
        long best = 0; int cap = 70;
        for (int m = 0; m < 4096; m++) { long tw = 0, tv = 0; for (int i = 0; i < 12; i++) if (m >> i & 1) { tw += ww[i]; tv += vv[i]; } if (tw <= cap && tv > best) best = tv; }
        CHECK(knapsack_dp(ww, vv, 12, cap, NULL) == best);
        for (int m = 0; m < 3; m++) CHECK(knapsack_bnb(ww, vv, 12, cap, (BnbMode)m, NULL, NULL) == best);
    }
    SECTION("matrix chain, LCS, optimal BST, TSP");
    long dims[] = {30, 35, 15, 5, 10, 20, 25}; char paren[200];
    CHECK(matrix_chain(dims, 6, paren, sizeof paren) == 15125);                     /* CLRS */
    CHECK(strcmp(paren, "((A1 (A2 A3)) ((A4 A5) A6))") == 0);
    long d1[] = {10, 20}; CHECK(matrix_chain(d1, 1, NULL, 0) == 0 && matrix_chain(d1, 0, NULL, 0) == 0);
    char out[16];
    CHECK(lcs("ABCBDAB", "BDCABA", out) == 4 && strlen(out) == 4);
    CHECK(lcs("", "ABC", out) == 0 && lcs("AAA", "BBB", out) == 0 && lcs("XYZ", "XYZ", out) == 3 && strcmp(out, "XYZ") == 0);
    double p[] = {0.5, 0.3, 0.2};
    CHECK(NEAR(optimal_bst(p, 3), 1.7) && NEAR(optimal_bst(p, 1), 0.5) && optimal_bst(p, 0) == 0);
    double tsp4[] = {0, 10, 15, 20, 10, 0, 35, 25, 15, 35, 0, 30, 20, 25, 30, 0};
    int tour[4];
    CHECK(NEAR(tsp_dp(tsp4, 4, tour), 80) && tour[0] == 0);
    for (int m = 0; m < 3; m++) CHECK(NEAR(tsp_bnb(tsp4, 4, (BnbMode)m, tour, NULL), 80));
    CHECK(tsp_dp(tsp4, 17, NULL) == -1 && tsp_dp(tsp4, 0, NULL) == -1);
    double t1[1] = {0}; CHECK(tsp_dp(t1, 1, tour) == 0);
}

/* ---------------------------------------------------------------- point 7 */
static void test_backtracking(void) {
    SECTION("backtracking and branch and bound");
    static const long K[] = {0, 1, 0, 0, 2, 10, 4, 40, 92, 352, 724};
    for (int n = 1; n <= 10; n++) CHECK(nqueens_count(n) == K[n]);
    CHECK(nqueens_count(0) == 0 && nqueens_count(-3) == 0);
    int col[8]; CHECK(nqueens_first(8, col) == 1 && nqueens_first(3, col) == 0);
    long a[] = {3, 34, 4, 12, 5, 2}; int ch[6];
    CHECK(subset_sum_bt(a, 6, 9, ch) == 1);
    long sum = 0; for (int i = 0; i < 6; i++) if (ch[i]) sum += a[i];
    CHECK(sum == 9);
    CHECK(subset_sum_bt(a, 6, 30, ch) == 0 && subset_sum_bt(a, 6, 0, ch) == 1 && subset_sum_bt(a, 6, -1, ch) == 0);
    long neg[] = {1, -2}; CHECK(subset_sum_bt(neg, 2, 1, ch) == 0);                  /* invalid input rejected */
    int w[] = {1}; long v[] = {1};
    CHECK(knapsack_bnb(w, v, 65, 5, BNB_FIFO, NULL, NULL) == -1);                    /* too many items for mask */
    CHECK(strcmp(bnb_name(BNB_FIFO), "FIFO") == 0 && strcmp(bnb_name(BNB_LIFO), "LIFO") == 0);
}

/* ---------------------------------------------------------------- point 8 */
static void test_flow(void) {
    SECTION("max flow and matching");
    FlowNet f; flow_init(&f, 6);
    flow_add_edge(&f, 0, 1, 16); flow_add_edge(&f, 0, 2, 13); flow_add_edge(&f, 1, 3, 12); flow_add_edge(&f, 2, 1, 4);
    flow_add_edge(&f, 2, 4, 14); flow_add_edge(&f, 3, 2, 9); flow_add_edge(&f, 3, 5, 20); flow_add_edge(&f, 4, 3, 7); flow_add_edge(&f, 4, 5, 4);
    CHECK(ford_fulkerson(&f, 0, 5) == 23 && flow_mincut(&f, 0) == 23);                /* CLRS Figure 26.1 */
    flow_reset(&f);
    CHECK(edmonds_karp(&f, 0, 5) == 23 && flow_mincut(&f, 0) == 23);
    CHECK(ford_fulkerson(&f, 2, 2) == 0 && ford_fulkerson(&f, -1, 5) == 0);
    flow_free(&f);
    FlowNet z; flow_init(&z, 3); flow_add_edge(&z, 0, 1, 0); flow_add_edge(&z, 1, 2, 5); flow_add_edge(&z, 0, 2, -4);   /* zero and negative capacity */
    CHECK(ford_fulkerson(&z, 0, 2) == 0);
    flow_free(&z);
    FlowNet dc; flow_init(&dc, 4); flow_add_edge(&dc, 0, 1, 3);                                                        /* sink unreachable */
    CHECK(edmonds_karp(&dc, 0, 3) == 0);
    flow_free(&dc);
    int eu[] = {0, 0, 1, 2, 2}, ev[] = {0, 1, 0, 1, 2}, ml[3];
    CHECK(bipartite_matching(3, 3, eu, ev, 5, ml) == 3 && matching_via_flow(3, 3, eu, ev, 5) == 3);
    int eu2[] = {0, 1, 2}, ev2[] = {0, 0, 0};                                         /* all want the same right vertex */
    CHECK(bipartite_matching(3, 3, eu2, ev2, 3, ml) == 1);
    CHECK(bipartite_matching(3, 3, eu, ev, 0, ml) == 0);
    for (int r = 0; r < 15; r++) {
        int a[60], b[60], m = gen_bipartite(15, 12, 40, (uint64_t)r, a, b);
        CHECK(bipartite_matching(15, 12, a, b, m, (int[15]){0}) == matching_via_flow(15, 12, a, b, m));
    }
    for (int r = 0; r < 10; r++) {
        FlowNet x, y; gen_flow_net(&x, 30, 120, 40, (uint64_t)r); gen_flow_net(&y, 30, 120, 40, (uint64_t)r);
        long a = ford_fulkerson(&x, 0, 29), b = edmonds_karp(&y, 0, 29);
        CHECK(a == b && a == flow_mincut(&x, 0));
        flow_free(&x); flow_free(&y);
    }
}

/* ---------------------------------------------------------------- point 9 */
static void test_number_strings(void) {
    SECTION("number theory");
    CHECK(gcd_l(12, 18) == 6 && gcd_l(0, 5) == 5 && gcd_l(-12, 18) == 6);
    long x, y; long g = ext_gcd(240, 46, &x, &y);
    CHECK(g == 2 && 240 * x + 46 * y == 2);
    long rem[] = {2, 3, 2}, mod[] = {3, 5, 7}, r, M;
    CHECK(crt(rem, mod, 3, &r, &M) && r == 23 && M == 105);
    long rem2[] = {1, 3}, mod2[] = {4, 6};
    CHECK(crt(rem2, mod2, 2, &r, &M) && r == 9 && M == 12);                           /* non-coprime moduli */
    long rem3[] = {1, 2}, mod3[] = {4, 6}; CHECK(!crt(rem3, mod3, 2, &r, &M));        /* inconsistent */
    long bad[] = {0}; CHECK(!crt(rem, bad, 1, &r, &M));
    CHECK(crt(rem, mod, 0, &r, &M) && r == 0 && M == 1);
    SECTION("string matching");
    typedef long (*Fn)(const char *, size_t, const char *, size_t, long *, long);
    Fn fn[4] = {naive_search, rabin_karp, automaton_search, kmp_search};
    for (int i = 0; i < 4; i++) {
        long pos[8];
        CHECK(fn[i]("abababa", 7, "aba", 3, pos, 8) == 3 && pos[0] == 0 && pos[1] == 2 && pos[2] == 4);   /* overlaps */
        CHECK(fn[i]("aaaaaa", 6, "aaaa", 4, NULL, 0) == 3);
        CHECK(fn[i]("abc", 3, "", 0, NULL, 0) == 0);                                      /* empty pattern */
        CHECK(fn[i]("ab", 2, "abc", 3, NULL, 0) == 0);                                    /* pattern longer than text */
        CHECK(fn[i]("", 0, "a", 1, NULL, 0) == 0);
        CHECK(fn[i]("xyz", 3, "xyz", 3, NULL, 0) == 1 && fn[i]("xyz", 3, "q", 1, NULL, 0) == 0);
    }
    for (int rr = 0; rr < 20; rr++) {                                                     /* all four agree on random text */
        char t[300]; rng_seed((uint64_t)rr);
        for (int i = 0; i < 299; i++) t[i] = "ab"[rng_next() % 2];
        t[299] = 0; char p[6]; memcpy(p, t + 10, 5); p[5] = 0;
        long c0 = naive_search(t, 299, p, 5, NULL, 0);
        CHECK(c0 >= 1 && rabin_karp(t, 299, p, 5, NULL, 0) == c0 && automaton_search(t, 299, p, 5, NULL, 0) == c0 && kmp_search(t, 299, p, 5, NULL, 0) == c0);
    }
}

/* ---------------------------------------------------------------- loader & detection */
static int load_text(const char *text, EventList *l, LoadReport *rep) {
    FILE *f = tmp_file();
    fputs(text, f); rewind(f);
    int rc = load_events(f, l, rep);
    fclose(f);
    return rc;
}
static void test_loader(void) {
    SECTION("CSV loader: valid and invalid input");
    EventList l; LoadReport rep;
    const char *H = "ts,ip,host,user,type,status,message\n";
    char buf[1024];
    snprintf(buf, sizeof buf, "%s100,10.0.0.1,3,alice,LOGIN,FAIL,login failed\n101,10.0.0.2,4,bob,WEB,SUCCESS,GET /a,b\n", H);
    CHECK(load_text(buf, &l, &rep) == ERR_OK && rep.valid == 2 && rep.invalid == 0);
    CHECK(l.n == 2 && l.ev[0].ts == 100 && l.ev[0].status == ST_FAIL && l.ev[1].type == EV_WEB && strcmp(l.ev[1].msg, "GET /a,b") == 0);
    char ip[16]; ip_format(l.ev[0].ip, ip); CHECK(strcmp(ip, "10.0.0.1") == 0);
    el_free(&l);
    snprintf(buf, sizeof buf, "\xEF\xBB\xBF%s", H);                       /* Excel UTF-8 BOM and CRLF line endings */
    strcat(buf, "100,10.0.0.1,3,alice,LOGIN,FAIL,login failed\r\n101,10.0.0.2,4,bob,WEB,SUCCESS,GET /a\r\n");
    CHECK(load_text(buf, &l, &rep) == ERR_OK && rep.valid == 2 && rep.invalid == 0 && l.n == 2 && strcmp(l.ev[1].msg, "GET /a") == 0);
    el_free(&l);
    CHECK(load_text("", &l, &rep) == ERR_EMPTY);
    CHECK(load_text("wrong,header\n1,2\n", &l, &rep) == ERR_FORMAT);
    CHECK(load_text(H, &l, &rep) == ERR_EMPTY);
    snprintf(buf, sizeof buf, "%s%s", H,
             "abc,1.1.1.1,1,u,LOGIN,FAIL,m\n"            /* bad ts */
             "1,1.1.1,1,u,LOGIN,FAIL,m\n"                 /* bad ip */
             "2,256.1.1.1,1,u,LOGIN,FAIL,m\n"             /* ip octet out of range */
             "3,1.1.1.1,99999,u,LOGIN,FAIL,m\n"           /* bad host */
             "4,1.1.1.1,1,,LOGIN,FAIL,m\n"                /* empty user */
             "5,1.1.1.1,1,bad user!,LOGIN,FAIL,m\n"       /* bad user chars */
             "6,1.1.1.1,1,u,NOPE,FAIL,m\n"                /* bad type */
             "7,1.1.1.1,1,u,LOGIN,MAYBE,m\n"              /* bad status */
             "8,1.1.1.1,1,u\n"                            /* missing fields */
             "-9,1.1.1.1,1,u,LOGIN,FAIL,m\n"              /* negative ts */
             "10,1.1.1.1,1,u,LOGIN,FAIL,this message is much too long to fit in the event record buffer\n"
             "\n"                                         /* blank line is skipped */
             "11,1.1.1.1,1,u,LOGIN,FAIL,ok\n");
    CHECK(load_text(buf, &l, &rep) == ERR_OK && rep.valid == 1 && rep.invalid == 11 && l.n == 1 && rep.nerr == 5);
    el_free(&l);
    uint32_t v; CHECK(ip_parse("0.0.0.0", &v) && v == 0 && ip_parse("255.255.255.255", &v) && v == 0xFFFFFFFFu);
    CHECK(!ip_parse("", &v) && !ip_parse("1.2.3.4.5", &v) && !ip_parse("a.b.c.d", &v) && !ip_parse("1.2.3.", &v) && !ip_parse("1234.1.1.1", &v));
    CHECK(load_events(NULL, &l, &rep) == ERR_IO);
    EventList g; gen_events(&g, 200, 1, GEN_NORMAL);                                      /* save then load round trip */
    FILE *f = tmp_file(); save_events_csv(&g, f); rewind(f);
    EventList back; CHECK(load_events(f, &back, &rep) == ERR_OK && back.n == g.n);
    int same = 1; for (size_t i = 0; i < g.n; i++) if (g.ev[i].ts != back.ev[i].ts || g.ev[i].ip != back.ev[i].ip || strcmp(g.ev[i].msg, back.ev[i].msg)) same = 0;
    CHECK(same);
    fclose(f); el_free(&g); el_free(&back);
}

static void ev_push(EventList *l, long ts, const char *ip, int type, int status, const char *msg) {
    Event e; memset(&e, 0, sizeof e);
    e.id = (long)l->n + 1; e.ts = ts; ip_parse(ip, &e.ip); e.type = (uint8_t)type; e.status = (uint8_t)status;
    snprintf(e.user, sizeof e.user, "user"); snprintf(e.msg, sizeof e.msg, "%s", msg);
    el_push(l, &e);
}
static int run_det(const EventList *l, AlertList *al) {
    SigList s = sig_default(); DetectConfig c; detect_default(&c);
    al_init(al);
    int n = detect_run(l, &s, &c, al);
    sig_free(&s);
    return n;
}
static void test_detection(void) {
    SECTION("detection rules");
    EventList l; AlertList al;
    el_init(&l);                                                       /* A: 6 fast failures -> one brute-force alert */
    for (int i = 0; i < 6; i++) ev_push(&l, 100 + i * 5, "1.2.3.4", EV_LOGIN, ST_FAIL, "login failed");
    CHECK(run_det(&l, &al) == 1 && !strcmp(al.a[0].rule, "BRUTE_FORCE") && al.a[0].severity == SEV_HIGH && al.a[0].nev == 5);
    CHECK(al.a[0].ts_start == 100 && strstr(al.a[0].reason, "5 failed logins") != NULL);
    al_free(&al); el_free(&l);
    el_init(&l);                                                       /* B: only 4 failures -> nothing */
    for (int i = 0; i < 4; i++) ev_push(&l, 100 + i, "1.2.3.4", EV_LOGIN, ST_FAIL, "login failed");
    CHECK(run_det(&l, &al) == 0); al_free(&al); el_free(&l);
    el_init(&l);                                                       /* C: slow attacker, 25 s apart -> missed by rule */
    for (int i = 0; i < 5; i++) ev_push(&l, 100 + i * 25, "5.5.5.5", EV_LOGIN, ST_FAIL, "login failed");
    CHECK(run_det(&l, &al) == 0); al_free(&al); el_free(&l);
    el_init(&l);                                                       /* D: forgetful user, 3 failures then success */
    for (int i = 0; i < 3; i++) ev_push(&l, 100 + i * 10, "10.0.0.9", EV_LOGIN, ST_FAIL, "login failed");
    ev_push(&l, 140, "10.0.0.9", EV_LOGIN, ST_SUCCESS, "login ok");
    CHECK(run_det(&l, &al) == 0); al_free(&al); el_free(&l);
    el_init(&l);                                                       /* E: 5 failures + success -> two alerts, critical first */
    for (int i = 0; i < 5; i++) ev_push(&l, 100 + i * 4, "9.9.9.9", EV_LOGIN, ST_FAIL, "login failed");
    ev_push(&l, 130, "9.9.9.9", EV_LOGIN, ST_SUCCESS, "login ok");
    CHECK(run_det(&l, &al) == 2 && al.a[0].severity == SEV_CRITICAL && !strcmp(al.a[0].rule, "SUCCESS_AFTER_FAILS") && al.a[0].id == 1 && al.a[1].id == 2);
    al_free(&al); el_free(&l);
    el_init(&l);                                                       /* F: signature in a web request */
    ev_push(&l, 100, "7.7.7.7", EV_WEB, ST_SUCCESS, "GET /item?id=1' OR 1=1--");
    ev_push(&l, 101, "7.7.7.8", EV_WEB, ST_SUCCESS, "GET /index.html");
    CHECK(run_det(&l, &al) == 1 && !strcmp(al.a[0].rule, "SIGNATURE") && al.a[0].ip != 0); al_free(&al); el_free(&l);
    el_init(&l);                                                       /* G: failures spread over two IPs -> nothing */
    for (int i = 0; i < 3; i++) { ev_push(&l, 100 + i, "1.1.1.1", EV_LOGIN, ST_FAIL, "login failed"); ev_push(&l, 100 + i, "2.2.2.2", EV_LOGIN, ST_FAIL, "login failed"); }
    CHECK(run_det(&l, &al) == 0); al_free(&al); el_free(&l);
    el_init(&l);                                                       /* H: failure of a non-login event type is ignored */
    for (int i = 0; i < 8; i++) ev_push(&l, 100 + i, "3.3.3.3", EV_WEB, ST_FAIL, "GET /missing");
    CHECK(run_det(&l, &al) == 0); al_free(&al); el_free(&l);
    el_init(&l); CHECK(run_det(&l, &al) == 0); al_free(&al); el_free(&l);   /* I: empty input */

    SECTION("exports");
    EventList g; gen_events(&g, 3000, 4, GEN_NORMAL);
    CHECK(run_det(&g, &al) > 0);
    CHECK(alerts_export_csv(&al, "build/test_alerts.csv") == 0 && alerts_export_json(&al, "build/test_alerts.json") == 0);
    FILE *f = fopen("build/test_alerts.json", "r"); char c = 0; CHECK(f && fread(&c, 1, 1, f) == 1 && c == '[');
    if (f) fclose(f);
    CHECK(alerts_export_csv(&al, "/nonexistent_dir/x.csv") != 0);
    ResultSet rs; memset(&rs, 0, sizeof rs); AlgoStats st = {1.5, 100, 2.5, 1};
    rs_add(&rs, "t", "task", "strat", &st, "note \"quoted\"");
    CHECK(rs_export_csv(&rs, "build/test_results.csv") == 0 && rs_export_json(&rs, "build/test_results.json") == 0 && rs_all_ok(&rs));
    rs_free(&rs); al_free(&al); el_free(&g);
}

/* ---------------------------------------------------------------- regression (golden files) */
static void alerts_text(const AlertList *al, char *buf, size_t cap) {
    size_t l = 0; buf[0] = 0;
    for (int i = 0; i < al->n && l + 200 < cap; i++) {
        const Alert *a = &al->a[i]; char ip[16] = "-"; if (a->ip) ip_format(a->ip, ip);
        l += (size_t)snprintf(buf + l, cap - l, "%s,%s,%s,%d,%ld,%ld\n", a->rule, sev_name(a->severity), ip, a->nev, a->ts_start, a->ts_end);
    }
}
static void golden(const char *path, const char *text) {
    if (getenv("UPDATE_GOLDEN")) { FILE *f = fopen(path, "w"); if (f) { fputs(text, f); fclose(f); } return; }
    FILE *f = fopen(path, "r");
    char exp[65536]; size_t n = 0;
    if (f) { n = fread(exp, 1, sizeof exp - 1, f); fclose(f); }
    exp[n] = 0;
    CHECK(f != NULL);
    CHECK(strcmp(exp, text) == 0);
}
static void test_regression(void) {
    SECTION("regression: golden alert lists");
    static char txt[65536];
    EventList g; AlertList al;
    gen_events(&g, 2000, 7, GEN_NORMAL);
    run_det(&g, &al); alerts_text(&al, txt, sizeof txt);
    golden("tests/regression/expected_generated_2000_seed7.txt", txt);
    al_free(&al); el_free(&g);
    FILE *f = fopen("data/sample_events_small.csv", "r");                    /* shipped sample file through the loader */
    CHECK(f != NULL);
    if (f) {
        EventList l; LoadReport rep;
        CHECK(load_events(f, &l, &rep) == ERR_OK && rep.invalid == 0);
        fclose(f);
        merge_sort(l.ev, l.n, sizeof(Event), cmp_ev_ts);
        run_det(&l, &al); alerts_text(&al, txt, sizeof txt);
        golden("tests/regression/expected_sample_small.txt", txt);
        al_free(&al); el_free(&l);
    }
}

/* ---------------------------------------------------------------- registry sweep (oracles, leaks) */
static void test_registry(void) {
    SECTION("every algorithm: small + adversarial instance, verified, no leaks");
    int n; const AlgoEntry *t = algo_table(&n);
    CHECK(n >= 43);
    for (int i = 0; i < n; i++) {
        for (int adv = 0; adv < 2; adv++) {
            AlgoStats st; memset(&st, 0, sizeof st); char note[96] = "";
            size_t base = mem_current();
            t[i].run(t[i].sz[0], adv, 4242 + (uint64_t)i, &st, note);
            if (!st.ok || mem_current() != base) printf("  problem in %s adv=%d ok=%d leak=%zu\n", t[i].name, adv, st.ok, mem_current() - base);
            CHECK(st.ok);
            CHECK(mem_current() == base);
        }
        AlgoStats st2; memset(&st2, 0, sizeof st2); char nt[96];                     /* edge sizes must not crash */
        t[i].run(1, 0, 1, &st2, nt); t[i].run(0, 0, 1, &st2, nt);
    }
    CHECK(algo_find("kmp_search") != NULL && algo_find("no_such_algo") == NULL);
}

/* ---------------------------------------------------------------- integration */
static void test_integration(void) {
    SECTION("integration: scenarios and benchmark runner end to end");
    size_t base = mem_current();
    ResultSet rs; memset(&rs, 0, sizeof rs);
    int r1 = scenario_run(1, 3000, &rs), r2 = scenario_run(2, 3000, &rs), r3 = scenario_run(3, 30000, &rs);
    int rb = bench_run("sorting", "small", &rs), rf = bench_run("no_such_family", "small", &rs);
    CHECK(r1 == 0 && r2 == 0 && r3 == 0 && rb == 0);
    CHECK(rf == 2);                                                              /* unknown family rejected */
    CHECK(rs.n > 60 && rs_all_ok(&rs));
    rs_free(&rs);
    CHECK(mem_current() == base);                                                /* no leaks in scenarios */
}

int main(void) {
    test_memory();
    test_sort_search();
    test_divide();
    test_greedy();
    test_graphs();
    test_dp();
    test_backtracking();
    test_flow();
    test_number_strings();
    test_loader();
    test_detection();
    test_regression();
    test_registry();
    test_integration();
    printf("\n%d checks passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
