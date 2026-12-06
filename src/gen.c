/* gen.c - deterministic synthetic data generators (all inputs are reproducible from a seed) */
#include "gen.h"
#include "common.h"
#include <string.h>

static const char *USERS[] = {"alice", "bob", "carol", "dave", "erin", "frank", "grace", "heidi"};
static const char *NORMAL_MSG[] = {"GET /index.html", "GET /api/items", "POST /api/order", "read report.pdf",
                                   "cron job done", "GET /static/app.js", "session refresh", "GET /about"};
static const char *ATTACK_MSG[] = {"GET /item?id=1' OR 1=1--", "GET /../etc/passwd", "GET /q?x=1 UNION SELECT *",
                                   "UA: sqlmap/1.7", "GET /?q=<script>alert(1)", "UA: nikto/2.1"};
#define T0 1735689600L   /* 2025-01-01 00:00:00 UTC */

static int cmp_ev_ts(const void *a, const void *b) {
    long x = ((const Event *)a)->ts, y = ((const Event *)b)->ts;
    return (x > y) - (x < y);
}
static void put(EventList *l, long ts, uint32_t ip, int host, const char *user, int type, int status, const char *msg) {
    Event e;
    memset(&e, 0, sizeof e);
    e.ts = ts; e.ip = ip; e.host = (int16_t)host; e.type = (uint8_t)type; e.status = (uint8_t)status;
    snprintf(e.user, sizeof e.user, "%s", user);
    snprintf(e.msg, sizeof e.msg, "%s", msg);
    el_push(l, &e);
}
static uint32_t internal_ip(void) {
    return (10u << 24) | ((uint32_t)(rng_next() % 4) << 8) | (uint32_t)(1 + rng_next() % 250);
}
static uint32_t external_ip(long k) {
    return (203u << 24) | ((uint32_t)((k / 250) % 256) << 16) | (113u << 8) | (uint32_t)(1 + k % 250);
}

void gen_events(EventList *out, long n, uint64_t seed, int mode) {
    rng_seed(seed);
    el_init(out);
    if (n < 1) n = 1;
    long t = T0;
    for (long i = 0; i < n; i++) {
        t += rng_range(0, 4);
        const char *u = USERS[rng_next() % 8];
        uint32_t ip = internal_ip();
        int host = (int)(rng_next() % 20), r = (int)(rng_next() % 100);
        if (r < 8) put(out, t, ip, host, u, EV_LOGIN, ST_SUCCESS, "login ok");
        else if (r < 10) put(out, t, ip, host, u, EV_LOGIN, ST_FAIL, "login failed");
        else {
            int k = (int)(rng_next() % 8);
            put(out, t, ip, host, u, k == 3 ? EV_FILE : k == 4 ? EV_SYS : EV_WEB, ST_SUCCESS, NORMAL_MSG[k]);
        }
    }
    long span = t - T0 > 400 ? t - T0 : 400;
    long k = 0;
    long nbf = n / 2500 > 0 ? n / 2500 : 1;
    for (long a = 0; a < nbf; a++, k++) {                       /* brute-force attackers (6-12 fails, some succeed) */
        long st = T0 + rng_range(0, span - 100);
        int fails = (int)rng_range(6, 12), host = (int)(rng_next() % 20);
        uint32_t ip = external_ip(k);
        for (int i = 0; i < fails; i++) put(out, st + (i * 35) / fails, ip, host, "admin", EV_LOGIN, ST_FAIL, "login failed");
        if (a % 2 == 0) put(out, st + 40, ip, host, "admin", EV_LOGIN, ST_SUCCESS, "login ok");
    }
    long nfg = n / 1500 > 0 ? n / 1500 : 1;
    for (long a = 0; a < nfg; a++) {                            /* forgetful users: 3 fails then success (no alert) */
        long st = T0 + rng_range(0, span - 100);
        uint32_t ip = internal_ip(); int host = (int)(rng_next() % 20);
        const char *u = USERS[rng_next() % 8];
        for (int i = 0; i < 3; i++) put(out, st + i * 10, ip, host, u, EV_LOGIN, ST_FAIL, "login failed");
        put(out, st + 35, ip, host, u, EV_LOGIN, ST_SUCCESS, "login ok");
    }
    long nsl = n / 3000 > 0 ? n / 3000 : 1;
    for (long a = 0; a < nsl; a++, k++) {                       /* slow attackers: 5 fails, 25 s apart (rule misses) */
        long st = T0 + rng_range(0, span - 200);
        uint32_t ip = external_ip(k); int host = (int)(rng_next() % 20);
        for (int i = 0; i < 5; i++) put(out, st + i * 25, ip, host, "root", EV_LOGIN, ST_FAIL, "login failed");
    }
    long nsg = n / 1000 + 1;
    for (long a = 0; a < nsg; a++, k++) {                       /* signature (injection / scanner) events */
        long st = T0 + rng_range(0, span);
        put(out, st, external_ip(k), (int)(rng_next() % 20), "guest", EV_WEB, ST_SUCCESS, ATTACK_MSG[rng_next() % 6]);
    }
    if (n >= 5000) {                                            /* traffic burst */
        long st = T0 + span / 2;
        for (int i = 0; i < 300; i++)
            put(out, st + rng_range(0, 29), internal_ip(), (int)(rng_next() % 20), USERS[rng_next() % 8], EV_WEB, ST_SUCCESS, "GET /api/items");
    }
    merge_sort(out->ev, out->n, sizeof(Event), cmp_ev_ts);
    for (size_t i = 0; i < out->n; i++) out->ev[i].id = (long)i + 1;
    if (mode == GEN_SHUFFLED) {
        for (size_t i = out->n; i > 1; i--) {
            size_t j = (size_t)(rng_next() % i);
            Event tmp = out->ev[i - 1]; out->ev[i - 1] = out->ev[j]; out->ev[j] = tmp;
        }
    } else if (mode == GEN_REVERSE) {
        for (size_t i = 0; i < out->n / 2; i++) { Event tmp = out->ev[i]; out->ev[i] = out->ev[out->n - 1 - i]; out->ev[out->n - 1 - i] = tmp; }
    } else if (mode == GEN_EQUALTS) {
        for (size_t i = 0; i < out->n; i++) out->ev[i].ts = T0;
    }
}

void gen_actions(Action *a, int n, uint64_t seed) {
    rng_seed(seed + 101);
    for (int i = 0; i < n; i++) { a[i].id = i; a[i].cost = (int)rng_range(5, 60); a[i].value = rng_range(10, 120); }
}
void gen_tasks(long *s, long *f, int n, uint64_t seed) {
    rng_seed(seed + 202);
    for (int i = 0; i < n; i++) { s[i] = rng_range(0, (long)n * 2); f[i] = s[i] + rng_range(1, 20); }
}

void gen_graph(Graph *g, int n, int m, uint64_t seed, int equal_w) {
    rng_seed(seed + 303);
    graph_init(g, n);
    for (int i = 0; i + 1 < n; i++) {
        graph_add_edge(g, i, i + 1, equal_w ? 10 : (double)rng_range(1, 100));
        graph_add_edge(g, i + 1, i, equal_w ? 10 : (double)rng_range(1, 100));
    }
    for (int e = g->m; e < m && n > 1; e++) {
        int u = (int)(rng_next() % (uint64_t)n), v = (int)(rng_next() % (uint64_t)n);
        if (u == v) { e--; continue; }
        graph_add_edge(g, u, v, equal_w ? 10 : (double)rng_range(1, 100));
    }
}
void gen_graph_negative(Graph *neg, Graph *orig, double *pot, int n, int m, uint64_t seed) {
    gen_graph(orig, n, m, seed, 0);
    rng_seed(seed + 404);
    for (int i = 0; i < n; i++) pot[i] = (double)rng_range(0, 50);
    graph_init(neg, n);
    for (int e = 0; e < orig->m; e++)
        graph_add_edge(neg, orig->from[e], orig->to[e], orig->w[e] + pot[orig->from[e]] - pot[orig->to[e]]);
}
void gen_undirected(Graph *g, int n, int m, uint64_t seed, int equal_w) {
    rng_seed(seed + 505);
    graph_init(g, n);
    for (int i = 0; i + 1 < n; i++) graph_add_undirected(g, i, i + 1, equal_w ? 10 : (double)rng_range(1, 100));
    for (int e = n - 1; e < m && n > 1; e++) {
        int u = (int)(rng_next() % (uint64_t)n), v = (int)(rng_next() % (uint64_t)n);
        if (u == v) { e--; continue; }
        graph_add_undirected(g, u, v, equal_w ? 10 : (double)rng_range(1, 100));
    }
}
void gen_flow_net(FlowNet *f, int n, int m, long maxcap, uint64_t seed) {
    rng_seed(seed + 606);
    flow_init(f, n);
    for (int i = 0; i + 1 < n; i++) flow_add_edge(f, i, i + 1, rng_range(1, maxcap));
    for (int e = n - 1; e < m && n > 1; e++) {
        int u = (int)(rng_next() % (uint64_t)n), v = (int)(rng_next() % (uint64_t)n);
        if (u == v) { e--; continue; }
        if (u > v && rng_next() % 5) { int t = u; u = v; v = t; }
        flow_add_edge(f, u, v, rng_range(1, maxcap));
    }
}
int gen_bipartite(int nl, int nr, int m, uint64_t seed, int *eu, int *ev) {
    rng_seed(seed + 707);
    for (int i = 0; i < m; i++) { eu[i] = (int)(rng_next() % (uint64_t)nl); ev[i] = (int)(rng_next() % (uint64_t)nr); }
    return m;
}
void gen_knapsack(int *wt, long *val, int n, uint64_t seed, int correlated) {
    rng_seed(seed + 808);
    for (int i = 0; i < n; i++) {
        wt[i] = (int)rng_range(5, 60);
        val[i] = correlated ? wt[i] + 10 : rng_range(10, 100);
    }
}
long *gen_longs(long n, uint64_t seed, int mode) {
    rng_seed(seed + 909);
    long *a = (long *)xmalloc((size_t)(n > 0 ? n : 1) * sizeof(long));
    for (long i = 0; i < n; i++) {
        if (mode == 1) a[i] = i * 2;
        else if (mode == 2) a[i] = (n - i) * 2;
        else if (mode == 3) a[i] = 42;
        else a[i] = rng_range(0, 999999999);
    }
    return a;
}
