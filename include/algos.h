/* algos.h - reusable algorithm library (all mandatory syllabus items) */
#ifndef ALGOS_H
#define ALGOS_H
#include <stddef.h>
#include <stdint.h>

typedef int (*CmpFn)(const void *, const void *);

/* ---- sort.c : brief point 3 ---- */
void merge_sort(void *base, size_t n, size_t sz, CmpFn cmp);              /* stable, O(n log n)        */
void quick_sort(void *base, size_t n, size_t sz, CmpFn cmp);              /* random pivot, 3-way       */
void quick_sort_first_pivot(void *base, size_t n, size_t sz, CmpFn cmp);  /* classic, O(n^2) worst     */
int  is_sorted_arr(const void *base, size_t n, size_t sz, CmpFn cmp);
int  cmp_long(const void *a, const void *b);

/* ---- search.c : brief point 3 ---- */
long   binary_search_iter(const long *a, size_t n, long key);   /* index or -1 */
long   binary_search_rec(const long *a, size_t n, long key);
size_t lower_bound_long(const long *a, size_t n, long key);     /* first i with a[i] >= key */
size_t upper_bound_long(const long *a, size_t n, long key);     /* first i with a[i] >  key */
typedef struct { long key; size_t idx; } KeyIdx;
typedef struct { KeyIdx *e; size_t n; } Index;                  /* domain-specific index    */
void   index_build(Index *ix, const long *keys, size_t n);
void   index_free(Index *ix);
size_t index_range(const Index *ix, long lo, long hi, size_t *first); /* count of keys in [lo,hi] */

/* ---- divide.c : brief point 4 ---- */
int64_t  max_subarray_dc(const int64_t *a, size_t n, size_t *lo, size_t *hi);
int64_t  max_subarray_kadane(const int64_t *a, size_t n, size_t *lo, size_t *hi);
uint64_t mul_mod(uint64_t a, uint64_t b, uint64_t m);
uint64_t pow_mod(uint64_t b, uint64_t e, uint64_t m);
int      celebrity(const unsigned char *knows, int n);            /* O(n), -1 if none */
int      celebrity_bruteforce(const unsigned char *knows, int n); /* O(n^2)           */
void     matmul_classical(const double *A, const double *B, double *C, int n);
void     matmul_strassen(const double *A, const double *B, double *C, int n);

/* ---- greedy.c : brief point 5 ---- */
int activity_selection(const long *s, const long *f, int n, int *sel);   /* returns count   */
int interval_partition(const long *s, const long *f, int n, int *room);  /* returns rooms   */
typedef struct {
    int lc[512], rc[512], sym[512], root, nodes;
    char *code[256];
    int  nsym;
} HuffTable;
int    huffman_build(HuffTable *t, const unsigned char *text, size_t n);
char  *huffman_encode(const HuffTable *t, const unsigned char *text, size_t n, size_t *nbits);
size_t huffman_decode(const HuffTable *t, const char *bits, size_t nbits, unsigned char *out);
void   huffman_free(HuffTable *t);

/* ---- graph.c : brief points 5 and 6 ---- */
typedef struct { int n, m, cap; int *head, *next, *to, *from; double *w; } Graph;
void graph_init(Graph *g, int n);
void graph_free(Graph *g);
void graph_add_edge(Graph *g, int u, int v, double w);
void graph_add_undirected(Graph *g, int u, int v, double w);
int  dijkstra(const Graph *g, int src, double *dist, int *prev);        /* 0 if negative edge   */
int  bellman_ford(const Graph *g, int src, double *dist, int *prev);    /* 0 if negative cycle  */
void floyd_warshall(const Graph *g, double *dist);                      /* dist is n*n          */
double prim_mst(const Graph *g, int *connected);
double kruskal_mst(const Graph *g, int *connected);
int  path_extract(const int *prev, int src, int dst, int *out);         /* returns length or 0  */

/* ---- dp.c : brief point 6 ---- */
long   knapsack_dp(const int *wt, const long *val, int n, int cap, int *chosen);
long   knapsack_greedy(const int *wt, const long *val, int n, int cap, int *chosen);
long   matrix_chain(const long *dims, int n, char *paren, size_t plen);  /* n matrices, dims n+1 */
int    lcs(const char *a, const char *b, char *out);                     /* returns length       */
double optimal_bst(const double *p, int n);
double tsp_dp(const double *d, int n, int *tour);                        /* n <= 16 */

/* ---- backtrack.c / bnb.c : brief point 7 ---- */
long nqueens_count(int n);
int  nqueens_first(int n, int *col);
int  subset_sum_bt(const long *a, int n, long target, int *chosen);
typedef enum { BNB_FIFO = 0, BNB_LIFO = 1, BNB_LEAST_COST = 2 } BnbMode;
typedef struct { long nodes; int truncated; } BnbStats;
const char *bnb_name(BnbMode m);
long   knapsack_bnb(const int *wt, const long *val, int n, int cap, BnbMode m, int *chosen, BnbStats *st);
double tsp_bnb(const double *d, int n, BnbMode m, int *tour, BnbStats *st);

/* ---- flow.c / match.c : brief point 8 ---- */
typedef struct { int n, m, cap; int *head, *next, *to; long *c, *c0; long augmentations; } FlowNet;
void flow_init(FlowNet *f, int n);
void flow_free(FlowNet *f);
void flow_add_edge(FlowNet *f, int u, int v, long cap);
void flow_reset(FlowNet *f);
long ford_fulkerson(FlowNet *f, int s, int t);   /* DFS augmenting paths */
long edmonds_karp(FlowNet *f, int s, int t);     /* BFS augmenting paths */
long flow_mincut(const FlowNet *f, int s);       /* cut capacity (after a max-flow run) */
int  bipartite_matching(int nl, int nr, const int *eu, const int *ev, int m, int *match_l);
int  matching_via_flow(int nl, int nr, const int *eu, const int *ev, int m);

/* ---- numtheory.c / strmatch.c : brief point 9 ---- */
long gcd_l(long a, long b);
long ext_gcd(long a, long b, long *x, long *y);
int  crt(const long *rem, const long *mod, int n, long *x, long *M);   /* 1 if solvable */
long naive_search(const char *t, size_t n, const char *p, size_t m, long *pos, long maxpos);
long rabin_karp(const char *t, size_t n, const char *p, size_t m, long *pos, long maxpos);
long automaton_search(const char *t, size_t n, const char *p, size_t m, long *pos, long maxpos);
long kmp_search(const char *t, size_t n, const char *p, size_t m, long *pos, long maxpos);

#endif
