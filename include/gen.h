/* gen.h - deterministic synthetic data generators (events, actions, graphs, ...) */
#ifndef GEN_H
#define GEN_H
#include "model.h"
#include "algos.h"

#define GEN_NORMAL   0   /* time ordered                    */
#define GEN_SHUFFLED 1   /* random order (sort input)       */
#define GEN_REVERSE  2   /* reverse time order (adversarial) */
#define GEN_EQUALTS  3   /* all timestamps equal (adversarial) */

void gen_events(EventList *out, long n, uint64_t seed, int mode);
void gen_actions(Action *a, int n, uint64_t seed);
void gen_tasks(long *s, long *f, int n, uint64_t seed);
/* nonneg directed connected graph; negative graph shares structure (potential trick, no neg cycles) */
void gen_graph(Graph *g, int n, int m, uint64_t seed, int equal_w);
void gen_graph_negative(Graph *neg, Graph *orig, double *pot, int n, int m, uint64_t seed);
void gen_undirected(Graph *g, int n, int m, uint64_t seed, int equal_w);
void gen_flow_net(FlowNet *f, int n, int m, long maxcap, uint64_t seed);
int  gen_bipartite(int nl, int nr, int m, uint64_t seed, int *eu, int *ev);   /* returns edge count */
void gen_knapsack(int *wt, long *val, int n, uint64_t seed, int correlated);
long *gen_longs(long n, uint64_t seed, int mode);  /* 0 random 1 sorted 2 reverse 3 equal; xmalloc'ed */

#endif
