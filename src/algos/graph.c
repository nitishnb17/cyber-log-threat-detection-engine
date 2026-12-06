/* graph.c - weighted graph, Dijkstra, Bellman-Ford, Floyd-Warshall, Prim, Kruskal */
#include "algos.h"
#include "common.h"
#include <string.h>

void graph_init(Graph *g, int n) {
    g->n = n; g->m = 0; g->cap = 16;
    g->head = (int *)xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int));
    for (int i = 0; i < n; i++) g->head[i] = -1;
    g->next = (int *)xmalloc((size_t)g->cap * sizeof(int));
    g->to = (int *)xmalloc((size_t)g->cap * sizeof(int));
    g->from = (int *)xmalloc((size_t)g->cap * sizeof(int));
    g->w = (double *)xmalloc((size_t)g->cap * sizeof(double));
}
void graph_free(Graph *g) {
    xfree(g->head); xfree(g->next); xfree(g->to); xfree(g->from); xfree(g->w);
    memset(g, 0, sizeof *g);
}
void graph_add_edge(Graph *g, int u, int v, double w) {
    if (g->m == g->cap) {
        g->cap *= 2;
        g->next = (int *)xrealloc(g->next, (size_t)g->cap * sizeof(int));
        g->to = (int *)xrealloc(g->to, (size_t)g->cap * sizeof(int));
        g->from = (int *)xrealloc(g->from, (size_t)g->cap * sizeof(int));
        g->w = (double *)xrealloc(g->w, (size_t)g->cap * sizeof(double));
    }
    int e = g->m++;
    g->from[e] = u; g->to[e] = v; g->w[e] = w;
    g->next[e] = g->head[u]; g->head[u] = e;
}
void graph_add_undirected(Graph *g, int u, int v, double w) { graph_add_edge(g, u, v, w); graph_add_edge(g, v, u, w); }

/* ---- binary min-heap of (key, vertex), lazy deletion ---- */
typedef struct { double d; int v; } HE;
static void hp_push(HE *h, int *n, HE x) {
    int k = (*n)++;
    h[k] = x;
    while (k > 0) { int p = (k - 1) / 2; if (h[p].d <= h[k].d) break; HE t = h[p]; h[p] = h[k]; h[k] = t; k = p; }
}
static HE hp_pop(HE *h, int *n) {
    HE top = h[0];
    h[0] = h[--(*n)];
    int k = 0;
    for (;;) {
        int l = 2 * k + 1, r = l + 1, m = k;
        if (l < *n && h[l].d < h[m].d) m = l;
        if (r < *n && h[r].d < h[m].d) m = r;
        if (m == k) break;
        HE t = h[m]; h[m] = h[k]; h[k] = t; k = m;
    }
    return top;
}

int dijkstra(const Graph *g, int src, double *dist, int *prev) {
    for (int e = 0; e < g->m; e++) if (g->w[e] < 0) return 0;
    for (int i = 0; i < g->n; i++) { dist[i] = INF_D; if (prev) prev[i] = -1; }
    if (src < 0 || src >= g->n) return 1;
    HE *h = (HE *)xmalloc((size_t)(g->m + 2) * sizeof(HE));
    int hn = 0;
    dist[src] = 0;
    hp_push(h, &hn, (HE){0, src});
    while (hn > 0) {
        HE x = hp_pop(h, &hn);
        if (x.d > dist[x.v]) continue;
        for (int e = g->head[x.v]; e != -1; e = g->next[e]) {
            int v = g->to[e];
            double nd = x.d + g->w[e];
            if (nd < dist[v]) { dist[v] = nd; if (prev) prev[v] = x.v; hp_push(h, &hn, (HE){nd, v}); }
        }
    }
    xfree(h);
    return 1;
}

int bellman_ford(const Graph *g, int src, double *dist, int *prev) {
    int n = g->n;
    for (int i = 0; i < n; i++) { dist[i] = INF_D; if (prev) prev[i] = -1; }
    if (src < 0 || src >= n) return 1;
    dist[src] = 0;
    for (int round = 0; round < n - 1; round++) {
        int changed = 0;
        for (int e = 0; e < g->m; e++) {
            int u = g->from[e], v = g->to[e];
            if (dist[u] < INF_D / 2 && dist[u] + g->w[e] < dist[v]) {
                dist[v] = dist[u] + g->w[e]; if (prev) prev[v] = u; changed = 1;
            }
        }
        if (!changed) return 1;
    }
    for (int e = 0; e < g->m; e++)
        if (dist[g->from[e]] < INF_D / 2 && dist[g->from[e]] + g->w[e] < dist[g->to[e]]) return 0;   /* negative cycle */
    return 1;
}

void floyd_warshall(const Graph *g, double *d) {
    int n = g->n;
    for (int i = 0; i < n * n; i++) d[i] = INF_D;
    for (int i = 0; i < n; i++) d[i * n + i] = 0;
    for (int e = 0; e < g->m; e++) {
        int u = g->from[e], v = g->to[e];
        if (g->w[e] < d[u * n + v]) d[u * n + v] = g->w[e];
    }
    for (int k = 0; k < n; k++)
        for (int i = 0; i < n; i++) {
            double dik = d[i * n + k];
            if (dik >= INF_D / 2) continue;
            for (int j = 0; j < n; j++) {
                double dkj = d[k * n + j];
                if (dkj < INF_D / 2 && dik + dkj < d[i * n + j]) d[i * n + j] = dik + dkj;
            }
        }
}

double prim_mst(const Graph *g, int *connected) {
    int n = g->n;
    if (n == 0) { if (connected) *connected = 1; return 0; }
    char *in = (char *)xcalloc((size_t)n, 1);
    HE *h = (HE *)xmalloc((size_t)(g->m + 2) * sizeof(HE));
    int hn = 0, cnt = 0;
    double total = 0;
    hp_push(h, &hn, (HE){0, 0});
    while (hn > 0) {
        HE x = hp_pop(h, &hn);
        if (in[x.v]) continue;
        in[x.v] = 1; cnt++; total += x.d;
        for (int e = g->head[x.v]; e != -1; e = g->next[e]) if (!in[g->to[e]]) hp_push(h, &hn, (HE){g->w[e], g->to[e]});
    }
    xfree(in); xfree(h);
    if (connected) *connected = (cnt == n);
    return total;
}

typedef struct { double w; int u, v; } KE;
static int cmp_ke(const void *a, const void *b) {
    const KE *x = (const KE *)a, *y = (const KE *)b;
    return (x->w > y->w) - (x->w < y->w);
}
static int uf_find(int *p, int x) { while (p[x] != x) { p[x] = p[p[x]]; x = p[x]; } return x; }

double kruskal_mst(const Graph *g, int *connected) {
    int n = g->n;
    KE *es = (KE *)xmalloc((size_t)(g->m + 1) * sizeof(KE));
    int cnt = 0;
    for (int e = 0; e < g->m; e++) es[cnt++] = (KE){g->w[e], g->from[e], g->to[e]};
    merge_sort(es, (size_t)cnt, sizeof(KE), cmp_ke);
    int *p = (int *)xmalloc((size_t)(n + 1) * sizeof(int)), *rk = (int *)xcalloc((size_t)n + 1, sizeof(int));
    for (int i = 0; i < n; i++) p[i] = i;
    double total = 0; int used = 0;
    for (int i = 0; i < cnt && used < n - 1; i++) {
        int a = uf_find(p, es[i].u), b = uf_find(p, es[i].v);
        if (a == b) continue;
        if (rk[a] < rk[b]) { int t = a; a = b; b = t; }
        p[b] = a; if (rk[a] == rk[b]) rk[a]++;
        total += es[i].w; used++;
    }
    xfree(es); xfree(p); xfree(rk);
    if (connected) *connected = (n == 0 || used == n - 1);
    return total;
}

int path_extract(const int *prev, int src, int dst, int *out) {
    int len = 0, v = dst;
    while (v != -1) {
        out[len++] = v;
        if (v == src) break;
        v = prev[v];
    }
    if (len == 0 || out[len - 1] != src) return 0;
    for (int i = 0; i < len / 2; i++) { int t = out[i]; out[i] = out[len - 1 - i]; out[len - 1 - i] = t; }
    return len;
}
