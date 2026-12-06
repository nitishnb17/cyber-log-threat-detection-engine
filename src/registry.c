/* registry.c - one uniform runner per algorithm.
   Each runner builds a deterministic instance (size n, adv=1 for adversarial), runs the algorithm inside a
   measurement probe, then verifies the result with an independent oracle outside the measured region. */
#include "registry.h"
#include "algos.h"
#include "gen.h"
#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#define NOTE(...) snprintf(note, 96, __VA_ARGS__)
static int dbl_eq(double a, double b) { return fabs(a - b) <= 1e-6 * (1.0 + fabs(a) + fabs(b)); }
static size_t U(long n) { return (size_t)(n > 0 ? n : 1); }

/* ====================== sorting (point 3) ====================== */
static int run_sort(int which, long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 0) n = 0;
    long *a = gen_longs(n, seed, adv ? (which == 0 ? 2 : which == 1 ? 3 : 1) : 0);
    long *b = (long *)xmalloc(U(n) * sizeof(long));
    memcpy(b, a, (size_t)n * sizeof(long));
    qsort(b, (size_t)n, sizeof(long), cmp_long);
    if (which == 0) TIMED(st, merge_sort(a, (size_t)n, sizeof(long), cmp_long));
    else if (which == 1) TIMED(st, quick_sort(a, (size_t)n, sizeof(long), cmp_long));
    else TIMED(st, quick_sort_first_pivot(a, (size_t)n, sizeof(long), cmp_long));
    st->ok = memcmp(a, b, (size_t)n * sizeof(long)) == 0;
    st->quality = (double)n;
    NOTE("%s", !adv ? "random input" : which == 0 ? "reverse-sorted input" : which == 1 ? "all-equal keys" : "already sorted input");
    xfree(a); xfree(b);
    return 0;
}
static int r_merge(long n, int adv, uint64_t s, AlgoStats *st, char *note) { return run_sort(0, n, adv, s, st, note); }
static int r_quick(long n, int adv, uint64_t s, AlgoStats *st, char *note) { return run_sort(1, n, adv, s, st, note); }
static int r_quick_first(long n, int adv, uint64_t s, AlgoStats *st, char *note) { return run_sort(2, n, adv, s, st, note); }

/* ====================== searching ====================== */
static int run_bsearch(int rec, long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 1) n = 1;
    const long Q = 100000;
    long *a = gen_longs(n, seed, 1);                          /* a[i] = 2*i */
    long *keys = (long *)xmalloc((size_t)Q * sizeof(long)), *res = (long *)xmalloc((size_t)Q * sizeof(long));
    rng_seed(seed + 11);
    for (long q = 0; q < Q; q++) keys[q] = adv ? ((q & 1) ? 2 * n + 1 : -1) : rng_range(0, 2 * n);
    Probe p; probe_start(&p);
    if (rec) for (long q = 0; q < Q; q++) res[q] = binary_search_rec(a, (size_t)n, keys[q]);
    else for (long q = 0; q < Q; q++) res[q] = binary_search_iter(a, (size_t)n, keys[q]);
    probe_stop(&p, st);
    long found = 0; int ok = 1;
    for (long q = 0; q < Q; q++) {
        long k = keys[q], want = (k >= 0 && k < 2 * n && k % 2 == 0) ? k / 2 : -1;
        if (res[q] != want) ok = 0;
        if (res[q] >= 0) found++;
    }
    st->ok = ok; st->quality = (double)found;
    NOTE("%ld queries, %s", Q, adv ? "all absent (worst depth)" : "mixed hit/miss");
    xfree(a); xfree(keys); xfree(res);
    return 0;
}
static int r_bs_iter(long n, int adv, uint64_t s, AlgoStats *st, char *note) { return run_bsearch(0, n, adv, s, st, note); }
static int r_bs_rec(long n, int adv, uint64_t s, AlgoStats *st, char *note) { return run_bsearch(1, n, adv, s, st, note); }

static int r_index(long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    EventList ev; gen_events(&ev, n, seed, adv ? GEN_EQUALTS : GEN_NORMAL);
    size_t N = ev.n;
    long *keys = (long *)xmalloc(N * sizeof(long));
    for (size_t i = 0; i < N; i++) keys[i] = ev.ev[i].ts;
    long tmin = keys[0], tmax = keys[N - 1];
    enum { Q = 1000 };
    long lo[Q], hi[Q]; size_t cnt[Q];
    rng_seed(seed + 12);
    for (int q = 0; q < Q; q++) { lo[q] = rng_range(tmin, tmax); hi[q] = lo[q] + rng_range(0, 300); }
    Index ix; Probe p; probe_start(&p);
    index_build(&ix, keys, N);
    for (int q = 0; q < Q; q++) cnt[q] = index_range(&ix, lo[q], hi[q], NULL);
    probe_stop(&p, st);
    int ok = 1; double total = 0;
    for (int q = 0; q < Q; q++) total += (double)cnt[q];
    for (int q = 0; q < 20 && ok; q++) {                                   /* oracle: linear scan */
        size_t c = 0;
        for (size_t i = 0; i < N; i++) if (keys[i] >= lo[q] && keys[i] <= hi[q]) c++;
        if (c != cnt[q]) ok = 0;
    }
    st->ok = ok; st->quality = total;
    NOTE("%zu events, %d range queries on timestamp index", N, (int)Q);
    index_free(&ix); xfree(keys); el_free(&ev);
    return 0;
}

/* ====================== divide and conquer (point 4) ====================== */
static int run_maxsub(int dc, long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 0) n = 0;
    int64_t *a = (int64_t *)xmalloc(U(n) * sizeof(int64_t));
    rng_seed(seed + 13);
    for (long i = 0; i < n; i++) a[i] = adv ? -rng_range(1, 50) : rng_range(-50, 50);
    size_t lo = 0, hi = 0, l2, h2; int64_t r;
    if (dc) TIMED(st, r = max_subarray_dc(a, (size_t)n, &lo, &hi));
    else TIMED(st, r = max_subarray_kadane(a, (size_t)n, &lo, &hi));
    int64_t other = dc ? max_subarray_kadane(a, (size_t)n, &l2, &h2) : max_subarray_dc(a, (size_t)n, &l2, &h2);
    int ok = (r == other);
    if (n > 0) { int64_t s = 0; for (size_t i = lo; i <= hi; i++) s += a[i]; if (s != r) ok = 0; }
    if (n > 0 && n <= 2000) {
        int64_t best = a[0];
        for (long i = 0; i < n; i++) { int64_t s = 0; for (long j = i; j < n; j++) { s += a[j]; if (s > best) best = s; } }
        if (best != r) ok = 0;
    }
    st->ok = ok; st->quality = (double)r;
    NOTE("best sum %ld over [%zu,%zu]%s", (long)r, lo, hi, adv ? " (all negative input)" : "");
    xfree(a);
    return 0;
}
static int r_maxsub_dc(long n, int adv, uint64_t s, AlgoStats *st, char *note) { return run_maxsub(1, n, adv, s, st, note); }
static int r_maxsub_kad(long n, int adv, uint64_t s, AlgoStats *st, char *note) { return run_maxsub(0, n, adv, s, st, note); }

static int r_pow(long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 1) n = 1;
    const uint64_t m = adv ? 9223372036854775783ULL : 1000000007ULL;       /* both prime */
    uint64_t *b = (uint64_t *)xmalloc(U(n) * 8), *e = (uint64_t *)xmalloc(U(n) * 8), *r = (uint64_t *)xmalloc(U(n) * 8);
    rng_seed(seed + 17);
    for (long i = 0; i < n; i++) { b[i] = 1 + rng_next() % (m - 1); e[i] = rng_next(); }
    Probe p; probe_start(&p);
    for (long i = 0; i < n; i++) r[i] = pow_mod(b[i], e[i], m);
    probe_stop(&p, st);
    int ok = 1;
    for (long i = 0; i < n && ok; i++) {                                   /* Fermat: b^(m-1)=1, exponent reduces mod m-1 */
        if (pow_mod(b[i], m - 1, m) != 1) ok = 0;
        if (r[i] != pow_mod(b[i], e[i] % (m - 1), m)) ok = 0;
    }
    st->ok = ok; st->quality = (double)n;
    NOTE("%ld modular exponentiations, modulus %s", n, adv ? "2^63-25" : "1e9+7");
    xfree(b); xfree(e); xfree(r);
    return 0;
}

static unsigned char *make_acq(int n, int adv, uint64_t seed, int *c) {
    unsigned char *k = (unsigned char *)xcalloc((size_t)n * (size_t)n, 1);
    rng_seed(seed + 19);
    *c = (int)(rng_next() % (uint64_t)n);
    for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) if (i != j && rng_next() % 100 < 30) k[i * n + j] = 1;
    for (int i = 0; i < n; i++) { k[*c * n + i] = 0; if (i != *c) k[i * n + *c] = 1; }
    if (adv && n > 1) k[((*c + 1) % n) * n + *c] = 0;                      /* one person does not know c: no celebrity */
    return k;
}
static int run_celeb(int fast, long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 1) n = 1;
    int c, N = (int)n;
    unsigned char *k = make_acq(N, adv, seed, &c);
    int r;
    if (fast) TIMED(st, r = celebrity(k, N));
    else TIMED(st, r = celebrity_bruteforce(k, N));
    int ref = fast ? celebrity_bruteforce(k, N) : celebrity(k, N);
    int want = (adv && N > 1) ? -1 : c;
    st->ok = (r == ref) && (r == want);
    st->quality = (double)r;
    NOTE("%d hosts, celebrity=%d", N, r);
    xfree(k);
    return 0;
}
static int r_celeb_fast(long n, int adv, uint64_t s, AlgoStats *st, char *note) { return run_celeb(1, n, adv, s, st, note); }
static int r_celeb_brute(long n, int adv, uint64_t s, AlgoStats *st, char *note) { return run_celeb(0, n, adv, s, st, note); }

static int run_matmul(int strassen, long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 1) n = 1;
    int N = (int)n; size_t sz = (size_t)N * N;
    double *A = (double *)xmalloc(sz * 8), *B = (double *)xmalloc(sz * 8), *C = (double *)xmalloc(sz * 8), *R = (double *)xmalloc(sz * 8);
    rng_seed(seed + 23);
    for (size_t i = 0; i < sz; i++) { A[i] = rng_unit(); B[i] = rng_unit(); }
    if (strassen) TIMED(st, matmul_strassen(A, B, C, N));
    else TIMED(st, matmul_classical(A, B, C, N));
    int ok = 1; double err = 0;
    if (strassen) {
        matmul_classical(A, B, R, N);
        for (size_t i = 0; i < sz; i++) err = fmax(err, fabs(C[i] - R[i]));
        ok = err < 1e-8 * N;
    } else {
        for (int t = 0; t < 10 && ok; t++) {                              /* spot-check entries by definition */
            int i = (int)(rng_next() % (uint64_t)N), j = (int)(rng_next() % (uint64_t)N);
            double s = 0; for (int k = 0; k < N; k++) s += A[i * N + k] * B[k * N + j];
            if (fabs(s - C[i * N + j]) > 1e-9 * N) ok = 0;
        }
    }
    st->ok = ok; st->quality = err;
    NOTE("%dx%d%s%s", N, N, adv ? " (not a power of two)" : "", strassen ? ", quality = max error vs classical" : "");
    xfree(A); xfree(B); xfree(C); xfree(R);
    return 0;
}
static int r_mm_classic(long n, int adv, uint64_t s, AlgoStats *st, char *note) { return run_matmul(0, n, adv, s, st, note); }
static int r_mm_strassen(long n, int adv, uint64_t s, AlgoStats *st, char *note) { return run_matmul(1, n, adv, s, st, note); }

/* ====================== greedy (point 5) ====================== */
typedef struct { long s, f; } SF;
static int cmp_sf_f(const void *a, const void *b) { const SF *x = (const SF *)a, *y = (const SF *)b; return (x->f > y->f) - (x->f < y->f); }
static int cmp_sf_s(const void *a, const void *b) { const SF *x = (const SF *)a, *y = (const SF *)b; return (x->s > y->s) - (x->s < y->s); }

static void make_tasks(long *s, long *f, int n, int adv, uint64_t seed) {
    gen_tasks(s, f, n, seed);
    if (adv) for (int i = 0; i < n; i++) { s[i] = 0; f[i] = 10; }          /* all intervals identical */
}
static int r_activity(long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 1) n = 1;
    int N = (int)n;
    long *s = (long *)xmalloc(U(N) * 8), *f = (long *)xmalloc(U(N) * 8);
    int *sel = (int *)xmalloc(U(N) * sizeof(int));
    make_tasks(s, f, N, adv, seed);
    int cnt; TIMED(st, cnt = activity_selection(s, f, N, sel));
    SF *v = (SF *)xmalloc(U(N) * sizeof(SF)), *pick = (SF *)xmalloc(U(N) * sizeof(SF));
    int *dp = (int *)xcalloc((size_t)N + 1, sizeof(int)), np = 0;
    for (int i = 0; i < N; i++) { v[i].s = s[i]; v[i].f = f[i]; if (sel[i]) pick[np++] = v[i]; }
    qsort(v, (size_t)N, sizeof(SF), cmp_sf_f);                             /* oracle: DP over intervals sorted by finish */
    for (int i = 1; i <= N; i++) {
        int lo = 0, hi = i - 1;
        while (lo < hi) { int m = (lo + hi) / 2; if (v[m].f <= v[i - 1].s) lo = m + 1; else hi = m; }
        dp[i] = dp[i - 1] > 1 + dp[lo] ? dp[i - 1] : 1 + dp[lo];
    }
    int ok = (cnt == dp[N]) && (np == cnt);
    qsort(pick, (size_t)np, sizeof(SF), cmp_sf_s);
    for (int i = 1; i < np; i++) if (pick[i].s < pick[i - 1].f) ok = 0;    /* chosen set must be compatible */
    st->ok = ok; st->quality = cnt;
    NOTE("%d of %d activities selected%s", cnt, N, adv ? " (identical intervals)" : "");
    xfree(s); xfree(f); xfree(sel); xfree(v); xfree(pick); xfree(dp);
    return 0;
}

typedef struct { long t; int d; } EvT;
static int cmp_evt(const void *a, const void *b) { const EvT *x = (const EvT *)a, *y = (const EvT *)b; return x->t != y->t ? (x->t > y->t) - (x->t < y->t) : x->d - y->d; }
typedef struct { int room; long s, f; } RSF;
static int cmp_rsf(const void *a, const void *b) { const RSF *x = (const RSF *)a, *y = (const RSF *)b; return x->room != y->room ? x->room - y->room : (x->s > y->s) - (x->s < y->s); }
static int r_partition(long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 1) n = 1;
    int N = (int)n;
    long *s = (long *)xmalloc(U(N) * 8), *f = (long *)xmalloc(U(N) * 8);
    int *room = (int *)xmalloc(U(N) * sizeof(int));
    make_tasks(s, f, N, adv, seed);
    int rooms; TIMED(st, rooms = interval_partition(s, f, N, room));
    EvT *e = (EvT *)xmalloc(U(2L * N) * sizeof(EvT));
    for (int i = 0; i < N; i++) { e[2 * i] = (EvT){s[i], 1}; e[2 * i + 1] = (EvT){f[i], -1}; }
    qsort(e, (size_t)(2 * N), sizeof(EvT), cmp_evt);
    int depth = 0, maxd = 0;
    for (int i = 0; i < 2 * N; i++) { depth += e[i].d; if (depth > maxd) maxd = depth; }
    RSF *r = (RSF *)xmalloc(U(N) * sizeof(RSF));
    int ok = (rooms == maxd);
    for (int i = 0; i < N; i++) { r[i] = (RSF){room[i], s[i], f[i]}; if (room[i] < 0 || room[i] >= rooms) ok = 0; }
    qsort(r, (size_t)N, sizeof(RSF), cmp_rsf);
    for (int i = 1; i < N; i++) if (r[i].room == r[i - 1].room && r[i].s < r[i - 1].f) ok = 0;
    st->ok = ok; st->quality = rooms;
    NOTE("%d tasks need %d parallel rooms (max overlap %d)", N, rooms, maxd);
    xfree(s); xfree(f); xfree(room); xfree(e); xfree(r);
    return 0;
}

static int r_huffman(long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 1) n = 1;
    unsigned char *t = (unsigned char *)xmalloc(U(n)), *dec = (unsigned char *)xmalloc(U(n));
    rng_seed(seed + 29);
    for (long i = 0; i < n; i++) {
        if (adv) t[i] = (unsigned char)(rng_next() & 255);                 /* uniform bytes: nothing to compress */
        else { unsigned a = (unsigned)(rng_next() % 16), b = (unsigned)(rng_next() % 16); t[i] = (unsigned char)('a' + (a < b ? a : b)); }
    }
    HuffTable ht; char *bits; size_t nbits = 0, dn;
    Probe p; probe_start(&p);
    huffman_build(&ht, t, (size_t)n);
    bits = huffman_encode(&ht, t, (size_t)n, &nbits);
    dn = huffman_decode(&ht, bits, nbits, dec);
    probe_stop(&p, st);
    st->ok = (dn == (size_t)n) && memcmp(dec, t, (size_t)n) == 0;
    st->quality = (double)nbits / (8.0 * (double)n);
    NOTE("compressed to %.1f%% of original, %d symbols", 100.0 * st->quality, ht.nsym);
    xfree(bits); huffman_free(&ht); xfree(t); xfree(dec);
    return 0;
}

/* ====================== graphs (points 5, 6) ====================== */
static int r_dijkstra(long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 2) n = 2;
    int N = (int)n, M = (adv ? 10 : 5) * N;
    Graph g; gen_graph(&g, N, M, seed, adv);
    double *dist = (double *)xmalloc(U(N) * 8); int *prev = (int *)xmalloc(U(N) * sizeof(int));
    int rc; TIMED(st, rc = dijkstra(&g, 0, dist, prev));
    int ok = rc;
    for (int e = 0; e < g.m && ok; e++) if (dist[g.from[e]] < INF_D / 2 && dist[g.to[e]] > dist[g.from[e]] + g.w[e] + 1e-9) ok = 0;
    for (int v = 0; v < N && ok; v++) if (dist[v] >= INF_D / 2) ok = 0;    /* graph is connected */
    if (ok && N <= 1500) {
        double *d2 = (double *)xmalloc(U(N) * 8);
        bellman_ford(&g, 0, d2, NULL);
        for (int v = 0; v < N; v++) if (!dbl_eq(dist[v], d2[v])) ok = 0;
        xfree(d2);
    }
    st->ok = ok; st->quality = dist[N - 1];
    NOTE("%d nodes, %d edges, cost to last node", N, g.m);
    xfree(dist); xfree(prev); graph_free(&g);
    return 0;
}
static int r_bellman(long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 2) n = 2;
    int N = (int)n, M = 5 * N;
    Graph neg, orig; double *pot = (double *)xmalloc(U(N) * 8);
    gen_graph_negative(&neg, &orig, pot, N, M, seed);
    if (adv) graph_add_edge(&neg, N - 1, 0, -1e9);                          /* plant a negative cycle */
    double *dist = (double *)xmalloc(U(N) * 8), *d2 = (double *)xmalloc(U(N) * 8);
    int rc; TIMED(st, rc = bellman_ford(&neg, 0, dist, NULL));
    int ok;
    if (adv) ok = (rc == 0);                                               /* must be detected */
    else {
        ok = rc;
        dijkstra(&orig, 0, d2, NULL);                                      /* oracle by reweighting */
        for (int v = 0; v < N && ok; v++) if (!dbl_eq(dist[v], d2[v] + pot[0] - pot[v])) ok = 0;
    }
    st->ok = ok; st->quality = adv ? 0 : dist[N - 1];
    NOTE("%s", adv ? "negative cycle planted and detected" : "negative edges, verified by Johnson reweighting");
    xfree(pot); xfree(dist); xfree(d2); graph_free(&neg); graph_free(&orig);
    return 0;
}
static int r_floyd(long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 2) n = 2;
    int N = (int)n, M = adv ? N * N / 4 : 5 * N;
    if (M < 2 * (N - 1)) M = 2 * (N - 1);
    Graph g; gen_graph(&g, N, M, seed, 0);
    double *d = (double *)xmalloc((size_t)N * N * 8), *row = (double *)xmalloc(U(N) * 8);
    TIMED(st, floyd_warshall(&g, d));
    int ok = 1, srcs = N <= 100 ? N : 5;
    for (int k = 0; k < srcs && ok; k++) {
        int s = N <= 100 ? k : (int)((long)k * (N - 1) / 4);
        dijkstra(&g, s, row, NULL);
        for (int v = 0; v < N; v++) if (!dbl_eq(d[s * N + v], row[v])) ok = 0;
    }
    st->ok = ok; st->quality = d[N - 1];
    NOTE("%d nodes, %d edges%s", N, g.m, adv ? " (dense)" : "");
    xfree(d); xfree(row); graph_free(&g);
    return 0;
}
static int run_mst(int prim, long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 2) n = 2;
    int N = (int)n, c1, c2;
    Graph g; gen_undirected(&g, N, 5 * N, seed, adv);
    double w1, w2;
    if (prim) TIMED(st, w1 = prim_mst(&g, &c1));
    else TIMED(st, w1 = kruskal_mst(&g, &c1));
    w2 = prim ? kruskal_mst(&g, &c2) : prim_mst(&g, &c2);
    st->ok = c1 && c2 && dbl_eq(w1, w2) && (!adv || dbl_eq(w1, 10.0 * (N - 1)));
    st->quality = w1;
    NOTE("%d nodes, %d undirected edges, MST weight", N, g.m / 2);
    graph_free(&g);
    return 0;
}
static int r_prim(long n, int adv, uint64_t s, AlgoStats *st, char *note) { return run_mst(1, n, adv, s, st, note); }
static int r_kruskal(long n, int adv, uint64_t s, AlgoStats *st, char *note) { return run_mst(0, n, adv, s, st, note); }

/* ====================== dynamic programming (point 6) ====================== */
static long knap_brute(const int *w, const long *v, int n, int cap) {
    long best = 0;
    for (long m = 0; m < (1L << n); m++) {
        long tw = 0, tv = 0;
        for (int i = 0; i < n; i++) if (m & (1L << i)) { tw += w[i]; tv += v[i]; }
        if (tw <= cap && tv > best) best = tv;
    }
    return best;
}
static int knap_instance(long n, int adv, uint64_t seed, int **w, long **v, int *N, int *cap) {
    if (n < 1) n = 1;
    *N = (int)n; *cap = *N * 10;
    *w = (int *)xmalloc(U(*N) * sizeof(int)); *v = (long *)xmalloc(U(*N) * 8);
    gen_knapsack(*w, *v, *N, seed, adv);                                   /* adv = strongly correlated (hard) */
    return 0;
}
static int r_knap_dp(long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    int *w, N, cap; long *v;
    knap_instance(n, adv, seed, &w, &v, &N, &cap);
    int *ch = (int *)xmalloc(U(N) * sizeof(int));
    long best; TIMED(st, best = knapsack_dp(w, v, N, cap, ch));
    long sw = 0, sv = 0;
    for (int i = 0; i < N; i++) if (ch[i]) { sw += w[i]; sv += v[i]; }
    int ok = (sw <= cap) && (sv == best) && (best >= knapsack_greedy(w, v, N, cap, NULL));
    if (N <= 18) ok = ok && (best == knap_brute(w, v, N, cap));
    else if (N <= 40) ok = ok && (best == knapsack_bnb(w, v, N, cap, BNB_LEAST_COST, NULL, NULL));
    st->ok = ok; st->quality = (double)best;
    NOTE("%d items, capacity %d, value %ld%s", N, cap, best, adv ? " (correlated items)" : "");
    xfree(w); xfree(v); xfree(ch);
    return 0;
}
static int r_knap_greedy(long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    int *w, N, cap; long *v;
    knap_instance(n, adv, seed, &w, &v, &N, &cap);
    int *ch = (int *)xmalloc(U(N) * sizeof(int));
    long g; TIMED(st, g = knapsack_greedy(w, v, N, cap, ch));
    long opt = knapsack_dp(w, v, N, cap, NULL), sw = 0, sv = 0;
    for (int i = 0; i < N; i++) if (ch[i]) { sw += w[i]; sv += v[i]; }
    st->ok = (sw <= cap) && (sv == g) && (g <= opt);
    st->quality = (double)g;
    NOTE("value %ld vs optimum %ld (gap %.2f%%)", g, opt, opt ? 100.0 * (double)(opt - g) / (double)opt : 0.0);
    xfree(w); xfree(v); xfree(ch);
    return 0;
}

static long mcm_memo(const long *d, long *m, int n, int i, int j) {
    if (i == j) return 0;
    long *c = &m[i * n + j];
    if (*c >= 0) return *c;
    long best = -1;
    for (int k = i; k < j; k++) {
        long x = mcm_memo(d, m, n, i, k) + mcm_memo(d, m, n, k + 1, j) + d[i] * d[k + 1] * d[j + 1];
        if (best < 0 || x < best) best = x;
    }
    return *c = best;
}
static int r_mcm(long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 1) n = 1;
    int N = (int)n;
    long *d = (long *)xmalloc((size_t)(N + 1) * 8);
    rng_seed(seed + 31);
    for (int i = 0; i <= N; i++) d[i] = adv ? ((i & 1) ? 100 : 1) : rng_range(5, 50);
    char *paren = (char *)xmalloc(4096);
    long r; TIMED(st, r = matrix_chain(d, N, paren, 4096));
    long *m = (long *)xmalloc((size_t)N * N * 8);
    for (int i = 0; i < N * N; i++) m[i] = -1;
    st->ok = (r == mcm_memo(d, m, N, 0, N - 1));
    st->quality = (double)r;
    NOTE("%d matrices, min multiplications %ld%s", N, r, N <= 6 ? "" : "");
    xfree(d); xfree(paren); xfree(m);
    return 0;
}

static int lcs_len_rolling(const char *a, const char *b) {
    size_t la = strlen(a), lb = strlen(b);
    int *prev = (int *)xcalloc(lb + 1, sizeof(int)), *cur = (int *)xcalloc(lb + 1, sizeof(int));
    for (size_t i = 1; i <= la; i++) {
        for (size_t j = 1; j <= lb; j++)
            cur[j] = a[i - 1] == b[j - 1] ? prev[j - 1] + 1 : (prev[j] > cur[j - 1] ? prev[j] : cur[j - 1]);
        int *t = prev; prev = cur; cur = t;
    }
    int r = prev[lb];
    xfree(prev); xfree(cur);
    return r;
}
static int is_subseq(const char *sub, const char *s) {
    while (*sub && *s) { if (*sub == *s) sub++; s++; }
    return *sub == 0;
}
static int r_lcs(long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 1) n = 1;
    if (n > 5000) n = 5000;
    char *a = (char *)xmalloc(U(n) + 1), *b = (char *)xmalloc(U(n) + 1), *out = (char *)xmalloc(U(n) + 1);
    rng_seed(seed + 37);
    for (long i = 0; i < n; i++) a[i] = "ACGT"[rng_next() % 4];
    a[n] = 0;
    if (adv) memcpy(b, a, U(n) + 1);                                       /* identical strings */
    else { for (long i = 0; i < n; i++) b[i] = "ACGT"[rng_next() % 4]; b[n] = 0; }
    int len; TIMED(st, len = lcs(a, b, out));
    st->ok = (len == lcs_len_rolling(a, b)) && ((int)strlen(out) == len) && is_subseq(out, a) && is_subseq(out, b) && (!adv || len == n);
    st->quality = len;
    NOTE("two DNA-like strings of length %ld, LCS length %d", n, len);
    xfree(a); xfree(b); xfree(out);
    return 0;
}

static double bst_median_cost(const double *p, int lo, int hi, int depth) {   /* keys lo..hi-1 */
    if (lo >= hi) return 0;
    int r = (lo + hi) / 2;
    return p[r] * depth + bst_median_cost(p, lo, r, depth + 1) + bst_median_cost(p, r + 1, hi, depth + 1);
}
static double bst_brute(const double *p, int lo, int hi) {                 /* expected cost with root at depth 1 */
    if (lo >= hi) return 0;
    double sum = 0, best = 1e300;
    for (int i = lo; i < hi; i++) sum += p[i];
    for (int r = lo; r < hi; r++) { double c = bst_brute(p, lo, r) + bst_brute(p, r + 1, hi) + sum; if (c < best) best = c; }
    return best;
}
static int r_obst(long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 1) n = 1;
    int N = (int)n;
    double *p = (double *)xmalloc(U(N) * 8), tot = 0;
    rng_seed(seed + 41);
    for (int i = 0; i < N; i++) { p[i] = adv ? 1.0 : 0.1 + rng_unit(); tot += p[i]; }
    for (int i = 0; i < N; i++) p[i] /= tot;
    double c; TIMED(st, c = optimal_bst(p, N));
    int ok = c <= bst_median_cost(p, 0, N, 1) + 1e-9;
    if (N <= 8) ok = ok && dbl_eq(c, bst_brute(p, 0, N));
    if (adv) ok = ok && dbl_eq(c, bst_median_cost(p, 0, N, 1));            /* uniform: balanced tree is optimal */
    st->ok = ok; st->quality = c;
    NOTE("%d keys, expected search cost %.4f", N, c);
    xfree(p);
    return 0;
}

static double *make_dist(int n, int adv, uint64_t seed) {
    double *x = (double *)xmalloc(U(n) * 8), *y = (double *)xmalloc(U(n) * 8), *d = (double *)xmalloc((size_t)n * n * 8);
    rng_seed(seed + 43);
    for (int i = 0; i < n; i++) { x[i] = rng_unit() * 100; y[i] = rng_unit() * 100; }
    for (int i = 0; i < n; i++) for (int j = 0; j < n; j++)
        d[i * n + j] = i == j ? 0 : adv ? 10.0 : sqrt((x[i] - x[j]) * (x[i] - x[j]) + (y[i] - y[j]) * (y[i] - y[j]));
    xfree(x); xfree(y);
    return d;
}
static double tour_len(const double *d, int n, const int *t) {
    double s = 0; for (int i = 0; i < n; i++) s += d[t[i] * n + t[(i + 1) % n]];
    return s;
}
static int tour_valid(const int *t, int n) {
    unsigned seen = 0;
    if (t[0] != 0) return 0;
    for (int i = 0; i < n; i++) { if (t[i] < 0 || t[i] >= n || (seen & (1u << t[i]))) return 0; seen |= 1u << t[i]; }
    return 1;
}
static double tsp_perm(const double *d, int n, int *perm, int k, double cost, double best) {
    if (k == n) { double t = cost + d[perm[n - 1] * n]; return t < best ? t : best; }
    for (int i = k; i < n; i++) {
        int t = perm[k]; perm[k] = perm[i]; perm[i] = t;
        double c = cost + d[perm[k - 1] * n + perm[k]];
        if (c < best) best = tsp_perm(d, n, perm, k + 1, c, best);
        t = perm[k]; perm[k] = perm[i]; perm[i] = t;
    }
    return best;
}
static int r_tsp_dp(long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 2) n = 2;
    if (n > 15) n = 15;
    int N = (int)n, tour[16];
    double *d = make_dist(N, adv, seed);
    double c; TIMED(st, c = tsp_dp(d, N, tour));
    int ok = tour_valid(tour, N) && dbl_eq(c, tour_len(d, N, tour));
    if (N <= 8) { int perm[16]; for (int i = 0; i < N; i++) perm[i] = i; ok = ok && dbl_eq(c, tsp_perm(d, N, perm, 1, 0, 1e300)); }
    else if (N <= 11) ok = ok && dbl_eq(c, tsp_bnb(d, N, BNB_LEAST_COST, NULL, NULL));
    if (adv) ok = ok && dbl_eq(c, 10.0 * N);
    st->ok = ok; st->quality = c;
    NOTE("%d cities, optimal tour length %.3f", N, c);
    xfree(d);
    return 0;
}

/* ====================== backtracking and branch and bound (point 7) ====================== */
static int r_nqueens(long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    (void)adv; (void)seed;
    static const long KNOWN[] = {1, 1, 0, 0, 2, 10, 4, 40, 92, 352, 724, 2680, 14200, 73712};
    if (n < 1) n = 1;
    if (n > 13) n = 13;
    int col[16]; long cnt; TIMED(st, cnt = nqueens_count((int)n));
    int ok = (cnt == KNOWN[n]);
    if (n >= 4) {
        int f = nqueens_first((int)n, col);
        ok = ok && f;
        for (int i = 0; i < n && f; i++) for (int j = i + 1; j < n; j++)
            if (col[i] == col[j] || labs((long)col[i] - col[j]) == j - i) ok = 0;
    }
    st->ok = ok; st->quality = (double)cnt;
    NOTE("%ld solutions for %ld queens", cnt, n);
    return 0;
}
static int r_subset(long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 1) n = 1;
    if (n > 40) n = 40;
    int N = (int)n;
    long *a = (long *)xmalloc(U(N) * 8); int *ch = (int *)xmalloc(U(N) * sizeof(int));
    rng_seed(seed + 47);
    long total = 0;
    for (int i = 0; i < N; i++) { a[i] = adv ? 2 * rng_range(1, 25) : rng_range(1, 50); total += a[i]; }
    long target;
    if (adv) target = (total / 2) | 1;                                     /* odd target, all items even: unreachable */
    else { target = 0; for (int i = 0; i < N; i++) if (rng_next() % 2) target += a[i]; }
    int found; TIMED(st, found = subset_sum_bt(a, N, target, ch));
    unsigned char *reach = (unsigned char *)xcalloc((size_t)total + 2, 1);   /* oracle: boolean DP */
    reach[0] = 1;
    for (int i = 0; i < N; i++) for (long s = total; s >= a[i]; s--) if (reach[s - a[i]]) reach[s] = 1;
    int ok = (found == (target <= total ? reach[target] : 0));
    if (found) { long s = 0; for (int i = 0; i < N; i++) if (ch[i]) s += a[i]; if (s != target) ok = 0; }
    st->ok = ok; st->quality = found;
    NOTE("%d items, target %ld: %s", N, target, found ? "subset found" : "no subset exists");
    xfree(a); xfree(ch); xfree(reach);
    return 0;
}
static int run_knap_bnb(BnbMode mode, long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n > 40) n = 40;
    int *w, N, cap; long *v;
    knap_instance(n, adv, seed, &w, &v, &N, &cap);
    int *ch = (int *)xmalloc(U(N) * sizeof(int));
    BnbStats bs; long best; TIMED(st, best = knapsack_bnb(w, v, N, cap, mode, ch, &bs));
    long opt = knapsack_dp(w, v, N, cap, NULL), sw = 0, sv = 0;
    for (int i = 0; i < N; i++) if (ch[i]) { sw += w[i]; sv += v[i]; }
    st->ok = (sw <= cap) && (sv == best) && (bs.truncated ? best <= opt : best == opt);
    st->quality = (double)best;
    NOTE("%s: %ld nodes expanded%s", bnb_name(mode), bs.nodes, bs.truncated ? " (TRUNCATED)" : "");
    xfree(w); xfree(v); xfree(ch);
    return 0;
}
static int r_kb_fifo(long n, int a, uint64_t s, AlgoStats *st, char *note) { return run_knap_bnb(BNB_FIFO, n, a, s, st, note); }
static int r_kb_lifo(long n, int a, uint64_t s, AlgoStats *st, char *note) { return run_knap_bnb(BNB_LIFO, n, a, s, st, note); }
static int r_kb_lc(long n, int a, uint64_t s, AlgoStats *st, char *note) { return run_knap_bnb(BNB_LEAST_COST, n, a, s, st, note); }
static int run_tsp_bnb(BnbMode mode, long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 2) n = 2;
    if (n > 12) n = 12;
    int N = (int)n, tour[16];
    double *d = make_dist(N, adv, seed);
    BnbStats bs; double c; TIMED(st, c = tsp_bnb(d, N, mode, tour, &bs));
    double opt = tsp_dp(d, N, NULL);
    st->ok = tour_valid(tour, N) && dbl_eq(c, tour_len(d, N, tour)) && (bs.truncated ? c >= opt - 1e-6 : dbl_eq(c, opt));
    st->quality = c;
    NOTE("%s: %ld nodes expanded%s", bnb_name(mode), bs.nodes, bs.truncated ? " (TRUNCATED)" : "");
    xfree(d);
    return 0;
}
static int r_tb_fifo(long n, int a, uint64_t s, AlgoStats *st, char *note) { return run_tsp_bnb(BNB_FIFO, n, a, s, st, note); }
static int r_tb_lifo(long n, int a, uint64_t s, AlgoStats *st, char *note) { return run_tsp_bnb(BNB_LIFO, n, a, s, st, note); }
static int r_tb_lc(long n, int a, uint64_t s, AlgoStats *st, char *note) { return run_tsp_bnb(BNB_LEAST_COST, n, a, s, st, note); }

/* ====================== flow and matching (point 8) ====================== */
static int run_flow(int ek, long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 4) n = 4;
    int N = (int)n;
    long maxcap = adv ? 1000000 : 50;
    FlowNet f, g;
    gen_flow_net(&f, N, 5 * N, maxcap, seed);
    gen_flow_net(&g, N, 5 * N, maxcap, seed);                              /* identical copy for the second method */
    long a; if (ek) TIMED(st, a = edmonds_karp(&f, 0, N - 1)); else TIMED(st, a = ford_fulkerson(&f, 0, N - 1));
    long b = ek ? ford_fulkerson(&g, 0, N - 1) : edmonds_karp(&g, 0, N - 1);
    long cut = flow_mincut(&f, 0);                                         /* max-flow = min-cut certificate */
    st->ok = (a == b) && (a == cut);
    st->quality = (double)a;
    NOTE("max flow %ld in %ld augmentations%s", a, f.augmentations, adv ? " (capacities up to 1e6)" : "");
    flow_free(&f); flow_free(&g);
    return 0;
}
static int r_ff(long n, int a, uint64_t s, AlgoStats *st, char *note) { return run_flow(0, n, a, s, st, note); }
static int r_ek(long n, int a, uint64_t s, AlgoStats *st, char *note) { return run_flow(1, n, a, s, st, note); }

static int r_matching(long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    if (n < 2) n = 2;
    int N = (int)n, M = adv ? (int)(n * n / 4) : 5 * N;
    int *eu = (int *)xmalloc(U(M) * sizeof(int)), *ev = (int *)xmalloc(U(M) * sizeof(int)), *ml = (int *)xmalloc(U(N) * sizeof(int));
    gen_bipartite(N, N, M, seed, eu, ev);
    int size; TIMED(st, size = bipartite_matching(N, N, eu, ev, M, ml));
    int ok = (size == matching_via_flow(N, N, eu, ev, M));
    if (N <= 2000) {
        unsigned char *adj = (unsigned char *)xcalloc((size_t)N * N, 1), *used = (unsigned char *)xcalloc((size_t)N, 1);
        for (int i = 0; i < M; i++) adj[eu[i] * N + ev[i]] = 1;
        int cnt = 0;
        for (int u = 0; u < N; u++) if (ml[u] >= 0) {
            if (!adj[u * N + ml[u]] || used[ml[u]]) ok = 0;
            used[ml[u]] = 1; cnt++;
        }
        if (cnt != size) ok = 0;
        xfree(adj); xfree(used);
    }
    st->ok = ok; st->quality = size;
    NOTE("%d x %d vertices, %d edges, matching size %d", N, N, M, size);
    xfree(eu); xfree(ev); xfree(ml);
    return 0;
}

/* ====================== number theory and strings (point 9) ====================== */
static int r_crt(long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    static const long PR[8] = {3, 5, 7, 11, 13, 17, 19, 23};
    static const long NC[8] = {12, 18, 30, 42, 66, 78, 102, 114};          /* not pairwise coprime */
    if (n < 1) n = 1;
    if (n > 8) n = 8;
    int K = (int)n;
    long mod[8], rem[8], x = -1, M = 0, lcm = 1;
    for (int i = 0; i < K; i++) { mod[i] = adv ? NC[i] : PR[i]; lcm = lcm / gcd_l(lcm, mod[i]) * mod[i]; }
    rng_seed(seed + 53);
    long xt = rng_range(0, lcm - 1);
    for (int i = 0; i < K; i++) rem[i] = xt % mod[i];
    int solved = 0;
    Probe p; probe_start(&p);
    for (int rep = 0; rep < 2000; rep++) solved = crt(rem, mod, K, &x, &M);
    probe_stop(&p, st);
    int ok = solved && (M == lcm);
    for (int i = 0; i < K; i++) if (x % mod[i] != rem[i]) ok = 0;
    if (!adv) ok = ok && (x == xt);                                         /* unique solution below the product */
    if (adv && K >= 2) {                                                    /* an inconsistent system must be rejected */
        long bad[2] = {rem[0], 0}, g = gcd_l(mod[0], mod[1]);
        bad[1] = (rem[0] + 1) % mod[1];                                     /* differs from rem[0] modulo g */
        if (bad[1] % g != rem[0] % g && crt(bad, mod, 2, &x, &M)) ok = 0;
    }
    st->ok = ok; st->quality = (double)xt;
    NOTE("%d congruences, modulus lcm %ld, x = %ld", K, lcm, xt);
    return 0;
}

typedef long (*SFn)(const char *, size_t, const char *, size_t, long *, long);
static int run_str(int which, long n, int adv, uint64_t seed, AlgoStats *st, char *note) {
    static const SFn FN[4] = {naive_search, rabin_karp, automaton_search, kmp_search};
    if (n < 8) n = 8;
    char *t = (char *)xmalloc(U(n) + 1), pat[600];
    size_t m;
    rng_seed(seed + 59);
    if (adv) {
        memset(t, 'a', (size_t)n); t[n] = 0;
        m = (size_t)(n / 2 < 500 ? n / 2 : 500);
        memset(pat, 'a', m - 1); pat[m - 1] = 'b'; pat[m] = 0;               /* worst case for naive: a^(m-1) b */
    } else {
        for (long i = 0; i < n; i++) t[i] = "ACGT"[rng_next() % 4];
        t[n] = 0;
        m = n >= 16 ? 8 : 4;
        memcpy(pat, t + n / 2, m); pat[m] = 0;
    }
    long pos[64], ref[64], cnt;
    TIMED(st, cnt = FN[which](t, (size_t)n, pat, m, pos, 64));
    long rc = FN[which == 3 ? 0 : 3](t, (size_t)n, pat, m, ref, 64);        /* compare against a different method */
    int ok = (cnt == rc);
    for (long i = 0; i < cnt && i < 64 && ok; i++) if (pos[i] != ref[i]) ok = 0;
    if (adv) ok = ok && cnt == 0; else ok = ok && cnt >= 1;
    st->ok = ok; st->quality = (double)cnt;
    NOTE("text %ld chars, pattern %zu chars, %ld matches%s", n, m, cnt, adv ? " (a^n vs a^(m-1)b)" : "");
    xfree(t);
    return 0;
}
static int r_naive(long n, int a, uint64_t s, AlgoStats *st, char *note) { return run_str(0, n, a, s, st, note); }
static int r_rk(long n, int a, uint64_t s, AlgoStats *st, char *note) { return run_str(1, n, a, s, st, note); }
static int r_dfa(long n, int a, uint64_t s, AlgoStats *st, char *note) { return run_str(2, n, a, s, st, note); }
static int r_kmp(long n, int a, uint64_t s, AlgoStats *st, char *note) { return run_str(3, n, a, s, st, note); }

/* ====================== the table ====================== */
static const AlgoEntry TABLE[] = {
    {"merge_sort", "sorting", "Stable divide-and-conquer sort", r_merge, {1000, 100000, 1000000, 100000}},
    {"quick_sort", "sorting", "Randomised 3-way quick sort", r_quick, {1000, 100000, 1000000, 100000}},
    {"quick_sort_first_pivot", "sorting", "Classic quick sort, first-element pivot", r_quick_first, {1000, 5000, 20000, 5000}},
    {"binary_search_iter", "searching", "Iterative binary search", r_bs_iter, {1000, 100000, 1000000, 1000000}},
    {"binary_search_rec", "searching", "Recursive binary search", r_bs_rec, {1000, 100000, 1000000, 1000000}},
    {"index_range_query", "searching", "Timestamp index + range queries", r_index, {1000, 50000, 300000, 50000}},
    {"max_subarray_dc", "divide-conquer", "Maximum subarray (divide and conquer)", r_maxsub_dc, {1000, 100000, 1000000, 100000}},
    {"max_subarray_kadane", "divide-conquer", "Maximum subarray (Kadane, linear)", r_maxsub_kad, {1000, 100000, 1000000, 100000}},
    {"fast_pow", "divide-conquer", "Modular fast powering", r_pow, {1000, 20000, 100000, 50000}},
    {"celebrity", "divide-conquer", "Celebrity discovery, O(n)", r_celeb_fast, {100, 1000, 3000, 2000}},
    {"celebrity_bruteforce", "divide-conquer", "Celebrity discovery, O(n^2)", r_celeb_brute, {100, 1000, 3000, 2000}},
    {"matmul_classical", "matrix", "Classical matrix multiplication", r_mm_classic, {32, 128, 256, 130}},
    {"matmul_strassen", "matrix", "Strassen matrix multiplication", r_mm_strassen, {32, 128, 256, 130}},
    {"activity_selection", "greedy", "Activity selection (earliest finish)", r_activity, {100, 10000, 200000, 10000}},
    {"interval_partition", "greedy", "Interval partitioning (min rooms)", r_partition, {100, 10000, 200000, 5000}},
    {"huffman", "greedy", "Huffman coding round trip", r_huffman, {1000, 100000, 1000000, 100000}},
    {"dijkstra", "graph", "Dijkstra shortest paths (heap)", r_dijkstra, {100, 5000, 100000, 5000}},
    {"bellman_ford", "graph", "Bellman-Ford (negative edges)", r_bellman, {50, 1000, 3000, 500}},
    {"floyd_warshall", "graph", "Floyd-Warshall all pairs", r_floyd, {30, 150, 400, 150}},
    {"prim", "graph", "Prim minimum spanning tree", r_prim, {100, 10000, 100000, 10000}},
    {"kruskal", "graph", "Kruskal minimum spanning tree", r_kruskal, {100, 10000, 100000, 10000}},
    {"knapsack_dp", "dp", "0/1 knapsack dynamic programming", r_knap_dp, {20, 200, 1000, 100}},
    {"knapsack_greedy", "dp", "0/1 knapsack greedy by ratio", r_knap_greedy, {20, 200, 1000, 100}},
    {"matrix_chain", "dp", "Matrix chain multiplication", r_mcm, {8, 100, 300, 100}},
    {"lcs", "dp", "Longest common subsequence", r_lcs, {100, 1000, 3000, 1000}},
    {"optimal_bst", "dp", "Optimal binary search tree", r_obst, {8, 100, 250, 100}},
    {"tsp_dp", "dp", "Bounded TSP, Held-Karp DP", r_tsp_dp, {6, 10, 15, 12}},
    {"nqueens", "backtracking", "N-Queens counting", r_nqueens, {6, 8, 10, 11}},
    {"subset_sum", "backtracking", "Subset sum backtracking", r_subset, {10, 20, 26, 22}},
    {"knapsack_bnb_fifo", "branch-bound", "Knapsack B&B, FIFO queue", r_kb_fifo, {15, 25, 34, 30}},
    {"knapsack_bnb_lifo", "branch-bound", "Knapsack B&B, LIFO stack", r_kb_lifo, {15, 25, 34, 30}},
    {"knapsack_bnb_lc", "branch-bound", "Knapsack B&B, least-cost", r_kb_lc, {15, 25, 34, 30}},
    {"tsp_bnb_fifo", "branch-bound", "TSP B&B, FIFO queue", r_tb_fifo, {6, 9, 11, 9}},
    {"tsp_bnb_lifo", "branch-bound", "TSP B&B, LIFO stack", r_tb_lifo, {6, 9, 11, 9}},
    {"tsp_bnb_lc", "branch-bound", "TSP B&B, least-cost", r_tb_lc, {6, 9, 11, 9}},
    {"ford_fulkerson", "flow", "Ford-Fulkerson (DFS)", r_ff, {20, 200, 1000, 200}},
    {"edmonds_karp", "flow", "Edmonds-Karp (BFS)", r_ek, {20, 200, 1000, 200}},
    {"bipartite_matching", "flow", "Maximum bipartite matching", r_matching, {20, 500, 2000, 300}},
    {"crt", "number-theory", "Chinese Remainder Theorem", r_crt, {3, 5, 8, 6}},
    {"naive_search", "strings", "Naive string search", r_naive, {1000, 100000, 1000000, 200000}},
    {"rabin_karp", "strings", "Rabin-Karp string search", r_rk, {1000, 100000, 1000000, 200000}},
    {"automaton_search", "strings", "Finite-automaton string search", r_dfa, {1000, 100000, 1000000, 200000}},
    {"kmp_search", "strings", "Knuth-Morris-Pratt string search", r_kmp, {1000, 100000, 1000000, 200000}},
};

const AlgoEntry *algo_table(int *count) {
    if (count) *count = (int)(sizeof TABLE / sizeof TABLE[0]);
    return TABLE;
}
const AlgoEntry *algo_find(const char *name) {
    for (size_t i = 0; i < sizeof TABLE / sizeof TABLE[0]; i++) if (!strcmp(TABLE[i].name, name)) return &TABLE[i];
    return NULL;
}
