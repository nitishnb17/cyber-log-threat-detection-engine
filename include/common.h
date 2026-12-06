/* common.h - shared utilities: tracked memory, timing, RNG, result tables */
#ifndef COMMON_H
#define COMMON_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define INF_D 1e18

/* Consistent statistics record filled by every algorithm runner. */
typedef struct {
    double time_ms;     /* wall time of the measured region          */
    size_t peak_bytes;  /* peak extra heap bytes (tracked allocator) */
    double quality;     /* objective value / result size / ratio     */
    int    ok;          /* 1 = verified correct against an oracle    */
} AlgoStats;

/* Tracked allocator: every byte is counted so memory can be compared. */
void  *xmalloc(size_t n);
void  *xcalloc(size_t count, size_t n);
void  *xrealloc(void *p, size_t n);
void   xfree(void *p);
size_t mem_current(void);
size_t mem_peak(void);
void   mem_reset_peak(void);

/* Timing / measurement probe. */
double now_ms(void);
typedef struct { double t0; size_t base; } Probe;
void probe_start(Probe *p);
void probe_stop(Probe *p, AlgoStats *st);

/* Deterministic random numbers (splitmix64). */
void     rng_seed(uint64_t s);
uint64_t rng_next(void);
double   rng_unit(void);
long     rng_range(long lo, long hi);   /* inclusive */

/* Result table used by scenarios and benchmarks (CSV/JSON export). */
typedef struct {
    char   scenario[24];
    char   task[44];
    char   strategy[34];
    double time_ms;
    size_t peak_bytes;
    double quality;
    int    ok;
    char   note[96];
} ResultRow;
typedef struct { ResultRow *rows; int n, cap; } ResultSet;

void rs_add(ResultSet *rs, const char *scenario, const char *task, const char *strategy,
            const AlgoStats *st, const char *note);
void rs_print(const ResultSet *rs, int from);
int  rs_export_csv(const ResultSet *rs, const char *path);
int  rs_export_json(const ResultSet *rs, const char *path);
void rs_free(ResultSet *rs);
int  rs_all_ok(const ResultSet *rs);

#define TIMED(stp, call) do { Probe _pr; probe_start(&_pr); call; probe_stop(&_pr, (stp)); } while (0)

#endif
