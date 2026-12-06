/* bnb.c - branch and bound with FIFO, LIFO and least-cost (best-first) node selection */
#include "algos.h"
#include "common.h"
#include <string.h>

#define BNB_MAX_NODES 3000000L

const char *bnb_name(BnbMode m) {
    return m == BNB_FIFO ? "FIFO" : m == BNB_LIFO ? "LIFO" : "LeastCost";
}

/* generic frontier: nodes are structs whose first member is a double key (smaller = better) */
typedef struct { unsigned char *buf; size_t sz, n, cap, head; BnbMode mode; } Frontier;
static void fr_init(Frontier *f, size_t sz, BnbMode m) {
    f->sz = sz; f->n = 0; f->head = 0; f->cap = 64; f->mode = m;
    f->buf = (unsigned char *)xmalloc(f->cap * sz);
}
static void fr_free(Frontier *f) { xfree(f->buf); f->buf = NULL; }
static size_t fr_size(const Frontier *f) { return f->n - f->head; }
static double fr_key(const Frontier *f, size_t i) { double k; memcpy(&k, f->buf + i * f->sz, sizeof k); return k; }
static void fr_swap(Frontier *f, size_t a, size_t b) {
    unsigned char t[128];
    memcpy(t, f->buf + a * f->sz, f->sz); memcpy(f->buf + a * f->sz, f->buf + b * f->sz, f->sz); memcpy(f->buf + b * f->sz, t, f->sz);
}
static void fr_push(Frontier *f, const void *node) {
    if (f->n == f->cap) {
        if (f->head > f->cap / 2) {                                  /* compact FIFO queue */
            memmove(f->buf, f->buf + f->head * f->sz, (f->n - f->head) * f->sz);
            f->n -= f->head; f->head = 0;
        } else { f->cap *= 2; f->buf = (unsigned char *)xrealloc(f->buf, f->cap * f->sz); }
    }
    memcpy(f->buf + f->n * f->sz, node, f->sz);
    size_t k = f->n++;
    if (f->mode == BNB_LEAST_COST)
        while (k > 0) { size_t p = (k - 1) / 2; if (fr_key(f, p) <= fr_key(f, k)) break; fr_swap(f, p, k); k = p; }
}
static int fr_pop(Frontier *f, void *out) {
    if (fr_size(f) == 0) return 0;
    if (f->mode == BNB_FIFO) {
        memcpy(out, f->buf + f->head * f->sz, f->sz); f->head++;
        if (f->head == f->n) f->head = f->n = 0;
    } else if (f->mode == BNB_LIFO) {
        f->n--; memcpy(out, f->buf + f->n * f->sz, f->sz);
    } else {
        memcpy(out, f->buf, f->sz);
        f->n--;
        if (f->n > 0) {
            memcpy(f->buf, f->buf + f->n * f->sz, f->sz);
            size_t k = 0;
            for (;;) {
                size_t l = 2 * k + 1, r = l + 1, m = k;
                if (l < f->n && fr_key(f, l) < fr_key(f, m)) m = l;
                if (r < f->n && fr_key(f, r) < fr_key(f, m)) m = r;
                if (m == k) break;
                fr_swap(f, m, k); k = m;
            }
        }
    }
    return 1;
}

/* ---------------- 0/1 knapsack ---------------- */
typedef struct { double key; double ub; long profit; long weight; uint64_t mask; int level; int pad; } KNode;
typedef struct { double r; int i; } KR;
static int cmp_kr(const void *a, const void *b) {
    const KR *x = (const KR *)a, *y = (const KR *)b;
    return (x->r < y->r) - (x->r > y->r);
}
static double kbound(const int *w, const long *v, int n, int cap, int level, long profit, long weight) {
    double b = (double)profit; long tw = weight;
    for (int j = level; j < n; j++) {
        if (tw + w[j] <= cap) { tw += w[j]; b += (double)v[j]; }
        else { b += (double)v[j] * (double)(cap - tw) / (double)w[j]; break; }
    }
    return b;
}
long knapsack_bnb(const int *wt, const long *val, int n, int cap, BnbMode mode, int *chosen, BnbStats *st) {
    if (st) { st->nodes = 0; st->truncated = 0; }
    if (chosen) for (int i = 0; i < n; i++) chosen[i] = 0;
    if (n <= 0 || n > 64 || cap < 0) return n > 64 ? -1 : 0;
    KR *kr = (KR *)xmalloc((size_t)n * sizeof(KR));
    for (int i = 0; i < n; i++) { kr[i].i = i; kr[i].r = wt[i] > 0 ? (double)val[i] / wt[i] : 1e18; }
    merge_sort(kr, (size_t)n, sizeof(KR), cmp_kr);
    int *w = (int *)xmalloc((size_t)n * sizeof(int));
    long *v = (long *)xmalloc((size_t)n * sizeof(long));
    for (int k = 0; k < n; k++) { w[k] = wt[kr[k].i]; v[k] = val[kr[k].i]; }

    Frontier fr; fr_init(&fr, sizeof(KNode), mode);
    long best = 0; uint64_t bestmask = 0, mask0 = 0;
    KNode root = {0, kbound(w, v, n, cap, 0, 0, 0), 0, 0, 0, 0, 0};
    root.key = -root.ub;
    fr_push(&fr, &root);
    KNode cur; long nodes = 0;
    while (fr_pop(&fr, &cur)) {
        if (++nodes > BNB_MAX_NODES) { if (st) st->truncated = 1; break; }
        if (cur.ub < (double)best + 1 - 1e-9 || cur.level >= n) continue;
        int L = cur.level;
        if (cur.weight + w[L] <= cap) {                                   /* include item L */
            KNode c = cur;
            c.profit += v[L]; c.weight += w[L]; c.mask |= ((uint64_t)1 << L); c.level = L + 1;
            if (c.profit > best) { best = c.profit; bestmask = c.mask; }
            c.ub = kbound(w, v, n, cap, c.level, c.profit, c.weight); c.key = -c.ub;
            if (c.ub >= (double)best + 1 - 1e-9) fr_push(&fr, &c);
        }
        KNode e = cur; e.level = L + 1;                                   /* exclude item L */
        e.ub = kbound(w, v, n, cap, e.level, e.profit, e.weight); e.key = -e.ub;
        if (e.ub >= (double)best + 1 - 1e-9) fr_push(&fr, &e);
    }
    (void)mask0;
    if (chosen) for (int k = 0; k < n; k++) if (bestmask & ((uint64_t)1 << k)) chosen[kr[k].i] = 1;
    if (st) st->nodes = nodes;
    fr_free(&fr); xfree(kr); xfree(w); xfree(v);
    return best;
}

/* ---------------- TSP (n <= 16) ---------------- */
typedef struct { double key; double cost; unsigned mask; int last; int level; signed char path[20]; } TNode;

static double tsp_lb(const double *d, int n, const TNode *t) {
    double lb = t->cost;
    unsigned unv = ~t->mask & ((1u << n) - 1);
    if (!unv) return lb + d[t->last * n];
    double mo = INF_D;
    for (int c = 0; c < n; c++) if (unv & (1u << c)) { if (d[t->last * n + c] < mo) mo = d[t->last * n + c]; }
    lb += mo;
    for (int u = 0; u < n; u++) {
        if (!(unv & (1u << u))) continue;
        double m = d[u * n + 0];
        for (int v = 0; v < n; v++) if (v != u && (unv & (1u << v)) && d[u * n + v] < m) m = d[u * n + v];
        lb += m;
    }
    return lb;
}
double tsp_bnb(const double *d, int n, BnbMode mode, int *tour, BnbStats *st) {
    if (st) { st->nodes = 0; st->truncated = 0; }
    if (n <= 0 || n > 16) return -1;
    if (n == 1) { if (tour) tour[0] = 0; return 0; }
    /* initial upper bound: nearest neighbour tour */
    int bt[16]; double best = 0; unsigned seen = 1; int cur = 0; bt[0] = 0;
    for (int k = 1; k < n; k++) {
        int nx = -1; double bd = INF_D;
        for (int c = 0; c < n; c++) if (!(seen & (1u << c)) && d[cur * n + c] < bd) { bd = d[cur * n + c]; nx = c; }
        bt[k] = nx; seen |= 1u << nx; best += bd; cur = nx;
    }
    best += d[cur * n + 0];
    Frontier fr; fr_init(&fr, sizeof(TNode), mode);
    TNode root; memset(&root, 0, sizeof root);
    root.mask = 1; root.last = 0; root.level = 1; root.path[0] = 0;
    root.key = tsp_lb(d, n, &root);
    fr_push(&fr, &root);
    TNode c; long nodes = 0;
    while (fr_pop(&fr, &c)) {
        if (++nodes > BNB_MAX_NODES) { if (st) st->truncated = 1; break; }
        if (c.key >= best - 1e-9) continue;
        for (int nx = 1; nx < n; nx++) {
            if (c.mask & (1u << nx)) continue;
            TNode ch = c;
            ch.cost = c.cost + d[c.last * n + nx];
            ch.mask |= 1u << nx; ch.path[c.level] = (signed char)nx; ch.last = nx; ch.level = c.level + 1;
            if (ch.level == n) {
                double total = ch.cost + d[nx * n + 0];
                if (total < best - 1e-9) { best = total; for (int k = 0; k < n; k++) bt[k] = ch.path[k]; }
            } else {
                ch.key = tsp_lb(d, n, &ch);
                if (ch.key < best - 1e-9) fr_push(&fr, &ch);
            }
        }
    }
    if (tour) for (int k = 0; k < n; k++) tour[k] = bt[k];
    if (st) st->nodes = nodes;
    fr_free(&fr);
    return best;
}
