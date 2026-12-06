/* registry.h - uniform runner interface for every algorithm (CLI, benchmarks, tests) */
#ifndef REGISTRY_H
#define REGISTRY_H
#include "common.h"

/* Builds an instance of size n (adv=1: adversarial), runs the algorithm,
   verifies against an oracle, fills stats. Returns 0 on success. */
typedef int (*RunFn)(long n, int adv, uint64_t seed, AlgoStats *st, char *note);

typedef struct {
    const char *name;
    const char *family;
    const char *desc;
    RunFn       run;
    long        sz[4];   /* small, medium, large, adversarial sizes */
} AlgoEntry;

const AlgoEntry *algo_table(int *count);
const AlgoEntry *algo_find(const char *name);

#endif
