/* divide.c - max subarray (D&C), fast powering, celebrity, classical vs Strassen multiplication */
#include "algos.h"
#include "common.h"
#include <string.h>

/* ---- maximum subarray, divide and conquer: T(n) = 2T(n/2) + O(n) ---- */
static int64_t msa(const int64_t *a, size_t lo, size_t hi, size_t *bl, size_t *bh) {   /* [lo,hi), non-empty */
    if (hi - lo == 1) { *bl = lo; *bh = lo; return a[lo]; }
    size_t mid = lo + (hi - lo) / 2, l1, h1, l2, h2;
    int64_t left = msa(a, lo, mid, &l1, &h1);
    int64_t right = msa(a, mid, hi, &l2, &h2);
    int64_t s = 0, bestL = a[mid - 1]; size_t cl = mid - 1;
    for (size_t i = mid; i-- > lo;) { s += a[i]; if (s > bestL || i == mid - 1) { bestL = s; cl = i; } }
    s = 0; int64_t bestR = a[mid]; size_t cr = mid;
    for (size_t i = mid; i < hi; i++) { s += a[i]; if (s > bestR || i == mid) { bestR = s; cr = i; } }
    int64_t cross = bestL + bestR;
    if (left >= right && left >= cross) { *bl = l1; *bh = h1; return left; }
    if (right >= left && right >= cross) { *bl = l2; *bh = h2; return right; }
    *bl = cl; *bh = cr; return cross;
}
int64_t max_subarray_dc(const int64_t *a, size_t n, size_t *lo, size_t *hi) {
    size_t l = 0, h = 0;
    int64_t r = 0;
    if (n) r = msa(a, 0, n, &l, &h);
    if (lo) *lo = l;
    if (hi) *hi = h;
    return r;
}
int64_t max_subarray_kadane(const int64_t *a, size_t n, size_t *lo, size_t *hi) {
    if (!n) { if (lo) *lo = 0; if (hi) *hi = 0; return 0; }
    int64_t best = a[0], cur = a[0];
    size_t bl = 0, bh = 0, cl = 0;
    for (size_t i = 1; i < n; i++) {
        if (cur < 0) { cur = a[i]; cl = i; } else cur += a[i];
        if (cur > best) { best = cur; bl = cl; bh = i; }
    }
    if (lo) *lo = bl;
    if (hi) *hi = bh;
    return best;
}

/* ---- fast powering: T(e) = T(e/2) + O(1) ---- */
uint64_t mul_mod(uint64_t a, uint64_t b, uint64_t m) {
#ifdef __SIZEOF_INT128__
    __extension__ typedef unsigned __int128 u128;
    return (uint64_t)(((u128)a * b) % m);
#else
    uint64_t r = 0; a %= m;
    while (b) { if (b & 1) { r += a; if (r >= m) r -= m; } a <<= 1; if (a >= m) a -= m; b >>= 1; }
    return r;
#endif
}
uint64_t pow_mod(uint64_t b, uint64_t e, uint64_t m) {
    if (m == 1) return 0;
    uint64_t r = 1; b %= m;
    while (e) { if (e & 1) r = mul_mod(r, b, m); b = mul_mod(b, b, m); e >>= 1; }
    return r;
}

/* ---- celebrity discovery: knows[i*n+j] = 1 if i knows j ---- */
int celebrity(const unsigned char *k, int n) {
    if (n <= 0) return -1;
    int c = 0;
    for (int i = 1; i < n; i++) if (k[c * n + i]) c = i;          /* c knows i => c cannot be celebrity */
    for (int i = 0; i < n; i++) {
        if (i == c) continue;
        if (k[c * n + i] || !k[i * n + c]) return -1;
    }
    return c;
}
int celebrity_bruteforce(const unsigned char *k, int n) {
    for (int c = 0; c < n; c++) {
        int ok = 1;
        for (int i = 0; i < n && ok; i++) if (i != c && (k[c * n + i] || !k[i * n + c])) ok = 0;
        if (ok) return c;
    }
    return -1;
}

/* ---- matrix multiplication ---- */
void matmul_classical(const double *A, const double *B, double *C, int n) {
    for (int i = 0; i < n; i++) {
        for (int j = 0; j < n; j++) C[i * n + j] = 0;
        for (int k = 0; k < n; k++) {
            double a = A[i * n + k];
            for (int j = 0; j < n; j++) C[i * n + j] += a * B[k * n + j];
        }
    }
}
#define STRASSEN_CUTOFF 32
static void blk_get(const double *s, int n, int r, int c, double *d, int h) {
    for (int i = 0; i < h; i++) memcpy(d + i * h, s + (r + i) * n + c, (size_t)h * sizeof(double));
}
static void blk_put(double *d, int n, int r, int c, const double *s, int h) {
    for (int i = 0; i < h; i++) memcpy(d + (r + i) * n + c, s + i * h, (size_t)h * sizeof(double));
}
static void madd(const double *a, const double *b, double *c, int h) { for (int i = 0; i < h * h; i++) c[i] = a[i] + b[i]; }
static void msub(const double *a, const double *b, double *c, int h) { for (int i = 0; i < h * h; i++) c[i] = a[i] - b[i]; }

static void strassen_rec(const double *A, const double *B, double *C, int n) {   /* n power of two */
    if (n <= STRASSEN_CUTOFF) { matmul_classical(A, B, C, n); return; }
    int h = n / 2;
    size_t hb = (size_t)h * h * sizeof(double);
    double *blk[17];
    for (int i = 0; i < 17; i++) blk[i] = (double *)xmalloc(hb);
    double *A11 = blk[0], *A12 = blk[1], *A21 = blk[2], *A22 = blk[3];
    double *B11 = blk[4], *B12 = blk[5], *B21 = blk[6], *B22 = blk[7];
    double *M1 = blk[8], *M2 = blk[9], *M3 = blk[10], *M4 = blk[11], *M5 = blk[12], *M6 = blk[13], *M7 = blk[14];
    double *T1 = blk[15], *T2 = blk[16];
    blk_get(A, n, 0, 0, A11, h); blk_get(A, n, 0, h, A12, h); blk_get(A, n, h, 0, A21, h); blk_get(A, n, h, h, A22, h);
    blk_get(B, n, 0, 0, B11, h); blk_get(B, n, 0, h, B12, h); blk_get(B, n, h, 0, B21, h); blk_get(B, n, h, h, B22, h);
    madd(A11, A22, T1, h); madd(B11, B22, T2, h); strassen_rec(T1, T2, M1, h);
    madd(A21, A22, T1, h); strassen_rec(T1, B11, M2, h);
    msub(B12, B22, T2, h); strassen_rec(A11, T2, M3, h);
    msub(B21, B11, T2, h); strassen_rec(A22, T2, M4, h);
    madd(A11, A12, T1, h); strassen_rec(T1, B22, M5, h);
    msub(A21, A11, T1, h); madd(B11, B12, T2, h); strassen_rec(T1, T2, M6, h);
    msub(A12, A22, T1, h); madd(B21, B22, T2, h); strassen_rec(T1, T2, M7, h);
    /* C11 = M1+M4-M5+M7, C12 = M3+M5, C21 = M2+M4, C22 = M1-M2+M3+M6 */
    madd(M1, M4, T1, h); msub(T1, M5, T1, h); madd(T1, M7, T1, h); blk_put(C, n, 0, 0, T1, h);
    madd(M3, M5, T1, h); blk_put(C, n, 0, h, T1, h);
    madd(M2, M4, T1, h); blk_put(C, n, h, 0, T1, h);
    msub(M1, M2, T1, h); madd(T1, M3, T1, h); madd(T1, M6, T1, h); blk_put(C, n, h, h, T1, h);
    for (int i = 0; i < 17; i++) xfree(blk[i]);
}
void matmul_strassen(const double *A, const double *B, double *C, int n) {
    int m = 1;
    while (m < n) m <<= 1;
    if (m == n) { strassen_rec(A, B, C, n); return; }
    size_t bytes = (size_t)m * m * sizeof(double);
    double *PA = (double *)xcalloc(1, bytes), *PB = (double *)xcalloc(1, bytes), *PC = (double *)xmalloc(bytes);
    for (int i = 0; i < n; i++) {
        memcpy(PA + (size_t)i * m, A + (size_t)i * n, (size_t)n * sizeof(double));
        memcpy(PB + (size_t)i * m, B + (size_t)i * n, (size_t)n * sizeof(double));
    }
    strassen_rec(PA, PB, PC, m);
    for (int i = 0; i < n; i++) memcpy(C + (size_t)i * n, PC + (size_t)i * m, (size_t)n * sizeof(double));
    xfree(PA); xfree(PB); xfree(PC);
}
