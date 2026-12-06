/* dp.c - 0/1 knapsack (DP + greedy), matrix chain, LCS, optimal BST, TSP (bitmask DP) */
#include "algos.h"
#include "common.h"
#include <stdio.h>
#include <string.h>

long knapsack_dp(const int *wt, const long *val, int n, int cap, int *chosen) {
    if (chosen) for (int i = 0; i < n; i++) chosen[i] = 0;
    if (n <= 0 || cap < 0) return 0;
    size_t W = (size_t)cap + 1;
    long *dp = (long *)xcalloc(W, sizeof(long));
    unsigned char *keep = chosen ? (unsigned char *)xcalloc((size_t)n, W) : NULL;
    for (int i = 0; i < n; i++) {
        if (wt[i] < 0) continue;
        for (int c = cap; c >= wt[i]; c--) {
            long cand = dp[c - wt[i]] + val[i];
            if (cand > dp[c]) { dp[c] = cand; if (keep) keep[(size_t)i * W + (size_t)c] = 1; }
        }
    }
    long best = dp[cap];
    if (keep) {
        int c = cap;
        for (int i = n - 1; i >= 0; i--) if (keep[(size_t)i * W + (size_t)c]) { chosen[i] = 1; c -= wt[i]; }
    }
    xfree(dp); xfree(keep);
    return best;
}

typedef struct { double r; int i; } Ratio;
static int cmp_ratio_desc(const void *a, const void *b) {
    const Ratio *x = (const Ratio *)a, *y = (const Ratio *)b;
    return (x->r < y->r) - (x->r > y->r);
}
long knapsack_greedy(const int *wt, const long *val, int n, int cap, int *chosen) {
    if (chosen) for (int i = 0; i < n; i++) chosen[i] = 0;
    if (n <= 0) return 0;
    Ratio *r = (Ratio *)xmalloc((size_t)n * sizeof(Ratio));
    for (int i = 0; i < n; i++) { r[i].i = i; r[i].r = wt[i] > 0 ? (double)val[i] / wt[i] : 1e18; }
    merge_sort(r, (size_t)n, sizeof(Ratio), cmp_ratio_desc);
    long total = 0; int w = 0;
    for (int k = 0; k < n; k++) {
        int i = r[k].i;
        if (wt[i] >= 0 && w + wt[i] <= cap) { w += wt[i]; total += val[i]; if (chosen) chosen[i] = 1; }
    }
    xfree(r);
    return total;
}

/* ---- matrix chain: dims has n+1 entries ---- */
static size_t paren_build(char *buf, size_t cap, size_t pos, const int *s, int n, int i, int j) {
    if (pos + 16 >= cap) return pos;
    if (i == j) return pos + (size_t)snprintf(buf + pos, cap - pos, "A%d", i + 1);
    buf[pos++] = '(';
    pos = paren_build(buf, cap, pos, s, n, i, s[i * n + j]);
    buf[pos++] = ' ';
    pos = paren_build(buf, cap, pos, s, n, s[i * n + j] + 1, j);
    buf[pos++] = ')';
    buf[pos] = 0;
    return pos;
}
long matrix_chain(const long *dims, int n, char *paren, size_t plen) {
    if (n <= 0) { if (paren && plen) paren[0] = 0; return 0; }
    long *m = (long *)xcalloc((size_t)n * (size_t)n, sizeof(long));
    int *s = (int *)xcalloc((size_t)n * (size_t)n, sizeof(int));
    for (int len = 2; len <= n; len++)
        for (int i = 0; i + len - 1 < n; i++) {
            int j = i + len - 1;
            long best = -1; int bk = i;
            for (int k = i; k < j; k++) {
                long c = m[i * n + k] + m[(k + 1) * n + j] + dims[i] * dims[k + 1] * dims[j + 1];
                if (best < 0 || c < best) { best = c; bk = k; }
            }
            m[i * n + j] = best; s[i * n + j] = bk;
        }
    long res = m[0 * n + (n - 1)];
    if (paren && plen > 20) { paren[0] = 0; paren_build(paren, plen, 0, s, n, 0, n - 1); }
    xfree(m); xfree(s);
    return res;
}

/* ---- longest common subsequence ---- */
int lcs(const char *a, const char *b, char *out) {
    size_t la = strlen(a), lb = strlen(b);
    size_t W = lb + 1;
    unsigned short *t = (unsigned short *)xcalloc((la + 1) * W, sizeof(unsigned short));
    for (size_t i = 1; i <= la; i++)
        for (size_t j = 1; j <= lb; j++) {
            if (a[i - 1] == b[j - 1]) t[i * W + j] = (unsigned short)(t[(i - 1) * W + j - 1] + 1);
            else t[i * W + j] = t[(i - 1) * W + j] >= t[i * W + j - 1] ? t[(i - 1) * W + j] : t[i * W + j - 1];
        }
    int len = t[la * W + lb];
    if (out) {
        out[len] = 0;
        size_t i = la, j = lb; int k = len;
        while (i > 0 && j > 0) {
            if (a[i - 1] == b[j - 1]) { out[--k] = a[i - 1]; i--; j--; }
            else if (t[(i - 1) * W + j] >= t[i * W + j - 1]) i--;
            else j--;
        }
    }
    xfree(t);
    return len;
}

/* ---- optimal BST (successful searches only), O(n^3) ---- */
double optimal_bst(const double *p, int n) {
    if (n <= 0) return 0;
    size_t N = (size_t)n + 1;
    double *e = (double *)xcalloc(N * N, sizeof(double));
    double *pre = (double *)xcalloc(N, sizeof(double));
    for (int i = 0; i < n; i++) pre[i + 1] = pre[i] + p[i];
    for (int len = 1; len <= n; len++)
        for (int i = 0; i + len <= n; i++) {
            int j = i + len;                                   /* keys i..j-1 */
            double best = 1e300, sum = pre[j] - pre[i];
            for (int r = i; r < j; r++) {
                double c = e[(size_t)i * N + (size_t)r] + e[(size_t)(r + 1) * N + (size_t)j] + sum;
                if (c < best) best = c;
            }
            e[(size_t)i * N + (size_t)j] = best;
        }
    double res = e[(size_t)0 * N + (size_t)n];
    xfree(e); xfree(pre);
    return res;
}

/* ---- TSP, Held-Karp bitmask DP (bounded: n <= 16) ---- */
double tsp_dp(const double *d, int n, int *tour) {
    if (n <= 0 || n > 16) return -1;
    if (n == 1) { if (tour) tour[0] = 0; return 0; }
    size_t S = (size_t)1 << n;
    double *dp = (double *)xmalloc(S * (size_t)n * sizeof(double));
    signed char *par = (signed char *)xmalloc(S * (size_t)n);
    for (size_t i = 0; i < S * (size_t)n; i++) { dp[i] = INF_D; par[i] = -1; }
    dp[1 * (size_t)n + 0] = 0;
    for (size_t mask = 1; mask < S; mask++) {
        if (!(mask & 1)) continue;
        for (int last = 0; last < n; last++) {
            double cur = dp[mask * (size_t)n + (size_t)last];
            if (!(mask & ((size_t)1 << last)) || cur >= INF_D / 2) continue;
            for (int nx = 1; nx < n; nx++) {
                if (mask & ((size_t)1 << nx)) continue;
                size_t nm = mask | ((size_t)1 << nx);
                double c = cur + d[last * n + nx];
                if (c < dp[nm * (size_t)n + (size_t)nx]) { dp[nm * (size_t)n + (size_t)nx] = c; par[nm * (size_t)n + (size_t)nx] = (signed char)last; }
            }
        }
    }
    size_t full = S - 1;
    double best = INF_D; int bl = 0;
    for (int last = 1; last < n; last++) {
        double c = dp[full * (size_t)n + (size_t)last] + d[last * n + 0];
        if (c < best) { best = c; bl = last; }
    }
    if (tour) {
        size_t mask = full; int cur = bl;
        for (int k = n - 1; k >= 0; k--) {
            tour[k] = cur;
            int pv = par[mask * (size_t)n + (size_t)cur];
            mask &= ~((size_t)1 << cur);
            cur = pv < 0 ? 0 : pv;
        }
    }
    xfree(dp); xfree(par);
    return best;
}
