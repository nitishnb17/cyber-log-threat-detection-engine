/* bench.c - benchmark runner: every algorithm on small / medium / large / adversarial inputs */
#include "scenarios.h"
#include "registry.h"
#include <stdlib.h>
#include <string.h>

static const char *CLS[4] = {"small", "medium", "large", "adversarial"};

static int cmp_stats_time(const void *a, const void *b) {
    double x = ((const AlgoStats *)a)->time_ms, y = ((const AlgoStats *)b)->time_ms;
    return (x > y) - (x < y);
}

int bench_run(const char *what, const char *cls, ResultSet *rs) {
    int n, bad = 0, start = rs->n;
    const AlgoEntry *t = algo_table(&n);
    int found = 0;
    for (int c = 0; c < 4; c++) {
        if (strcmp(cls, "all") && strcmp(cls, CLS[c])) continue;
        for (int i = 0; i < n; i++) {
            if (strcmp(what, "all") && strcmp(what, t[i].family) && strcmp(what, t[i].name)) continue;
            found = 1;
            AlgoStats runs[3]; char note[96] = ""; int reps = 0;
            for (int r = 0; r < 3; r++) {
                memset(&runs[r], 0, sizeof runs[r]);
                t[i].run(t[i].sz[c], c == 3, 12345, &runs[r], note);
                reps++;
                if (runs[r].time_ms > 300.0 || !runs[r].ok) break;          /* slow or failing: one run is enough */
            }
            AlgoStats med = runs[reps - 1];
            if (reps == 3) { AlgoStats tmp[3]; memcpy(tmp, runs, sizeof tmp); qsort(tmp, 3, sizeof(AlgoStats), cmp_stats_time); med = tmp[1]; med.ok = runs[0].ok && runs[1].ok && runs[2].ok; }
            char sc[24]; snprintf(sc, sizeof sc, "bench-%s", CLS[c]);
            char nt[96]; snprintf(nt, sizeof nt, "n=%ld; %.60s", t[i].sz[c], note);
            rs_add(rs, sc, t[i].family, t[i].name, &med, nt);
            if (!med.ok) bad++;
        }
    }
    if (!found) { fprintf(stderr, "no algorithm or family named '%s' (try: engine list)\n", what); return 2; }
    rs_print(rs, start);
    printf("\n%d benchmark rows, %d failed verification\n", rs->n - start, bad);
    return bad ? 1 : 0;
}
