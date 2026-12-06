/* sort.c - merge sort, quick sort (randomised 3-way), classic quick sort (first pivot) */
#include "algos.h"
#include "common.h"
#include <string.h>

int cmp_long(const void *a, const void *b) {
    long x = *(const long *)a, y = *(const long *)b;
    return (x > y) - (x < y);
}
int is_sorted_arr(const void *base, size_t n, size_t sz, CmpFn cmp) {
    const unsigned char *b = (const unsigned char *)base;
    for (size_t i = 1; i < n; i++) if (cmp(b + (i - 1) * sz, b + i * sz) > 0) return 0;
    return 1;
}

/* ---------- merge sort: T(n) = 2T(n/2) + O(n) ---------- */
static void msort(unsigned char *a, unsigned char *tmp, size_t n, size_t sz, CmpFn cmp) {
    if (n < 2) return;
    size_t h = n / 2;
    msort(a, tmp, h, sz, cmp);
    msort(a + h * sz, tmp, n - h, sz, cmp);
    if (cmp(a + (h - 1) * sz, a + h * sz) <= 0) return;          /* already ordered */
    memcpy(tmp, a, h * sz);
    size_t i = 0, j = h, k = 0;
    while (i < h && j < n) {
        if (cmp(tmp + i * sz, a + j * sz) <= 0) { memcpy(a + k * sz, tmp + i * sz, sz); i++; }
        else { memcpy(a + k * sz, a + j * sz, sz); j++; }
        k++;
    }
    while (i < h) { memcpy(a + k * sz, tmp + i * sz, sz); i++; k++; }
}
void merge_sort(void *base, size_t n, size_t sz, CmpFn cmp) {
    if (n < 2) return;
    unsigned char *tmp = (unsigned char *)xmalloc((n / 2 + 1) * sz);
    msort((unsigned char *)base, tmp, n, sz, cmp);
    xfree(tmp);
}

/* ---------- quick sort: random pivot, 3-way partition, recurse on smaller side ---------- */
static void swp(unsigned char *a, unsigned char *b, size_t sz) {
    unsigned char t[256];
    memcpy(t, a, sz); memcpy(a, b, sz); memcpy(b, t, sz);
}
static void qs(unsigned char *b, size_t lo, size_t hi, size_t sz, CmpFn cmp) {   /* [lo,hi) */
    unsigned char pv[256];
    while (hi - lo > 16) {
        size_t p = lo + (size_t)(rng_next() % (hi - lo));
        memcpy(pv, b + p * sz, sz);
        size_t lt = lo, i = lo, gt = hi;
        while (i < gt) {
            int r = cmp(b + i * sz, pv);
            if (r < 0) { swp(b + lt * sz, b + i * sz, sz); lt++; i++; }
            else if (r > 0) { gt--; swp(b + i * sz, b + gt * sz, sz); }
            else i++;
        }
        if (lt - lo < hi - gt) { qs(b, lo, lt, sz, cmp); lo = gt; }
        else { qs(b, gt, hi, sz, cmp); hi = lt; }
    }
    for (size_t i = lo + 1; i < hi; i++) {                         /* insertion sort for tiny ranges */
        unsigned char key[256];
        memcpy(key, b + i * sz, sz);
        size_t j = i;
        while (j > lo && cmp(b + (j - 1) * sz, key) > 0) { memcpy(b + j * sz, b + (j - 1) * sz, sz); j--; }
        memcpy(b + j * sz, key, sz);
    }
}
void quick_sort(void *base, size_t n, size_t sz, CmpFn cmp) {
    if (n < 2 || sz > 256) return;
    qs((unsigned char *)base, 0, n, sz, cmp);
}

/* ---------- classic Lomuto quick sort with first-element pivot (adversarial comparison) ---------- */
static void qf(unsigned char *b, size_t lo, size_t hi, size_t sz, CmpFn cmp) {
    while (hi - lo > 1) {
        size_t i = lo;
        for (size_t j = lo + 1; j < hi; j++)
            if (cmp(b + j * sz, b + lo * sz) < 0) { i++; swp(b + i * sz, b + j * sz, sz); }
        swp(b + lo * sz, b + i * sz, sz);
        qf(b, lo, i, sz, cmp);
        lo = i + 1;
    }
}
void quick_sort_first_pivot(void *base, size_t n, size_t sz, CmpFn cmp) {
    if (n < 2 || sz > 256) return;
    qf((unsigned char *)base, 0, n, sz, cmp);
}
