/* numtheory.c - gcd, extended gcd, Chinese Remainder Theorem (general moduli) */
#include "algos.h"
#include "common.h"

#ifdef __SIZEOF_INT128__
__extension__ typedef __int128 i128;
#else
typedef long long i128;
#endif

long gcd_l(long a, long b) {
    if (a < 0) a = -a;
    if (b < 0) b = -b;
    while (b) { long t = a % b; a = b; b = t; }
    return a;
}
long ext_gcd(long a, long b, long *x, long *y) {
    long x0 = 1, y0 = 0, x1 = 0, y1 = 1;
    while (b) {
        long q = a / b, t;
        t = a - q * b; a = b; b = t;
        t = x0 - q * x1; x0 = x1; x1 = t;
        t = y0 - q * y1; y0 = y1; y1 = t;
    }
    if (a < 0) { a = -a; x0 = -x0; y0 = -y0; }
    *x = x0; *y = y0;
    return a;
}
static long norm(i128 v, long m) { i128 r = v % m; if (r < 0) r += m; return (long)r; }

/* Solve x = rem[i] (mod mod[i]) for all i. Returns 1 and sets x in [0,M) with M = lcm(mod). */
int crt(const long *rem, const long *mod, int n, long *x, long *M) {
    long cx = 0, cm = 1;
    for (int i = 0; i < n; i++) {
        long mi = mod[i];
        if (mi <= 0) return 0;
        long ri = norm(rem[i], mi);
        long g = gcd_l(cm, mi);
        long diff = ri - cx;
        if (diff % g != 0) return 0;
        long m1 = cm / g, mi1 = mi / g;
        long t = 0;
        if (mi1 > 1) {
            long inv, tmp;
            ext_gcd(m1 % mi1, mi1, &inv, &tmp);
            inv = norm(inv, mi1);
            t = norm((i128)(diff / g) * inv, mi1);
        }
        i128 lcm = (i128)cm * mi1;
        if (lcm > (i128)4000000000000000000LL) return 0;
        cx = norm((i128)cx + (i128)cm * t, (long)lcm);
        cm = (long)lcm;
    }
    if (x) *x = cx;
    if (M) *M = cm;
    return 1;
}
