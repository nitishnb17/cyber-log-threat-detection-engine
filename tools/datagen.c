/* datagen.c - writes synthetic event logs as CSV.  usage: datagen <n> [seed] [normal|shuffled|reverse|equal] */
#include "gen.h"
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <n> [seed] [normal|shuffled|reverse|equal]\n", argv[0]); return 1; }
    long n = atol(argv[1]);
    unsigned long seed = argc > 2 ? strtoul(argv[2], NULL, 10) : 1;
    int mode = GEN_NORMAL;
    if (argc > 3) {
        if (!strcmp(argv[3], "shuffled")) mode = GEN_SHUFFLED;
        else if (!strcmp(argv[3], "reverse")) mode = GEN_REVERSE;
        else if (!strcmp(argv[3], "equal")) mode = GEN_EQUALTS;
        else if (strcmp(argv[3], "normal")) { fprintf(stderr, "unknown mode '%s'\n", argv[3]); return 1; }
    }
    if (n < 1 || n > 20000000) { fprintf(stderr, "n must be in 1..20000000\n"); return 1; }
    EventList l; gen_events(&l, n, seed, mode);
    save_events_csv(&l, stdout);
    el_free(&l);
    return 0;
}
