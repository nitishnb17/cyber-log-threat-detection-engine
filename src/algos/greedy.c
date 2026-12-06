/* greedy.c - activity selection, interval partitioning, Huffman coding */
#include "algos.h"
#include "common.h"
#include <string.h>

typedef struct { long s, f; int id; } Iv;
static int cmp_by_finish(const void *a, const void *b) {
    const Iv *x = (const Iv *)a, *y = (const Iv *)b;
    if (x->f != y->f) return (x->f > y->f) - (x->f < y->f);
    return (x->s > y->s) - (x->s < y->s);
}
static int cmp_by_start(const void *a, const void *b) {
    const Iv *x = (const Iv *)a, *y = (const Iv *)b;
    if (x->s != y->s) return (x->s > y->s) - (x->s < y->s);
    return (x->id > y->id) - (x->id < y->id);
}

/* Greedy by earliest finish time: maximises the number of compatible activities. */
int activity_selection(const long *s, const long *f, int n, int *sel) {
    if (n <= 0) return 0;
    Iv *v = (Iv *)xmalloc((size_t)n * sizeof(Iv));
    for (int i = 0; i < n; i++) { v[i].s = s[i]; v[i].f = f[i]; v[i].id = i; sel[i] = 0; }
    merge_sort(v, (size_t)n, sizeof(Iv), cmp_by_finish);
    int cnt = 0; long last = -1;
    for (int i = 0; i < n; i++)
        if (cnt == 0 || v[i].s >= last) { sel[v[i].id] = 1; last = v[i].f; cnt++; }
    xfree(v);
    return cnt;
}

/* Interval partitioning: sort by start, reuse the room that frees up earliest (min-heap on finish). */
typedef struct { long f; int room; } RoomEnt;
static void room_sift_up(RoomEnt *h, int k) {
    while (k > 0) {
        int p = (k - 1) / 2;
        if (h[p].f <= h[k].f) break;
        RoomEnt t = h[p]; h[p] = h[k]; h[k] = t; k = p;
    }
}
static void room_sift_down(RoomEnt *h, int n, int k) {
    for (;;) {
        int l = 2 * k + 1, r = l + 1, m = k;
        if (l < n && h[l].f < h[m].f) m = l;
        if (r < n && h[r].f < h[m].f) m = r;
        if (m == k) break;
        RoomEnt t = h[m]; h[m] = h[k]; h[k] = t; k = m;
    }
}
int interval_partition(const long *s, const long *f, int n, int *room) {
    if (n <= 0) return 0;
    Iv *v = (Iv *)xmalloc((size_t)n * sizeof(Iv));
    for (int i = 0; i < n; i++) { v[i].s = s[i]; v[i].f = f[i]; v[i].id = i; }
    merge_sort(v, (size_t)n, sizeof(Iv), cmp_by_start);
    RoomEnt *h = (RoomEnt *)xmalloc((size_t)n * sizeof(RoomEnt));
    int hn = 0, rooms = 0;
    for (int i = 0; i < n; i++) {
        if (hn > 0 && h[0].f <= v[i].s) {                    /* earliest-free room is available */
            h[0].f = v[i].f;
            room[v[i].id] = h[0].room;
            room_sift_down(h, hn, 0);
        } else {                                             /* open a new room */
            h[hn].f = v[i].f; h[hn].room = rooms; room[v[i].id] = rooms;
            rooms++; hn++;
            room_sift_up(h, hn - 1);
        }
    }
    xfree(v); xfree(h);
    return rooms;
}

/* ---------------- Huffman coding ---------------- */
typedef struct { long w; int id; } HNode;
static int hless(const HNode *a, const HNode *b) { return a->w < b->w || (a->w == b->w && a->id < b->id); }
static void hpush(HNode *h, int *n, HNode x) {
    int k = (*n)++;
    h[k] = x;
    while (k > 0) { int p = (k - 1) / 2; if (hless(&h[k], &h[p])) { HNode t = h[k]; h[k] = h[p]; h[p] = t; k = p; } else break; }
}
static HNode hpop(HNode *h, int *n) {
    HNode top = h[0];
    h[0] = h[--(*n)];
    int k = 0;
    for (;;) {
        int l = 2 * k + 1, r = l + 1, m = k;
        if (l < *n && hless(&h[l], &h[m])) m = l;
        if (r < *n && hless(&h[r], &h[m])) m = r;
        if (m == k) break;
        HNode t = h[m]; h[m] = h[k]; h[k] = t; k = m;
    }
    return top;
}
static void assign_codes(HuffTable *t, int node, char *buf, int depth) {
    if (t->lc[node] < 0) {
        if (depth == 0) { buf[0] = '0'; depth = 1; }          /* single-symbol text */
        buf[depth] = 0;
        t->code[t->sym[node]] = (char *)xmalloc((size_t)depth + 1);
        memcpy(t->code[t->sym[node]], buf, (size_t)depth + 1);
        return;
    }
    buf[depth] = '0'; assign_codes(t, t->lc[node], buf, depth + 1);
    buf[depth] = '1'; assign_codes(t, t->rc[node], buf, depth + 1);
}
int huffman_build(HuffTable *t, const unsigned char *text, size_t n) {
    memset(t, 0, sizeof *t);
    t->root = -1;
    long freq[256] = {0};
    for (size_t i = 0; i < n; i++) freq[text[i]]++;
    HNode heap[256];
    int hn = 0;
    for (int c = 0; c < 256; c++) {
        t->lc[c] = t->rc[c] = -1;
        if (freq[c]) { t->sym[c] = c; hpush(heap, &hn, (HNode){freq[c], c}); t->nsym++; }
    }
    t->nodes = 256;
    if (t->nsym == 0) return 0;
    while (hn > 1) {
        HNode a = hpop(heap, &hn), b = hpop(heap, &hn);
        int id = t->nodes++;
        t->lc[id] = a.id; t->rc[id] = b.id; t->sym[id] = -1;
        hpush(heap, &hn, (HNode){a.w + b.w, id});
    }
    t->root = heap[0].id;
    char *buf = (char *)xmalloc(520);
    assign_codes(t, t->root, buf, 0);
    xfree(buf);
    return t->nsym;
}
char *huffman_encode(const HuffTable *t, const unsigned char *text, size_t n, size_t *nbits) {
    size_t total = 0;
    for (size_t i = 0; i < n; i++) total += strlen(t->code[text[i]]);
    char *out = (char *)xmalloc(total + 1);
    size_t k = 0;
    for (size_t i = 0; i < n; i++) { const char *c = t->code[text[i]]; size_t l = strlen(c); memcpy(out + k, c, l); k += l; }
    out[k] = 0;
    if (nbits) *nbits = total;
    return out;
}
size_t huffman_decode(const HuffTable *t, const char *bits, size_t nbits, unsigned char *out) {
    size_t k = 0;
    if (t->root < 0) return 0;
    if (t->lc[t->root] < 0) {                                  /* single symbol: every bit is that symbol */
        for (size_t i = 0; i < nbits; i++) out[k++] = (unsigned char)t->sym[t->root];
        return k;
    }
    int cur = t->root;
    for (size_t i = 0; i < nbits; i++) {
        cur = bits[i] == '0' ? t->lc[cur] : t->rc[cur];
        if (t->lc[cur] < 0) { out[k++] = (unsigned char)t->sym[cur]; cur = t->root; }
    }
    return k;
}
void huffman_free(HuffTable *t) {
    for (int c = 0; c < 256; c++) { xfree(t->code[c]); t->code[c] = NULL; }
}
