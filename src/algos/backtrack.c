/* backtrack.c - N-Queens and subset sum by backtracking */
#include "algos.h"
#include "common.h"
#include <string.h>

static long nq(int n, int row, unsigned cols, unsigned d1, unsigned d2) {
    if (row == n) return 1;
    long cnt = 0;
    unsigned avail = ((1u << n) - 1) & ~(cols | d1 | d2);
    while (avail) {
        unsigned bit = avail & (~avail + 1);
        avail ^= bit;
        cnt += nq(n, row + 1, cols | bit, ((d1 | bit) << 1) & ((1u << n) - 1), (d2 | bit) >> 1);
    }
    return cnt;
}
long nqueens_count(int n) { return (n <= 0 || n > 16) ? 0 : nq(n, 0, 0, 0, 0); }

static int nq_first(int n, int row, int *col) {
    if (row == n) return 1;
    for (int c = 0; c < n; c++) {
        int ok = 1;
        for (int r = 0; r < row && ok; r++) if (col[r] == c || col[r] - c == r - row || col[r] - c == row - r) ok = 0;
        if (!ok) continue;
        col[row] = c;
        if (nq_first(n, row + 1, col)) return 1;
    }
    return 0;
}
int nqueens_first(int n, int *col) { return n <= 0 ? 0 : nq_first(n, 0, col); }

static int ss(const long *a, const long *suf, int i, int n, long rem, int *chosen) {
    if (rem == 0) return 1;
    if (i == n || rem < 0 || suf[i] < rem) return 0;                 /* prune: cannot reach rem */
    chosen[i] = 1;
    if (ss(a, suf, i + 1, n, rem - a[i], chosen)) return 1;
    chosen[i] = 0;
    return ss(a, suf, i + 1, n, rem, chosen);
}
/* items must be non-negative */
int subset_sum_bt(const long *a, int n, long target, int *chosen) {
    for (int i = 0; i < n; i++) { chosen[i] = 0; if (a[i] < 0) return 0; }
    if (target < 0) return 0;
    long *suf = (long *)xmalloc((size_t)(n + 1) * sizeof(long));
    suf[n] = 0;
    for (int i = n - 1; i >= 0; i--) suf[i] = suf[i + 1] + a[i];
    int r = ss(a, suf, 0, n, target, chosen);
    xfree(suf);
    return r;
}
