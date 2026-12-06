/* scenarios.h - the three demonstration scenarios */
#ifndef SCENARIOS_H
#define SCENARIOS_H
#include "common.h"

/* which: 1 normal, 2 constraint shock, 3 large-data stress. size = event count (0 = default). */
int scenario_run(int which, long size, ResultSet *rs);
int bench_run(const char *family_or_all, const char *cls, ResultSet *rs);   /* cls: small|medium|large|adversarial|all */

#endif
