/* flow.c - Ford-Fulkerson (DFS), Edmonds-Karp (BFS), min-cut certificate; match.c content below */
#include "algos.h"
#include "common.h"
#include <limits.h>
#include <string.h>

void flow_init(FlowNet *f, int n) {
    f->n = n; f->m = 0; f->cap = 32; f->augmentations = 0;
    f->head = (int *)xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int));
    for (int i = 0; i < n; i++) f->head[i] = -1;
    f->next = (int *)xmalloc((size_t)f->cap * sizeof(int));
    f->to = (int *)xmalloc((size_t)f->cap * sizeof(int));
    f->c = (long *)xmalloc((size_t)f->cap * sizeof(long));
    f->c0 = (long *)xmalloc((size_t)f->cap * sizeof(long));
}
void flow_free(FlowNet *f) {
    xfree(f->head); xfree(f->next); xfree(f->to); xfree(f->c); xfree(f->c0);
    memset(f, 0, sizeof *f);
}
static void flow_edge1(FlowNet *f, int u, int v, long cap) {
    if (f->m == f->cap) {
        f->cap *= 2;
        f->next = (int *)xrealloc(f->next, (size_t)f->cap * sizeof(int));
        f->to = (int *)xrealloc(f->to, (size_t)f->cap * sizeof(int));
        f->c = (long *)xrealloc(f->c, (size_t)f->cap * sizeof(long));
        f->c0 = (long *)xrealloc(f->c0, (size_t)f->cap * sizeof(long));
    }
    int e = f->m++;
    f->to[e] = v; f->c[e] = cap; f->c0[e] = cap; f->next[e] = f->head[u]; f->head[u] = e;
}
void flow_add_edge(FlowNet *f, int u, int v, long cap) {
    if (cap < 0) cap = 0;
    flow_edge1(f, u, v, cap);      /* even index: forward edge   */
    flow_edge1(f, v, u, 0);        /* odd index: residual edge   */
}
void flow_reset(FlowNet *f) {
    for (int i = 0; i < f->m; i++) f->c[i] = f->c0[i];
    f->augmentations = 0;
}

static long ff_dfs(FlowNet *f, int u, int t, long push, char *seen) {
    if (u == t) return push;
    seen[u] = 1;
    for (int e = f->head[u]; e != -1; e = f->next[e]) {
        int v = f->to[e];
        if (!seen[v] && f->c[e] > 0) {
            long r = ff_dfs(f, v, t, push < f->c[e] ? push : f->c[e], seen);
            if (r > 0) { f->c[e] -= r; f->c[e ^ 1] += r; return r; }
        }
    }
    return 0;
}
long ford_fulkerson(FlowNet *f, int s, int t) {
    if (s == t || s < 0 || t < 0 || s >= f->n || t >= f->n) return 0;
    char *seen = (char *)xmalloc((size_t)f->n);
    long flow = 0;
    f->augmentations = 0;
    for (;;) {
        memset(seen, 0, (size_t)f->n);
        long r = ff_dfs(f, s, t, LONG_MAX, seen);
        if (r <= 0) break;
        flow += r; f->augmentations++;
    }
    xfree(seen);
    return flow;
}
long edmonds_karp(FlowNet *f, int s, int t) {
    if (s == t || s < 0 || t < 0 || s >= f->n || t >= f->n) return 0;
    int *pe = (int *)xmalloc((size_t)f->n * sizeof(int)), *q = (int *)xmalloc((size_t)f->n * sizeof(int));
    long flow = 0;
    f->augmentations = 0;
    for (;;) {
        for (int i = 0; i < f->n; i++) pe[i] = -2;
        pe[s] = -1;
        int qh = 0, qt = 0;
        q[qt++] = s;
        while (qh < qt && pe[t] == -2) {
            int u = q[qh++];
            for (int e = f->head[u]; e != -1; e = f->next[e])
                if (f->c[e] > 0 && pe[f->to[e]] == -2) { pe[f->to[e]] = e; q[qt++] = f->to[e]; }
        }
        if (pe[t] == -2) break;
        long b = LONG_MAX;
        for (int v = t; v != s; v = f->to[pe[v] ^ 1]) if (f->c[pe[v]] < b) b = f->c[pe[v]];
        for (int v = t; v != s; v = f->to[pe[v] ^ 1]) { f->c[pe[v]] -= b; f->c[pe[v] ^ 1] += b; }
        flow += b; f->augmentations++;
    }
    xfree(pe); xfree(q);
    return flow;
}
long flow_mincut(const FlowNet *f, int s) {
    char *seen = (char *)xcalloc((size_t)f->n, 1);
    int *q = (int *)xmalloc((size_t)f->n * sizeof(int));
    int qh = 0, qt = 0;
    q[qt++] = s; seen[s] = 1;
    while (qh < qt) {
        int u = q[qh++];
        for (int e = f->head[u]; e != -1; e = f->next[e])
            if (f->c[e] > 0 && !seen[f->to[e]]) { seen[f->to[e]] = 1; q[qt++] = f->to[e]; }
    }
    long cut = 0;
    for (int e = 0; e < f->m; e += 2) {
        int u = f->to[e ^ 1], v = f->to[e];
        if (seen[u] && !seen[v]) cut += f->c0[e];
    }
    xfree(seen); xfree(q);
    return cut;
}
