/* detect.c - rule-based detection with explainable alerts.
   Uses: merge sort (index), KMP (signatures), maximum subarray (burst), binary search (evidence). */
#include "detect.h"
#include "algos.h"
#include "common.h"
#include <string.h>

void detect_default(DetectConfig *c) {
    c->fail_threshold = 5; c->window_s = 60; c->saf_min_fails = 4;
    c->burst_bucket_s = 60; c->burst_factor = 5;
}

static void al_push(AlertList *l, const Alert *a) {
    if (l->n == l->cap) { l->cap = l->cap ? l->cap * 2 : 32; l->a = (Alert *)xrealloc(l->a, (size_t)l->cap * sizeof(Alert)); }
    l->a[l->n++] = *a;
}
static void mk(Alert *a, const char *rule, int sev, const Event *e, long ts0, long ts1) {
    memset(a, 0, sizeof *a);
    snprintf(a->rule, sizeof a->rule, "%s", rule);
    a->severity = sev; a->ip = e->ip; a->host = e->host; a->ts_start = ts0; a->ts_end = ts1;
}
static int cmp_alert(const void *x, const void *y) {
    const Alert *a = (const Alert *)x, *b = (const Alert *)y;
    if (a->severity != b->severity) return b->severity - a->severity;           /* higher severity first */
    if (a->ts_start != b->ts_start) return (a->ts_start > b->ts_start) - (a->ts_start < b->ts_start);
    return strcmp(a->rule, b->rule);
}

int detect_run(const EventList *evl, const SigList *sigs, const DetectConfig *cfg, AlertList *out) {
    const Event *ev = evl->ev;
    size_t n = evl->n;
    int first = out->n;
    if (n == 0) return 0;
    char ipbuf[16];

    /* index of events by source IP (stable merge sort keeps time order inside each IP) */
    long *keys = (long *)xmalloc(n * sizeof(long));
    for (size_t i = 0; i < n; i++) keys[i] = (long)ev[i].ip;
    Index ix; index_build(&ix, keys, n);
    xfree(keys);

    size_t *f = (size_t *)xmalloc(n * sizeof(size_t));      /* scratch: failed-login event indices of one IP */
    size_t g0 = 0;
    while (g0 < n) {
        size_t g1 = g0;
        while (g1 < n && ix.e[g1].key == ix.e[g0].key) g1++;
        size_t ft = 0, h_bf = 0, h_saf = 0;
        for (size_t k = g0; k < g1; k++) {
            size_t i = ix.e[k].idx;
            const Event *e = &ev[i];
            if (e->type != EV_LOGIN) continue;
            if (e->status == ST_FAIL) {
                f[ft++] = i;
                while (e->ts - ev[f[h_bf]].ts > cfg->window_s) h_bf++;
                if ((int)(ft - h_bf) >= cfg->fail_threshold) {            /* brute force */
                    Alert a; mk(&a, "BRUTE_FORCE", SEV_HIGH, e, ev[f[h_bf]].ts, e->ts);
                    size_t cnt = ft - h_bf, from = cnt > 8 ? ft - 8 : h_bf;
                    for (size_t q = from; q < ft; q++) a.evid[a.nev++] = ev[f[q]].id;
                    ip_format(e->ip, ipbuf);
                    snprintf(a.reason, sizeof a.reason, "%zu failed logins from %s within %ld s (threshold %d in %ld s)",
                             cnt, ipbuf, e->ts - ev[f[h_bf]].ts, cfg->fail_threshold, cfg->window_s);
                    al_push(out, &a);
                    h_bf = ft;                                              /* reset to avoid duplicate alerts */
                }
            } else {
                while (h_saf < ft && e->ts - ev[f[h_saf]].ts > cfg->window_s) h_saf++;
                if ((int)(ft - h_saf) >= cfg->saf_min_fails) {              /* success after failures */
                    Alert a; mk(&a, "SUCCESS_AFTER_FAILS", SEV_CRITICAL, e, ev[f[h_saf]].ts, e->ts);
                    size_t cnt = ft - h_saf, from = cnt > 7 ? ft - 7 : h_saf;
                    for (size_t q = from; q < ft; q++) a.evid[a.nev++] = ev[f[q]].id;
                    a.evid[a.nev++] = e->id;
                    ip_format(e->ip, ipbuf);
                    snprintf(a.reason, sizeof a.reason, "successful login for '%s' from %s after %zu failures in %ld s",
                             e->user, ipbuf, cnt, cfg->window_s);
                    al_push(out, &a);
                    h_saf = ft;
                }
            }
        }
        g0 = g1;
    }
    xfree(f);
    index_free(&ix);

    /* signature hits (KMP over each event message) */
    if (sigs) {
        for (size_t i = 0; i < n; i++) {
            size_t ml = strlen(ev[i].msg);
            if (ml < 4) continue;
            for (int s = 0; s < sigs->n; s++) {
                if (kmp_search(ev[i].msg, ml, sigs->s[s].pat, strlen(sigs->s[s].pat), NULL, 0) > 0) {
                    Alert a; mk(&a, "SIGNATURE", sigs->s[s].severity, &ev[i], ev[i].ts, ev[i].ts);
                    a.evid[a.nev++] = ev[i].id;
                    ip_format(ev[i].ip, ipbuf);
                    snprintf(a.reason, sizeof a.reason, "signature \"%s\" found in message from %s: %.40s", sigs->s[s].pat, ipbuf, ev[i].msg);
                    al_push(out, &a);
                }
            }
        }
    }

    /* traffic burst: maximum subarray over (bucket count - mean), scaled by number of buckets */
    long tmin = ev[0].ts, tmax = ev[0].ts;
    for (size_t i = 1; i < n; i++) { if (ev[i].ts < tmin) tmin = ev[i].ts; if (ev[i].ts > tmax) tmax = ev[i].ts; }
    long nb = (tmax - tmin) / cfg->burst_bucket_s + 1;
    if (nb >= 8) {
        int64_t *cnt = (int64_t *)xcalloc((size_t)nb, sizeof(int64_t));
        for (size_t i = 0; i < n; i++) cnt[(ev[i].ts - tmin) / cfg->burst_bucket_s]++;
        int64_t total = (int64_t)n;
        for (long b = 0; b < nb; b++) cnt[b] = cnt[b] * nb - total;
        size_t lo, hi;
        int64_t best = max_subarray_dc(cnt, (size_t)nb, &lo, &hi);
        if (best > (int64_t)cfg->burst_factor * total) {
            long t0 = tmin + (long)lo * cfg->burst_bucket_s, t1 = tmin + ((long)hi + 1) * cfg->burst_bucket_s;
            Alert a; mk(&a, "BURST", SEV_MEDIUM, &ev[0], t0, t1);
            a.ip = 0; a.host = -1;
            long *ts = (long *)xmalloc(n * sizeof(long));
            for (size_t i = 0; i < n; i++) ts[i] = ev[i].ts;               /* events are sorted by time */
            size_t a0 = lower_bound_long(ts, n, t0), a1 = upper_bound_long(ts, n, t1 - 1);
            for (size_t i = a0; i < a1 && a.nev < 8; i++) a.evid[a.nev++] = ev[i].id;
            snprintf(a.reason, sizeof a.reason, "traffic burst: %zu events in %ld s, about %ld above the normal rate for that period",
                     a1 - a0, t1 - t0, (long)(best / (int64_t)nb));
            xfree(ts);
            al_push(out, &a);
        }
        xfree(cnt);
    }

    /* prioritise: severity first, then time (merge sort), then number the alerts */
    merge_sort(out->a + first, (size_t)(out->n - first), sizeof(Alert), cmp_alert);
    for (int i = first; i < out->n; i++) out->a[i].id = i + 1;
    return out->n - first;
}

void alert_print(const Alert *a, FILE *f) {
    char ip[16] = "-";
    if (a->ip) ip_format(a->ip, ip);
    fprintf(f, "ALERT #%d  severity=%s  rule=%s  ip=%s  host=%d\n", a->id, sev_name(a->severity), a->rule, ip, a->host);
    fprintf(f, "  reason  : %s\n  window  : %ld - %ld\n  evidence: ", a->reason, a->ts_start, a->ts_end);
    for (int i = 0; i < a->nev; i++) fprintf(f, "%s%ld", i ? ", " : "", a->evid[i]);
    fprintf(f, "%s\n", a->nev == 8 ? ", ..." : "");
}
int alerts_count_rule(const AlertList *l, const char *rule) {
    int c = 0;
    for (int i = 0; i < l->n; i++) if (!strcmp(l->a[i].rule, rule)) c++;
    return c;
}
static void jesc(FILE *f, const char *s) {
    for (; *s; s++) { if (*s == '"' || *s == '\\') fputc('\\', f); if ((unsigned char)*s >= 32) fputc(*s, f); }
}
int alerts_export_csv(const AlertList *l, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "id,rule,severity,ip,host,ts_start,ts_end,evidence_ids,reason\n");
    for (int i = 0; i < l->n; i++) {
        const Alert *a = &l->a[i];
        char ip[16] = "-"; if (a->ip) ip_format(a->ip, ip);
        fprintf(f, "%d,%s,%s,%s,%d,%ld,%ld,\"", a->id, a->rule, sev_name(a->severity), ip, a->host, a->ts_start, a->ts_end);
        for (int k = 0; k < a->nev; k++) fprintf(f, "%s%ld", k ? " " : "", a->evid[k]);
        fprintf(f, "\",\""); jesc(f, a->reason); fprintf(f, "\"\n");
    }
    fclose(f);
    return 0;
}
int alerts_export_json(const AlertList *l, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "[\n");
    for (int i = 0; i < l->n; i++) {
        const Alert *a = &l->a[i];
        char ip[16] = "-"; if (a->ip) ip_format(a->ip, ip);
        fprintf(f, "  {\"id\":%d,\"rule\":\"%s\",\"severity\":\"%s\",\"ip\":\"%s\",\"host\":%d,\"ts_start\":%ld,\"ts_end\":%ld,\"evidence\":[",
                a->id, a->rule, sev_name(a->severity), ip, a->host, a->ts_start, a->ts_end);
        for (int k = 0; k < a->nev; k++) fprintf(f, "%s%ld", k ? "," : "", a->evid[k]);
        fprintf(f, "],\"reason\":\""); jesc(f, a->reason);
        fprintf(f, "\"}%s\n", i + 1 < l->n ? "," : "");
    }
    fprintf(f, "]\n");
    fclose(f);
    return 0;
}
