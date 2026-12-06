/* match.c - maximum bipartite matching (augmenting paths) and a flow-based oracle */
#include "algos.h"
#include "common.h"
#include <string.h>

typedef struct { const int *start, *adj; int *match_r; char *vis; } KCtx;
static int kuhn(KCtx *k, int u, int *match_l) {
    for (int i = k->start[u]; i < k->start[u + 1]; i++) {
        int v = k->adj[i];
        if (k->vis[v]) continue;
        k->vis[v] = 1;
        if (k->match_r[v] < 0 || kuhn(k, k->match_r[v], match_l)) { k->match_r[v] = u; match_l[u] = v; return 1; }
    }
    return 0;
}
int bipartite_matching(int nl, int nr, const int *eu, const int *ev, int m, int *match_l) {
    int *start = (int *)xcalloc((size_t)nl + 2, sizeof(int)), *adj = (int *)xmalloc((size_t)(m + 1) * sizeof(int));
    for (int i = 0; i < m; i++) start[eu[i] + 1]++;
    for (int i = 0; i < nl; i++) start[i + 1] += start[i];
    int *fill = (int *)xmalloc((size_t)(nl + 1) * sizeof(int));
    memcpy(fill, start, (size_t)(nl + 1) * sizeof(int));
    for (int i = 0; i < m; i++) adj[fill[eu[i]]++] = ev[i];
    int *match_r = (int *)xmalloc((size_t)(nr + 1) * sizeof(int));
    for (int i = 0; i < nr; i++) match_r[i] = -1;
    char *vis = (char *)xmalloc((size_t)nr + 1);
    for (int i = 0; i < nl; i++) match_l[i] = -1;
    KCtx k = {start, adj, match_r, vis};
    int res = 0;
    for (int u = 0; u < nl; u++) {
        memset(vis, 0, (size_t)nr + 1);
        if (kuhn(&k, u, match_l)) res++;
    }
    xfree(start); xfree(adj); xfree(fill); xfree(match_r); xfree(vis);
    return res;
}
int matching_via_flow(int nl, int nr, const int *eu, const int *ev, int m) {
    FlowNet f; flow_init(&f, nl + nr + 2);
    int s = nl + nr, t = s + 1;
    for (int i = 0; i < nl; i++) flow_add_edge(&f, s, i, 1);
    for (int j = 0; j < nr; j++) flow_add_edge(&f, nl + j, t, 1);
    for (int i = 0; i < m; i++) flow_add_edge(&f, eu[i], nl + ev[i], 1);
    long r = ford_fulkerson(&f, s, t);
    flow_free(&f);
    return (int)r;
}
