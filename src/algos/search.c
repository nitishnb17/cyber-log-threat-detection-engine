/* search.c - binary search (iterative + recursive), bounds, domain-specific index */
#include "algos.h"
#include "common.h"

long binary_search_iter(const long *a, size_t n, long key) {
    size_t lo = 0, hi = n;                       /* [lo,hi) */
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (a[mid] == key) return (long)mid;
        if (a[mid] < key) lo = mid + 1; else hi = mid;
    }
    return -1;
}
static long bsr(const long *a, size_t lo, size_t hi, long key) {
    if (lo >= hi) return -1;
    size_t mid = lo + (hi - lo) / 2;
    if (a[mid] == key) return (long)mid;
    return a[mid] < key ? bsr(a, mid + 1, hi, key) : bsr(a, lo, mid, key);
}
long binary_search_rec(const long *a, size_t n, long key) { return bsr(a, 0, n, key); }

size_t lower_bound_long(const long *a, size_t n, long key) {
    size_t lo = 0, hi = n;
    while (lo < hi) { size_t m = lo + (hi - lo) / 2; if (a[m] < key) lo = m + 1; else hi = m; }
    return lo;
}
size_t upper_bound_long(const long *a, size_t n, long key) {
    size_t lo = 0, hi = n;
    while (lo < hi) { size_t m = lo + (hi - lo) / 2; if (a[m] <= key) lo = m + 1; else hi = m; }
    return lo;
}

static int cmp_keyidx(const void *x, const void *y) {
    const KeyIdx *a = (const KeyIdx *)x, *b = (const KeyIdx *)y;
    return (a->key > b->key) - (a->key < b->key);
}
void index_build(Index *ix, const long *keys, size_t n) {
    ix->n = n;
    ix->e = (KeyIdx *)xmalloc((n ? n : 1) * sizeof(KeyIdx));
    for (size_t i = 0; i < n; i++) { ix->e[i].key = keys[i]; ix->e[i].idx = i; }
    merge_sort(ix->e, n, sizeof(KeyIdx), cmp_keyidx);   /* stable: equal keys keep original order */
}
void index_free(Index *ix) { xfree(ix->e); ix->e = NULL; ix->n = 0; }

size_t index_range(const Index *ix, long lo, long hi, size_t *first) {
    size_t a = 0, b = ix->n;
    while (a < b) { size_t m = a + (b - a) / 2; if (ix->e[m].key < lo) a = m + 1; else b = m; }
    size_t start = a;
    b = ix->n;
    while (a < b) { size_t m = a + (b - a) / 2; if (ix->e[m].key <= hi) a = m + 1; else b = m; }
    if (first) *first = start;
    return a > start ? a - start : 0;
}
