#include "model.h"
#include "common.h"
#include <ctype.h>
#include <string.h>
#include <stdlib.h>

void el_init(EventList *l) { l->ev = NULL; l->n = l->cap = 0; }
void el_push(EventList *l, const Event *e) {
    if (l->n == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 256;
        l->ev = (Event *)xrealloc(l->ev, l->cap * sizeof(Event));
    }
    l->ev[l->n++] = *e;
}
void el_free(EventList *l) { xfree(l->ev); l->ev = NULL; l->n = l->cap = 0; }
int el_copy(EventList *dst, const EventList *src) {
    el_init(dst);
    if (src->n == 0) return 0;
    dst->ev = (Event *)xmalloc(src->n * sizeof(Event));
    memcpy(dst->ev, src->ev, src->n * sizeof(Event));
    dst->n = dst->cap = src->n;
    return 0;
}

const char *sev_name(int s) {
    switch (s) { case SEV_LOW: return "LOW"; case SEV_MEDIUM: return "MEDIUM";
                 case SEV_HIGH: return "HIGH"; case SEV_CRITICAL: return "CRITICAL"; }
    return "?";
}

SigList sig_default(void) {
    static const struct { const char *p; int sev; double f; } T[] = {
        {"' OR 1=1", SEV_HIGH, 0.30}, {"../etc/passwd", SEV_HIGH, 0.20}, {"UNION SELECT", SEV_HIGH, 0.15},
        {"sqlmap", SEV_MEDIUM, 0.15}, {"<script>", SEV_MEDIUM, 0.12}, {"nikto", SEV_LOW, 0.08}};
    SigList l;
    l.n = (int)(sizeof T / sizeof T[0]);
    l.s = (Signature *)xmalloc((size_t)l.n * sizeof(Signature));
    for (int i = 0; i < l.n; i++) {
        memset(&l.s[i], 0, sizeof(Signature));
        snprintf(l.s[i].pat, sizeof l.s[i].pat, "%s", T[i].p);
        l.s[i].severity = T[i].sev;
        l.s[i].freq = T[i].f;
    }
    return l;
}
void sig_free(SigList *l) { xfree(l->s); l->s = NULL; l->n = 0; }

void al_init(AlertList *l) { l->a = NULL; l->n = l->cap = 0; }
void al_free(AlertList *l) { xfree(l->a); l->a = NULL; l->n = l->cap = 0; }

const char *err_name(int e) {
    switch (e) { case ERR_OK: return "OK"; case ERR_IO: return "IO_ERROR"; case ERR_FORMAT: return "BAD_FORMAT";
                 case ERR_RANGE: return "OUT_OF_RANGE"; case ERR_EMPTY: return "EMPTY_INPUT"; }
    return "?";
}

int ip_parse(const char *s, uint32_t *out) {
    uint32_t r = 0;
    const char *p = s;
    for (int part = 0; part < 4; part++) {
        if (!isdigit((unsigned char)*p)) return 0;
        unsigned v = 0; int dig = 0;
        while (isdigit((unsigned char)*p)) {
            v = v * 10 + (unsigned)(*p - '0');
            if (v > 255 || ++dig > 3) return 0;
            p++;
        }
        r = (r << 8) | v;
        if (part < 3) { if (*p != '.') return 0; p++; }
    }
    if (*p) return 0;
    *out = r;
    return 1;
}
void ip_format(uint32_t ip, char buf[16]) {
    snprintf(buf, 16, "%u.%u.%u.%u", (ip >> 24) & 255u, (ip >> 16) & 255u, (ip >> 8) & 255u, ip & 255u);
}
const char *type_name(int t) {
    static const char *N[] = {"LOGIN", "WEB", "FILE", "SYS"};
    return (t >= 0 && t < 4) ? N[t] : "?";
}
const char *status_name(int s) { return s == ST_SUCCESS ? "SUCCESS" : "FAIL"; }
