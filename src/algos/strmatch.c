/* strmatch.c - naive, Rabin-Karp, finite automaton and KMP string matching */
#include "algos.h"
#include "common.h"
#include <string.h>

#define RECORD(count, pos, maxpos, idx) do { if ((pos) && (count) < (maxpos)) (pos)[count] = (long)(idx); (count)++; } while (0)

long naive_search(const char *t, size_t n, const char *p, size_t m, long *pos, long maxpos) {
    if (m == 0 || m > n) return 0;
    long cnt = 0;
    for (size_t i = 0; i + m <= n; i++) {
        size_t j = 0;
        while (j < m && t[i + j] == p[j]) j++;
        if (j == m) RECORD(cnt, pos, maxpos, i);
    }
    return cnt;
}

long rabin_karp(const char *t, size_t n, const char *p, size_t m, long *pos, long maxpos) {
    if (m == 0 || m > n) return 0;
    const uint64_t MOD = 1000000007ULL, B = 256;
    uint64_t h = pow_mod(B, m - 1, MOD), hp = 0, ht = 0;
    for (size_t i = 0; i < m; i++) { hp = (hp * B + (unsigned char)p[i]) % MOD; ht = (ht * B + (unsigned char)t[i]) % MOD; }
    long cnt = 0;
    for (size_t i = 0; i + m <= n; i++) {
        if (hp == ht && memcmp(t + i, p, m) == 0) RECORD(cnt, pos, maxpos, i);
        if (i + m < n) {
            ht = (ht + MOD - ((unsigned char)t[i] * h) % MOD) % MOD;
            ht = (ht * B + (unsigned char)t[i + m]) % MOD;
        }
    }
    return cnt;
}

long automaton_search(const char *t, size_t n, const char *p, size_t m, long *pos, long maxpos) {
    if (m == 0 || m > n) return 0;
    int *dfa = (int *)xcalloc((m + 1) * 256, sizeof(int));          /* dfa[state*256 + c] */
    dfa[(unsigned char)p[0]] = 1;
    size_t X = 0;
    for (size_t j = 1; j <= m; j++) {
        memcpy(dfa + j * 256, dfa + X * 256, 256 * sizeof(int));
        if (j < m) { dfa[j * 256 + (unsigned char)p[j]] = (int)j + 1; X = (size_t)dfa[X * 256 + (unsigned char)p[j]]; }
    }
    long cnt = 0; size_t st = 0;
    for (size_t i = 0; i < n; i++) {
        st = (size_t)dfa[st * 256 + (unsigned char)t[i]];
        if (st == m) RECORD(cnt, pos, maxpos, i + 1 - m);
    }
    xfree(dfa);
    return cnt;
}

long kmp_search(const char *t, size_t n, const char *p, size_t m, long *pos, long maxpos) {
    if (m == 0 || m > n) return 0;
    size_t *fail = (size_t *)xmalloc(m * sizeof(size_t));
    fail[0] = 0;
    for (size_t i = 1, k = 0; i < m; i++) {
        while (k > 0 && p[i] != p[k]) k = fail[k - 1];
        if (p[i] == p[k]) k++;
        fail[i] = k;
    }
    long cnt = 0; size_t k = 0;
    for (size_t i = 0; i < n; i++) {
        while (k > 0 && (k == m || t[i] != p[k])) k = fail[k - 1];
        if (t[i] == p[k]) k++;
        if (k == m) RECORD(cnt, pos, maxpos, i + 1 - m);
    }
    xfree(fail);
    return cnt;
}
