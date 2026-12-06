/* model.h - typed records: events, signatures, alerts, actions; CSV loading */
#ifndef MODEL_H
#define MODEL_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef enum { EV_LOGIN = 0, EV_WEB, EV_FILE, EV_SYS } EventType;
typedef enum { ST_FAIL = 0, ST_SUCCESS = 1 } EventStatus;

#define MAX_USER 15
#define MAX_MSG  47

typedef struct {
    long     id;
    long     ts;            /* unix seconds */
    uint32_t ip;
    int16_t  host;
    uint8_t  type;
    uint8_t  status;
    char     user[MAX_USER + 1];
    char     msg[MAX_MSG + 1];
} Event;

typedef struct { Event *ev; size_t n, cap; } EventList;

void el_init(EventList *l);
void el_push(EventList *l, const Event *e);
void el_free(EventList *l);
int  el_copy(EventList *dst, const EventList *src);

typedef enum { SEV_LOW = 1, SEV_MEDIUM = 2, SEV_HIGH = 3, SEV_CRITICAL = 4 } Severity;
const char *sev_name(int s);

typedef struct { char pat[32]; int severity; double freq; } Signature;
typedef struct { Signature *s; int n; } SigList;
SigList sig_default(void);
void    sig_free(SigList *l);

typedef struct {
    int      id;
    char     rule[24];
    int      severity;
    uint32_t ip;
    int      host;
    long     ts_start, ts_end;
    int      nev;
    long     evid[8];
    char     reason[160];
} Alert;
typedef struct { Alert *a; int n, cap; } AlertList;
void al_init(AlertList *l);
void al_free(AlertList *l);

/* containment action: cost to perform, risk-reduction value gained */
typedef struct { int id; int cost; long value; } Action;

/* errors */
typedef enum { ERR_OK = 0, ERR_IO = 1, ERR_FORMAT = 2, ERR_RANGE = 3, ERR_EMPTY = 4 } ErrCode;
const char *err_name(int e);

typedef struct { long total, valid, invalid; int nerr; char err[5][96]; } LoadReport;

int  ip_parse(const char *s, uint32_t *out);
void ip_format(uint32_t ip, char buf[16]);
const char *type_name(int t);
const char *status_name(int s);

/* Load events from CSV (header: ts,ip,host,user,type,status,message). */
int load_events(FILE *f, EventList *out, LoadReport *rep);
int save_events_csv(const EventList *l, FILE *f);

#endif
