/* cli.c - command-line interface: interactive menu and scripted sub-commands */
#include "cli.h"
#include "algos.h"
#include "common.h"
#include "detect.h"
#include "gen.h"
#include "model.h"
#include "registry.h"
#include "scenarios.h"
#include <stdlib.h>
#include <string.h>

typedef struct { EventList ev; int loaded, sorted; AlertList al; ResultSet rs; } State;

static int cmp_ev_ts(const void *a, const void *b) {
    long x = ((const Event *)a)->ts, y = ((const Event *)b)->ts;
    return (x > y) - (x < y);
}
static const char *opt(int argc, char **argv, const char *name) {
    for (int i = 0; i + 1 < argc; i++) if (!strcmp(argv[i], name)) return argv[i + 1];
    return NULL;
}
static int has(int argc, char **argv, const char *name) {
    for (int i = 0; i < argc; i++) if (!strcmp(argv[i], name)) return 1;
    return 0;
}

static void usage(void) {
    printf(
        "Cybersecurity Log Threat Detection Engine (C17)\n\n"
        "usage: engine [command] [options]\n"
        "  (no command) | menu            interactive menu\n"
        "  list                           list every algorithm in the library\n"
        "  gen <n> [--seed S] [--mode normal|shuffled|reverse|equal] [--out file]\n"
        "                                 write a synthetic event log (CSV)\n"
        "  detect <file|-> [--strict] [--csv f] [--json f]\n"
        "                                 load events (CSV or stdin '-') and print explainable alerts\n"
        "  algo <name> [n] [--adv]        run one algorithm on a generated instance and verify it\n"
        "  scenario <1|2|3|all> [--size N] [--csv f] [--json f]\n"
        "                                 run the demonstration scenarios (1 normal, 2 shock, 3 stress)\n"
        "  bench [family|name|all] [small|medium|large|adversarial|all] [--csv f] [--json f]\n"
        "                                 benchmark runner\n"
        "  help                           this text\n\n"
        "exit codes: 0 ok, 1 usage, 2 input/IO error, 3 invalid rows with --strict, 4 verification failure\n");
}

static void export_results(const ResultSet *rs, const char *csv, const char *json) {
    if (csv) printf("%s results CSV: %s\n", rs_export_csv(rs, csv) == 0 ? "wrote" : "FAILED to write", csv);
    if (json) printf("%s results JSON: %s\n", rs_export_json(rs, json) == 0 ? "wrote" : "FAILED to write", json);
}

static void list_algos(void) {
    int n; const AlgoEntry *t = algo_table(&n);
    printf("%-26s %-15s %s\n", "name", "family", "description");
    for (int i = 0; i < n; i++) printf("%-26s %-15s %s\n", t[i].name, t[i].family, t[i].desc);
    printf("\n%d algorithms. Run one with: engine algo <name> [n] [--adv]\n", n);
}

/* ---- loading / detection ---- */
static int load_path(State *s, const char *path, int strict) {
    FILE *f = !strcmp(path, "-") ? stdin : fopen(path, "r");
    if (!f) { fprintf(stderr, "error: cannot open '%s'\n", path); return 2; }
    if (s->loaded) el_free(&s->ev);
    LoadReport rep;
    int rc = load_events(f, &s->ev, &rep);
    if (f != stdin) fclose(f);
    if (rc == ERR_FORMAT || rc == ERR_EMPTY || rc == ERR_IO) {
        fprintf(stderr, "error: %s (%s)\n", err_name(rc), rep.nerr ? rep.err[0] : "no valid rows");
        s->loaded = 0;
        return 2;
    }
    printf("loaded %ld valid events from %s (%ld rows read, %ld rejected)\n", rep.valid, !strcmp(path, "-") ? "stdin" : path, rep.total, rep.invalid);
    for (int i = 0; i < rep.nerr; i++) printf("  rejected %s\n", rep.err[i]);
    if (rep.invalid > rep.nerr) printf("  ... %ld more rejected rows\n", rep.invalid - rep.nerr);
    s->loaded = 1; s->sorted = 0;
    return (strict && rep.invalid > 0) ? 3 : 0;
}
static void ensure_sorted(State *s) {
    if (!s->loaded || s->sorted) return;
    if (!is_sorted_arr(s->ev.ev, s->ev.n, sizeof(Event), cmp_ev_ts)) {
        merge_sort(s->ev.ev, s->ev.n, sizeof(Event), cmp_ev_ts);
        printf("events were not in time order: sorted by timestamp with merge sort\n");
    }
    s->sorted = 1;
}
static int run_detection(State *s, int show) {
    if (!s->loaded) { printf("no data loaded: load a CSV or generate events first\n"); return 2; }
    ensure_sorted(s);
    al_free(&s->al); al_init(&s->al);
    SigList sigs = sig_default(); DetectConfig cfg; detect_default(&cfg);
    AlgoStats st; int n;
    TIMED(&st, n = detect_run(&s->ev, &sigs, &cfg, &s->al));
    static const char *R[] = {"BRUTE_FORCE", "SUCCESS_AFTER_FAILS", "SIGNATURE", "BURST"};
    printf("\n%zu events analysed in %.2f ms -> %d alerts (", s->ev.n, st.time_ms, n);
    for (int i = 0; i < 4; i++) printf("%s%s=%d", i ? ", " : "", R[i], alerts_count_rule(&s->al, R[i]));
    printf(")\n\n");
    for (int i = 0; i < n && i < show; i++) alert_print(&s->al.a[i], stdout);
    if (n > show) printf("... %d more alerts (use --csv / --json to export all)\n", n - show);
    sig_free(&sigs);
    return 0;
}

static int cmd_detect(int argc, char **argv, State *s) {
    if (argc < 3) { usage(); return 1; }
    int rc = load_path(s, argv[2], has(argc, argv, "--strict"));
    if (rc) return rc;
    run_detection(s, 20);
    const char *c = opt(argc, argv, "--csv"), *j = opt(argc, argv, "--json");
    if (c) printf("%s alerts CSV: %s\n", alerts_export_csv(&s->al, c) == 0 ? "wrote" : "FAILED to write", c);
    if (j) printf("%s alerts JSON: %s\n", alerts_export_json(&s->al, j) == 0 ? "wrote" : "FAILED to write", j);
    return 0;
}
static int cmd_gen(int argc, char **argv) {
    if (argc < 3) { usage(); return 1; }
    long n = atol(argv[2]);
    if (n < 1 || n > 20000000) { fprintf(stderr, "error: n must be 1..20000000\n"); return 1; }
    const char *seed = opt(argc, argv, "--seed"), *mode = opt(argc, argv, "--mode"), *out = opt(argc, argv, "--out");
    int m = GEN_NORMAL;
    if (mode) { if (!strcmp(mode, "shuffled")) m = GEN_SHUFFLED; else if (!strcmp(mode, "reverse")) m = GEN_REVERSE; else if (!strcmp(mode, "equal")) m = GEN_EQUALTS; else if (strcmp(mode, "normal")) { fprintf(stderr, "error: unknown mode\n"); return 1; } }
    EventList l; gen_events(&l, n, seed ? strtoul(seed, NULL, 10) : 1, m);
    FILE *f = out ? fopen(out, "w") : stdout;
    if (!f) { fprintf(stderr, "error: cannot write '%s'\n", out); el_free(&l); return 2; }
    save_events_csv(&l, f);
    if (out) { fclose(f); fprintf(stderr, "wrote %zu events to %s\n", l.n, out); }
    el_free(&l);
    return 0;
}
static int cmd_algo(int argc, char **argv) {
    if (argc < 3) { usage(); return 1; }
    const AlgoEntry *e = algo_find(argv[2]);
    if (!e) { fprintf(stderr, "error: unknown algorithm '%s' (try: engine list)\n", argv[2]); return 1; }
    int adv = has(argc, argv, "--adv");
    long n = (argc > 3 && argv[3][0] != '-') ? atol(argv[3]) : e->sz[adv ? 3 : 1];
    AlgoStats st = {0}; char note[96] = "";
    e->run(n, adv, 12345, &st, note);
    printf("%s  (%s)\n  input     : n=%ld%s\n  time      : %.3f ms\n  peak mem  : %.1f KB\n  quality   : %.4f\n  verified  : %s\n  note      : %s\n",
           e->name, e->desc, n, adv ? " (adversarial)" : "", st.time_ms, (double)st.peak_bytes / 1024.0, st.quality, st.ok ? "yes (matches oracle)" : "NO - MISMATCH", note);
    return st.ok ? 0 : 4;
}
static int cmd_scenario(int argc, char **argv, State *s) {
    if (argc < 3) { usage(); return 1; }
    int which = !strcmp(argv[2], "all") ? 0 : atoi(argv[2]);
    if (which < 0 || which > 3 || (which == 0 && strcmp(argv[2], "all"))) { fprintf(stderr, "error: scenario must be 1, 2, 3 or all\n"); return 1; }
    const char *sz = opt(argc, argv, "--size");
    int rc = scenario_run(which, sz ? atol(sz) : 0, &s->rs);
    export_results(&s->rs, opt(argc, argv, "--csv"), opt(argc, argv, "--json"));
    return rc ? 4 : 0;
}
static int cmd_bench(int argc, char **argv, State *s) {
    const char *what = "all", *cls = "all";
    int k = 0;
    for (int i = 2; i < argc; i++) {
        if (argv[i][0] == '-') { i++; continue; }
        if (k == 0) what = argv[i]; else if (k == 1) cls = argv[i];
        k++;
    }
    if (k == 1 && (!strcmp(what, "small") || !strcmp(what, "medium") || !strcmp(what, "large") || !strcmp(what, "adversarial"))) { cls = what; what = "all"; }
    int rc = bench_run(what, cls, &s->rs);
    export_results(&s->rs, opt(argc, argv, "--csv"), opt(argc, argv, "--json"));
    return rc == 1 ? 4 : rc;
}

/* ---- interactive menu ---- */
static void readline_prompt(const char *prompt, char *buf, size_t n) {
    printf("%s", prompt); fflush(stdout);
    if (!fgets(buf, (int)n, stdin)) { buf[0] = 0; return; }
    buf[strcspn(buf, "\r\n")] = 0;
}
static int menu(State *s) {
    char line[256], a[256];
    for (;;) {
        printf("\n=== Cybersecurity Log Threat Detection Engine ===\n"
               " 1) Load events from CSV file        6) Run benchmarks\n"
               " 2) Generate synthetic events        7) Export last results (CSV/JSON)\n"
               " 3) Run detection (explainable)      8) Export last alerts (CSV/JSON)\n"
               " 4) Run one algorithm                9) List algorithms\n"
               " 5) Run a scenario (1 / 2 / 3)       0) Exit\n");
        if (s->loaded) printf(" [data: %zu events loaded%s]\n", s->ev.n, s->al.n ? ", alerts available" : "");
        readline_prompt("choice> ", line, sizeof line);
        if (!line[0] && feof(stdin)) return 0;
        switch (atoi(line)) {
        case 1: readline_prompt("CSV path (or - for stdin)> ", a, sizeof a); if (a[0]) load_path(s, a, 0); break;
        case 2: { readline_prompt("number of events [20000]> ", a, sizeof a); long n = a[0] ? atol(a) : 20000;
                  if (n < 1 || n > 5000000) { printf("n must be 1..5000000\n"); break; }
                  if (s->loaded) el_free(&s->ev);
                  gen_events(&s->ev, n, 1, GEN_SHUFFLED); s->loaded = 1; s->sorted = 0;
                  printf("generated %zu events (arrival order shuffled)\n", s->ev.n); break; }
        case 3: run_detection(s, 10); break;
        case 4: { list_algos(); readline_prompt("algorithm name> ", a, sizeof a);
                  const AlgoEntry *e = algo_find(a);
                  if (!e) { printf("unknown algorithm\n"); break; }
                  char nb[64]; readline_prompt("size n (blank = medium)> ", nb, sizeof nb);
                  char ab[16]; readline_prompt("adversarial input? (y/N)> ", ab, sizeof ab);
                  int adv = (ab[0] == 'y' || ab[0] == 'Y');
                  long n = nb[0] ? atol(nb) : e->sz[adv ? 3 : 1];
                  AlgoStats st = {0}; char note[96] = "";
                  e->run(n, adv, 12345, &st, note);
                  printf("time %.3f ms, peak %.1f KB, quality %.4f, verified: %s\n%s\n", st.time_ms, (double)st.peak_bytes / 1024.0, st.quality, st.ok ? "yes" : "NO", note);
                  rs_add(&s->rs, "menu", e->family, e->name, &st, note); break; }
        case 5: readline_prompt("scenario 1, 2, 3 or all> ", a, sizeof a);
                if (!strcmp(a, "all") || (a[0] >= '1' && a[0] <= '3' && !a[1])) scenario_run(!strcmp(a, "all") ? 0 : atoi(a), 0, &s->rs);
                else printf("choose 1, 2, 3 or all\n");
                break;
        case 6: { char f[64], c[64];
                  readline_prompt("family or name (blank = all)> ", f, sizeof f);
                  readline_prompt("class small|medium|large|adversarial (blank = small)> ", c, sizeof c);
                  bench_run(f[0] ? f : "all", c[0] ? c : "small", &s->rs); break; }
        case 7: { if (!s->rs.n) { printf("no results yet\n"); break; }
                  readline_prompt("file name ending in .csv or .json> ", a, sizeof a);
                  size_t l = strlen(a);
                  if (l > 5 && !strcmp(a + l - 5, ".json")) printf("%s\n", rs_export_json(&s->rs, a) == 0 ? "written" : "write failed");
                  else if (l > 4 && !strcmp(a + l - 4, ".csv")) printf("%s\n", rs_export_csv(&s->rs, a) == 0 ? "written" : "write failed");
                  else printf("file name must end in .csv or .json\n");
                  break; }
        case 8: { if (!s->al.n) { printf("no alerts yet: run detection first\n"); break; }
                  readline_prompt("file name ending in .csv or .json> ", a, sizeof a);
                  size_t l = strlen(a);
                  if (l > 5 && !strcmp(a + l - 5, ".json")) printf("%s\n", alerts_export_json(&s->al, a) == 0 ? "written" : "write failed");
                  else if (l > 4 && !strcmp(a + l - 4, ".csv")) printf("%s\n", alerts_export_csv(&s->al, a) == 0 ? "written" : "write failed");
                  else printf("file name must end in .csv or .json\n");
                  break; }
        case 9: list_algos(); break;
        case 0: if (line[0] == '0') return 0; /* fall through */
        default: printf("please enter a number from the menu\n");
        }
    }
}

int cli_main(int argc, char **argv) {
    State s; memset(&s, 0, sizeof s);
    al_init(&s.al); el_init(&s.ev);
    int rc;
    const char *cmd = argc > 1 ? argv[1] : "menu";
    if (!strcmp(cmd, "menu")) rc = menu(&s);
    else if (!strcmp(cmd, "list")) { list_algos(); rc = 0; }
    else if (!strcmp(cmd, "gen")) rc = cmd_gen(argc, argv);
    else if (!strcmp(cmd, "detect")) rc = cmd_detect(argc, argv, &s);
    else if (!strcmp(cmd, "algo")) rc = cmd_algo(argc, argv);
    else if (!strcmp(cmd, "scenario")) rc = cmd_scenario(argc, argv, &s);
    else if (!strcmp(cmd, "bench")) rc = cmd_bench(argc, argv, &s);
    else if (!strcmp(cmd, "help") || !strcmp(cmd, "--help") || !strcmp(cmd, "-h")) { usage(); rc = 0; }
    else { fprintf(stderr, "unknown command '%s'\n\n", cmd); usage(); rc = 1; }
    if (s.loaded) el_free(&s.ev);
    al_free(&s.al); rs_free(&s.rs);
    return rc;
}
