/* gui_main.c - native Windows (Win32) desktop interface for the engine. Pure C, no external libraries.
   Tabs: Detection (alerts), Scenarios (3 demonstration scenarios + strategy chart), Algorithms (run one
   algorithm / benchmark runner + chart). All heavy work runs on a worker thread; the engine is only ever
   used by one thread at a time (controls are disabled while a job runs).
   Hidden option for automated checks:  engine_gui.exe --selftest <output-dir> */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "algos.h"
#include "common.h"
#include "detect.h"
#include "gen.h"
#include "model.h"
#include "registry.h"
#include "scenarios.h"

#define WM_APP_JOB (WM_APP + 1)
#define APP_TITLE "Cybersecurity Log Threat Detection Engine"

enum {
    ID_TAB = 100, ID_STATUS,
    ID_LOAD, ID_GEN, ID_EDGEN, ID_DETECT, ID_EXPA, ID_LVA, ID_DETAIL,
    ID_CBSCN, ID_EDSIZE, ID_RUNSCN, ID_EXPS, ID_LVS,
    ID_LVALG, ID_EDN, ID_ADV, ID_RUNALG, ID_CBFAM, ID_CBCLS, ID_BENCH, ID_CLEAR, ID_EXPR, ID_LVR
};
enum { JOB_LOAD = 1, JOB_GEN, JOB_DETECT, JOB_SCEN, JOB_ALGO, JOB_BENCH };

typedef struct { HWND lv, chart; ResultSet *rs; int sel; } ResPane;

typedef struct {
    int  kind, which, adv, rc;
    long n;
    char path[MAX_PATH], name[64], family[32], cls[16], msg[512];
} Job;

static HINSTANCE g_inst;
static HWND g_main, g_tab, g_status;
static HFONT g_font;
static int g_dpi = 96;
#define S(x) MulDiv((x), g_dpi, 96)

static EventList g_ev;
static int g_loaded, g_sorted;
static AlertList g_al;
static ResultSet g_rs_sc, g_rs_al;
static ResPane g_pscn, g_palg;
static volatile LONG g_busy;
static Job g_job;
static int g_selftest;
static char g_selfdir[MAX_PATH];
static int g_selffail;

static struct {
    HWND btnLoad, lblGen, edGen, btnGen, btnDetect, btnExpA, lblInfo, lvA, edDetail;
    HWND lblScn, cbScn, lblSize, edSize, btnScn, btnExpS, lblNote, lvS, chS;
    HWND lblN, edN, chkAdv, btnAlg, lblFam, cbFam, lblCls, cbCls, btnBench, btnClear, btnExpR, lvAlg, lvR, chR;
} U;
static HWND g_kids[3][40];
static int g_nkids[3];
static HWND g_actions[24];
static int g_nactions;

/* ------------------------------------------------------------------ helpers */
static void kid(int tab, HWND h) { g_kids[tab][g_nkids[tab]++] = h; }
static HWND mk(int tab, const char *cls, const char *txt, DWORD style, DWORD ex, int id) {
    HWND h = CreateWindowEx(ex, cls, txt, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, g_main, (HMENU)(INT_PTR)id, g_inst, NULL);
    SendMessage(h, WM_SETFONT, (WPARAM)g_font, TRUE);
    kid(tab, h);
    return h;
}
static HWND mkbtn(int tab, const char *txt, int id) {
    HWND h = mk(tab, "BUTTON", txt, BS_PUSHBUTTON | WS_TABSTOP, 0, id);
    g_actions[g_nactions++] = h;
    return h;
}
static void mv(HWND h, int x, int y, int w, int hgt) { MoveWindow(h, x, y, w, hgt, TRUE); }
static void status(const char *s) { SendMessage(g_status, SB_SETTEXT, 0, (LPARAM)s); }
static void msgbox(const char *s, UINT icon) { MessageBox(g_main, s, APP_TITLE, MB_OK | icon); }

static HWND make_lv(int tab, int id) {
    HWND h = mk(tab, WC_LISTVIEW, "", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP, WS_EX_CLIENTEDGE, id);
    ListView_SetExtendedListViewStyle(h, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);
    return h;
}
static void add_col(HWND lv, int i, const char *t, int w, int right) {
    LVCOLUMN c; memset(&c, 0, sizeof c);
    c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT | LVCF_SUBITEM;
    c.pszText = (LPSTR)t; c.cx = S(w); c.fmt = right ? LVCFMT_RIGHT : LVCFMT_LEFT; c.iSubItem = i;
    ListView_InsertColumn(lv, i, &c);
}
static void lv_text(HWND lv, int row, int col, const char *t) {
    if (col == 0) {
        LVITEM it; memset(&it, 0, sizeof it);
        it.mask = LVIF_TEXT; it.iItem = row; it.pszText = (LPSTR)t;
        ListView_InsertItem(lv, &it);
    } else ListView_SetItemText(lv, row, col, (LPSTR)t);
}
static void set_busy(int busy) {
    g_busy = busy;
    for (int i = 0; i < g_nactions; i++) EnableWindow(g_actions[i], !busy);
}

/* ------------------------------------------------------------------ result tables and chart */
static void fill_results(ResPane *p) {
    char b[64];
    ListView_DeleteAllItems(p->lv);
    SendMessage(p->lv, WM_SETREDRAW, FALSE, 0);
    for (int i = 0; i < p->rs->n; i++) {
        const ResultRow *r = &p->rs->rows[i];
        lv_text(p->lv, i, 0, r->task);
        lv_text(p->lv, i, 1, r->strategy);
        snprintf(b, sizeof b, "%.3f", r->time_ms); lv_text(p->lv, i, 2, b);
        snprintf(b, sizeof b, "%.1f", (double)r->peak_bytes / 1024.0); lv_text(p->lv, i, 3, b);
        snprintf(b, sizeof b, "%.4g", r->quality); lv_text(p->lv, i, 4, b);
        lv_text(p->lv, i, 5, r->ok ? "yes" : "NO");
        lv_text(p->lv, i, 6, r->note);
    }
    SendMessage(p->lv, WM_SETREDRAW, TRUE, 0);
    p->sel = -1;
    InvalidateRect(p->chart, NULL, TRUE);
}
static void init_result_cols(HWND lv) {
    add_col(lv, 0, "Task", 230, 0); add_col(lv, 1, "Strategy", 190, 0); add_col(lv, 2, "Time (ms)", 85, 1);
    add_col(lv, 3, "Peak (KB)", 85, 1); add_col(lv, 4, "Quality", 95, 1); add_col(lv, 5, "OK", 40, 0); add_col(lv, 6, "Note", 420, 0);
}

static const COLORREF PAL[8] = {RGB(46, 117, 182), RGB(237, 125, 49), RGB(112, 173, 71), RGB(255, 192, 0),
                                RGB(112, 48, 160), RGB(0, 176, 240), RGB(192, 80, 77), RGB(127, 127, 127)};

static void draw_text(HDC dc, int x, int y, const char *t, COLORREF c, UINT align) {
    SetTextColor(dc, c); SetTextAlign(dc, align | TA_TOP);
    TextOut(dc, x, y, t, (int)strlen(t));
}
static void chart_draw(HDC dc, RECT *rc, ResPane *p) {
    HBRUSH bg = CreateSolidBrush(RGB(255, 255, 255));
    FillRect(dc, rc, bg); DeleteObject(bg);
    SelectObject(dc, g_font); SetBkMode(dc, TRANSPARENT);
    int W = rc->right, H = rc->bottom;
    if (!p || !p->rs || p->sel < 0 || p->sel >= p->rs->n) {
        draw_text(dc, S(10), S(10), "Select a row above to compare all strategies of that task (time and memory).", RGB(110, 110, 110), TA_LEFT);
        return;
    }
    const ResultRow *base = &p->rs->rows[p->sel];
    int idx[64], n = 0;
    for (int i = 0; i < p->rs->n && n < 64; i++)
        if (!strcmp(p->rs->rows[i].task, base->task) && !strcmp(p->rs->rows[i].scenario, base->scenario)) idx[n++] = i;
    double maxt = 0, maxm = 0;
    for (int k = 0; k < n; k++) {
        const ResultRow *r = &p->rs->rows[idx[k]];
        if (r->time_ms > maxt) maxt = r->time_ms;
        if ((double)r->peak_bytes / 1024.0 > maxm) maxm = (double)r->peak_bytes / 1024.0;
    }
    if (maxt <= 0) maxt = 1;
    if (maxm <= 0) maxm = 1;
    int top = S(34), labw = S(210), gap = S(24), avail = W - labw - 2 * S(10) - gap;
    int colw = avail / 2; if (colw < S(80)) colw = S(80);
    int rowh = (H - top - S(6)) / (n ? n : 1); if (rowh > S(30)) rowh = S(30); if (rowh < S(14)) rowh = S(14);
    char b[96];
    snprintf(b, sizeof b, "%s", base->task);
    draw_text(dc, S(10), S(6), b, RGB(20, 40, 75), TA_LEFT);
    int x1 = S(10) + labw, x2 = x1 + colw + gap;
    draw_text(dc, x1, S(18), "Time (ms)", RGB(90, 90, 90), TA_LEFT);
    draw_text(dc, x2, S(18), "Peak memory (KB)", RGB(90, 90, 90), TA_LEFT);
    for (int k = 0; k < n; k++) {
        const ResultRow *r = &p->rs->rows[idx[k]];
        int y = top + k * rowh, bh = rowh - S(6);
        draw_text(dc, S(10), y + (bh - S(13)) / 2, r->strategy, r->ok ? RGB(30, 30, 30) : RGB(190, 0, 0), TA_LEFT);
        HBRUSH br = CreateSolidBrush(PAL[k % 8]);
        double kb = (double)r->peak_bytes / 1024.0;
        int wt = (int)((double)(colw - S(70)) * r->time_ms / maxt); if (wt < 2) wt = 2;
        int wm = (int)((double)(colw - S(70)) * kb / maxm); if (wm < 2 && kb > 0) wm = 2;
        RECT a = {x1, y, x1 + wt, y + bh}; FillRect(dc, &a, br);
        snprintf(b, sizeof b, "%.3f", r->time_ms); draw_text(dc, x1 + wt + S(4), y + (bh - S(13)) / 2, b, RGB(60, 60, 60), TA_LEFT);
        if (kb > 0) { RECT m = {x2, y, x2 + wm, y + bh}; FillRect(dc, &m, br); }
        snprintf(b, sizeof b, "%.1f", kb); draw_text(dc, x2 + (kb > 0 ? wm : 0) + S(4), y + (bh - S(13)) / 2, b, RGB(60, 60, 60), TA_LEFT);
        DeleteObject(br);
    }
}
static LRESULT CALLBACK chart_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT rc; GetClientRect(h, &rc);
        HDC mem = CreateCompatibleDC(dc); HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right > 0 ? rc.right : 1, rc.bottom > 0 ? rc.bottom : 1);
        HBITMAP old = (HBITMAP)SelectObject(mem, bmp);
        chart_draw(mem, &rc, (ResPane *)GetWindowLongPtr(h, GWLP_USERDATA));
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old); DeleteObject(bmp); DeleteDC(mem);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    }
    return DefWindowProc(h, m, w, l);
}

/* ------------------------------------------------------------------ alerts */
static void alert_text(const Alert *a, char *b, size_t n) {
    char ip[16] = "-"; if (a->ip) ip_format(a->ip, ip);
    int l = snprintf(b, n, "ALERT #%d   severity: %s   rule: %s\r\nsource IP: %s    host: %d\r\nreason  : %s\r\nwindow  : %ld - %ld  (%ld s)\r\nevidence event ids: ",
                     a->id, sev_name(a->severity), a->rule, ip, a->host, a->reason, a->ts_start, a->ts_end, a->ts_end - a->ts_start);
    for (int i = 0; i < a->nev && l > 0 && (size_t)l + 24 < n; i++) l += snprintf(b + l, n - (size_t)l, "%s%ld", i ? ", " : "", a->evid[i]);
}
static void fill_alerts(void) {
    char b[160];
    ListView_DeleteAllItems(U.lvA);
    SendMessage(U.lvA, WM_SETREDRAW, FALSE, 0);
    for (int i = 0; i < g_al.n; i++) {
        const Alert *a = &g_al.a[i];
        char ip[16] = "-"; if (a->ip) ip_format(a->ip, ip);
        snprintf(b, sizeof b, "%d", a->id); lv_text(U.lvA, i, 0, b);
        lv_text(U.lvA, i, 1, sev_name(a->severity));
        lv_text(U.lvA, i, 2, a->rule);
        lv_text(U.lvA, i, 3, ip);
        snprintf(b, sizeof b, "%d", a->host); lv_text(U.lvA, i, 4, b);
        snprintf(b, sizeof b, "%ld s", a->ts_end - a->ts_start); lv_text(U.lvA, i, 5, b);
        lv_text(U.lvA, i, 6, a->reason);
    }
    SendMessage(U.lvA, WM_SETREDRAW, TRUE, 0);
    SetWindowText(U.edDetail, "Select an alert to see its explanation and evidence.");
}
static void update_info(void) {
    char b[300];
    if (!g_loaded) { SetWindowText(U.lblInfo, "No data loaded. Load a CSV file or generate synthetic events."); return; }
    int c[5] = {0};
    for (int i = 0; i < g_al.n; i++) if (g_al.a[i].severity >= 1 && g_al.a[i].severity <= 4) c[g_al.a[i].severity]++;
    snprintf(b, sizeof b, "Events: %lu%s    Alerts: %d  (CRITICAL %d, HIGH %d, MEDIUM %d, LOW %d)", (unsigned long)g_ev.n,
             g_sorted ? " (time-sorted)" : "", g_al.n, c[4], c[3], c[2], c[1]);
    SetWindowText(U.lblInfo, b);
}

/* ------------------------------------------------------------------ worker thread */
static int cmp_ev_ts(const void *a, const void *b) {
    long x = ((const Event *)a)->ts, y = ((const Event *)b)->ts;
    return (x > y) - (x < y);
}
static DWORD WINAPI job_thread(LPVOID p) {
    Job *j = (Job *)p;
    j->rc = 0; j->msg[0] = 0;
    switch (j->kind) {
    case JOB_LOAD: {
        FILE *f = fopen(j->path, "r");
        if (!f) { j->rc = 2; snprintf(j->msg, sizeof j->msg, "Cannot open %s", j->path); break; }
        if (g_loaded) el_free(&g_ev);
        LoadReport rep; int rc = load_events(f, &g_ev, &rep);
        fclose(f);
        if (rc != ERR_OK) {
            g_loaded = 0; j->rc = 2;
            snprintf(j->msg, sizeof j->msg, "%s: %s", err_name(rc), rep.nerr ? rep.err[0] : "no valid rows");
            break;
        }
        g_loaded = 1; g_sorted = 0; al_free(&g_al); al_init(&g_al);
        int l = snprintf(j->msg, sizeof j->msg, "Loaded %ld valid events (%ld rows read, %ld rejected).", rep.valid, rep.total, rep.invalid);
        for (int i = 0; i < rep.nerr && l > 0 && (size_t)l + 110 < sizeof j->msg; i++) l += snprintf(j->msg + l, sizeof j->msg - (size_t)l, "\r\nrejected %s", rep.err[i]);
        break;
    }
    case JOB_GEN:
        if (g_loaded) el_free(&g_ev);
        gen_events(&g_ev, j->n, 1, GEN_SHUFFLED);
        g_loaded = 1; g_sorted = 0; al_free(&g_al); al_init(&g_al);
        snprintf(j->msg, sizeof j->msg, "Generated %lu synthetic events (arrival order shuffled).", (unsigned long)g_ev.n);
        break;
    case JOB_DETECT: {
        if (!g_sorted) {
            if (!is_sorted_arr(g_ev.ev, g_ev.n, sizeof(Event), cmp_ev_ts)) merge_sort(g_ev.ev, g_ev.n, sizeof(Event), cmp_ev_ts);
            g_sorted = 1;
        }
        al_free(&g_al); al_init(&g_al);
        SigList sg = sig_default(); DetectConfig cfg; detect_default(&cfg);
        AlgoStats st; int n;
        TIMED(&st, n = detect_run(&g_ev, &sg, &cfg, &g_al));
        sig_free(&sg);
        snprintf(j->msg, sizeof j->msg, "Analysed %lu events in %.2f ms: %d alerts.", (unsigned long)g_ev.n, st.time_ms, n);
        break;
    }
    case JOB_SCEN:
        rs_free(&g_rs_sc);
        j->rc = scenario_run(j->which, j->n, &g_rs_sc);
        snprintf(j->msg, sizeof j->msg, "Scenario finished: %d comparison rows, %s.", g_rs_sc.n, j->rc ? "SOME FAILED VERIFICATION" : "all verified");
        break;
    case JOB_ALGO: {
        const AlgoEntry *e = algo_find(j->name);
        if (!e) { j->rc = 1; snprintf(j->msg, sizeof j->msg, "Unknown algorithm"); break; }
        AlgoStats st; memset(&st, 0, sizeof st); char note[96] = "";
        e->run(j->n, j->adv, 12345, &st, note);
        char task[44]; snprintf(task, sizeof task, "%s (n=%ld%s)", e->family, j->n, j->adv ? ", adversarial" : "");
        rs_add(&g_rs_al, "single", task, e->name, &st, note);
        j->rc = st.ok ? 0 : 4;
        snprintf(j->msg, sizeof j->msg, "%s: %.3f ms, %.1f KB, verified: %s", e->name, st.time_ms, (double)st.peak_bytes / 1024.0, st.ok ? "yes" : "NO");
        break;
    }
    case JOB_BENCH:
        rs_free(&g_rs_al);
        j->rc = bench_run(j->family, j->cls, &g_rs_al);
        snprintf(j->msg, sizeof j->msg, "Benchmark finished: %d rows, %s.", g_rs_al.n, j->rc ? "SOME FAILED OR NOT FOUND" : "all verified");
        break;
    }
    PostMessage(g_main, WM_APP_JOB, 0, 0);
    return 0;
}
static void start_job(const char *running_msg) {
    if (g_busy) return;
    set_busy(1);
    status(running_msg);
    HANDLE h = CreateThread(NULL, 0, job_thread, &g_job, 0, NULL);
    if (!h) { set_busy(0); status("could not start worker thread"); return; }
    CloseHandle(h);
}
static void job_done(void) {
    set_busy(0);
    switch (g_job.kind) {
    case JOB_LOAD: case JOB_GEN:
        fill_alerts(); update_info();
        if (g_job.kind == JOB_LOAD && g_job.rc) msgbox(g_job.msg, MB_ICONERROR);
        else if (strstr(g_job.msg, "rejected")) msgbox(g_job.msg, MB_ICONINFORMATION);
        break;
    case JOB_DETECT: fill_alerts(); update_info(); break;
    case JOB_SCEN: fill_results(&g_pscn); break;
    case JOB_ALGO: case JOB_BENCH:
        fill_results(&g_palg);
        if (g_palg.rs->n > 0) {
            int last = g_palg.rs->n - 1;
            ListView_SetItemState(g_palg.lv, last, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
            ListView_EnsureVisible(g_palg.lv, last, FALSE);
        }
        break;
    }
    if (g_job.kind == JOB_SCEN || g_job.kind == JOB_BENCH || g_job.kind == JOB_ALGO) {
        if (g_job.rc == 2 && g_job.kind == JOB_BENCH) msgbox("No algorithm or family matches that selection.", MB_ICONWARNING);
        else if (g_job.rc && g_job.kind != JOB_BENCH) { /* shown in status */ }
    }
    status(g_job.msg);
}

/* ------------------------------------------------------------------ actions */
static int file_dialog(int save, char *path, const char *filter, const char *defext) {
    OPENFILENAME o; memset(&o, 0, sizeof o);
    o.lStructSize = sizeof o; o.hwndOwner = g_main; o.lpstrFile = path; o.nMaxFile = MAX_PATH;
    o.lpstrFilter = filter; o.lpstrDefExt = defext;
    o.Flags = OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    return save ? GetSaveFileName(&o) : GetOpenFileName(&o);
}
static int ends_with(const char *s, const char *suf) {
    size_t a = strlen(s), b = strlen(suf);
    if (a < b) return 0;
    for (size_t i = 0; i < b; i++) if (tolower((unsigned char)s[a - b + i]) != suf[i]) return 0;
    return 1;
}
static void do_load(const char *path) {
    memset(&g_job, 0, sizeof g_job);
    g_job.kind = JOB_LOAD; snprintf(g_job.path, sizeof g_job.path, "%s", path);
    start_job("Loading and validating events...");
}
static void do_load_dialog(void) {
    char path[MAX_PATH] = "";
    if (!file_dialog(0, path, "CSV files (*.csv)\0*.csv\0All files\0*.*\0", "csv")) return;
    do_load(path);
}
static void do_generate(void) {
    char t[32]; GetWindowText(U.edGen, t, sizeof t);
    long n = atol(t);
    if (n < 1 || n > 5000000) { msgbox("Enter a number of events between 1 and 5000000.", MB_ICONWARNING); return; }
    memset(&g_job, 0, sizeof g_job);
    g_job.kind = JOB_GEN; g_job.n = n;
    start_job("Generating synthetic events...");
}
static void do_detect(void) {
    if (!g_loaded) { msgbox("Load a CSV file or generate events first.", MB_ICONINFORMATION); return; }
    memset(&g_job, 0, sizeof g_job);
    g_job.kind = JOB_DETECT;
    start_job("Running detection...");
}
static void do_export_alerts(void) {
    if (g_al.n == 0) { msgbox("There are no alerts yet. Run detection first.", MB_ICONINFORMATION); return; }
    char path[MAX_PATH] = "alerts.csv";
    if (!file_dialog(1, path, "CSV (*.csv)\0*.csv\0JSON (*.json)\0*.json\0", "csv")) return;
    int rc = ends_with(path, ".json") ? alerts_export_json(&g_al, path) : alerts_export_csv(&g_al, path);
    char m[MAX_PATH + 40]; snprintf(m, sizeof m, rc == 0 ? "Wrote %s" : "FAILED to write %s", path);
    status(m);
}
static void do_scenario(void) {
    char t[32]; GetWindowText(U.edSize, t, sizeof t);
    long n = atol(t);
    if (n < 0 || n > 5000000) { msgbox("Events must be blank (default) or between 1 and 5000000.", MB_ICONWARNING); return; }
    int sel = (int)SendMessage(U.cbScn, CB_GETCURSEL, 0, 0);
    memset(&g_job, 0, sizeof g_job);
    g_job.kind = JOB_SCEN; g_job.which = sel == 3 ? 0 : sel + 1; g_job.n = n;
    start_job(sel == 2 || sel == 3 ? "Running scenario (large data: a few seconds)..." : "Running scenario...");
}
static void do_algo(void) {
    int i = ListView_GetNextItem(U.lvAlg, -1, LVNI_SELECTED);
    if (i < 0) { msgbox("Select an algorithm in the list first.", MB_ICONINFORMATION); return; }
    int cnt; const AlgoEntry *t = algo_table(&cnt);
    char s[32]; GetWindowText(U.edN, s, sizeof s);
    int adv = (SendMessage(U.chkAdv, BM_GETCHECK, 0, 0) == BST_CHECKED);
    long n = s[0] ? atol(s) : t[i].sz[adv ? 3 : 1];
    if (n < 1) { msgbox("Size n must be a positive number (blank = default).", MB_ICONWARNING); return; }
    memset(&g_job, 0, sizeof g_job);
    g_job.kind = JOB_ALGO; g_job.n = n; g_job.adv = adv; snprintf(g_job.name, sizeof g_job.name, "%s", t[i].name);
    start_job("Running algorithm...");
}
static void do_bench(void) {
    memset(&g_job, 0, sizeof g_job);
    g_job.kind = JOB_BENCH;
    GetWindowText(U.cbFam, g_job.family, sizeof g_job.family);
    GetWindowText(U.cbCls, g_job.cls, sizeof g_job.cls);
    start_job("Running benchmark...");
}
static void do_export_results(ResPane *p) {
    if (p->rs->n == 0) { msgbox("There are no results yet.", MB_ICONINFORMATION); return; }
    char path[MAX_PATH] = "results.csv";
    if (!file_dialog(1, path, "CSV (*.csv)\0*.csv\0JSON (*.json)\0*.json\0", "csv")) return;
    int rc = ends_with(path, ".json") ? rs_export_json(p->rs, path) : rs_export_csv(p->rs, path);
    char m[MAX_PATH + 40]; snprintf(m, sizeof m, rc == 0 ? "Wrote %s" : "FAILED to write %s", path);
    status(m);
}

/* ------------------------------------------------------------------ layout and tabs */
static void show_tab(int t) {
    for (int k = 0; k < 3; k++) for (int i = 0; i < g_nkids[k]; i++) ShowWindow(g_kids[k][i], k == t ? SW_SHOW : SW_HIDE);
}
static void layout(void) {
    RECT rc; GetClientRect(g_main, &rc);
    SendMessage(g_status, WM_SIZE, 0, 0);
    RECT sr; GetWindowRect(g_status, &sr);
    int sbh = sr.bottom - sr.top;
    mv(g_tab, 0, 0, rc.right, rc.bottom - sbh);
    RECT t = {0, 0, rc.right, rc.bottom - sbh};
    TabCtrl_AdjustRect(g_tab, FALSE, &t);
    int x = t.left + S(8), y = t.top + S(8), w = t.right - t.left - S(16), h = t.bottom - t.top - S(16);
    int bh = S(26), g = S(8);
    /* Detection */
    int cx = x;
    mv(U.btnLoad, cx, y, S(120), bh); cx += S(120) + g * 2;
    mv(U.lblGen, cx, y + S(5), S(90), S(18)); cx += S(92);
    mv(U.edGen, cx, y, S(80), bh); cx += S(80) + g;
    mv(U.btnGen, cx, y, S(90), bh); cx += S(90) + g * 2;
    mv(U.btnDetect, cx, y, S(140), bh); cx += S(140) + g;
    mv(U.btnExpA, cx, y, S(150), bh);
    mv(U.lblInfo, x, y + bh + g, w, S(20));
    int ly = y + bh + g + S(26), rem = h - (ly - y);
    int lh = rem * 62 / 100;
    mv(U.lvA, x, ly, w, lh);
    mv(U.edDetail, x, ly + lh + g, w, rem - lh - g);
    /* Scenarios */
    cx = x;
    mv(U.lblScn, cx, y + S(5), S(70), S(18)); cx += S(72);
    mv(U.cbScn, cx, y, S(250), S(200)); cx += S(250) + g * 2;
    mv(U.lblSize, cx, y + S(5), S(150), S(18)); cx += S(152);
    mv(U.edSize, cx, y, S(90), bh); cx += S(90) + g * 2;
    mv(U.btnScn, cx, y, S(130), bh); cx += S(130) + g;
    mv(U.btnExpS, cx, y, S(150), bh);
    mv(U.lblNote, x, y + bh + g, w, S(20));
    ly = y + bh + g + S(26); rem = h - (ly - y); lh = rem * 55 / 100;
    mv(U.lvS, x, ly, w, lh);
    mv(U.chS, x, ly + lh + g, w, rem - lh - g);
    /* Algorithms */
    cx = x;
    mv(U.lblN, cx, y + S(5), S(60), S(18)); cx += S(62);
    mv(U.edN, cx, y, S(100), bh); cx += S(100) + g;
    mv(U.chkAdv, cx, y + S(3), S(120), S(22)); cx += S(120) + g;
    mv(U.btnAlg, cx, y, S(160), bh); cx += S(160) + g * 3;
    mv(U.lblFam, cx, y + S(5), S(55), S(18)); cx += S(57);
    mv(U.cbFam, cx, y, S(140), S(220)); cx += S(140) + g;
    mv(U.lblCls, cx, y + S(5), S(45), S(18)); cx += S(47);
    mv(U.cbCls, cx, y, S(120), S(200)); cx += S(120) + g;
    mv(U.btnBench, cx, y, S(130), bh); cx += S(130) + g;
    mv(U.btnClear, cx, y, S(70), bh); cx += S(70) + g;
    mv(U.btnExpR, cx, y, S(110), bh);
    ly = y + bh + g; rem = h - (ly - y);
    int lw = w * 34 / 100;
    mv(U.lvAlg, x, ly, lw, rem);
    int rx = x + lw + g, rw = w - lw - g, rh = rem * 56 / 100;
    mv(U.lvR, rx, ly, rw, rh);
    mv(U.chR, rx, ly + rh + g, rw, rem - rh - g);
}

/* ------------------------------------------------------------------ self test (automated check) */
static void bmp_capture(HWND hw, const char *file) {
    RECT r; GetWindowRect(hw, &r);
    int W = r.right - r.left, H = r.bottom - r.top;
    HDC wd = GetWindowDC(hw), md = CreateCompatibleDC(wd);
    HBITMAP bm = CreateCompatibleBitmap(wd, W, H);
    HBITMAP old = (HBITMAP)SelectObject(md, bm);
    BitBlt(md, 0, 0, W, H, wd, 0, 0, SRCCOPY);
    BITMAPINFOHEADER bi; memset(&bi, 0, sizeof bi);
    bi.biSize = sizeof bi; bi.biWidth = W; bi.biHeight = H; bi.biPlanes = 1; bi.biBitCount = 24;
    int stride = ((W * 3 + 3) / 4) * 4;
    unsigned char *px = (unsigned char *)malloc((size_t)stride * H);
    GetDIBits(md, bm, 0, H, px, (BITMAPINFO *)&bi, DIB_RGB_COLORS);
    BITMAPFILEHEADER bf; memset(&bf, 0, sizeof bf);
    bf.bfType = 0x4D42; bf.bfOffBits = sizeof bf + sizeof bi; bf.bfSize = bf.bfOffBits + (DWORD)(stride * H);
    FILE *f = fopen(file, "wb");
    if (f) { fwrite(&bf, sizeof bf, 1, f); fwrite(&bi, sizeof bi, 1, f); fwrite(px, 1, (size_t)stride * H, f); fclose(f); }
    free(px); SelectObject(md, old); DeleteObject(bm); DeleteDC(md); ReleaseDC(hw, wd);
}
static void self_log(const char *fmt, int v1, int v2) {
    char p[MAX_PATH + 32]; snprintf(p, sizeof p, "%s\\selftest.txt", g_selfdir);
    FILE *f = fopen(p, "a");
    if (f) { fprintf(f, fmt, v1, v2); fprintf(f, "\n"); fclose(f); }
}
static void self_shot(const char *name) {
    char p[MAX_PATH + 32]; snprintf(p, sizeof p, "%s\\%s.bmp", g_selfdir, name);
    UpdateWindow(g_main);
    bmp_capture(g_main, p);
}
static void select_row(HWND lv, int row) {
    ListView_SetItemState(lv, row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    ListView_EnsureVisible(lv, row, FALSE);
}
static void self_step(void) {
    static int step = 0;
    if (g_busy) return;
    switch (step++) {
    case 0: SetWindowText(U.edGen, "20000"); do_generate(); break;
    case 1: self_log("generated events: %d", (int)g_ev.n, 0); if (g_ev.n < 20000) g_selffail = 1; do_detect(); break;
    case 2:
        self_log("alerts: %d", g_al.n, 0); if (g_al.n < 5) g_selffail = 1;
        if (g_al.n > 0) select_row(U.lvA, 0);
        break;
    case 3: self_shot("1_detection"); TabCtrl_SetCurSel(g_tab, 1); show_tab(1); SetWindowText(U.edSize, "3000"); SendMessage(U.cbScn, CB_SETCURSEL, 1, 0); do_scenario(); break;
    case 4: self_log("scenario rows: %d (job rc %d)", g_rs_sc.n, g_job.rc); if (g_job.rc || g_rs_sc.n < 10) g_selffail = 1; select_row(U.lvS, 3); break;
    case 5: self_shot("2_scenarios"); TabCtrl_SetCurSel(g_tab, 2); show_tab(2); select_row(U.lvAlg, 40); SetWindowText(U.edN, "100000");
            SendMessage(U.chkAdv, BM_SETCHECK, BST_CHECKED, 0); do_algo(); break;
    case 6: self_log("algorithm job rc: %d, rows %d", g_job.rc, g_rs_al.n); if (g_job.rc) g_selffail = 1;
            SendMessage(U.cbFam, CB_SELECTSTRING, (WPARAM)-1, (LPARAM)"strings"); SendMessage(U.cbCls, CB_SETCURSEL, 3, 0); do_bench(); break;
    case 7: self_log("benchmark rows: %d (job rc %d)", g_rs_al.n, g_job.rc); if (g_job.rc || g_rs_al.n != 4) g_selffail = 1;
            if (g_rs_al.n) { select_row(U.lvR, 0); }
            break;
    case 8: self_shot("3_algorithms"); self_log("RESULT: %d (0 = pass)", g_selffail, 0); PostMessage(g_main, WM_CLOSE, 0, 0); break;
    }
}

/* ------------------------------------------------------------------ window procedure */
static int sev_color_row(const Alert *a, COLORREF *c) {
    switch (a->severity) {
    case SEV_CRITICAL: *c = RGB(255, 205, 205); return 1;
    case SEV_HIGH:     *c = RGB(255, 228, 196); return 1;
    case SEV_MEDIUM:   *c = RGB(255, 247, 200); return 1;
    case SEV_LOW:      *c = RGB(228, 238, 255); return 1;
    }
    return 0;
}
static LRESULT on_notify(LPARAM l) {
    NMHDR *h = (NMHDR *)l;
    if (h->idFrom == ID_TAB && h->code == TCN_SELCHANGE) { show_tab(TabCtrl_GetCurSel(g_tab)); return 0; }
    if (h->code == LVN_ITEMCHANGED) {
        NMLISTVIEW *nm = (NMLISTVIEW *)l;
        if ((nm->uNewState & LVIS_SELECTED) && !(nm->uOldState & LVIS_SELECTED)) {
            if (h->hwndFrom == U.lvA && nm->iItem >= 0 && nm->iItem < g_al.n) {
                char b[1024]; alert_text(&g_al.a[nm->iItem], b, sizeof b); SetWindowText(U.edDetail, b);
            } else if (h->hwndFrom == U.lvS) { g_pscn.sel = nm->iItem; InvalidateRect(U.chS, NULL, TRUE); }
            else if (h->hwndFrom == U.lvR) { g_palg.sel = nm->iItem; InvalidateRect(U.chR, NULL, TRUE); }
        }
        return 0;
    }
    if (h->code == NM_CUSTOMDRAW && (h->hwndFrom == U.lvA || h->hwndFrom == U.lvS || h->hwndFrom == U.lvR)) {
        NMLVCUSTOMDRAW *cd = (NMLVCUSTOMDRAW *)l;
        if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
        if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
            int i = (int)cd->nmcd.dwItemSpec;
            if (h->hwndFrom == U.lvA && i >= 0 && i < g_al.n) {
                COLORREF c; if (sev_color_row(&g_al.a[i], &c)) cd->clrTextBk = c;
            } else if (h->hwndFrom != U.lvA) {
                ResPane *p = h->hwndFrom == U.lvS ? &g_pscn : &g_palg;
                if (i >= 0 && i < p->rs->n && !p->rs->rows[i].ok) { cd->clrText = RGB(190, 0, 0); cd->clrTextBk = RGB(255, 225, 225); }
            }
            return CDRF_NEWFONT;
        }
    }
    return 0;
}
static LRESULT CALLBACK main_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_SIZE: if (g_tab) layout(); return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO *)l)->ptMinTrackSize.x = S(980); ((MINMAXINFO *)l)->ptMinTrackSize.y = S(620); return 0;
    case WM_NOTIFY: return on_notify(l);
    case WM_SETCURSOR: if (g_busy && LOWORD(l) == HTCLIENT) { SetCursor(LoadCursor(NULL, IDC_WAIT)); return TRUE; } break;
    case WM_APP_JOB: job_done(); return 0;
    case WM_TIMER: if (w == 1 && g_selftest) self_step(); return 0;
    case WM_COMMAND:
        if (HIWORD(w) == BN_CLICKED) {
            switch (LOWORD(w)) {
            case ID_LOAD: do_load_dialog(); break;
            case ID_GEN: do_generate(); break;
            case ID_DETECT: do_detect(); break;
            case ID_EXPA: do_export_alerts(); break;
            case ID_RUNSCN: do_scenario(); break;
            case ID_EXPS: do_export_results(&g_pscn); break;
            case ID_RUNALG: do_algo(); break;
            case ID_BENCH: do_bench(); break;
            case ID_CLEAR: rs_free(&g_rs_al); fill_results(&g_palg); status("Results cleared."); break;
            case ID_EXPR: do_export_results(&g_palg); break;
            }
        }
        return 0;
    case WM_CLOSE:
        if (g_busy) { msgbox("A job is still running. Please wait for it to finish.", MB_ICONINFORMATION); return 0; }
        DestroyWindow(h); return 0;
    case WM_DESTROY: PostQuitMessage(g_selffail); return 0;
    }
    return DefWindowProc(h, m, w, l);
}

/* ------------------------------------------------------------------ construction */
static void build_ui(void) {
    g_tab = CreateWindowEx(0, WC_TABCONTROL, "", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP, 0, 0, 10, 10, g_main, (HMENU)ID_TAB, g_inst, NULL);
    SendMessage(g_tab, WM_SETFONT, (WPARAM)g_font, TRUE);
    const char *names[3] = {"  Detection  ", "  Scenarios  ", "  Algorithms and Benchmarks  "};
    for (int i = 0; i < 3; i++) { TCITEM ti; memset(&ti, 0, sizeof ti); ti.mask = TCIF_TEXT; ti.pszText = (LPSTR)names[i]; TabCtrl_InsertItem(g_tab, i, &ti); }
    g_status = CreateWindowEx(0, STATUSCLASSNAME, "Ready.", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, g_main, (HMENU)ID_STATUS, g_inst, NULL);
    SendMessage(g_status, WM_SETFONT, (WPARAM)g_font, TRUE);

    /* tab 0: detection */
    U.btnLoad = mkbtn(0, "Load CSV file...", ID_LOAD);
    U.lblGen = mk(0, "STATIC", "or generate:", SS_LEFT, 0, 0);
    U.edGen = mk(0, "EDIT", "20000", ES_NUMBER | ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, ID_EDGEN);
    U.btnGen = mkbtn(0, "Generate", ID_GEN);
    U.btnDetect = mkbtn(0, "Run detection", ID_DETECT);
    U.btnExpA = mkbtn(0, "Export alerts...", ID_EXPA);
    U.lblInfo = mk(0, "STATIC", "", SS_LEFT, 0, 0);
    U.lvA = make_lv(0, ID_LVA);
    add_col(U.lvA, 0, "#", 45, 1); add_col(U.lvA, 1, "Severity", 80, 0); add_col(U.lvA, 2, "Rule", 160, 0);
    add_col(U.lvA, 3, "Source IP", 120, 0); add_col(U.lvA, 4, "Host", 55, 1); add_col(U.lvA, 5, "Duration", 75, 1); add_col(U.lvA, 6, "Reason", 700, 0);
    U.edDetail = mk(0, "EDIT", "", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, WS_EX_CLIENTEDGE, ID_DETAIL);

    /* tab 1: scenarios */
    U.lblScn = mk(1, "STATIC", "Scenario:", SS_LEFT, 0, 0);
    U.cbScn = mk(1, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, ID_CBSCN);
    SendMessage(U.cbScn, CB_ADDSTRING, 0, (LPARAM)"1 - Normal operation");
    SendMessage(U.cbScn, CB_ADDSTRING, 0, (LPARAM)"2 - Capacity / constraint shock");
    SendMessage(U.cbScn, CB_ADDSTRING, 0, (LPARAM)"3 - Large-data stress");
    SendMessage(U.cbScn, CB_ADDSTRING, 0, (LPARAM)"All three scenarios");
    SendMessage(U.cbScn, CB_SETCURSEL, 0, 0);
    U.lblSize = mk(1, "STATIC", "Events (blank = default):", SS_LEFT, 0, 0);
    U.edSize = mk(1, "EDIT", "", ES_NUMBER | ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, ID_EDSIZE);
    U.btnScn = mkbtn(1, "Run scenario", ID_RUNSCN);
    U.btnExpS = mkbtn(1, "Export results...", ID_EXPS);
    U.lblNote = mk(1, "STATIC", "Every task gives the same input to two or more strategies. Select a row to compare them in the chart. Defaults: 20 000 events (scenario 3: 1 000 000, a few seconds).", SS_LEFT, 0, 0);
    U.lvS = make_lv(1, ID_LVS); init_result_cols(U.lvS);
    U.chS = mk(1, "CyberChart", "", 0, WS_EX_CLIENTEDGE, 0);

    /* tab 2: algorithms and benchmarks */
    U.lblN = mk(2, "STATIC", "Size n:", SS_LEFT, 0, 0);
    U.edN = mk(2, "EDIT", "", ES_NUMBER | ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, ID_EDN);
    U.chkAdv = mk(2, "BUTTON", "Adversarial", BS_AUTOCHECKBOX | WS_TABSTOP, 0, ID_ADV);
    U.btnAlg = mkbtn(2, "Run selected algorithm", ID_RUNALG);
    U.lblFam = mk(2, "STATIC", "Family:", SS_LEFT, 0, 0);
    U.cbFam = mk(2, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, ID_CBFAM);
    SendMessage(U.cbFam, CB_ADDSTRING, 0, (LPARAM)"all");
    int cnt; const AlgoEntry *t = algo_table(&cnt);
    for (int i = 0; i < cnt; i++) {
        char buf[48]; int seen = 0, nf = (int)SendMessage(U.cbFam, CB_GETCOUNT, 0, 0);
        for (int k = 0; k < nf && !seen; k++) { SendMessage(U.cbFam, CB_GETLBTEXT, (WPARAM)k, (LPARAM)buf); if (!strcmp(buf, t[i].family)) seen = 1; }
        if (!seen) SendMessage(U.cbFam, CB_ADDSTRING, 0, (LPARAM)t[i].family);
    }
    SendMessage(U.cbFam, CB_SETCURSEL, 0, 0);
    U.lblCls = mk(2, "STATIC", "Class:", SS_LEFT, 0, 0);
    U.cbCls = mk(2, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, ID_CBCLS);
    const char *cls[5] = {"small", "medium", "large", "adversarial", "all"};
    for (int i = 0; i < 5; i++) SendMessage(U.cbCls, CB_ADDSTRING, 0, (LPARAM)cls[i]);
    SendMessage(U.cbCls, CB_SETCURSEL, 0, 0);
    U.btnBench = mkbtn(2, "Run benchmark", ID_BENCH);
    U.btnClear = mkbtn(2, "Clear", ID_CLEAR);
    U.btnExpR = mkbtn(2, "Export...", ID_EXPR);
    U.lvAlg = make_lv(2, ID_LVALG);
    add_col(U.lvAlg, 0, "Algorithm", 170, 0); add_col(U.lvAlg, 1, "Family", 100, 0); add_col(U.lvAlg, 2, "Description", 260, 0);
    for (int i = 0; i < cnt; i++) { lv_text(U.lvAlg, i, 0, t[i].name); lv_text(U.lvAlg, i, 1, t[i].family); lv_text(U.lvAlg, i, 2, t[i].desc); }
    select_row(U.lvAlg, 0);
    U.lvR = make_lv(2, ID_LVR); init_result_cols(U.lvR);
    U.chR = mk(2, "CyberChart", "", 0, WS_EX_CLIENTEDGE, 0);

    g_pscn.lv = U.lvS; g_pscn.chart = U.chS; g_pscn.rs = &g_rs_sc; g_pscn.sel = -1;
    g_palg.lv = U.lvR; g_palg.chart = U.chR; g_palg.rs = &g_rs_al; g_palg.sel = -1;
    SetWindowLongPtr(U.chS, GWLP_USERDATA, (LONG_PTR)&g_pscn);
    SetWindowLongPtr(U.chR, GWLP_USERDATA, (LONG_PTR)&g_palg);
    SetWindowText(U.edDetail, "Load a CSV file or generate events, then run detection.");
    update_info();
    show_tab(0);
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cmd, int show) {
    (void)hp;
    g_inst = hi;
    if (cmd && strstr(cmd, "--selftest")) {
        const char *d = strstr(cmd, "--selftest") + 10;
        while (*d == ' ') d++;
        snprintf(g_selfdir, sizeof g_selfdir, "%s", d);
        size_t l = strlen(g_selfdir);
        while (l && (g_selfdir[l - 1] == ' ' || g_selfdir[l - 1] == '"')) g_selfdir[--l] = 0;
        if (g_selfdir[0] == '"') memmove(g_selfdir, g_selfdir + 1, strlen(g_selfdir));
        if (!g_selfdir[0]) snprintf(g_selfdir, sizeof g_selfdir, ".");
        g_selftest = 1;
    }
    INITCOMMONCONTROLSEX ic = {sizeof ic, ICC_LISTVIEW_CLASSES | ICC_TAB_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&ic);
    HDC sdc = GetDC(NULL); g_dpi = GetDeviceCaps(sdc, LOGPIXELSX); ReleaseDC(NULL, sdc);
    if (g_dpi < 96) g_dpi = 96;
    NONCLIENTMETRICS ncm; memset(&ncm, 0, sizeof ncm); ncm.cbSize = sizeof ncm;
    if (SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0)) g_font = CreateFontIndirect(&ncm.lfMessageFont);
    if (!g_font) g_font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

    WNDCLASS wc; memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = main_proc; wc.hInstance = hi; wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.lpszClassName = "CyberEngineMain";
    RegisterClass(&wc);
    WNDCLASS cc; memset(&cc, 0, sizeof cc);
    cc.lpfnWndProc = chart_proc; cc.hInstance = hi; cc.hCursor = LoadCursor(NULL, IDC_ARROW); cc.lpszClassName = "CyberChart";
    RegisterClass(&cc);

    g_main = CreateWindowEx(0, "CyberEngineMain", APP_TITLE, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, S(1220), S(780), NULL, NULL, hi, NULL);
    build_ui();
    layout();
    ShowWindow(g_main, show);
    UpdateWindow(g_main);
    if (g_selftest) SetTimer(g_main, 1, 700, NULL);

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessage(g_main, &msg)) { TranslateMessage(&msg); DispatchMessage(&msg); }
    }
    if (g_loaded) el_free(&g_ev);
    al_free(&g_al); rs_free(&g_rs_sc); rs_free(&g_rs_al);
    return (int)msg.wParam;
}
