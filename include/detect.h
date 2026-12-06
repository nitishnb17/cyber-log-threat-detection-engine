/* detect.h - explainable rule-based detection */
#ifndef DETECT_H
#define DETECT_H
#include "model.h"

typedef struct {
    int  fail_threshold;     /* failed logins that trigger BRUTE_FORCE      */
    long window_s;           /* sliding window in seconds                   */
    int  saf_min_fails;      /* fails before a success => SUCCESS_AFTER_FAILS */
    long burst_bucket_s;     /* bucket length for burst detection           */
    long burst_factor;       /* excess events (in average buckets) to flag  */
} DetectConfig;

void detect_default(DetectConfig *c);
/* events MUST be sorted by timestamp. Returns number of alerts. */
int  detect_run(const EventList *sorted, const SigList *sigs, const DetectConfig *cfg, AlertList *out);
void alert_print(const Alert *a, FILE *f);
int  alerts_export_csv(const AlertList *l, const char *path);
int  alerts_export_json(const AlertList *l, const char *path);
int  alerts_count_rule(const AlertList *l, const char *rule);

#endif
