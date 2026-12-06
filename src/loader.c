/* loader.c - CSV loader with validation. Rows that fail validation are rejected with a reason. */
#include "model.h"
#include "common.h"
#include <ctype.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define LINE_MAX_LEN 512
static const char *HEADER = "ts,ip,host,user,type,status,message";

static void note_err(LoadReport *r, long line, const char *why) {
    r->invalid++;
    if (r->nerr < 5) snprintf(r->err[r->nerr++], sizeof r->err[0], "line %ld: %s", line, why);
}

static int parse_type(const char *s) {
    if (!strcmp(s, "LOGIN")) return EV_LOGIN;
    if (!strcmp(s, "WEB")) return EV_WEB;
    if (!strcmp(s, "FILE")) return EV_FILE;
    if (!strcmp(s, "SYS")) return EV_SYS;
    return -1;
}

static int parse_long(const char *s, long *out) {
    if (!*s) return 0;
    for (const char *p = s; *p; p++) if (!isdigit((unsigned char)*p)) return 0;
    if (strlen(s) > 12) return 0;
    long long v = strtoll(s, NULL, 10);
    if (v > (long long)LONG_MAX) return 0;                       /* does not fit the platform long */
    *out = (long)v;
    return 1;
}

int load_events(FILE *f, EventList *out, LoadReport *rep) {
    LoadReport tmp;
    if (!rep) rep = &tmp;
    memset(rep, 0, sizeof *rep);
    el_init(out);
    if (!f) return ERR_IO;
    char line[LINE_MAX_LEN + 2];
    long lineno = 0;
    if (!fgets(line, sizeof line, f)) return ERR_EMPTY;
    lineno++;
    line[strcspn(line, "\r\n")] = 0;
    if ((unsigned char)line[0] == 0xEF && (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF)
        memmove(line, line + 3, strlen(line + 3) + 1);                /* skip UTF-8 byte order mark (Excel) */
    if (strcmp(line, HEADER) != 0) { snprintf(rep->err[rep->nerr++], sizeof rep->err[0], "line 1: header must be '%s'", HEADER); return ERR_FORMAT; }

    while (fgets(line, sizeof line, f)) {
        lineno++;
        size_t len = strlen(line);
        if (len > 0 && line[len - 1] != '\n' && !feof(f)) {            /* overlong line: consume the rest */
            int c; while ((c = fgetc(f)) != '\n' && c != EOF) {}
            rep->total++; note_err(rep, lineno, "line too long"); continue;
        }
        line[strcspn(line, "\r\n")] = 0;
        if (!line[0]) continue;
        rep->total++;

        char *fld[6]; char *p = line; int k = 0;
        for (; k < 6; k++) {                                            /* first six fields end at ',' */
            char *c = strchr(p, ',');
            if (!c) break;
            *c = 0; fld[k] = p; p = c + 1;
        }
        if (k < 6) { note_err(rep, lineno, "expected 7 fields"); continue; }
        const char *msg = p;

        long ts, host; uint32_t ip; int type;
        if (!parse_long(fld[0], &ts)) { note_err(rep, lineno, "bad timestamp"); continue; }
        if (!ip_parse(fld[1], &ip)) { note_err(rep, lineno, "bad IP address"); continue; }
        if (!parse_long(fld[2], &host) || host > 32000) { note_err(rep, lineno, "bad host id"); continue; }
        size_t ul = strlen(fld[3]);
        if (ul == 0 || ul > MAX_USER) { note_err(rep, lineno, "bad user length"); continue; }
        int bad = 0;
        for (size_t i = 0; i < ul; i++) if (!isalnum((unsigned char)fld[3][i]) && !strchr("_-.", fld[3][i])) bad = 1;
        if (bad) { note_err(rep, lineno, "bad user characters"); continue; }
        type = parse_type(fld[4]);
        if (type < 0) { note_err(rep, lineno, "bad event type"); continue; }
        int status;
        if (!strcmp(fld[5], "SUCCESS")) status = ST_SUCCESS;
        else if (!strcmp(fld[5], "FAIL")) status = ST_FAIL;
        else { note_err(rep, lineno, "bad status"); continue; }
        if (strlen(msg) > MAX_MSG) { note_err(rep, lineno, "message too long"); continue; }

        Event e;
        memset(&e, 0, sizeof e);
        e.id = ++rep->valid;
        e.ts = ts; e.ip = ip; e.host = (int16_t)host; e.type = (uint8_t)type; e.status = (uint8_t)status;
        memcpy(e.user, fld[3], ul + 1);           /* length already validated <= MAX_USER */
        memcpy(e.msg, msg, strlen(msg) + 1);   /* length already validated <= MAX_MSG */
        el_push(out, &e);
    }
    return rep->valid == 0 ? ERR_EMPTY : ERR_OK;
}

int save_events_csv(const EventList *l, FILE *f) {
    fprintf(f, "%s\n", HEADER);
    for (size_t i = 0; i < l->n; i++) {
        const Event *e = &l->ev[i];
        char ip[16]; ip_format(e->ip, ip);
        fprintf(f, "%ld,%s,%d,%s,%s,%s,%s\n", e->ts, ip, (int)e->host, e->user, type_name(e->type),
                status_name(e->status), e->msg);
    }
    return 0;
}
