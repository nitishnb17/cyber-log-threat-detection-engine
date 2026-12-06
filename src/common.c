#include "common.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#endif

typedef struct { size_t size; size_t pad; } MemHdr;
static size_t g_cur = 0, g_peak = 0;

void *xmalloc(size_t n) {
    MemHdr *h = (MemHdr *)malloc(sizeof(MemHdr) + n);
    if (!h) { fprintf(stderr, "fatal: out of memory (%zu bytes)\n", n); exit(2); }
    h->size = n;
    g_cur += n;
    if (g_cur > g_peak) g_peak = g_cur;
    return h + 1;
}
void *xcalloc(size_t count, size_t n) {
    if (count && n > (size_t)-1 / count) { fprintf(stderr, "fatal: size overflow\n"); exit(2); }
    size_t t = count * n;
    void *p = xmalloc(t);
    memset(p, 0, t);
    return p;
}
void xfree(void *p) {
    if (!p) return;
    MemHdr *h = (MemHdr *)p - 1;
    g_cur -= h->size;
    free(h);
}
void *xrealloc(void *p, size_t n) {
    if (!p) return xmalloc(n);
    MemHdr *h = (MemHdr *)p - 1;
    void *q = xmalloc(n);
    memcpy(q, p, h->size < n ? h->size : n);
    xfree(p);
    return q;
}
size_t mem_current(void) { return g_cur; }
size_t mem_peak(void) { return g_peak; }
void mem_reset_peak(void) { g_peak = g_cur; }

double now_ms(void) {
#ifdef _WIN32
    static LARGE_INTEGER freq;
    LARGE_INTEGER c;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / (double)freq.QuadPart;
#else
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
#endif
}
void probe_start(Probe *p) { p->base = g_cur; mem_reset_peak(); p->t0 = now_ms(); }
void probe_stop(Probe *p, AlgoStats *st) {
    double t1 = now_ms();
    st->time_ms = t1 - p->t0;
    st->peak_bytes = g_peak > p->base ? g_peak - p->base : 0;
}

static uint64_t g_rng = 88172645463325252ULL;
void rng_seed(uint64_t s) { g_rng = s * 0x9E3779B97F4A7C15ULL + 0x1234567ULL; }
uint64_t rng_next(void) {
    uint64_t z = (g_rng += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}
double rng_unit(void) { return (double)(rng_next() >> 11) / 9007199254740992.0; }
long rng_range(long lo, long hi) {
    if (hi <= lo) return lo;
    return lo + (long)(rng_next() % (uint64_t)(hi - lo + 1));
}

/* ---------------- result sets ---------------- */
void rs_add(ResultSet *rs, const char *sc, const char *task, const char *strat,
            const AlgoStats *st, const char *note) {
    if (rs->n == rs->cap) {
        rs->cap = rs->cap ? rs->cap * 2 : 64;
        rs->rows = (ResultRow *)realloc(rs->rows, (size_t)rs->cap * sizeof(ResultRow));
        if (!rs->rows) { fprintf(stderr, "fatal: out of memory\n"); exit(2); }
    }
    ResultRow *r = &rs->rows[rs->n++];
    snprintf(r->scenario, sizeof r->scenario, "%s", sc);
    snprintf(r->task, sizeof r->task, "%s", task);
    snprintf(r->strategy, sizeof r->strategy, "%s", strat);
    r->time_ms = st->time_ms;
    r->peak_bytes = st->peak_bytes;
    r->quality = st->quality;
    r->ok = st->ok;
    snprintf(r->note, sizeof r->note, "%s", note ? note : "");
}
void rs_free(ResultSet *rs) { free(rs->rows); rs->rows = NULL; rs->n = rs->cap = 0; }
int rs_all_ok(const ResultSet *rs) {
    for (int i = 0; i < rs->n; i++) if (!rs->rows[i].ok) return 0;
    return 1;
}
void rs_print(const ResultSet *rs, int from) {
    printf("%-36s %-30s %10s %11s %14s %3s  %s\n", "task", "strategy", "time(ms)", "peak(KB)", "quality", "ok", "note");
    for (int i = from; i < rs->n; i++) {
        const ResultRow *r = &rs->rows[i];
        printf("%-36.36s %-30.30s %10.3f %11.1f %14.4f %3s  %s\n", r->task, r->strategy, r->time_ms,
               (double)r->peak_bytes / 1024.0, r->quality, r->ok ? "yes" : "NO", r->note);
    }
}
int rs_export_csv(const ResultSet *rs, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "scenario,task,strategy,time_ms,peak_bytes,quality,correct,note\n");
    for (int i = 0; i < rs->n; i++) {
        const ResultRow *r = &rs->rows[i];
        fprintf(f, "%s,%s,%s,%.4f,%zu,%.6f,%d,\"%s\"\n", r->scenario, r->task, r->strategy, r->time_ms,
                r->peak_bytes, r->quality, r->ok, r->note);
    }
    fclose(f);
    return 0;
}
static void json_str(FILE *f, const char *s) {
    fputc('"', f);
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') { fputc('\\', f); fputc(*s, f); }
        else if ((unsigned char)*s < 32) fputc(' ', f);
        else fputc(*s, f);
    }
    fputc('"', f);
}
int rs_export_json(const ResultSet *rs, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "[\n");
    for (int i = 0; i < rs->n; i++) {
        const ResultRow *r = &rs->rows[i];
        fprintf(f, "  {\"scenario\":"); json_str(f, r->scenario);
        fprintf(f, ",\"task\":"); json_str(f, r->task);
        fprintf(f, ",\"strategy\":"); json_str(f, r->strategy);
        fprintf(f, ",\"time_ms\":%.4f,\"peak_bytes\":%zu,\"quality\":%.6f,\"correct\":%s,\"note\":",
                r->time_ms, r->peak_bytes, r->quality, r->ok ? "true" : "false");
        json_str(f, r->note);
        fprintf(f, "}%s\n", i + 1 < rs->n ? "," : "");
    }
    fprintf(f, "]\n");
    fclose(f);
    return 0;
}
