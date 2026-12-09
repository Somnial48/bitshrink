/* BitShrink - nucleu nativ (C99, fara dependente).
 *
 * Contine: RLE-optim, LZW-FP, LZ77-optim, codare aritmetica (flux identic cu
 * implementarile Python), plus algoritmii noi "cm-mix" (context mixing) si
 * "lz-arith" (LZ + codare aritmetica, parsing prin drum minim), BWT prin SA-IS,
 * MTF, predictorul MED si compensarea de miscare prin cautare exhaustiva.
 *
 * Reguli: nicio codare Huffman; nicio parsare de tip "cea mai lunga potrivire".
 * Decodoarele primesc date NESIGURE: orice citire/scriere este verificata.
 * Partea de codare foloseste numai aritmetica intreaga, deci arhivele sunt
 * portabile intre platforme. Numerele reale apar doar in preturi si statistici.
 *
 * Coduri de retur: >=0 lungimea rezultatului; negative = erori (vezi BS_ERR_*).
 */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t i32;
typedef int64_t i64;

#define BS_ERR_CAP (-1)   /* tamponul de iesire e prea mic */
#define BS_ERR_DATA (-2)  /* date corupte */
#define BS_ERR_MEM (-3)   /* memorie insuficienta */
#define BS_ERR_ARG (-4)   /* parametri invalizi */
#define BS_ERR_VERIFY (-6) /* verificarea in paralel a gasit o diferenta (nu se livreaza nimic) */

enum { K_LITERAL, K_COPY, K_RUN, K_PHRASE, K_BYTE };
typedef struct { i32 start, length; float bits; i32 kind; } bs_seg;

API int bs_abi(void) { return 3; }

static inline void seg_add(bs_seg *s, i64 cap, i64 *cnt, i64 st, i64 len, double bits, int kind) {
    if (s && *cnt < cap && st < cap) {
        s[*cnt].start = (i32)st; s[*cnt].length = (i32)len; s[*cnt].bits = (float)bits; s[*cnt].kind = kind;
        ++*cnt;
    }
}

/* ------------------------------------------------------------ biti */
typedef struct { u8 *o; i64 cap, n; u64 acc; int nb, fail; } bitw;
static inline void bw_put(bitw *b, u32 v, int n) {
    if (!n) return;
    b->acc = (b->acc << n) | (v & ((1ULL << n) - 1));
    b->nb += n;
    while (b->nb >= 8) {
        b->nb -= 8;
        if (b->n < b->cap) b->o[b->n++] = (u8)(b->acc >> b->nb); else b->fail = 1;
    }
    b->acc &= (1ULL << b->nb) - 1;
}
static inline int bitlen(u64 v) { int n = 0; while (v) { n++; v >>= 1; } return n; }
static inline void bw_gamma(bitw *b, u32 v) { int n = bitlen(v); bw_put(b, 0, n - 1); bw_put(b, v, n); }
static inline void bw_flush(bitw *b) {
    if (b->nb) { if (b->n < b->cap) b->o[b->n++] = (u8)(b->acc << (8 - b->nb)); else b->fail = 1; b->nb = 0; }
}
typedef struct { const u8 *d; i64 m, p; u64 acc; int nb, fail; } bitr;
static inline u32 br_get(bitr *b, int n) {
    if (!n) return 0;
    while (b->nb < n) {
        if (b->p >= b->m) { b->fail = 1; return 0; }
        b->acc = (b->acc << 8) | b->d[b->p++];
        b->nb += 8;
    }
    b->nb -= n;
    u32 v = (u32)((b->acc >> b->nb) & ((1ULL << n) - 1));
    b->acc &= (1ULL << b->nb) - 1;
    return v;
}

/* ------------------------------------------------------------ RLE optim */
API i64 bs_rle_compress(const u8 *d, i64 n, u8 *out, i64 cap, bs_seg *seg, i64 seg_cap, i64 *seg_n, i64 *stats) {
    enum { MAXL = 128, MAXR = 129, RING = 512 };
    if (seg_n) *seg_n = 0;
    stats[0] = stats[1] = 0;
    if (n == 0) return 0;
    i64 *cost = calloc((size_t)n + 1, sizeof(i64));
    u8 *len = malloc((size_t)n);
    u8 *isrun = malloc((size_t)n);
    i32 *run = malloc((size_t)n * sizeof(i32));
    i64 r = BS_ERR_MEM;
    if (!cost || !len || !isrun || !run) goto done;
    run[n - 1] = 1;
    for (i64 i = n - 2; i >= 0; i--) run[i] = d[i] == d[i + 1] ? run[i + 1] + 1 : 1;
    {
        static const int M = RING - 1;
        i64 lv[RING], lj[RING], rv[RING], rj[RING];
        int lh = 0, lt = 0, rh = 0, rt = 0;           /* cozi monotone circulare */
        for (i64 i = n - 1; i >= 0; i--) {
            i64 j = i + 1, aj = j + cost[j];
            while (lh != lt && lv[(lt - 1) & M] >= aj) lt = (lt - 1) & M;
            lv[lt] = aj; lj[lt] = j; lt = (lt + 1) & M;
            while (lj[lh] > i + MAXL) lh = (lh + 1) & M;
            i64 best = 1 + lv[lh] - i, blen = lj[lh] - i;
            int brun = 0;
            if (i + 1 < n && d[i] != d[i + 1]) rh = rt = 0;
            if (run[i] >= 2) {
                j = i + 2;
                i64 cj = cost[j];
                while (rh != rt && rv[(rt - 1) & M] >= cj) rt = (rt - 1) & M;
                rv[rt] = cj; rj[rt] = j; rt = (rt + 1) & M;
                while (rj[rh] > i + MAXR) rh = (rh + 1) & M;
                if (2 + rv[rh] <= best) { best = 2 + rv[rh]; blen = rj[rh] - i; brun = 1; }
            } else rh = rt = 0;
            cost[i] = best; len[i] = (u8)(blen - 1); isrun[i] = (u8)brun;
        }
    }
    {
        i64 i = 0, o = 0;
        while (i < n) {
            i64 k = (i64)len[i] + 1;
            if (isrun[i]) {
                if (o + 2 > cap) { r = BS_ERR_CAP; goto done; }
                out[o++] = (u8)(128 + k - 2); out[o++] = d[i];
                stats[0]++;
                if (seg) seg_add(seg, seg_cap, seg_n, i, k, 16, K_RUN);
            } else {
                if (o + k + 1 > cap) { r = BS_ERR_CAP; goto done; }
                out[o++] = (u8)(k - 1); memcpy(out + o, d + i, (size_t)k); o += k;
                stats[1]++;
                if (seg) seg_add(seg, seg_cap, seg_n, i, k, 8.0 * (k + 1), K_LITERAL);
            }
            i += k;
        }
        r = o;
    }
done:
    free(cost); free(len); free(isrun); free(run);
    return r;
}

API i64 bs_rle_decompress(const u8 *c, i64 m, u8 *out, i64 out_len) {
    i64 i = 0, o = 0;
    while (i < m) {
        int h = c[i++];
        if (h < 128) {
            i64 k = h + 1;
            if (i + k > m || o + k > out_len) return BS_ERR_DATA;
            memcpy(out + o, c + i, (size_t)k); i += k; o += k;
        } else {
            i64 k = h - 128 + 2;
            if (i >= m || o + k > out_len) return BS_ERR_DATA;
            memset(out + o, c[i++], (size_t)k); o += k;
        }
    }
    return o;
}

/* ------------------------------------------------------------ LZW-FP */
typedef struct { u64 *key; u32 *val; u32 mask; } lzw_map;
static inline u32 lzw_slot(const lzw_map *m, u64 k) {
    u32 h = (u32)((k * 0x9E3779B97F4A7C15ULL) >> 32) & m->mask;
    while (m->key[h] && m->key[h] != k + 1) h = (h + 1) & m->mask;
    return h;
}
static inline i64 lzw_get(const lzw_map *m, u32 node, u8 b) {
    u32 h = lzw_slot(m, ((u64)node << 8) | b);
    return m->key[h] ? (i64)m->val[h] : -1;
}
static inline i64 lzw_longest(const lzw_map *m, const u8 *d, i64 n, i64 i, u32 *code) {
    if (i >= n) return 0;
    u32 node = d[i]; i64 l = 1;
    while (i + l < n) {
        i64 nx = lzw_get(m, node, d[i + l]);
        if (nx < 0) break;
        node = (u32)nx; l++;
    }
    if (code) *code = node;
    return l;
}
API i64 bs_lzw_compress(const u8 *d, i64 n, u8 *out, i64 cap, int max_bits, bs_seg *seg, i64 seg_cap, i64 *seg_n, i64 *stats) {
    if (max_bits < 9 || max_bits > 24) return BS_ERR_ARG;
    if (seg_n) *seg_n = 0;
    u64 max_size = 1ULL << max_bits, lim = (u64)n + 300 < max_size ? (u64)n + 300 : max_size;
    u32 tb = 1024; while (tb < lim * 3) tb <<= 1;
    lzw_map m = { calloc(tb, sizeof(u64)), malloc(tb * sizeof(u32)), tb - 1 };
    u32 *depth = malloc((size_t)lim * sizeof(u32));
    i64 r = BS_ERR_MEM;
    if (!m.key || !m.val || !depth) goto done;
    for (int k = 0; k < 256; k++) depth[k] = 1;
    {
        bitw bw = { out, cap, 0, 0, 0, 0 };
        u64 size = 256; i64 i = 0, max_len = 1, phrases = 0, prev = -1;
        while (i < n) {
            if (prev >= 0 && size < max_size) {
                u64 key = ((u64)prev << 8) | d[i];
                u32 h = lzw_slot(&m, key);
                if (!m.key[h]) {
                    m.key[h] = key + 1; m.val[h] = (u32)size;
                    i64 ln = (i64)depth[prev] + 1;
                    depth[size] = (u32)ln;
                    if (ln > max_len) max_len = ln;
                } else depth[size] = 0;
                size++;
            }
            i64 L = lzw_longest(&m, d, n, i, NULL);
            i64 best_l = L, best = L + lzw_longest(&m, d, n, i + L, NULL);
            for (i64 l = L - 1; l > 0; l--) {
                if (l + max_len <= best) break;
                i64 v = l + lzw_longest(&m, d, n, i + l, NULL);
                if (v > best) { best = v; best_l = l; }
            }
            u32 node = d[i];
            for (i64 k = 1; k < best_l; k++) node = (u32)lzw_get(&m, node, d[i + k]);
            int w = bitlen(size - 1); if (w < 8) w = 8;
            bw_put(&bw, node, w);
            if (seg) seg_add(seg, seg_cap, seg_n, i, best_l, w, K_PHRASE);
            prev = node; i += best_l; phrases++;
        }
        bw_flush(&bw);
        stats[0] = phrases; stats[1] = (i64)size;
        r = bw.fail ? BS_ERR_CAP : bw.n;
    }
done:
    free(m.key); free(m.val); free(depth);
    return r;
}
API i64 bs_lzw_decompress(const u8 *c, i64 m, u8 *out, i64 out_len, int max_bits) {
    if (max_bits < 9 || max_bits > 24) return BS_ERR_ARG;
    if (out_len == 0) return 0;
    u64 max_size = 1ULL << max_bits, lim = (u64)out_len + 300 < max_size ? (u64)out_len + 300 : max_size;
    /* fiecare intrare = bucata contigua din iesire */
    u32 *ofs = malloc((size_t)lim * sizeof(u32)), *len = malloc((size_t)lim * sizeof(u32));
    i64 r = BS_ERR_MEM;
    if (!ofs || !len) goto done;
    {
        bitr br = { c, m, 0, 0, 0, 0 };
        u64 size = 256; i64 o = 0, prev_start = -1, prev_len = 0;
        r = BS_ERR_DATA;
        while (o < out_len) {
            u64 exp = size + ((prev_start >= 0 && size < max_size) ? 1 : 0);
            int w = bitlen(exp - 1); if (w < 8) w = 8;
            u32 code = br_get(&br, w);
            if (br.fail) goto done;
            i64 cur_start = o, cur_len;
            if (code < 256) {
                cur_len = 1;
                out[o] = (u8)code;
            } else if (code < size) {
                cur_len = len[code];
                if (cur_len == 0 || o + cur_len > out_len) goto done;
                for (i64 k = 0; k < cur_len; k++) out[o + k] = out[ofs[code] + k];
            } else if (code == size && prev_start >= 0) {
                cur_len = prev_len + 1;
                if (o + cur_len > out_len) goto done;
                for (i64 k = 0; k < cur_len; k++) out[o + k] = out[prev_start + k];
            } else goto done;
            if (prev_start >= 0 && size < max_size) {
                if (size >= lim) goto done;
                ofs[size] = (u32)prev_start; len[size] = (u32)(prev_len + 1); size++;
            }
            o += cur_len;
            prev_start = cur_start; prev_len = cur_len;
        }
        r = o;
    }
done:
    free(ofs); free(len);
    return r;
}

/* ------------------------------------------------------------ LZ77 optim */
#define LZ_MIN 3
#define LZ_MAX 258
static inline int lz_len_cost(int L) { return 2 * bitlen((u64)(L - LZ_MIN + 1)) - 1; }
static inline int lz_dist_cost(i64 d) { return 5 + bitlen((u64)d) - 1; }
static inline int lcp(const u8 *a, const u8 *b, int max) {
    int k = 0;
    while (k < max && a[k] == b[k]) k++;
    return k;
}
API i64 bs_lz77_compress(const u8 *d, i64 n, u8 *out, i64 cap, int window_bits, int effort, int nice,
                         bs_seg *seg, i64 seg_cap, i64 *seg_n, i64 *stats) {
    static const int CLS[] = {3, 5, 9, 17, 33, 65, 129, 257};   /* lungimea maxima a fiecarei clase de cost */
    if (window_bits < 1 || window_bits > 30) return BS_ERR_ARG;
    if (seg_n) *seg_n = 0;
    i64 window = 1LL << window_bits;
    u64 *cost = malloc(((size_t)n + 1) * sizeof(u64));
    u16 *blen = calloc((size_t)n + 1, sizeof(u16));
    i32 *bdist = calloc((size_t)n + 1, sizeof(i32));
    i32 *head = calloc(1u << 24, sizeof(i32));
    i32 *prev = calloc((size_t)n + 1, sizeof(i32));
    i32 *path = malloc(((size_t)n + 1) * sizeof(i32));
    i64 r = BS_ERR_MEM;
    if (!cost || !blen || !bdist || !head || !prev || !path) goto done;
    for (i64 i = 0; i <= n; i++) cost[i] = UINT64_MAX;
    cost[0] = 0;
    {
        i64 skip_until = 0, carry_len = 0, carry_dist = 0;
        for (i64 i = 0; i < n; i++) {
            u64 ci = cost[i];
            if (ci + 9 < cost[i + 1]) { cost[i + 1] = ci + 9; blen[i + 1] = 1; bdist[i + 1] = 0; }
            i64 maxl = n - i < LZ_MAX ? n - i : LZ_MAX;
            if (maxl < LZ_MIN) continue;
            u32 key = ((u32)d[i] << 16) | ((u32)d[i + 1] << 8) | d[i + 2];
            int eL[320]; i64 eD[320]; int ne = 0;
            if (i < skip_until) {
                carry_len--;
                if (carry_len >= LZ_MIN) { eL[0] = (int)(carry_len < maxl ? carry_len : maxl); eD[0] = carry_dist; ne = 1; }
            } else {
                int best = LZ_MIN - 1, tries = effort;
                i64 p = (i64)head[key] - 1;
                while (p >= 0 && tries > 0 && i - p <= window) {
                    int l = lcp(d + p, d + i, (int)maxl);
                    if (l > best) {
                        i64 dist = i - p;
                        for (size_t c = 0; c < sizeof(CLS) / sizeof(CLS[0]); c++)
                            if (best < CLS[c] && CLS[c] < l) { eL[ne] = CLS[c]; eD[ne++] = dist; }
                        eL[ne] = l; eD[ne++] = dist;
                        best = l;
                        if (l == maxl) break;
                    }
                    p = (i64)prev[p] - 1;
                    tries--;
                }
                if (best >= nice) { skip_until = i + best; carry_len = best; carry_dist = eD[ne - 1]; }
            }
            for (int e = 0; e < ne; e++) {
                u64 c = ci + 1 + lz_len_cost(eL[e]) + lz_dist_cost(eD[e]);
                i64 j = i + eL[e];
                if (c < cost[j]) { cost[j] = c; blen[j] = (u16)eL[e]; bdist[j] = (i32)eD[e]; }
            }
            prev[i] = head[key];
            head[key] = (i32)(i + 1);
        }
    }
    {
        i64 np = 0, j = n;
        while (j > 0) { path[np++] = (i32)j; j -= blen[j]; }
        bitw bw = { out, cap, 0, 0, 0, 0 };
        i64 nl = 0, nm = 0, sl = 0, sd = 0;
        for (i64 q = np - 1; q >= 0; q--) {
            i64 e = path[q]; int L = blen[e]; i64 dist = bdist[e], pos = e - L;
            if (dist == 0) {
                bw_put(&bw, 0, 1); bw_put(&bw, d[pos], 8); nl++;
                if (seg) seg_add(seg, seg_cap, seg_n, pos, 1, 9, K_LITERAL);
            } else {
                bw_put(&bw, 1, 1); bw_gamma(&bw, (u32)(L - LZ_MIN + 1));
                int s = bitlen((u64)dist);
                bw_put(&bw, (u32)s, 5); bw_put(&bw, (u32)dist, s - 1);
                nm++; sl += L; sd += dist;
                if (seg) seg_add(seg, seg_cap, seg_n, pos, L, 1 + lz_len_cost(L) + lz_dist_cost(dist), K_COPY);
            }
            if (bw.fail) { r = BS_ERR_CAP; goto done; }
        }
        bw_flush(&bw);
        stats[0] = nl; stats[1] = nm; stats[2] = sl; stats[3] = sd; stats[4] = (i64)cost[n];
        r = bw.fail ? BS_ERR_CAP : bw.n;
    }
done:
    free(cost); free(blen); free(bdist); free(head); free(prev); free(path);
    return r;
}
API i64 bs_lz77_decompress(const u8 *c, i64 m, u8 *out, i64 out_len, int window_bits) {
    i64 window = 1LL << window_bits, o = 0;
    bitr b = { c, m, 0, 0, 0, 0 };
    while (o < out_len) {
        u32 f = br_get(&b, 1);
        if (b.fail) return BS_ERR_DATA;
        if (!f) {
            u32 v = br_get(&b, 8);
            if (b.fail) return BS_ERR_DATA;
            out[o++] = (u8)v;
            continue;
        }
        int z = 0;
        while (br_get(&b, 1) == 0) { if (b.fail || ++z > 40) return BS_ERR_DATA; }
        if (b.fail || z > 30) return BS_ERR_DATA;
        i64 L = (i64)((1ULL << z) | br_get(&b, z)) + LZ_MIN - 1;
        int s = (int)br_get(&b, 5);
        if (b.fail || s == 0) return BS_ERR_DATA;
        i64 dist = (i64)((1ULL << (s - 1)) | br_get(&b, s - 1));
        if (b.fail || dist > o || dist > window || L > LZ_MAX || o + L > out_len) return BS_ERR_DATA;
        for (i64 k = 0; k < L; k++) out[o + k] = out[o + k - dist];
        o += L;
    }
    return o;
}

/* ------------------------------------------------------------ range coder */
typedef struct { u64 low; u32 rng; u8 cache; u64 csize; u8 *o; i64 n, cap; int fail; } rce;
static inline void rce_init(rce *e, u8 *o, i64 cap) { e->low = 0; e->rng = 0xFFFFFFFF; e->cache = 0; e->csize = 1; e->o = o; e->n = 0; e->cap = cap; e->fail = 0; }
static inline void rce_shift(rce *e) {
    if ((u32)e->low < 0xFF000000u || (e->low >> 32)) {
        u8 temp = e->cache, carry = (u8)(e->low >> 32);
        do {
            if (e->n < e->cap) e->o[e->n++] = (u8)(temp + carry); else e->fail = 1;
            temp = 0xFF;
        } while (--e->csize);
        e->cache = (u8)(e->low >> 24);
    }
    e->csize++;
    e->low = (e->low & 0x00FFFFFF) << 8;
}
static inline void rce_flush(rce *e) { for (int k = 0; k < 5; k++) rce_shift(e); }
static inline void rce_bit(rce *e, u16 *pr, int bit, int B, int shift) {
    u32 p = *pr, bound = (e->rng >> B) * p, one = 1u << B;
    if (!bit) { e->rng = bound; *pr = (u16)(p + ((one - p) >> shift)); }
    else { e->low += bound; e->rng -= bound; *pr = (u16)(p - (p >> shift)); }
    while (e->rng < (1u << 24)) { e->rng <<= 8; rce_shift(e); }
}
static inline void rce_direct(rce *e, int bit) {
    e->rng >>= 1;
    if (bit) e->low += e->rng;
    while (e->rng < (1u << 24)) { e->rng <<= 8; rce_shift(e); }
}
typedef struct { const u8 *c; i64 m, p; u32 code, rng; } rcd;
static inline u8 rcd_byte(rcd *d) { return d->p < d->m ? d->c[d->p++] : (d->p++, 0); }
static inline void rcd_init(rcd *d, const u8 *c, i64 m) {
    d->c = c; d->m = m; d->p = 1; d->rng = 0xFFFFFFFF; d->code = 0;
    for (int k = 0; k < 4; k++) d->code = (d->code << 8) | rcd_byte(d);
}
static inline int rcd_bit(rcd *d, u16 *pr, int B, int shift) {
    u32 p = *pr, bound = (d->rng >> B) * p, one = 1u << B;
    int bit;
    if (d->code < bound) { d->rng = bound; *pr = (u16)(p + ((one - p) >> shift)); bit = 0; }
    else { d->code -= bound; d->rng -= bound; *pr = (u16)(p - (p >> shift)); bit = 1; }
    while (d->rng < (1u << 24)) { d->rng <<= 8; d->code = (d->code << 8) | rcd_byte(d); }
    return bit;
}
static inline int rcd_direct(rcd *d) {
    d->rng >>= 1;
    int bit = d->code >= d->rng;
    if (bit) d->code -= d->rng;
    while (d->rng < (1u << 24)) { d->rng <<= 8; d->code = (d->code << 8) | rcd_byte(d); }
    return bit;
}

/* ------------------------------------------------------------ aritmetic */
static inline u32 ar_ctx(int order, u32 mask, u32 p1, u32 p2) {
    if (order == 0) return 0;
    if (order == 1) return p1;
    return (u32)((((u64)((p2 << 8) | p1) * 2654435761ULL) >> 13) & mask);
}
static inline u16 *ar_tab(int order, int ctx_bits, int B) {
    size_t nctx = order == 0 ? 1 : order == 1 ? 256 : (size_t)1 << ctx_bits, tot = nctx * 256;
    u16 *p = malloc(tot * sizeof(u16));
    if (p) for (size_t i = 0; i < tot; i++) p[i] = (u16)(1u << (B - 1));
    return p;
}
API i64 bs_arith_compress(const u8 *d, i64 n, u8 *out, i64 cap, int order, int shift, int ctx_bits, int B,
                          bs_seg *seg, i64 seg_cap, i64 *seg_n) {
    if (B < 8 || B > 15 || order < 0 || order > 2 || ctx_bits < 1 || ctx_bits > 20) return BS_ERR_ARG;
    if (seg_n) *seg_n = 0;
    u16 *pr = ar_tab(order, ctx_bits, B);
    if (!pr) return BS_ERR_MEM;
    u32 mask = (1u << ctx_bits) - 1, p1 = 0, p2 = 0;
    double one = (double)(1u << B);
    rce e; rce_init(&e, out, cap);
    for (i64 pos = 0; pos < n; pos++) {
        u32 base = ar_ctx(order, mask, p1, p2) << 8, node = 1;
        int tr = seg && pos < seg_cap;
        double bits = 0;
        for (int k = 7; k >= 0; k--) {
            int bit = (d[pos] >> k) & 1;
            u16 *q = &pr[base | node];
            if (tr) bits -= log2((bit ? one - *q : *q) / one);
            rce_bit(&e, q, bit, B, shift);
            node = (node << 1) | (u32)bit;
        }
        if (tr) seg_add(seg, seg_cap, seg_n, pos, 1, bits, K_BYTE);
        p2 = p1; p1 = d[pos];
    }
    rce_flush(&e);
    free(pr);
    return e.fail ? BS_ERR_CAP : e.n;
}
API i64 bs_arith_decompress(const u8 *c, i64 m, u8 *out, i64 out_len, int order, int shift, int ctx_bits, int B) {
    if (B < 8 || B > 15 || order < 0 || order > 2 || ctx_bits < 1 || ctx_bits > 20) return BS_ERR_ARG;
    if (out_len == 0) return 0;
    if (m < 5) return BS_ERR_DATA;
    u16 *pr = ar_tab(order, ctx_bits, B);
    if (!pr) return BS_ERR_MEM;
    u32 mask = (1u << ctx_bits) - 1, p1 = 0, p2 = 0;
    rcd r; rcd_init(&r, c, m);
    for (i64 pos = 0; pos < out_len; pos++) {
        u32 base = ar_ctx(order, mask, p1, p2) << 8, node = 1;
        for (int k = 0; k < 8; k++) node = (node << 1) | (u32)rcd_bit(&r, &pr[base | node], B, shift);
        out[pos] = (u8)node;
        p2 = p1; p1 = out[pos];
    }
    free(pr);
    return out_len;
}

/* ------------------------------------------------------------ MTF */
API void bs_mtf_forward(const u8 *d, i64 n, u8 *out) {
    u8 t[256];
    for (int i = 0; i < 256; i++) t[i] = (u8)i;
    for (i64 i = 0; i < n; i++) {
        int k = 0;
        while (t[k] != d[i]) k++;
        out[i] = (u8)k;
        if (k) { memmove(t + 1, t, (size_t)k); t[0] = d[i]; }
    }
}
API void bs_mtf_inverse(const u8 *d, i64 n, u8 *out) {
    u8 t[256];
    for (int i = 0; i < 256; i++) t[i] = (u8)i;
    for (i64 i = 0; i < n; i++) {
        int k = d[i]; u8 c = t[k];
        out[i] = c;
        if (k) { memmove(t + 1, t, (size_t)k); t[0] = c; }
    }
}

/* ------------------------------------------------------------ SA-IS */
static void sais_induce(const i32 *s, i32 n, i32 upper, i32 *sa, const u8 *ls, const i32 *sl, const i32 *ss,
                        i32 *buf, const i32 *lms, i32 m) {
    size_t cnt = ((size_t)upper + 1) * sizeof(i32);
    for (i32 i = 0; i < n; i++) sa[i] = -1;
    memcpy(buf, ss, cnt);
    for (i32 i = 0; i < m; i++) { if (lms[i] == n) continue; sa[buf[s[lms[i]]]++] = lms[i]; }
    memcpy(buf, sl, cnt);
    sa[buf[s[n - 1]]++] = n - 1;
    for (i32 i = 0; i < n; i++) { i32 v = sa[i]; if (v >= 1 && !ls[v - 1]) sa[buf[s[v - 1]]++] = v - 1; }
    memcpy(buf, sl, cnt);
    for (i32 i = n - 1; i >= 0; i--) { i32 v = sa[i]; if (v >= 1 && ls[v - 1]) sa[--buf[s[v - 1] + 1]] = v - 1; }
}
static int sais(const i32 *s, i32 n, i32 upper, i32 *sa) {
    if (n == 0) return 0;
    if (n == 1) { sa[0] = 0; return 0; }
    if (n == 2) { sa[0] = s[0] < s[1] ? 0 : 1; sa[1] = 1 - sa[0]; return 0; }
    u8 *ls = calloc((size_t)n, 1);
    i32 *sl = calloc((size_t)upper + 2, sizeof(i32)), *ss = calloc((size_t)upper + 2, sizeof(i32));
    i32 *buf = malloc(((size_t)upper + 2) * sizeof(i32));
    i32 *map = malloc(((size_t)n + 1) * sizeof(i32)), *lms = malloc(((size_t)n + 1) * sizeof(i32));
    i32 *sorted = malloc(((size_t)n + 1) * sizeof(i32));
    i32 *rs = NULL, *rsa = NULL;
    int rc = BS_ERR_MEM;
    if (!ls || !sl || !ss || !buf || !map || !lms || !sorted) goto done;
    for (i32 i = n - 2; i >= 0; i--) ls[i] = s[i] == s[i + 1] ? ls[i + 1] : (u8)(s[i] < s[i + 1]);
    for (i32 i = 0; i < n; i++) { if (!ls[i]) ss[s[i]]++; else sl[s[i] + 1]++; }
    for (i32 i = 0; i <= upper; i++) { ss[i] += sl[i]; if (i < upper) sl[i + 1] += ss[i]; }
    {
        i32 m = 0;
        for (i32 i = 0; i <= n; i++) map[i] = -1;
        for (i32 i = 1; i < n; i++) if (!ls[i - 1] && ls[i]) { map[i] = m; lms[m++] = i; }
        sais_induce(s, n, upper, sa, ls, sl, ss, buf, lms, m);
        if (m) {
            i32 q = 0;
            for (i32 i = 0; i < n; i++) if (sa[i] >= 0 && map[sa[i]] != -1) sorted[q++] = sa[i];
            rs = malloc((size_t)m * sizeof(i32)); rsa = malloc((size_t)m * sizeof(i32));
            if (!rs || !rsa) goto done;
            i32 ru = 0;
            rs[map[sorted[0]]] = 0;
            for (i32 i = 1; i < m; i++) {
                i32 l = sorted[i - 1], r = sorted[i];
                i32 el = map[l] + 1 < m ? lms[map[l] + 1] : n, er = map[r] + 1 < m ? lms[map[r] + 1] : n;
                int same = 1;
                if (el - l != er - r) same = 0;
                else {
                    while (l < el) { if (s[l] != s[r]) break; l++; r++; }
                    if (l == n || s[l] != s[r]) same = 0;
                }
                if (!same) ru++;
                rs[map[sorted[i]]] = ru;
            }
            if ((rc = sais(rs, m, ru, rsa)) != 0) goto done;
            for (i32 i = 0; i < m; i++) sorted[i] = lms[rsa[i]];
            sais_induce(s, n, upper, sa, ls, sl, ss, buf, sorted, m);
        }
    }
    rc = 0;
done:
    free(ls); free(sl); free(ss); free(buf); free(map); free(lms); free(sorted); free(rs); free(rsa);
    return rc;
}
API i64 bs_bwt_forward(const u8 *d, i64 n, u8 *out, i64 *primary) {
    if (n <= 0 || n > 0x7FFFFFF0) return BS_ERR_ARG;
    i32 *s = malloc((size_t)n * sizeof(i32)), *sa = malloc((size_t)n * sizeof(i32));
    i64 r = BS_ERR_MEM;
    if (s && sa) {
        for (i64 i = 0; i < n; i++) s[i] = d[i];
        int rc = sais(s, (i32)n, 255, sa);
        if (rc) r = rc;
        else {
            i64 o = 0;
            out[o++] = d[n - 1];
            for (i64 k = 0; k < n; k++) {
                if (sa[k] == 0) *primary = k + 1;
                else out[o++] = d[sa[k] - 1];
            }
            r = n;
        }
    }
    free(s); free(sa);
    return r;
}
API i64 bs_bwt_inverse(const u8 *l, i64 n, i64 primary, u8 *out) {
    if (n <= 0 || primary < 1 || primary > n) return BS_ERR_DATA;
    i32 *lf = malloc(((size_t)n + 1) * sizeof(i32));
    if (!lf) return BS_ERR_MEM;
    i64 cnt[258] = {0};
    for (i64 i = 0; i < n; i++) cnt[(int)l[i] + 2]++;
    cnt[1] = 1;              /* "$" */
    for (int k = 1; k < 258; k++) cnt[k] += cnt[k - 1];
    /* cnt[c+1] = primul rand al simbolului c; "$" e randul 0 */
    {
        i64 row = 0;
        for (i64 i = 0; i <= n; i++) {
            if (i == primary) { lf[i] = 0; continue; }
            int c = l[row++];
            lf[i] = (i32)cnt[c + 1]++;
        }
    }
    i64 row = 0, r = n;
    for (i64 t = n - 1; t >= 0; t--) {
        if (row == primary) { r = BS_ERR_DATA; break; }
        out[t] = l[row < primary ? row : row - 1];
        row = lf[row];
    }
    free(lf);
    return r;
}

/* ------------------------------------------------------------ predictor MED (LOCO-I) */
static inline int med(int a, int b, int c) {
    int mx = a > b ? a : b, mn = a < b ? a : b;
    return c >= mx ? mn : c <= mn ? mx : a + b - c;
}
API i64 bs_med(const u8 *d, i64 n, u8 *out, i64 h, i64 w, int inverse) {
    if (h <= 0 || w <= 0 || n % (h * w)) return BS_ERR_ARG;
    i64 planes = n / (h * w);
    for (i64 pl = 0; pl < planes; pl++) {
        const u8 *src = d + pl * h * w;
        u8 *dst = out + pl * h * w;
        const u8 *ref = inverse ? dst : src;
        for (i64 y = 0; y < h; y++)
            for (i64 x = 0; x < w; x++) {
                int a = x ? ref[y * w + x - 1] : 0, b = y ? ref[(y - 1) * w + x] : 0, c = x && y ? ref[(y - 1) * w + x - 1] : 0;
                int p = med(a, b, c);
                dst[y * w + x] = (u8)(inverse ? src[y * w + x] + p : src[y * w + x] - p);
            }
    }
    return n;
}

/* ------------------------------------------------------------ compensare de miscare (cautare exhaustiva) */
API i64 bs_mc_forward(const u8 *d, i64 f, i64 c, i64 h, i64 w, int bs, int range, u8 *res, signed char *mv) {
    if (f < 1 || c < 1 || h < 1 || w < 1 || bs < 2 || range < 0 || range > 127) return BS_ERR_ARG;
    i64 frame = c * h * w, nmv = 0, gch = c > 1 ? 1 : 0;
    memcpy(res, d, (size_t)frame);
    for (i64 t = 1; t < f; t++) {
        const u8 *cur = d + t * frame, *ref = d + (t - 1) * frame;
        const u8 *gc = cur + gch * h * w, *gr = ref + gch * h * w;
        for (i64 by = 0; by < h; by += bs)
            for (i64 bx = 0; bx < w; bx += bs) {
                i64 bh = by + bs <= h ? bs : h - by, bw = bx + bs <= w ? bs : w - bx;
                u64 best = UINT64_MAX; int bdx = 0, bdy = 0, bm = 1 << 30;
                for (int dy = -range; dy <= range; dy++) {
                    if (by + dy < 0 || by + dy + bh > h) continue;
                    for (int dx = -range; dx <= range; dx++) {
                        if (bx + dx < 0 || bx + dx + bw > w) continue;
                        u64 sad = 0;
                        for (i64 y = 0; y < bh && sad <= best; y++) {
                            const u8 *pa = gc + (by + y) * w + bx, *pb = gr + (by + y + dy) * w + bx + dx;
                            for (i64 x = 0; x < bw; x++) sad += (u64)abs((int)pa[x] - (int)pb[x]);
                        }
                        int cost = abs(dx) + abs(dy);
                        if (sad < best || (sad == best && cost < bm)) { best = sad; bdx = dx; bdy = dy; bm = cost; }
                    }
                }
                mv[nmv++] = (signed char)bdy; mv[nmv++] = (signed char)bdx;
                for (i64 p = 0; p < c; p++)
                    for (i64 y = 0; y < bh; y++) {
                        const u8 *cu = cur + p * h * w + (by + y) * w + bx;
                        const u8 *rf = ref + p * h * w + (by + y + bdy) * w + bx + bdx;
                        u8 *o = res + t * frame + p * h * w + (by + y) * w + bx;
                        for (i64 x = 0; x < bw; x++) o[x] = (u8)(cu[x] - rf[x]);
                    }
            }
    }
    return nmv;
}
API i64 bs_mc_inverse(const u8 *res, i64 f, i64 c, i64 h, i64 w, int bs, const signed char *mv, i64 mv_n, u8 *out) {
    if (f < 1 || c < 1 || h < 1 || w < 1 || bs < 2) return BS_ERR_ARG;
    i64 frame = c * h * w, nmv = 0;
    memcpy(out, res, (size_t)frame);
    for (i64 t = 1; t < f; t++) {
        const u8 *ref = out + (t - 1) * frame;
        for (i64 by = 0; by < h; by += bs)
            for (i64 bx = 0; bx < w; bx += bs) {
                i64 bh = by + bs <= h ? bs : h - by, bw = bx + bs <= w ? bs : w - bx;
                if (nmv + 2 > mv_n) return BS_ERR_DATA;
                int dy = mv[nmv++], dx = mv[nmv++];
                if (by + dy < 0 || by + dy + bh > h || bx + dx < 0 || bx + dx + bw > w) return BS_ERR_DATA;
                for (i64 p = 0; p < c; p++)
                    for (i64 y = 0; y < bh; y++) {
                        const u8 *rs = res + t * frame + p * h * w + (by + y) * w + bx;
                        const u8 *rf = ref + p * h * w + (by + y + dy) * w + bx + dx;
                        u8 *o = out + t * frame + p * h * w + (by + y) * w + bx;
                        for (i64 x = 0; x < bw; x++) o[x] = (u8)(rs[x] + rf[x]);
                    }
            }
    }
    return frame * f;
}

/* ------------------------------------------------------------ CM: context mixing */
#define CM_MAXC 14
#define CM_NIN (CM_MAXC + 4)
static int g_stretch[4096], g_dt[1024];
static int g_ready = 0;
static int squash(int d) {
    static const int t[33] = {1,2,3,6,10,16,27,45,73,120,194,310,488,747,1101,1546,2047,2549,2994,3348,3607,3785,3901,3975,4022,4050,4068,4079,4085,4089,4092,4093,4094};
    if (d > 2047) return 4095;
    if (d < -2047) return 1;
    int w = d & 127;
    d = (d >> 7) + 16;
    return (t[d] * (128 - w) + t[d + 1] * w + 64) >> 7;
}
static int16_t g_sqt[4095];                            /* squash(-2047..2047): aceleasi valori, fara calcul */
#define SQT(d) (g_sqt[(d) + 2047])
static void cm_tables(void) {
    if (g_ready) return;
    for (int x = -2047; x <= 2047; x++) g_sqt[x + 2047] = (int16_t)squash(x);
    int pi = 0;
    for (int x = -2047; x <= 2047; x++) {
        int v = squash(x);
        for (int i = pi; i <= v; i++) g_stretch[i] = x;
        pi = v + 1;
    }
    for (int i = pi; i < 4096; i++) g_stretch[i] = 2047;
    for (int i = 0; i < 1024; i++) g_dt[i] = 16384 / (i + i + 3);
    g_ready = 1;
}
static inline void sm_update(u32 *t, int y, int limit) {
    u32 v = *t; int n = (int)(v & 1023); i32 p = (i32)(v >> 10);
    if (n < limit) v++; else v = (v & 0xFFFFFC00u) | (u32)limit;
    i64 delta = (i64)(((y << 22) - p) >> 3) * g_dt[n];
    *t = v + ((u32)(i32)delta & 0xFFFFFC00u);
}
typedef struct {
    u8 *buf; i64 pos, n; int write_hist, stride;
    int nc, tbits; u32 *tab[CM_MAXC], h[CM_MAXC]; u32 *slot[CM_MAXC];
    u32 *o0;                      /* ordin 0: indexat direct cu c0 */
    i32 *mt; int mbits; i64 mptr; int mlen, pbyte;
    u32 msm[64 * 2 + 2]; u32 *mslot;
    int nin, in[CM_NIN];
    i32 *w0, *w1; int s0, s1, p0, p1;
    u16 *a1, *a2; int ai1, ai2;
    u32 c0, c4, c8, word; int bp, pr;
    int use_rep; i64 rdist;       /* doar SCA: contexte de aliniere (ultima distanta de potrivire) */
} cm_t;
static void cm_free(cm_t *m) {
    for (int i = 0; i < CM_MAXC; i++) free(m->tab[i]);
    free(m->o0); free(m->mt); free(m->w0); free(m->w1); free(m->a1); free(m->a2);
}
static void cm_set_ctx(cm_t *m) {
    u32 c4 = m->c4, c8 = m->c8; int i = 0;
#define CMH(v) (m->h[i] = ((u32)(v) + (u32)(i + 1) * 0x3D4D51CBu) * 0x2F0B4C87u, i++)
    CMH(c4 & 0xFF);
    CMH(c4 & 0xFFFF);
    CMH(c4 & 0xFFFFFF);
    CMH(c4);
    CMH((c4 * 0x2F0B4C87u) ^ (c8 & 0xFFFF));
    CMH(m->word ^ ((c4 & 0xFF) << 24 >> 3));
    if (m->stride > 0) {
        i64 s = m->stride, p = m->pos;
        int N = p >= s ? m->buf[p - s] : 0, W = p >= 1 ? m->buf[p - 1] : 0, NW = p > s ? m->buf[p - s - 1] : 0;
        int NE = p >= s - 1 && s > 1 ? m->buf[p - s + 1] : 0, NN = p >= 2 * s ? m->buf[p - 2 * s] : 0;
        CMH(N | 0x10000);
        CMH((N << 8 | W) | 0x20000);
        CMH(((W + N - NW) & 0xFF) | 0x30000);
        CMH((N << 8 | NE) | 0x40000);
        CMH(((N * 2 - NN) & 0xFF) | ((W & 0xF0) << 4) | 0x50000);
    }
    if (m->use_rep) {
        /* octetul aflat la ultima distanta de potrivire ramane context si dupa o nepotrivire */
        u32 e = (m->rdist > 0 && m->rdist <= m->pos) ? (u32)m->buf[m->pos - m->rdist] | 0x100u : 0;
        CMH(e | 0x6000000u);
        CMH(e | (c4 & 0xFF) << 9 | 0x7000000u);
    }
#undef CMH
    m->nc = i;
}
static int cm_init2(cm_t *m, u8 *buf, i64 n, int write_hist, int mem_bits, int stride, int use_rep);
static int cm_init(cm_t *m, u8 *buf, i64 n, int write_hist, int mem_bits, int stride) {
    return cm_init2(m, buf, n, write_hist, mem_bits, stride, 0);
}
static int cm_init2(cm_t *m, u8 *buf, i64 n, int write_hist, int mem_bits, int stride, int use_rep) {
    memset(m, 0, sizeof(*m));
    cm_tables();
    m->use_rep = use_rep;
    m->buf = buf; m->n = n; m->write_hist = write_hist; m->stride = stride; m->c0 = 1;
    int b = 16;
    while (b < mem_bits && (1LL << b) < n * 16) b++;
    m->tbits = b;
    cm_set_ctx(m);
    for (int i = 0; i < m->nc; i++) {
        m->tab[i] = malloc(((size_t)1 << b) * sizeof(u32));
        if (!m->tab[i]) return BS_ERR_MEM;
        for (size_t k = 0; k < (size_t)1 << b; k++) m->tab[i][k] = 0x80000000u;
    }
    m->o0 = malloc(256 * sizeof(u32));
    m->mbits = b > 22 ? 22 : b;
    m->mt = calloc((size_t)1 << m->mbits, sizeof(i32));
    m->nin = m->nc + 4;
    m->w0 = malloc((size_t)256 * m->nin * sizeof(i32));
    m->w1 = malloc((size_t)65536 * m->nin * sizeof(i32) / 256);
    m->a1 = malloc(1024 * 33 * sizeof(u16));
    m->a2 = malloc(65536 * 33 * sizeof(u16));
    if (!m->o0 || !m->mt || !m->w0 || !m->w1 || !m->a1 || !m->a2) return BS_ERR_MEM;
    for (int k = 0; k < 256; k++) m->o0[k] = 0x80000000u;
    for (int k = 0; k < 130; k++) m->msm[k] = 0x80000000u;
    int init = (int)(65536 * 3 / (m->nin * 2 + 1));
    for (int k = 0; k < 256 * m->nin; k++) { m->w0[k] = init; m->w1[k] = init; }
    for (int i = 0; i < 1024; i++) for (int j = 0; j < 33; j++) m->a1[i * 33 + j] = (u16)(squash((j - 16) * 128) * 16);
    for (int i = 0; i < 65536; i++) for (int j = 0; j < 33; j++) m->a2[i * 33 + j] = (u16)(squash((j - 16) * 128) * 16);
    return 0;
}
static inline int cm_apm(u16 *t, int *idx, int pr, u32 cx) {
    int s = (g_stretch[pr] + 2048) * 32, wt = s & 0xFFF;
    u32 lo = cx * 33 + (u32)(s >> 12);
    *idx = (int)lo + (wt >> 11);
    return (t[lo] * (4096 - wt) + t[lo + 1] * wt) >> 16;
}
static inline int cm_predict(cm_t *m) {
    u32 c0 = m->c0;
    int k = 0;
    int sh = 32 - m->tbits;
    for (int i = 0; i < m->nc; i++) {
        u32 ix = ((m->h[i] + c0 * 0x9E3779B1u) * 0xD6E8FEB9u) >> sh;
        m->slot[i] = &m->tab[i][ix];
        m->in[k++] = g_stretch[*m->slot[i] >> 20];
    }
#if defined(__GNUC__) || defined(__clang__)
    if (m->bp < 7) for (int i = 0; i < m->nc; i++) {       /* bitul urmator: ambele variante, latenta ascunsa de amestec */
        u32 n0 = c0 << 1;
        __builtin_prefetch(&m->tab[i][((m->h[i] + n0 * 0x9E3779B1u) * 0xD6E8FEB9u) >> sh]);
        __builtin_prefetch(&m->tab[i][((m->h[i] + (n0 | 1) * 0x9E3779B1u) * 0xD6E8FEB9u) >> sh]);
    }
#endif
    m->in[k++] = g_stretch[m->o0[c0] >> 20];
    /* modelul de potrivire: prezice doar bitul urmator, nu decide nicio parsare */
    int mctx = 0, mstr = 0;
    if (m->mlen > 0 && ((u32)(m->pbyte + 256) >> (8 - m->bp)) == c0) {
        int exp = (m->pbyte >> (7 - m->bp)) & 1;
        int ln = m->mlen < 16 ? m->mlen : 16 + (m->mlen >= 32) + (m->mlen >= 64) + (m->mlen >= 128) + (m->mlen >= 256) + (m->mlen >= 512);
        mctx = ln * 2 + exp + 2;
        mstr = (exp ? 1 : -1) * (m->mlen < 32 ? m->mlen * 32 : 1024);
    }
    m->mslot = &m->msm[mctx];
    m->in[k++] = mctx ? g_stretch[*m->mslot >> 20] : 0;
    m->in[k++] = mstr;
    m->in[k++] = 256;
    m->s0 = (int)c0 * m->nin;
    m->s1 = (int)((m->c4 & 0xFF)) * m->nin;
    i64 d0 = 0, d1 = 0;
    for (int i = 0; i < m->nin; i++) { d0 += (i64)m->in[i] * m->w0[m->s0 + i]; d1 += (i64)m->in[i] * m->w1[m->s1 + i]; }
    int o0 = (int)(d0 >> 16), o1 = (int)(d1 >> 16);
    if (o0 > 2047) o0 = 2047; if (o0 < -2047) o0 = -2047;
    if (o1 > 2047) o1 = 2047; if (o1 < -2047) o1 = -2047;
    m->p0 = SQT(o0); m->p1 = SQT(o1);
    int pr = SQT((o0 + o1) >> 1);
    int a = cm_apm(m->a1, &m->ai1, pr, c0 | ((u32)(m->mlen > 0) << 8) | ((u32)(m->mlen > 15) << 9));
    u32 h2 = ((c0 | (m->c4 & 0xFF) << 8) * 0x9E3779B1u >> 16) & 0xFFFF;
    int b = cm_apm(m->a2, &m->ai2, pr, h2);
    pr = (pr * 2 + a + b + 2) >> 2;
    if (pr < 1) pr = 1;
    if (pr > 4095) pr = 4095;
    return m->pr = pr;
}
static inline void cm_update(cm_t *m, int y) {
    for (int i = 0; i < m->nc; i++) sm_update(m->slot[i], y, 127);
    sm_update(&m->o0[m->c0], y, 255);
    sm_update(m->mslot, y, 1023);
    int e0 = ((y << 12) - m->p0) * 6, e1 = ((y << 12) - m->p1) * 6;
    for (int i = 0; i < m->nin; i++) {
        m->w0[m->s0 + i] += (m->in[i] * e0 + 0x8000) >> 16;
        m->w1[m->s1 + i] += (m->in[i] * e1 + 0x8000) >> 16;
    }
    int g = (y << 16) + (y << 7) - y - y;
    m->a1[m->ai1] += (u16)((g - (int)m->a1[m->ai1]) >> 7);
    m->a2[m->ai2] += (u16)((g - (int)m->a2[m->ai2]) >> 7);
    m->c0 = (m->c0 << 1) | (u32)y;
    m->bp++;
    if (m->bp == 8) {
        u8 c = (u8)m->c0;
        if (m->write_hist) m->buf[m->pos] = c;
        m->pos++;
        m->c8 = (m->c8 << 8) | (m->c4 >> 24);
        m->c4 = (m->c4 << 8) | c;
        m->c0 = 1; m->bp = 0;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 128) m->word = (m->word + (c | 32u)) * 0x3D4D51CBu;
        else m->word = 0;
        if (m->mlen > 0 && m->mptr < m->pos - 1 && m->buf[m->mptr] == c) { if (m->mlen < 65535) m->mlen++; m->mptr++; }
        else m->mlen = 0;
        if (m->pos >= 5) {
            u32 hx = (((m->c4 * 0x2F0B4C87u) ^ ((m->c8 & 0xFF) * 0x9E3779B1u)) * 0xD6E8FEB9u) >> (32 - m->mbits);
            if (m->mlen == 0) {
                i64 p = (i64)m->mt[hx];
                if (p > 0) {
                    int l = 0;
                    while (l < 400 && p - l - 1 >= 0 && m->buf[p - l - 1] == m->buf[m->pos - l - 1]) l++;
                    if (l >= 4) { m->mlen = l; m->mptr = p; }
                }
            }
            m->mt[hx] = (i32)m->pos;
        }
        m->pbyte = (m->mlen > 0 && m->mptr < m->pos) ? m->buf[m->mptr] : 0;
        if (m->mptr >= m->pos) m->mlen = 0;
        if (m->mlen > 0) m->rdist = m->pos - m->mptr;
        cm_set_ctx(m);
    }
}
API i64 bs_cm_compress(const u8 *d, i64 n, u8 *out, i64 cap, int mem_bits, int stride, bs_seg *seg, i64 seg_cap, i64 *seg_n) {
    if (mem_bits < 16 || mem_bits > 26 || stride < 0) return BS_ERR_ARG;
    if (n > 0x7FFFFF00) return BS_ERR_ARG;
    if (seg_n) *seg_n = 0;
    if (n == 0) return 0;
    cm_t *m = malloc(sizeof(cm_t));
    if (!m) return BS_ERR_MEM;
    int rc = cm_init(m, (u8 *)d, n, 0, mem_bits, stride);
    if (rc) { cm_free(m); free(m); return rc; }
    u32 x1 = 0, x2 = 0xFFFFFFFFu;
    i64 o = 0; int fail = 0;
    for (i64 i = 0; i < n; i++) {
        double bits = 0; int tr = seg && i < seg_cap;
        for (int k = 7; k >= 0; k--) {
            int y = (d[i] >> k) & 1, p = cm_predict(m);
            if (tr) bits -= log2((y ? p : 4096 - p) / 4096.0);
            u32 xm = x1 + (u32)(((u64)(x2 - x1) * (u32)p) >> 12);
            if (y) x2 = xm; else x1 = xm + 1;
            cm_update(m, y);
            while (((x1 ^ x2) & 0xFF000000u) == 0) {
                if (o < cap) out[o++] = (u8)(x2 >> 24); else fail = 1;
                x1 <<= 8; x2 = (x2 << 8) | 255;
            }
        }
        if (tr) seg_add(seg, seg_cap, seg_n, i, 1, bits, K_BYTE);
        if (fail) break;
    }
    for (int k = 0; k < 4; k++) { if (o < cap) out[o++] = (u8)(x1 >> 24); else fail = 1; x1 <<= 8; }
    cm_free(m); free(m);
    return fail ? BS_ERR_CAP : o;
}
API i64 bs_cm_decompress(const u8 *c, i64 m_len, u8 *out, i64 out_len, int mem_bits, int stride) {
    if (mem_bits < 16 || mem_bits > 26 || stride < 0) return BS_ERR_ARG;
    if (out_len > 0x7FFFFF00) return BS_ERR_ARG;
    if (out_len == 0) return 0;
    cm_t *m = malloc(sizeof(cm_t));
    if (!m) return BS_ERR_MEM;
    int rc = cm_init(m, out, out_len, 1, mem_bits, stride);
    if (rc) { cm_free(m); free(m); return rc; }
    u32 x1 = 0, x2 = 0xFFFFFFFFu, x = 0;
    i64 ip = 0;
    for (int k = 0; k < 4; k++) x = (x << 8) | (ip < m_len ? c[ip] : 0), ip++;
    for (i64 i = 0; i < out_len; i++) {
        int v = 0;
        for (int k = 0; k < 8; k++) {
            int p = cm_predict(m);
            u32 xm = x1 + (u32)(((u64)(x2 - x1) * (u32)p) >> 12);
            int y = x <= xm;
            if (y) x2 = xm; else x1 = xm + 1;
            v = (v << 1) | y;
            cm_update(m, y);
            while (((x1 ^ x2) & 0xFF000000u) == 0) {
                x1 <<= 8; x2 = (x2 << 8) | 255;
                x = (x << 8) | (ip < m_len ? c[ip] : 0); ip++;
            }
        }
        (void)v;
    }
    cm_free(m); free(m);
    return out_len;
}

/* ------------------------------------------------------------ LZ + aritmetic, parsing prin drum minim
 * Fiecare pozitie din bloc e un nod; preturile muchiilor vin din statisticile
 * trecerii anterioare, iar drumul minim se recalculeaza la fiecare trecere. */
#define LA_B 12
#define LA_SHIFT 5
#define LA_MIN 2
#define LA_MAX 273
#define LA_BLOCK (1 << 19)
enum {
    N_ISM = 0, N_ISR = N_ISM + 3, N_G0 = N_ISR + 3, N_G1 = N_G0 + 3, N_LEN = N_G1 + 3,
    LEN_SZ = 2 + 8 + 8 + 256,
    N_SLOT = N_LEN + 2 * LEN_SZ, N_SPEC = N_SLOT + 4 * 64, N_ALIGN = N_SPEC + 14 * 64, N_LIT = N_ALIGN + 16,
    N_TOTAL = N_LIT + 8 * 256
};
typedef struct {
    u16 P[N_TOTAL]; rce *rc;
    u32 (*C)[2];                /* contoare (cand rc == NULL) */
} la_t;
static inline void la_bit(la_t *m, int node, int bit) {
    if (m->rc) rce_bit(m->rc, &m->P[node], bit, LA_B, LA_SHIFT); else m->C[node][bit]++;
}
static inline void la_dir(la_t *m, u32 v, int nb) {
    if (m->rc) for (int k = nb - 1; k >= 0; k--) rce_direct(m->rc, (v >> k) & 1);
}
static inline void la_tree(la_t *m, int base, int nb, u32 v) {
    u32 node = 1;
    for (int k = nb - 1; k >= 0; k--) { int b = (v >> k) & 1; la_bit(m, base + (int)node, b); node = (node << 1) | (u32)b; }
}
static inline int la_slot_of(u32 d0) {
    if (d0 < 4) return (int)d0;
    int nb = bitlen(d0) - 1;
    return (nb << 1) | (int)((d0 >> (nb - 1)) & 1);
}
static inline void la_len(la_t *m, int kind, int L) {
    int b = N_LEN + kind * LEN_SZ, v = L - LA_MIN;
    if (v < 8) { la_bit(m, b, 0); la_tree(m, b + 2 - 1, 3, (u32)v); }
    else if (v < 16) { la_bit(m, b, 1); la_bit(m, b + 1, 0); la_tree(m, b + 10 - 1, 3, (u32)(v - 8)); }
    else { la_bit(m, b, 1); la_bit(m, b + 1, 1); la_tree(m, b + 18 - 1, 8, (u32)(v - 16)); }
}
static inline void la_dist(la_t *m, u32 d0, int L) {
    int ls = L - LA_MIN < 3 ? L - LA_MIN : 3, slot = la_slot_of(d0);
    la_tree(m, N_SLOT + ls * 64, 6, (u32)slot);
    if (slot >= 4) {
        int fb = (slot >> 1) - 1;
        u32 base = (u32)(2 | (slot & 1)) << fb, rest = d0 - base;
        if (slot < 14) la_tree(m, N_SPEC + slot * 64, fb, rest);
        else { la_dir(m, rest >> 4, fb - 4); la_tree(m, N_ALIGN, 4, rest & 15); }
    }
}
typedef struct { u64 price; u32 dist, r[3]; u16 len; u8 kind, st; } la_arr;
typedef struct {
    u16 pr[N_TOTAL][2];
    u32 lenp[2][LA_MAX + 1];
    u32 slotp[4][64];
} la_price;
static void la_prices(la_price *x, u32 (*C)[2]) {
    for (int i = 0; i < N_TOTAL; i++) {
        double a = C[i][0] + 0.4, b = C[i][1] + 0.4, t = a + b;
        x->pr[i][0] = (u16)(-log2(a / t) * 16 + 0.5);
        x->pr[i][1] = (u16)(-log2(b / t) * 16 + 0.5);
    }
#define TP(base, nb, v, out) do { u32 nd = 1; out = 0; for (int q = (nb) - 1; q >= 0; q--) { int bt = ((v) >> q) & 1; out += x->pr[(base) + (int)nd][bt]; nd = (nd << 1) | (u32)bt; } } while (0)
    for (int k = 0; k < 2; k++) {
        int b = N_LEN + k * LEN_SZ;
        for (int L = LA_MIN; L <= LA_MAX; L++) {
            int v = L - LA_MIN; u32 s, t = 0;
            if (v < 8) { t = x->pr[b][0]; TP(b + 2 - 1, 3, (u32)v, s); }
            else if (v < 16) { t = x->pr[b][1] + x->pr[b + 1][0]; TP(b + 10 - 1, 3, (u32)(v - 8), s); }
            else { t = x->pr[b][1] + x->pr[b + 1][1]; TP(b + 18 - 1, 8, (u32)(v - 16), s); }
            x->lenp[k][L] = t + s;
        }
    }
    for (int ls = 0; ls < 4; ls++) for (int s = 0; s < 64; s++) { u32 o; TP(N_SLOT + ls * 64, 6, (u32)s, o); x->slotp[ls][s] = o; }
}
static inline u32 la_dist_price(const la_price *x, u32 d0, int L) {
    int ls = L - LA_MIN < 3 ? L - LA_MIN : 3, slot = la_slot_of(d0);
    u32 p = x->slotp[ls][slot];
    if (slot >= 4) {
        int fb = (slot >> 1) - 1;
        u32 base = (u32)(2 | (slot & 1)) << fb, rest = d0 - base, o;
        if (slot < 14) { TP(N_SPEC + slot * 64, fb, rest, o); p += o; }
        else { TP(N_ALIGN, 4, rest & 15, o); p += o + (u32)(fb - 4) * 16; }
    }
    return p;
}
static inline u32 la_lit_price(const la_price *x, const u8 *d, i64 i) {
    int ctx = i ? d[i - 1] >> 5 : 0, base = N_LIT + ctx * 256; u32 o;
    TP(base, 8, (u32)d[i], o);
    return o;
}
static inline void la_relax(la_arr *a, i64 j, u64 price, int kind, u32 dist, int L, const u32 *r0, int st) {
    if (price >= a[j].price) return;
    la_arr *e = &a[j];
    e->price = price; e->kind = (u8)kind; e->dist = dist; e->len = (u16)L;
    if (kind == 0) { memcpy(e->r, r0, 12); e->st = 0; }
    else if (kind == 1) { e->r[0] = dist; e->r[1] = r0[0]; e->r[2] = r0[1]; e->st = 1; }
    else {
        int k = kind - 2;
        e->r[0] = r0[k];
        if (k == 0) { e->r[1] = r0[1]; e->r[2] = r0[2]; }
        else if (k == 1) { e->r[1] = r0[0]; e->r[2] = r0[2]; }
        else { e->r[1] = r0[0]; e->r[2] = r0[1]; }
        e->st = 2;
    }
    (void)st;
}
static void la_emit(la_t *m, const u8 *d, i64 pos, int kind, u32 dist, int L, int st, const u32 *r) {
    if (kind == 0) {
        la_bit(m, N_ISM + st, 0);
        la_tree(m, N_LIT + (pos ? d[pos - 1] >> 5 : 0) * 256, 8, d[pos]);
    } else if (kind == 1) {
        la_bit(m, N_ISM + st, 1); la_bit(m, N_ISR + st, 0);
        la_len(m, 0, L); la_dist(m, dist - 1, L);
    } else {
        int k = kind - 2;
        la_bit(m, N_ISM + st, 1); la_bit(m, N_ISR + st, 1);
        la_bit(m, N_G0 + st, k > 0);
        if (k > 0) la_bit(m, N_G1 + st, k > 1);
        la_len(m, 1, L);
    }
    (void)r;
}
API i64 bs_la_compress(const u8 *d, i64 n, u8 *out, i64 cap, int window_bits, int effort, int nice, int passes,
                       bs_seg *seg, i64 seg_cap, i64 *seg_n, i64 *stats) {
    if (window_bits < 12 || window_bits > 30 || effort < 1 || nice < 8 || passes < 1 || passes > 6) return BS_ERR_ARG;
    if (n > 0x7FFFFF00) return BS_ERR_ARG;
    if (seg_n) *seg_n = 0;
    stats[0] = stats[1] = stats[2] = 0;
    if (n == 0) return 0;
    i64 window = 1LL << window_bits, r = BS_ERR_MEM;
    i64 bsz = n < LA_BLOCK ? n : LA_BLOCK;
    i32 *head = calloc(1u << 24, sizeof(i32)), *prev = calloc((size_t)n + 1, sizeof(i32));
    la_arr *a = malloc(((size_t)bsz + 1) * sizeof(la_arr));
    i32 *path = malloc(((size_t)bsz + 2) * sizeof(i32));
    la_t *mo = malloc(sizeof(la_t));
    la_price *px = malloc(sizeof(la_price));
    u32 (*C)[2] = calloc(N_TOTAL, sizeof(u32[2])), (*T)[2] = calloc(N_TOTAL, sizeof(u32[2]));
    if (!head || !prev || !a || !path || !mo || !px || !C || !T) goto done;
    {
        rce e; rce_init(&e, out, cap);
        for (int k = 0; k < N_TOTAL; k++) mo->P[k] = 1u << (LA_B - 1);
        la_prices(px, C);
        u32 rep[3] = {0, 0, 0}; int st = 0;
        i64 ins = 0;
        for (i64 bs = 0; bs < n; bs += bsz) {
            i64 be = bs + bsz < n ? bs + bsz : n, len = be - bs;
            /* tot lantul de hash al blocului se construieste o singura data; trecerile doar il citesc */
            for (; ins < be && ins + 3 <= n; ins++) {
                u32 key = ((u32)d[ins] << 16) | ((u32)d[ins + 1] << 8) | d[ins + 2];
                prev[ins] = head[key];
                head[key] = (i32)(ins + 1);
            }
            memcpy(T, C, N_TOTAL * sizeof(u32[2]));
            for (int pass = 0; pass < passes; pass++) {
                for (i64 i = 0; i <= len; i++) a[i].price = UINT64_MAX;
                a[0].price = 0; a[0].st = (u8)st; memcpy(a[0].r, rep, 12);
                i64 skip = 0; int clen = 0; u32 cdist = 0;
                for (i64 q = 0; q < len; q++) {
                    i64 i = bs + q;
                    const la_arr ar = a[q];
                    if (ar.price == UINT64_MAX) continue;
                    la_relax(a, q + 1, ar.price + px->pr[N_ISM + ar.st][0] + la_lit_price(px, d, i), 0, 0, 1, ar.r, ar.st);
                    i64 mx = be - i < LA_MAX ? be - i : LA_MAX;
                    if (mx < LA_MIN) continue;
                    u64 base1 = ar.price + px->pr[N_ISM + ar.st][1];
                    u64 repb = base1 + px->pr[N_ISR + ar.st][1];
                    for (int k = 0; k < 3; k++) {
                        u32 dd = ar.r[k];
                        if (!dd || dd > (u64)i) continue;
                        int L = lcp(d + i - dd, d + i, (int)mx);
                        if (L < LA_MIN) continue;
                        u32 sel = k == 0 ? px->pr[N_G0 + ar.st][0] : px->pr[N_G0 + ar.st][1] + px->pr[N_G1 + ar.st][k > 1];
                        if (L >= nice) {
                            for (int l = LA_MIN; l <= 4; l++) la_relax(a, q + l, repb + sel + px->lenp[1][l], 2 + k, dd, l, ar.r, ar.st);
                            la_relax(a, q + L, repb + sel + px->lenp[1][L], 2 + k, dd, L, ar.r, ar.st);
                        } else for (int l = LA_MIN; l <= L; l++) la_relax(a, q + l, repb + sel + px->lenp[1][l], 2 + k, dd, l, ar.r, ar.st);
                    }
                    if (mx < 3) continue;
                    u64 mb = base1 + px->pr[N_ISR + ar.st][0];
                    if (i < skip) {
                        clen--;
                        if (clen >= 3) {
                            int L = clen < mx ? clen : (int)mx;
                            la_relax(a, q + L, mb + px->lenp[0][L] + la_dist_price(px, cdist - 1, L), 1, cdist, L, ar.r, ar.st);
                        }
                        continue;
                    }
                    int best = 2, tries = effort;
                    i64 p = (i64)prev[i] - 1;
                    while (p >= 0 && tries > 0 && i - p <= window) {
                        int l = lcp(d + p, d + i, (int)mx);
                        if (l > best) {
                            u32 dist = (u32)(i - p);
                            int from = l >= nice && best + 1 < l - 8 ? l : best + 1;
                            for (int x = from; x <= l; x++)
                                la_relax(a, q + x, mb + px->lenp[0][x] + la_dist_price(px, dist - 1, x), 1, dist, x, ar.r, ar.st);
                            best = l;
                            cdist = dist;
                            if (l == mx) break;
                        }
                        p = (i64)prev[p] - 1;
                        tries--;
                    }
                    if (best >= nice) { skip = i + best; clen = best; }
                }
                /* drumul minim, numarat pentru pretul urmatoarei treceri */
                i64 np = 0, j = len;
                while (j > 0) { path[np++] = (i32)j; j -= a[j].len; }
                int fin = pass == passes - 1;
                if (!fin) {
                    mo->rc = NULL; mo->C = T;
                    int s2 = st;
                    for (i64 w = np - 1; w >= 0; w--) {
                        const la_arr *t = &a[path[w]];
                        la_emit(mo, d, bs + path[w] - t->len, t->kind, t->dist, t->len, s2, NULL);
                        s2 = t->st;
                    }
                    la_prices(px, T);
                    memcpy(T, C, N_TOTAL * sizeof(u32[2]));
                } else {
                    for (i64 w = np - 1; w >= 0; w--) {
                        const la_arr *t = &a[path[w]];
                        i64 pos = bs + path[w] - t->len;
                        mo->rc = &e; la_emit(mo, d, pos, t->kind, t->dist, t->len, st, NULL);
                        mo->rc = NULL; mo->C = C; la_emit(mo, d, pos, t->kind, t->dist, t->len, st, NULL);
                        if (t->kind == 0) stats[0]++; else if (t->kind == 1) stats[1]++; else stats[2]++;
                        if (seg) seg_add(seg, seg_cap, seg_n, pos, t->len, (double)(t->price - a[path[w] - t->len].price) / 16.0, t->kind == 0 ? K_LITERAL : K_COPY);
                        st = t->st;
                        if (e.fail) { r = BS_ERR_CAP; goto done; }
                    }
                    memcpy(rep, a[len].r, 12);
                    la_prices(px, C);
                }
            }
        }
        rce_flush(&e);
        r = e.fail ? BS_ERR_CAP : e.n;
    }
done:
    free(head); free(prev); free(a); free(path); free(mo); free(px); free(C); free(T);
    return r;
}
static inline u32 lad_tree(rcd *r, u16 *P, int base, int nb) {
    u32 node = 1;
    for (int k = 0; k < nb; k++) node = (node << 1) | (u32)rcd_bit(r, &P[base + (int)node], LA_B, LA_SHIFT);
    return node - (1u << nb);
}
static inline int lad_len(rcd *r, u16 *P, int kind) {
    int b = N_LEN + kind * LEN_SZ;
    if (!rcd_bit(r, &P[b], LA_B, LA_SHIFT)) return (int)lad_tree(r, P, b + 2 - 1, 3) + LA_MIN;
    if (!rcd_bit(r, &P[b + 1], LA_B, LA_SHIFT)) return (int)lad_tree(r, P, b + 10 - 1, 3) + 8 + LA_MIN;
    return (int)lad_tree(r, P, b + 18 - 1, 8) + 16 + LA_MIN;
}
API i64 bs_la_decompress(const u8 *c, i64 m, u8 *out, i64 out_len, int window_bits) {
    if (out_len == 0) return 0;
    if (m < 5) return BS_ERR_DATA;
    (void)window_bits;
    u16 *P = malloc(N_TOTAL * sizeof(u16));
    if (!P) return BS_ERR_MEM;
    for (int k = 0; k < N_TOTAL; k++) P[k] = 1u << (LA_B - 1);
    rcd r; rcd_init(&r, c, m);
    u64 rep[3] = {0, 0, 0}; int st = 0; i64 o = 0, res = out_len;
    /* limita de citire peste flux: un flux corect nu cere decat cativa octeti in plus */
    while (o < out_len) {
        if (r.p > m + 8) { res = BS_ERR_DATA; break; }
        if (!rcd_bit(&r, &P[N_ISM + st], LA_B, LA_SHIFT)) {
            out[o] = (u8)lad_tree(&r, P, N_LIT + (o ? out[o - 1] >> 5 : 0) * 256, 8);
            o++; st = 0;
            continue;
        }
        int L; u64 dist;
        if (!rcd_bit(&r, &P[N_ISR + st], LA_B, LA_SHIFT)) {
            L = lad_len(&r, P, 0);
            int ls = L - LA_MIN < 3 ? L - LA_MIN : 3;
            int slot = (int)lad_tree(&r, P, N_SLOT + ls * 64, 6);
            u64 d0;
            if (slot < 4) d0 = (u64)slot;
            else {
                int fb = (slot >> 1) - 1;
                u64 base = (u64)(2 | (slot & 1)) << fb, rest = 0;
                if (slot < 14) rest = lad_tree(&r, P, N_SPEC + slot * 64, fb);
                else {
                    for (int k = 0; k < fb - 4; k++) rest = (rest << 1) | (u64)rcd_direct(&r);
                    rest = (rest << 4) | lad_tree(&r, P, N_ALIGN, 4);
                }
                d0 = base + rest;
            }
            dist = d0 + 1;
            rep[2] = rep[1]; rep[1] = rep[0]; rep[0] = dist;
            st = 1;
        } else {
            int k = 0;
            if (rcd_bit(&r, &P[N_G0 + st], LA_B, LA_SHIFT)) k = 1 + rcd_bit(&r, &P[N_G1 + st], LA_B, LA_SHIFT);
            dist = rep[k];
            if (k == 1) { rep[1] = rep[0]; rep[0] = dist; }
            else if (k == 2) { rep[2] = rep[1]; rep[1] = rep[0]; rep[0] = dist; }
            L = lad_len(&r, P, 1);
            st = 2;
        }
        if (dist == 0 || dist > (u64)o || o + L > out_len) { res = BS_ERR_DATA; break; }
        for (int k = 0; k < L; k++) out[o + k] = out[o + k - (i64)dist];
        o += L;
    }
    free(P);
    return res;
}

/* ------------------------------------------------------------ SCA (Sandu-Costea-Alex)
 * Statistic + Copiere + Arbitraj.
 *
 * Doua moduri de a coda aceiasi octeti concureaza la fiecare pozitie:
 *   S  predictia statistica (context mixing): fiecare octet costa -log2(p);
 *   C  copierea dintr-un loc anterior: un jeton (lungime, distanta) sau
 *      repetarea ultimei distante.
 *   A  arbitrajul: costul EXACT in biti al fiecarui octet sub modelul statistic
 *      devine ponderea muchiei "literal" intr-un graf aciclic; copierile sunt
 *      muchii lungi cu pretul jetonului. Se emite DRUMUL MINIM pe tot blocul,
 *      recalculat de cateva ori cu preturile jetoanelor actualizate.
 *
 * Nu exista nicio alegere de tip "cea mai lunga potrivire" si niciun cod cu
 * numar intreg de biti: si jetoanele, si octetii trec prin acelasi codor
 * aritmetic binar. In modul 0 (maxim) modelul invata din toti octetii, deci
 * ponderile literalilor sunt exacte si rezultatul nu poate fi mai slab decat
 * modelul statistic singur decat prin costul indicatoarelor. In modul 1
 * (rapid) modelul sare peste octetii copiati: decodare mai rapida, ponderi
 * estimate. */
#define SCA_MIN 2
#define SCA_MAXV ((1 << 20) - 1)
#define SCA_BLOCK (1 << 20)
#define SCA_REPCAP 256
#define SCA_CARRYBIT 0x80000000u
#define SCA_NICE 128
#define SCA_CARRY 64
static double g_cost[4097];
static int g_cost_ready = 0;
static void sca_tables(void) {
    if (g_cost_ready) return;
    for (int p = 1; p < 4096; p++) g_cost[p] = -log2(p / 4096.0);
    g_cost[0] = g_cost[1]; g_cost[4096] = 0;
    g_cost_ready = 1;
}
static inline int sca_cls(int mlen) { return mlen == 0 ? 0 : mlen < 32 ? 1 : 2; }
/* avansul modelului cu un octet cunoscut, fara predictie si fara invatare */
static inline void cm_advance(cm_t *m, u8 c) {
    if (m->write_hist) m->buf[m->pos] = c;
    m->pos++;
    m->c8 = (m->c8 << 8) | (m->c4 >> 24);
    m->c4 = (m->c4 << 8) | c;
    m->c0 = 1; m->bp = 0;
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 128) m->word = (m->word + (c | 32u)) * 0x3D4D51CBu;
    else m->word = 0;
    if (m->mlen > 0 && m->mptr < m->pos - 1 && m->buf[m->mptr] == c) { if (m->mlen < 65535) m->mlen++; m->mptr++; }
    else m->mlen = 0;
    if (m->pos >= 5) {
        u32 hx = (((m->c4 * 0x2F0B4C87u) ^ ((m->c8 & 0xFF) * 0x9E3779B1u)) * 0xD6E8FEB9u) >> (32 - m->mbits);
        if (m->mlen == 0) {
            i64 p = (i64)m->mt[hx];
            if (p > 0) {
                int l = 0;
                while (l < 400 && p - l - 1 >= 0 && m->buf[p - l - 1] == m->buf[m->pos - l - 1]) l++;
                if (l >= 4) { m->mlen = l; m->mptr = p; }
            }
        }
        m->mt[hx] = (i32)m->pos;
    }
    m->pbyte = (m->mlen > 0 && m->mptr < m->pos) ? m->buf[m->mptr] : 0;
    if (m->mptr >= m->pos) m->mlen = 0;
    if (m->mlen > 0) m->rdist = m->pos - m->mptr;
    cm_set_ctx(m);
}
typedef struct { u16 ism[6], isr, len[2][32], slot[4][32], mant[2][4][128]; } sca_tok;       /* P(bit = 1) pe 16 biti */
typedef struct { u32 ism[6][2], isr[2], len[2][32], slot[4][32], lenv[2][256]; } sca_cnt;
typedef struct { float ism[6][2], isr[2], len[2][32], slot[4][32], mant[2][256]; } sca_price;
static void sca_tok_init(sca_tok *t) {
    u16 *p = (u16 *)t;
    for (size_t k = 0; k < sizeof(*t) / sizeof(u16); k++) p[k] = 32768;
}
static inline void sca_adapt(u16 *pr, int y) { if (y) *pr = (u16)(*pr + ((65536 - *pr) >> 5)); else *pr = (u16)(*pr - (*pr >> 5)); }
static inline int sca_p12(u16 pr) { int p = pr >> 4; return p < 1 ? 1 : p > 4095 ? 4095 : p; }
static inline int sca_len_sym(u32 v, int *nb, u32 *extra) {
    if (v < 16) { *nb = 0; *extra = 0; return (int)v; }
    int k = bitlen(v) - 5;
    *nb = k + 4; *extra = v - (1u << (k + 4));
    return 16 + k;
}
static inline int sca_dist_sym(u32 d0, int *nb, u32 *extra) {
    int s = bitlen(d0);
    if (s < 2) { *nb = 0; *extra = 0; } else { *nb = s - 1; *extra = d0 - (1u << (s - 1)); }
    return s;
}
/* codor */
typedef struct { u32 x1, x2; u8 *out; i64 o, cap; int fail, tr; double acc; } sca_enc;
static inline void sca_put(sca_enc *e, int p, int y) {
    if (e->tr) e->acc += g_cost[y ? p : 4096 - p];
    u32 xm = e->x1 + (u32)(((u64)(e->x2 - e->x1) * (u32)p) >> 12);
    if (y) e->x2 = xm; else e->x1 = xm + 1;
    while (((e->x1 ^ e->x2) & 0xFF000000u) == 0) {
        if (e->o < e->cap) e->out[e->o++] = (u8)(e->x2 >> 24); else e->fail = 1;
        e->x1 <<= 8; e->x2 = (e->x2 << 8) | 255;
    }
}
static inline void sca_ebit(sca_enc *e, u16 *pr, int y) { sca_put(e, sca_p12(*pr), y); sca_adapt(pr, y); }
static inline void sca_etree(sca_enc *e, u16 *t, int v) {
    int node = 1;
    for (int k = 4; k >= 0; k--) { int y = (v >> k) & 1; sca_ebit(e, &t[node], y); node = node * 2 + y; }
}
static inline void sca_entree(sca_enc *e, u16 *t, u32 v, int nb) {      /* mantisa lungimii: arbore adaptiv */
    int node = 1;
    for (int k = nb - 1; k >= 0; k--) { int y = (int)((v >> k) & 1); sca_ebit(e, &t[node], y); node = node * 2 + y; }
}
static inline void sca_edirect(sca_enc *e, u32 v, int nb) { for (int k = nb - 1; k >= 0; k--) sca_put(e, 2048, (int)((v >> k) & 1)); }
/* decodor */
typedef struct { u32 x1, x2, x; const u8 *c; i64 ip, m; } sca_dec;
static inline int sca_get(sca_dec *d, int p) {
    u32 xm = d->x1 + (u32)(((u64)(d->x2 - d->x1) * (u32)p) >> 12);
    int y = d->x <= xm;
    if (y) d->x2 = xm; else d->x1 = xm + 1;
    while (((d->x1 ^ d->x2) & 0xFF000000u) == 0) {
        d->x1 <<= 8; d->x2 = (d->x2 << 8) | 255;
        d->x = (d->x << 8) | (d->ip < d->m ? d->c[d->ip] : 0); d->ip++;
    }
    return y;
}
static inline int sca_dbit(sca_dec *d, u16 *pr) { int y = sca_get(d, sca_p12(*pr)); sca_adapt(pr, y); return y; }
static inline int sca_dtree(sca_dec *d, u16 *t) {
    int node = 1;
    for (int k = 0; k < 5; k++) node = node * 2 + sca_dbit(d, &t[node]);
    return node - 32;
}
static inline u32 sca_dntree(sca_dec *d, u16 *t, int nb) {
    int node = 1;
    for (int k = 0; k < nb; k++) node = node * 2 + sca_dbit(d, &t[node]);
    return (u32)(node - (1 << nb));
}
static inline u32 sca_ddirect(sca_dec *d, int nb) { u32 v = 0; for (int k = 0; k < nb; k++) v = (v << 1) | (u32)sca_get(d, 2048); return v; }

static inline float sca_clampf(double v) { return (float)(v < 0.0004 ? 0.0004 : v > 24.0 ? 24.0 : v); }
static void sca_default_prices(sca_price *P) {
    for (int c = 0; c < 6; c++) { int cl = c % 3; P->ism[c][0] = cl ? 0.7f : 0.1f; P->ism[c][1] = cl ? 1.5f : 6.0f; }
    P->isr[0] = P->isr[1] = 1.0f;
    for (int r = 0; r < 2; r++) for (int s = 0; s < 32; s++) P->len[r][s] = s < 16 ? 2.0f + 0.25f * s : 6.0f;
    for (int l = 0; l < 4; l++) for (int s = 0; s < 32; s++) P->slot[l][s] = 5.0f;
    for (int r = 0; r < 2; r++) for (int v = 16; v < 256; v++) P->mant[r][v] = (float)(bitlen((u64)v) - 1);
}
static void sca_copy_prices(sca_price *P) {            /* punct de plecare favorabil copierilor */
    for (int c = 0; c < 6; c++) P->ism[c][0] = P->ism[c][1] = 1.0f;
    P->isr[0] = P->isr[1] = 1.0f;
    for (int r = 0; r < 2; r++) for (int s = 0; s < 32; s++) P->len[r][s] = s < 16 ? 3.0f : 5.0f;
    for (int l = 0; l < 4; l++) for (int s = 0; s < 32; s++) P->slot[l][s] = 4.0f;
    for (int r = 0; r < 2; r++) for (int v = 16; v < 256; v++) P->mant[r][v] = 0.5f * (float)(bitlen((u64)v) - 1);
}
static void sca_prices_from(sca_price *P, const sca_cnt *C) {
    for (int c = 0; c < 6; c++) {
        double t = C->ism[c][0] + C->ism[c][1] + 0.8;
        for (int y = 0; y < 2; y++) { double v = -log2((C->ism[c][y] + 0.4) / t); P->ism[c][y] = sca_clampf(v > 12.0 ? 12.0 : v); }
    }
    double t = C->isr[0] + C->isr[1] + 0.8;
    for (int y = 0; y < 2; y++) P->isr[y] = sca_clampf(-log2((C->isr[y] + 0.4) / t));
    for (int r = 0; r < 2; r++) {
        double tot = 8; for (int s = 0; s < 32; s++) tot += C->len[r][s];
        for (int s = 0; s < 32; s++) P->len[r][s] = sca_clampf(-log2((C->len[r][s] + 0.25) / tot));
        for (int lo = 16; lo < 256; lo *= 2) {
            double tm = 0.1 * lo; for (int v = lo; v < 2 * lo; v++) tm += C->lenv[r][v];
            for (int v = lo; v < 2 * lo; v++) P->mant[r][v] = sca_clampf(-log2((C->lenv[r][v] + 0.1) / tm));
        }
    }
    for (int l = 0; l < 4; l++) {
        double tot = 8; for (int s = 0; s < 32; s++) tot += C->slot[l][s];
        for (int s = 0; s < 32; s++) P->slot[l][s] = sca_clampf(-log2((C->slot[l][s] + 0.25) / tot));
    }
}
static inline double sca_len_price(const sca_price *P, int rep, int L) {
    int nb; u32 ex; u32 v = (u32)(L - SCA_MIN); int s = sca_len_sym(v, &nb, &ex);
    return P->len[rep][s] + (nb && nb <= 7 ? P->mant[rep][v] : (float)nb);
}
static inline double sca_dist_price(const sca_price *P, u32 dist, int L) {
    int nb; u32 ex; int s = sca_dist_sym(dist - 1, &nb, &ex);
    int lc = L - SCA_MIN < 3 ? L - SCA_MIN : 3;
    return P->slot[lc][s] + nb;
}
/* costul EXACT al unei parsari: simuleaza codorul adaptiv al jetoanelor */
static double sca_sim(const sca_tok *T0, const i32 *tlen, const u32 *tdist, const u8 *trep, const u8 *mcls,
                      const float *lit, i64 B, int pm) {
    sca_tok T = *T0; double tot = 0;
#define SCA_SB(pr, y) do { int p_ = sca_p12(*(pr)); tot += g_cost[(y) ? p_ : 4096 - p_]; sca_adapt(pr, y); } while (0)
    for (i64 i = 0; i < B;) {
        int ctx = pm * 3 + mcls[i], L = tlen[i];
        if (!tdist[i]) { SCA_SB(&T.ism[ctx], 0); tot += lit[i]; pm = 0; }
        else {
            int nb; u32 ex; int r = trep[i];
            SCA_SB(&T.ism[ctx], 1); SCA_SB(&T.isr, r);
            int sy = sca_len_sym((u32)(L - SCA_MIN), &nb, &ex), node = 1;
            for (int k = 4; k >= 0; k--) { int y = (sy >> k) & 1; SCA_SB(&T.len[r][node], y); node = node * 2 + y; }
            if (nb && nb <= 7) { node = 1; for (int k = nb - 1; k >= 0; k--) { int y = (int)((ex >> k) & 1); SCA_SB(&T.mant[r][sy - 16][node], y); node = node * 2 + y; } }
            else tot += nb;
            if (!r) {
                u16 *t = T.slot[L - SCA_MIN < 3 ? L - SCA_MIN : 3];
                sy = sca_dist_sym(tdist[i] - 1, &nb, &ex); node = 1;
                for (int k = 4; k >= 0; k--) { int y = (sy >> k) & 1; SCA_SB(&t[node], y); node = node * 2 + y; }
                tot += nb;
            }
            pm = 1;
        }
        i += L;
    }
#undef SCA_SB
    return tot;
}
typedef struct { u32 len, dist; } sca_cand;
typedef struct { double *best; u32 *fdist, *rep; i32 *flen; u8 *frep; } sca_dp;
static inline void sca_relax(sca_dp *a, i64 j, double c, int L, u32 dist, int isrep, u32 repnew) {
    if (c < a->best[j]) { a->best[j] = c; a->flen[j] = L; a->fdist[j] = dist; a->frep[j] = (u8)isrep; a->rep[j] = repnew; }
}

API i64 bs_sca_compress(const u8 *d, i64 n, u8 *out, i64 cap, int mem_bits, int stride, int mode, int effort, int passes,
                        bs_seg *seg, i64 seg_cap, i64 *seg_n, i64 *stats) {
    if (mem_bits < 16 || mem_bits > 26 || stride < 0 || mode < 0 || mode > 1 || effort < 1 || effort > 4096 || passes < 1 || passes > 8)
        return BS_ERR_ARG;
    if (n > 0x7FFFFF00) return BS_ERR_ARG;
    if (seg_n) *seg_n = 0;
    if (stats) stats[0] = stats[1] = stats[2] = 0;
    if (n == 0) return 0;
    sca_tables();
    i64 res = BS_ERR_MEM;
    i64 BL = n < SCA_BLOCK ? n : SCA_BLOCK;
    int hb = 16; while (hb < 20 && (1LL << hb) < n) hb++;
    cm_t *m1 = calloc(1, sizeof(cm_t)), *m2 = mode ? calloc(1, sizeof(cm_t)) : NULL;
    u16 *probs = mode ? NULL : malloc((size_t)BL * 8 * sizeof(u16));
    float *lit = malloc((size_t)BL * sizeof(float));
    u8 *mcls = malloc((size_t)BL), *trep = malloc((size_t)BL), *frep = malloc((size_t)BL + 1), *brep = malloc((size_t)BL);
    u32 *bdist = malloc((size_t)BL * sizeof(u32)); i32 *blen = malloc((size_t)BL * sizeof(i32));
    double *best = malloc(((size_t)BL + 1) * sizeof(double));
    u32 *fdist = malloc(((size_t)BL + 1) * sizeof(u32)), *repa = malloc(((size_t)BL + 1) * sizeof(u32)), *tdist = malloc((size_t)BL * sizeof(u32));
    i32 *flen = malloc(((size_t)BL + 1) * sizeof(i32)), *tlen = malloc((size_t)BL * sizeof(i32));
    i32 *coff = malloc(((size_t)BL + 1) * sizeof(i32));
    i32 *head = malloc(((size_t)1 << hb) * sizeof(i32)), *prev = malloc((size_t)n * sizeof(i32));
    i64 ccap = BL + 1024; sca_cand *cand = malloc((size_t)ccap * sizeof(sca_cand));
    int ok1 = 0, ok2 = 0;
    if (!m1 || (mode && !m2) || (!mode && !probs) || !lit || !mcls || !trep || !frep || !best || !fdist || !repa || !tdist ||
        !flen || !tlen || !coff || !head || !prev || !cand || !brep || !bdist || !blen) goto done;
    if (cm_init2(m1, (u8 *)d, n, 0, mem_bits, stride, 1)) { ok1 = 1; goto done; }
    ok1 = 1;
    if (mode) { ok2 = 1; if (cm_init2(m2, (u8 *)d, n, 0, mem_bits, stride, 1)) goto done; }
    for (i64 k = 0; k < (1LL << hb); k++) head[k] = -1;
    sca_enc E = {0, 0xFFFFFFFFu, out, 0, cap, 0, 0, 0};
    sca_tok T; sca_tok_init(&T);
    sca_price P; sca_default_prices(&P);
    sca_cnt C;
    sca_dp A = {best, fdist, repa, flen, frep};
    u32 rep_state = 0; int pm_state = 0;
    i64 carry_len = 0; u32 carry_dist = 0;
    for (i64 base = 0; base < n; base += SCA_BLOCK) {
        i64 B = n - base < SCA_BLOCK ? n - base : SCA_BLOCK;
        /* 1. modelul statistic: costul exact al fiecarui octet */
        for (i64 i = 0; i < B; i++) {
            mcls[i] = (u8)sca_cls(m1->mlen);
            double bits = 0; int c = d[base + i];
            for (int k = 7; k >= 0; k--) {
                int y = (c >> k) & 1, p = cm_predict(m1);
                if (probs) probs[i * 8 + (7 - k)] = (u16)p;
                bits += g_cost[y ? p : 4096 - p];
                cm_update(m1, y);
            }
            lit[i] = (float)bits;
        }
        /* 2. candidatii de copiere (toate lungimile utile, nu doar cea mai lunga) */
        i64 nc = 0;
        for (i64 i = 0; i < B; i++) {
            i64 g = base + i; int lmax = (int)(B - i < SCA_MAXV + SCA_MIN ? B - i : SCA_MAXV + SCA_MIN);
            coff[i] = (i32)nc;
            if (nc + 40 > ccap) {
                ccap *= 2; sca_cand *t2 = realloc(cand, (size_t)ccap * sizeof(sca_cand));
                if (!t2) goto done;
                cand = t2;
            }
            if (g + 3 <= n) {
                u32 h = (((u32)d[g] | (u32)d[g + 1] << 8 | (u32)d[g + 2] << 16) * 2654435761u) >> (32 - hb);
                if (carry_len - 1 >= SCA_CARRY && lmax >= 3) {
                    carry_len--;
                    cand[nc].len = (u32)(carry_len < lmax ? carry_len : lmax); cand[nc].dist = carry_dist | SCA_CARRYBIT; nc++;
                } else if (lmax >= 3) {
                    carry_len = 0;
                    int bl = 2, tries = effort, kept = 0;
                    for (i32 p = head[h]; p >= 0 && tries-- > 0; p = prev[p]) {
                        if (d[p + bl] != d[g + bl]) continue;
                        int l = lcp(d + p, d + g, lmax);
                        if (l > bl) {
                            if (kept == 32) nc--; else kept++;
                            cand[nc].len = (u32)l; cand[nc].dist = (u32)(g - p); nc++;
                            bl = l;
                            if (l >= lmax || l >= 4 * SCA_NICE) break;
                        }
                    }
                    if (bl >= SCA_NICE) { carry_len = bl; carry_dist = cand[nc - 1].dist; }
                } else carry_len = 0;
                prev[g] = head[h]; head[h] = (i32)g;
            } else carry_len = 0;
        }
        coff[B] = (i32)nc;
        /* 3. arbitrajul: drum minim, repetat cu preturile jetoanelor actualizate */
        /* mai multe puncte de plecare pentru preturi: iteratia poate ramane intr-un minim local */
        for (i64 i = 0; i < B; i++) { blen[i] = 1; bdist[i] = 0; brep[i] = 0; }
        double best_total = sca_sim(&T, blen, bdist, brep, mcls, lit, B, pm_state);   /* doar predictie statistica */
        sca_price Pbest = P;
        for (int start = 0; start < 3; start++) {
        sca_price Q;
        if (start == 0) Q = P;
        else if (start == 1) sca_copy_prices(&Q);
        else { if (base == 0) break; sca_default_prices(&Q); }
        #define P Q
        for (int pass = 0; pass < passes; pass++) {
            for (i64 j = 1; j <= B; j++) best[j] = 1e300;
            best[0] = 0; fdist[0] = pm_state ? 1 : 0; repa[0] = rep_state; flen[0] = 0; frep[0] = 0;
            for (i64 i = 0; i < B; i++) {
                double c0 = best[i];
                int ctx = (fdist[i] ? 3 : 0) + mcls[i];
                u32 r = repa[i]; i64 g = base + i;
                int lmax = (int)(B - i < SCA_MAXV + SCA_MIN ? B - i : SCA_MAXV + SCA_MIN);
                sca_relax(&A, i + 1, c0 + P.ism[ctx][0] + lit[i], 1, 0, 0, r);
                double bm = c0 + P.ism[ctx][1];
                if (r && (i64)r <= g && lmax >= SCA_MIN) {
                    int l = lcp(d + g - r, d + g, lmax < SCA_REPCAP ? lmax : SCA_REPCAP);
                    for (int L = SCA_MIN; L <= l;) {
                        sca_relax(&A, i + L, bm + P.isr[1] + sca_len_price(&P, 1, L), L, r, 1, r);
                        if (L == l) break;
                        int st = L - SCA_MIN < 16 ? 1 : (L - SCA_MIN) / 2;
                        L = L + st > l ? l : L + st;
                    }
                }
                int lo = 3;
                for (i32 q = coff[i]; q < coff[i + 1]; q++) {
                    int l = (int)cand[q].len; u32 dist = cand[q].dist & ~SCA_CARRYBIT;
                    int carried = (cand[q].dist & SCA_CARRYBIT) != 0, isr = dist == r;
                    if (l > lmax) l = lmax;
                    double fix = bm + (isr ? P.isr[1] : P.isr[0]);
                    for (int L = carried ? l : lo; L <= l;) {
                        sca_relax(&A, i + L, fix + sca_len_price(&P, isr, L) + (isr ? 0.0 : sca_dist_price(&P, dist, L)), L, dist, isr, dist);
                        if (L == l) break;
                        int st = L - lo < 16 ? 1 : (L - lo) / 2;
                        L = L + st > l ? l : L + st;
                    }
                    if (l + 1 > lo) lo = l + 1;
                }
            }
            for (i64 j = B; j > 0;) { i32 L = flen[j]; tlen[j - L] = L; tdist[j - L] = fdist[j]; trep[j - L] = frep[j]; j -= L; }
            memset(&C, 0, sizeof(C));
            int pm = pm_state;
            for (i64 i = 0; i < B;) {
                int ctx = pm * 3 + mcls[i], L = tlen[i];
                if (!tdist[i]) { C.ism[ctx][0]++; pm = 0; }
                else {
                    int nb; u32 ex;
                    C.ism[ctx][1]++; C.isr[trep[i]]++;
                    C.len[trep[i]][sca_len_sym((u32)(L - SCA_MIN), &nb, &ex)]++;
                    if (L - SCA_MIN >= 16 && L - SCA_MIN < 256) C.lenv[trep[i]][L - SCA_MIN]++;
                    if (!trep[i]) C.slot[L - SCA_MIN < 3 ? L - SCA_MIN : 3][sca_dist_sym(tdist[i] - 1, &nb, &ex)]++;
                    pm = 1;
                }
                i += L;
            }
            sca_prices_from(&P, &C);
        }
        double total = sca_sim(&T, tlen, tdist, trep, mcls, lit, B, pm_state);
        #undef P
        if (total < best_total) {
            best_total = total; Pbest = Q;
            memcpy(blen, tlen, (size_t)B * sizeof(i32)); memcpy(bdist, tdist, (size_t)B * sizeof(u32)); memcpy(brep, trep, (size_t)B);
        }
        }
        P = Pbest;
        memcpy(tlen, blen, (size_t)B * sizeof(i32)); memcpy(tdist, bdist, (size_t)B * sizeof(u32)); memcpy(trep, brep, (size_t)B);
        /* 4. emiterea drumului ales */
        for (i64 i = 0; i < B;) {
            i64 g = base + i; int L = tlen[i];
            int ctx = pm_state * 3 + mcls[i];
            E.tr = seg && g < seg_cap; E.acc = 0;
            if (!tdist[i]) {
                sca_ebit(&E, &T.ism[ctx], 0);
                int c = d[g];
                if (probs) for (int k = 0; k < 8; k++) sca_put(&E, probs[i * 8 + k], (c >> (7 - k)) & 1);
                else for (int k = 7; k >= 0; k--) { int y = (c >> k) & 1; sca_put(&E, cm_predict(m2), y); cm_update(m2, y); }
                if (E.tr) seg_add(seg, seg_cap, seg_n, g, 1, E.acc, K_BYTE);
                if (stats) stats[0]++;
                pm_state = 0;
            } else {
                int nb; u32 ex;
                sca_ebit(&E, &T.ism[ctx], 1);
                sca_ebit(&E, &T.isr, trep[i]);
                int s = sca_len_sym((u32)(L - SCA_MIN), &nb, &ex);
                sca_etree(&E, T.len[trep[i]], s);
                if (nb && nb <= 7) sca_entree(&E, T.mant[trep[i]][s - 16], ex, nb); else sca_edirect(&E, ex, nb);
                if (!trep[i]) {
                    s = sca_dist_sym(tdist[i] - 1, &nb, &ex);
                    sca_etree(&E, T.slot[L - SCA_MIN < 3 ? L - SCA_MIN : 3], s); sca_edirect(&E, ex, nb);
                }
                if (m2) for (int k = 0; k < L; k++) cm_advance(m2, d[g + k]);
                if (E.tr) seg_add(seg, seg_cap, seg_n, g, L, E.acc, K_COPY);
                if (stats) { stats[1]++; stats[2] += trep[i]; }
                rep_state = tdist[i]; pm_state = 1;
            }
            i += L;
            if (E.fail) break;
        }
        if (E.fail) break;
    }
    for (int k = 0; k < 4; k++) { if (E.o < E.cap) E.out[E.o++] = (u8)(E.x1 >> 24); else E.fail = 1; E.x1 <<= 8; }
    res = E.fail ? BS_ERR_CAP : E.o;
done:
    if (m1) { if (ok1) cm_free(m1); free(m1); }
    if (m2) { if (ok2) cm_free(m2); free(m2); }
    free(probs); free(lit); free(mcls); free(trep); free(frep); free(best); free(fdist); free(repa); free(tdist);
    free(flen); free(tlen); free(coff); free(head); free(prev); free(cand); free(brep); free(bdist); free(blen);
    return res;
}

API i64 bs_sca_decompress(const u8 *c, i64 m_len, u8 *out, i64 out_len, int mem_bits, int stride, int mode) {
    if (mem_bits < 16 || mem_bits > 26 || stride < 0 || mode < 0 || mode > 1) return BS_ERR_ARG;
    if (out_len > 0x7FFFFF00) return BS_ERR_ARG;
    if (out_len == 0) return 0;
    sca_tables();
    cm_t *m = malloc(sizeof(cm_t));
    if (!m) return BS_ERR_MEM;
    int rc = cm_init2(m, out, out_len, 1, mem_bits, stride, 1);
    if (rc) { cm_free(m); free(m); return rc; }
    sca_dec D = {0, 0xFFFFFFFFu, 0, c, 0, m_len};
    for (int k = 0; k < 4; k++) { D.x = (D.x << 8) | (D.ip < m_len ? c[D.ip] : 0); D.ip++; }
    sca_tok T; sca_tok_init(&T);
    i64 o = 0, res = out_len; int pm = 0; u32 rep = 0;
    while (o < out_len) {
        int ctx = pm * 3 + sca_cls(m->mlen);
        if (!sca_dbit(&D, &T.ism[ctx])) {
            for (int k = 0; k < 8; k++) { int y = sca_get(&D, cm_predict(m)); cm_update(m, y); }
            o++; pm = 0;
            continue;
        }
        int isrep = sca_dbit(&D, &T.isr);
        int s = sca_dtree(&D, T.len[isrep]);
        u32 v = s < 16 ? (u32)s : (1u << (s - 12)) + (s - 12 <= 7 ? sca_dntree(&D, T.mant[isrep][s - 16], s - 12) : sca_ddirect(&D, s - 12));
        i64 L = (i64)v + SCA_MIN; u32 dist;
        if (isrep) dist = rep;
        else {
            s = sca_dtree(&D, T.slot[v < 3 ? v : 3]);
            u32 d0 = s < 2 ? (u32)s : (1u << (s - 1)) + sca_ddirect(&D, s - 1);
            dist = d0 + 1;
        }
        if (dist == 0 || (i64)dist > o || L > out_len - o) { res = BS_ERR_DATA; break; }
        for (i64 k = 0; k < L; k++) {
            u8 b = out[o - dist];
            if (mode) cm_advance(m, b);
            else for (int q = 7; q >= 0; q--) { cm_predict(m); cm_update(m, (b >> q) & 1); }
            o++;
        }
        rep = dist; pm = 1;
    }
    cm_free(m); free(m);
    return res;
}

/* ============================================================ SCA 2
 * Acelasi principiu ca SCA (Statistic + Copiere + Arbitraj prin drum minim, totul codat aritmetic),
 * cu un model statistic nou si un flux nou (versiunea 2). Fluxul SCA 1 (bs_sca_*) ramane neschimbat.
 *  - Model: contextele se citesc pe jumatati de octet; o „galeata” de 16 x u32 (o linie de cache) tine
 *    cele 15 noduri ale unei jumatati de octet, cu semnatura contra coliziunilor si 2 locuri alternative,
 *    deci 2 accese la memorie pe octet si context, nu 8. Ordin 0 si 1 directe, model de potrivire,
 *    contexte de aliniere (ultima distanta), trei retele de amestec unite de un strat final invatat, 2 APM.
 *  - Blocurile incompresibile (entropie ~8 biti/octet, fara copieri) se stocheaza direct.
 *  - Drumul minim se opreste cand o trecere nu mai castiga.
 *  - Paralelism, cu rezultat IDENTIC indiferent de numarul de fire: in fiecare segment, un fir cauta
 *    copierile si ruleaza modelul pentru blocul k+1 cat timp firul principal calculeaza drumul minim
 *    si scrie blocul k; segmentele de 4 MiB se comprima si se decomprima in paralel.
 *  - Mod „maxim”: modelul invata din toti octetii (costurile literalilor din graf sunt exacte).
 *    Mod „rapid”: mai putine contexte, iar decodorul nu ruleaza modelul pe octetii copiati.
 * Flux: 0x02, log2(marimea segmentului) pe un octet, nseg (varint), pentru fiecare segment
 * (lungime bruta, lungime comprimata) ca varint, apoi segmentele, fiecare un flux aritmetic propriu.
 * Decodorul primeste date nesigure. */

/* ---- fire de executie portabile (fara fire: totul secvential, acelasi rezultat) */
#if defined(BS_NO_THREADS) || (defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__))
#define BS_SEQ 1
#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
typedef struct { CRITICAL_SECTION cs; CONDITION_VARIABLE cv; } bs_mon;
typedef struct { void (*f)(void *); void *a; HANDLE h; } bs_thr;
static void mon_init(bs_mon *m) { InitializeCriticalSection(&m->cs); InitializeConditionVariable(&m->cv); }
static void mon_free(bs_mon *m) { DeleteCriticalSection(&m->cs); }
static void mon_lock(bs_mon *m) { EnterCriticalSection(&m->cs); }
static void mon_unlock(bs_mon *m) { LeaveCriticalSection(&m->cs); }
static void mon_wait(bs_mon *m) { SleepConditionVariableCS(&m->cv, &m->cs, INFINITE); }
static void mon_wake(bs_mon *m) { WakeAllConditionVariable(&m->cv); }
static DWORD WINAPI thr_tramp(LPVOID p) { bs_thr *t = (bs_thr *)p; t->f(t->a); return 0; }
static int thr_start(bs_thr *t, void (*f)(void *), void *a) { t->f = f; t->a = a; t->h = CreateThread(NULL, 0, thr_tramp, t, 0, NULL); return t->h ? 0 : -1; }
static void thr_join(bs_thr *t) { WaitForSingleObject(t->h, INFINITE); CloseHandle(t->h); }
static int bs_ncpu(void) { SYSTEM_INFO s; GetSystemInfo(&s); return (int)s.dwNumberOfProcessors; }
#else
#include <pthread.h>
#include <unistd.h>
typedef struct { pthread_mutex_t mu; pthread_cond_t cv; } bs_mon;
typedef struct { void (*f)(void *); void *a; pthread_t h; } bs_thr;
static void mon_init(bs_mon *m) { pthread_mutex_init(&m->mu, NULL); pthread_cond_init(&m->cv, NULL); }
static void mon_free(bs_mon *m) { pthread_mutex_destroy(&m->mu); pthread_cond_destroy(&m->cv); }
static void mon_lock(bs_mon *m) { pthread_mutex_lock(&m->mu); }
static void mon_unlock(bs_mon *m) { pthread_mutex_unlock(&m->mu); }
static void mon_wait(bs_mon *m) { pthread_cond_wait(&m->cv, &m->mu); }
static void mon_wake(bs_mon *m) { pthread_cond_broadcast(&m->cv); }
static void *thr_tramp(void *p) { bs_thr *t = (bs_thr *)p; t->f(t->a); return NULL; }
static int thr_start(bs_thr *t, void (*f)(void *), void *a) { t->f = f; t->a = a; return pthread_create(&t->h, NULL, thr_tramp, t); }
static void thr_join(bs_thr *t) { pthread_join(t->h, NULL); }
static int bs_ncpu(void) { long n = sysconf(_SC_NPROCESSORS_ONLN); return n > 0 ? (int)n : 1; }
#endif
static int g_threads = 0;                                  /* 0 = automat; 1 = fara fire (teste, masuratori) */
API void bs_set_threads(int n) { g_threads = n < 0 ? 0 : n; }

/* ---- SCA 4: retea neuronala mica (model de limbaj pe octeti), antrenata online pe fisier
 * Ideea „compresia = predictie” (orice predictor + codare aritmetica = compresor): reteaua prezice distributia
 * octetului urmator din ultimii 4 octeti si din cuvantul curent (vectori invatati, ca intr-un model de limbaj),
 * un strat ascuns tanh si softmax pe 256 de valori. Din distributie rezulta probabilitatea fiecarui bit, care
 * intra ca o intrare in plus in amestecul SCA. Totul in VIRGULA FIXA (numere intregi): aceeasi arhiva se
 * decomprima identic pe orice procesor si in WebAssembly (virgula mobila poate rotunji diferit). */
#ifndef NN_D
#define NN_D 16                                            /* marimea vectorului unui octet / cuvant */
#endif
#define NN_F 5                                             /* trasaturi: ultimii 4 octeti + cuvantul curent */
#ifndef NN_EMA
#define NN_EMA 2                                           /* memorie: medii glisante (scurta, lunga) ale octetilor */
#endif
#define NN_I (NN_D * (NN_F + NN_EMA))
#ifndef NN_H
#define NN_H 16                                            /* neuroni ascunsi (16 a iesit mai bine decat 32/64) */
#endif
#ifndef NN_LR2                                             /* ratele de invatare, ca deplasari (2^-k) */
#define NN_LR2 15
#endif
#ifndef NN_LR1
#define NN_LR1 15
#endif
#ifndef NN_LRE
#define NN_LRE 2
#endif
#define NN_WBITS 16
#define NN_ROWS (4 * 256 + (1 << NN_WBITS))
typedef struct {
    i32 *emb;                                              /* NN_ROWS x NN_D, Q12 */
    i32 w1[NN_H][NN_I], b1[NN_H], w2[256][NN_H], b2[256]; /* Q12 */
    i32 x[NN_I], h[NN_H]; int feat[NN_F];
    i32 ema[NN_EMA > 0 ? NN_EMA : 1][NN_D];
    u32 e[256], cum[257];
} nn_t;
static u16 g_nexp[4096];                                   /* e^(-k/256) in Q16, prin recurenta pe intregi */
static int g_nexp_ready = 0;
static void nn_tables(void) {
    if (g_nexp_ready) return;
    u64 v = (u64)1 << 30;
    for (int k = 0; k < 4096; k++) { g_nexp[k] = (u16)((v >> 14) > 65535 ? 65535 : (v >> 14)); v = (v * 1069555701ull) >> 30; }
    g_nexp_ready = 1;
}
static inline i32 nn_tanh(i64 z) {                         /* tanh(z) = 2*sigmoid(2z) - 1, din tabelul squash (intregi) */
    i64 d = z >> 3;
    if (d > 2047) d = 2047; if (d < -2047) d = -2047;
    return 2 * squash((int)d) - 4096;
}
static nn_t *nn_new(void) {
    nn_t *n = calloc(1, sizeof(nn_t));
    if (!n) return NULL;
    n->emb = malloc((size_t)NN_ROWS * NN_D * sizeof(i32));
    if (!n->emb) { free(n); return NULL; }
    nn_tables();
    u32 r = 0x9E3779B9u;                                    /* initializare determinista (LCG) */
#define NN_RND(a) (r = r * 1664525u + 1013904223u, (i32)((r >> 16) % (2 * (a) + 1)) - (a))
    for (i64 k = 0; k < (i64)NN_ROWS * NN_D; k++) n->emb[k] = NN_RND(400);
    for (int j = 0; j < NN_H; j++) for (int i = 0; i < NN_I; i++) n->w1[j][i] = NN_RND(460);
#undef NN_RND
    return n;
}
static void nn_free(nn_t *n) { if (n) { free(n->emb); free(n); } }
/* trasaturile pentru octetul urmator, apoi distributia lui (e[], cum[]) */
static void nn_forward(nn_t *n, u32 c4, u32 word) {
    for (int k = 0; k < 4; k++) n->feat[k] = k * 256 + (int)((c4 >> (8 * k)) & 0xFF);
    n->feat[4] = 4 * 256 + (int)((word * 0x9E3779B1u) >> (32 - NN_WBITS));
    for (int f = 0; f < NN_F; f++) memcpy(n->x + f * NN_D, n->emb + (size_t)n->feat[f] * NN_D, NN_D * sizeof(i32));
    for (int a = 0; a < NN_EMA; a++) {                     /* memoria: octetul tocmai vazut intra cu ponderea 2^-(3+3a) */
        const i32 *e0 = n->emb + (size_t)(c4 & 0xFF) * NN_D;
        for (int i = 0; i < NN_D; i++) { n->ema[a][i] += (e0[i] - n->ema[a][i]) >> (3 + 3 * a); n->x[(NN_F + a) * NN_D + i] = n->ema[a][i]; }
    }
    for (int j = 0; j < NN_H; j++) {
        i64 z = 0;
        for (int i = 0; i < NN_I; i++) z += (i64)n->w1[j][i] * n->x[i];
        n->h[j] = nn_tanh(n->b1[j] + (z >> 12));
    }
    i32 o[256], mx = INT32_MIN;
    for (int k = 0; k < 256; k++) {
        i64 z = 0;
        for (int j = 0; j < NN_H; j++) z += (i64)n->w2[k][j] * n->h[j];
        o[k] = n->b2[k] + (i32)(z >> 12);
        if (o[k] > mx) mx = o[k];
    }
    n->cum[0] = 0;
    for (int k = 0; k < 256; k++) {
        i64 d = ((i64)mx - o[k]) >> 4;                      /* pas 1/256 in unitati naturale */
        n->e[k] = 1u + (d < 4096 ? g_nexp[d] : 0);
        n->cum[k + 1] = n->cum[k] + n->e[k];
    }
}
/* probabilitatea (Q12) ca bitul urmator sa fie 1, stiind bitii deja codati ai octetului (c0, bp) */
static inline int nn_p1(const nn_t *n, u32 c0, int bp) {
    u32 w = 256u >> bp, lo = (c0 - (1u << bp)) << (8 - bp), mid = lo + w / 2;
    u64 s = n->cum[lo + w] - n->cum[lo], s1 = n->cum[lo + w] - n->cum[mid];
    int p = (int)((s1 * 4096 + s / 2) / (s ? s : 1));
    return p < 1 ? 1 : p > 4095 ? 4095 : p;
}
/* invatare dupa octetul real c: un pas de gradient pe entropia incrucisata (rata de invatare = deplasari) */
static void nn_learn(nn_t *n, int c) {
    i32 g[256], gh[NN_H], dz[NN_H];
    u64 S = n->cum[256];
    for (int k = 0; k < 256; k++) g[k] = (i32)(((u64)n->e[k] * 4096 + S / 2) / S) - (k == c ? 4096 : 0);
    for (int j = 0; j < NN_H; j++) gh[j] = 0;
    for (int k = 0; k < 256; k++) {
        i32 gk = g[k];
        if (!gk) continue;
        for (int j = 0; j < NN_H; j++) { gh[j] += (i32)(((i64)n->w2[k][j] * gk) >> 12); n->w2[k][j] -= (i32)(((i64)gk * n->h[j]) >> NN_LR2); }
        n->b2[k] -= gk >> (NN_LR2 - 12);
    }
    for (int j = 0; j < NN_H; j++) dz[j] = (i32)(((i64)gh[j] * (4096 - ((i64)n->h[j] * n->h[j] >> 12))) >> 12);
    i32 gx[NN_I];
    for (int i = 0; i < NN_I; i++) {
        i64 a = 0;
        for (int j = 0; j < NN_H; j++) a += (i64)n->w1[j][i] * dz[j];
        gx[i] = (i32)(a >> 12);
    }
    for (int j = 0; j < NN_H; j++) {
        i32 d = dz[j];
        if (!d) continue;
        for (int i = 0; i < NN_I; i++) n->w1[j][i] -= (i32)(((i64)d * n->x[i]) >> NN_LR1);
        n->b1[j] -= d >> (NN_LR1 - 12);
    }
    for (int f = 0; f < NN_F; f++) {
        i32 *row = n->emb + (size_t)n->feat[f] * NN_D;
        for (int i = 0; i < NN_D; i++) row[i] -= gx[f * NN_D + i] >> NN_LRE;
    }
}

/* ---- modelul statistic c2 */
#define C2_MAXC 16
#define C2_NIN (C2_MAXC + 6)
#define C2_SETS (256 + 256 + 128)
typedef struct {
    u8 *buf; i64 pos, n; int write_hist, stride, light;
    int nc, bbits;
    u32 *tab[C2_MAXC], h[C2_MAXC], *bk[C2_MAXC], *slot[C2_MAXC];
    u32 o0[256], *o1, *o1slot;
    i32 *mt; int mbits; i64 mptr; int mlen, pbyte; u32 msm[64]; u32 *mslot;
    i64 rdist;
    int nin; i32 in[C2_NIN];
    i32 *w; int ws[3], mo[3], mp[3]; i32 fw[8][3]; int pf;
    u16 *a1, *a2; int ai1, ai2;
    u32 c0, c4, c8, word; int bp, nib, pr;
    /* SCA 3: coloana in randul curent, inceputul randului curent si al celui anterior, cuvantul anterior */
    int v3, col; i64 line, pline; u32 w1;
    nn_t *nn;                                              /* SCA 4: reteaua neuronala (doar modelul complet) */
} c2_t;
static int16_t g_sq[4096];
static int g_sq_ready = 0;
static void c2_tables(void) {
    if (g_sq_ready) return;
    cm_tables();
    for (int i = 0; i < 4096; i++) g_sq[i] = (int16_t)squash(i - 2048);
    g_sq_ready = 1;
}
#define C2_SQ(x) (g_sq[(x) + 2048])
static inline u32 c2_mix(u32 x) { x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16; return x; }
static void c2_ctx(c2_t *m) {
    u32 c4 = m->c4, c8 = m->c8; int i = 0;
#define C2H(v) (m->h[i] = ((u32)(v) + (u32)(i + 1) * 0x3D4D51CBu) * 0x2F0B4C87u, i++)
    C2H(c4 & 0xFFFF);
    C2H(c4 & 0xFFFFFF);
    C2H(c4);
    C2H(m->word ^ ((c4 & 0xFF) << 21));
    if (!m->light) {
        C2H((c4 * 0x2F0B4C87u) ^ (c8 & 0xFFFF));
        C2H(c4 & 0x00FFFF00u);
    }
    if (m->stride > 0) {
        i64 s = m->stride, p = m->pos;
        int N = p >= s ? m->buf[p - s] : 0, W = p >= 1 ? m->buf[p - 1] : 0, NW = p > s ? m->buf[p - s - 1] : 0;
        int NE = p >= s - 1 && s > 1 ? m->buf[p - s + 1] : 0, NN = p >= 2 * s ? m->buf[p - 2 * s] : 0;
        C2H(N | 0x10000);
        C2H((N << 8 | W) | 0x20000);
        C2H(((W + N - NW) & 0xFF) | 0x30000);
        if (!m->light) { C2H((N << 8 | NE) | 0x40000); C2H(((N * 2 - NN) & 0xFF) | ((W & 0xF0) << 4) | 0x50000); }
    }
    u32 e = (m->rdist > 0 && m->rdist <= m->pos) ? (u32)m->buf[m->pos - m->rdist] | 0x100u : 0;
    C2H(e | (c4 & 0xFF) << 9 | 0x7000000u);
    if (!m->light) C2H(e | 0x6000000u);
    if (m->v3) {                                           /* SCA 3: tabele text (CSV, jurnale, cod) si cuvinte */
        i64 up = m->pline >= 0 && m->pline + m->col < m->line ? m->pline + m->col : -1;
        u32 above = up >= 0 ? (u32)m->buf[up] | 0x100u : 0, col = (u32)(m->col < 63 ? m->col : 63);
        C2H(above << 8 | (c4 & 0xFF) | 0x8100000u);                      /* octetul de deasupra + cel anterior */
        if (!m->light) {
            C2H(above | col << 9 | 0x8200000u);                          /* octetul de deasupra + coloana */
            C2H((m->word ^ m->w1 * 0x9E3779B1u) * 0x2F0B4C87u ^ 0x8300000u);   /* cuvantul anterior + cel curent */
        }
    }
#undef C2H
    m->nc = i;
}
static void c2_free(c2_t *m) {
    for (int i = 0; i < C2_MAXC; i++) free(m->tab[i]);
    free(m->o1); free(m->mt); free(m->w); free(m->a1); free(m->a2);
    nn_free(m->nn); m->nn = NULL;
}
static int c2_init(c2_t *m, u8 *buf, i64 n, int write_hist, int mem_bits, int stride, int light) {
    memset(m, 0, sizeof(*m));
    c2_tables();
    m->buf = buf; m->n = n; m->write_hist = write_hist; m->stride = stride; m->light = light & 1;
    m->v3 = (light >> 1) & 1; m->pline = -1;            /* bitul 1: modelul SCA 3 */
    if ((light >> 2) & 1 && !m->light) {                  /* bitul 2: SCA 4, cu reteaua neuronala */
        m->v3 = 1;
        if (!(m->nn = nn_new())) return BS_ERR_MEM;
        nn_forward(m->nn, 0, 0);
    }
    m->c0 = 1; m->nib = 1;
    int b = 16;
    while (b < mem_bits && (1LL << b) < n * 16) b++;
    m->bbits = b - 4;
    c2_ctx(m);
    for (int i = 0; i < m->nc; i++) {                     /* semnatura 0 nu apare niciodata: totul porneste gol */
        m->tab[i] = calloc((size_t)1 << b, sizeof(u32));
        if (!m->tab[i]) return BS_ERR_MEM;
    }
    m->o1 = malloc(65536 * sizeof(u32));
    m->mbits = b > 22 ? 22 : b;
    m->mt = calloc((size_t)1 << m->mbits, sizeof(i32));
    m->nin = m->nc + 5 + (m->nn != NULL);
    m->w = malloc((size_t)C2_SETS * m->nin * sizeof(i32));
    m->a1 = malloc(1024 * 33 * sizeof(u16));
    m->a2 = malloc(65536 * 33 * sizeof(u16));
    if (!m->o1 || !m->mt || !m->w || !m->a1 || !m->a2) return BS_ERR_MEM;
    for (int k = 0; k < 256; k++) m->o0[k] = 0x80000000u;
    for (int k = 0; k < 65536; k++) m->o1[k] = 0x80000000u;
    for (int k = 0; k < 64; k++) m->msm[k] = 0x80000000u;
    int init = (int)(65536 * 3 / (m->nin * 2 + 1));
    for (int k = 0; k < C2_SETS * m->nin; k++) m->w[k] = init;
    for (int b2 = 0; b2 < 8; b2++) for (int k = 0; k < 3; k++) m->fw[b2][k] = 65536 / 3;
    u16 row[33];
    for (int j = 0; j < 33; j++) row[j] = (u16)(squash((j - 16) * 128) * 16);
    for (int i = 0; i < 1024; i++) memcpy(m->a1 + i * 33, row, sizeof(row));
    for (int i = 0; i < 65536; i++) memcpy(m->a2 + i * 33, row, sizeof(row));
    return 0;
}
static inline u32 *c2_bucket(u32 *t, u32 hh, int bbits) {
    u32 idx = hh >> (32 - bbits), chk = (hh & 0xFFFFu) | 0x10000u;
    u32 *a = t + ((size_t)idx << 4), *b = t + ((size_t)(idx ^ 1u) << 4);
    if (a[0] == chk) return a;
    if (b[0] == chk) return b;
    u32 *r = (a[1] & 1023) <= (b[1] & 1023) ? a : b;   /* se inlocuieste galeata cu mai putina experienta */
    r[0] = chk;
    for (int k = 1; k < 16; k++) r[k] = 0x80000000u;
    return r;
}
static inline int c2_clamp(i64 v) { return v > 2047 ? 2047 : v < -2047 ? -2047 : (int)v; }
static inline int c2_predict(c2_t *m) {
    u32 c0 = m->c0; int k = 0, nc = m->nc;
    if (m->nib == 1) for (int i = 0; i < nc; i++) m->bk[i] = c2_bucket(m->tab[i], c2_mix(m->h[i] + c0 * 0x9E3779B1u), m->bbits);
    for (int i = 0; i < nc; i++) { m->slot[i] = m->bk[i] + m->nib; m->in[k++] = g_stretch[*m->slot[i] >> 20]; }
#if defined(__GNUC__) || defined(__clang__)
    if (m->bp == 3) for (int i = 0; i < nc; i++) {          /* galeata jumatatii urmatoare: ambele variante ale bitului */
        u32 n0 = c0 << 1, a0 = c2_mix(m->h[i] + n0 * 0x9E3779B1u) >> (32 - m->bbits), a1 = c2_mix(m->h[i] + (n0 | 1) * 0x9E3779B1u) >> (32 - m->bbits);
        __builtin_prefetch(m->tab[i] + ((size_t)a0 << 4)); __builtin_prefetch(m->tab[i] + ((size_t)(a0 ^ 1u) << 4));
        __builtin_prefetch(m->tab[i] + ((size_t)a1 << 4)); __builtin_prefetch(m->tab[i] + ((size_t)(a1 ^ 1u) << 4));
    }
#endif
    m->in[k++] = g_stretch[m->o0[c0] >> 20];
    m->o1slot = &m->o1[(m->c4 & 0xFF) << 8 | c0];
    m->in[k++] = g_stretch[*m->o1slot >> 20];
    int mctx = 0, mstr = 0, ml = m->mlen;
    if (ml > 0 && ((u32)(m->pbyte + 256) >> (8 - m->bp)) == c0) {
        int exp = (m->pbyte >> (7 - m->bp)) & 1;
        int ln = ml < 16 ? ml : 16 + (ml >= 32) + (ml >= 64) + (ml >= 128) + (ml >= 256) + (ml >= 512);
        mctx = ln * 2 + exp + 2;
        mstr = (exp ? 1 : -1) * (ml < 32 ? ml * 32 : 1024);
    }
    m->mslot = &m->msm[mctx];
    m->in[k++] = mctx ? g_stretch[*m->mslot >> 20] : 0;
    m->in[k++] = mstr;
    if (m->nn) m->in[k++] = g_stretch[nn_p1(m->nn, c0, m->bp)];
    m->in[k++] = 256;
    int nin = m->nin, mcl = ml == 0 ? 0 : (mctx ? 8 : 0) + (ml < 8 ? 1 : ml < 16 ? 2 : ml < 32 ? 3 : ml < 64 ? 4 : ml < 128 ? 5 : 6);
    m->ws[0] = (int)c0 * nin;
    m->ws[1] = (256 + (int)(m->c4 & 0xFF)) * nin;
    m->ws[2] = (512 + mcl * 8 + m->bp) * nin;
    i64 f = 0;
    for (int s = 0; s < 3; s++) {
        const i32 *w = m->w + m->ws[s]; i64 d = 0;
        for (int i = 0; i < nin; i++) d += (i64)m->in[i] * w[i];
        int o = c2_clamp(d >> 16);
        m->mo[s] = o; m->mp[s] = C2_SQ(o);
        f += (i64)o * m->fw[m->bp][s];
    }
    int pr = m->pf = C2_SQ(c2_clamp(f >> 16));
    int a = cm_apm(m->a1, &m->ai1, pr, c0 | ((u32)(ml > 0) << 8) | ((u32)(ml > 15) << 9));
    int b = cm_apm(m->a2, &m->ai2, pr, c0 | (m->c4 & 0xFF) << 8);
    pr = (pr * 2 + a * 3 + b * 3 + 4) >> 3;
    if (pr < 1) pr = 1;
    if (pr > 4095) pr = 4095;
    return m->pr = pr;
}
static void c2_byte(c2_t *m, u8 c) {                     /* sfarsitul unui octet: istoricul si potrivirea */
    if (m->write_hist) m->buf[m->pos] = c;
    m->pos++;
    m->c8 = (m->c8 << 8) | (m->c4 >> 24);
    m->c4 = (m->c4 << 8) | c;
    m->c0 = 1; m->bp = 0; m->nib = 1;
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 128) m->word = (m->word + (c | 32u)) * 0x3D4D51CBu;
    else { if (m->v3 && m->word) m->w1 = m->word; m->word = 0; }
    if (m->v3) { if (c == '\n') { m->pline = m->line; m->line = m->pos; m->col = 0; } else m->col++; }
    if (m->nn) { nn_learn(m->nn, c); nn_forward(m->nn, m->c4, m->word); }
    if (m->mlen > 0 && m->mptr < m->pos - 1 && m->buf[m->mptr] == c) { if (m->mlen < 65535) m->mlen++; m->mptr++; }
    else m->mlen = 0;
    if (m->pos >= 5) {
        u32 hx = (((m->c4 * 0x2F0B4C87u) ^ ((m->c8 & 0xFF) * 0x9E3779B1u)) * 0xD6E8FEB9u) >> (32 - m->mbits);
        if (m->mlen == 0) {
            i64 p = (i64)m->mt[hx];
            if (p > 0) {
                int l = 0;
                while (l < 400 && p - l - 1 >= 0 && m->buf[p - l - 1] == m->buf[m->pos - l - 1]) l++;
                if (l >= 4) { m->mlen = l; m->mptr = p; }
            }
        }
        m->mt[hx] = (i32)m->pos;
    }
    m->pbyte = (m->mlen > 0 && m->mptr < m->pos) ? m->buf[m->mptr] : 0;
    if (m->mptr >= m->pos) m->mlen = 0;
    if (m->mlen > 0) m->rdist = m->pos - m->mptr;
    c2_ctx(m);
#if defined(__GNUC__) || defined(__clang__)
    for (int i = 0; i < m->nc && m->tab[i]; i++) {
        u32 a0 = c2_mix(m->h[i] + 0x9E3779B1u) >> (32 - m->bbits);
        __builtin_prefetch(m->tab[i] + ((size_t)a0 << 4)); __builtin_prefetch(m->tab[i] + ((size_t)(a0 ^ 1u) << 4));
    }
#endif
}
static inline void c2_update(c2_t *m, int y) {
    for (int i = 0; i < m->nc; i++) sm_update(m->slot[i], y, 127);
    sm_update(&m->o0[m->c0], y, 255);
    sm_update(m->o1slot, y, 255);
    sm_update(m->mslot, y, 1023);
    int err = (y << 12) - m->pf, nin = m->nin;
    for (int s = 0; s < 3; s++) {
        i32 *w = m->w + m->ws[s];
        int e = ((y << 12) - m->mp[s]) * 6;
        for (int i = 0; i < nin; i++) w[i] += (m->in[i] * e + 0x8000) >> 16;
        m->fw[m->bp][s] += (m->mo[s] * err * 2 + 0x8000) >> 16;
    }
    int g = (y << 16) + (y << 7) - y - y;
    m->a1[m->ai1] += (u16)((g - (int)m->a1[m->ai1]) >> 7);
    m->a2[m->ai2] += (u16)((g - (int)m->a2[m->ai2]) >> 7);
    m->c0 = (m->c0 << 1) | (u32)y;
    m->nib = m->nib >= 8 ? 1 : (m->nib << 1) | y;
    if (++m->bp == 8) c2_byte(m, (u8)m->c0);
}
static void c2_jump(c2_t *m, i64 to) {                   /* bloc stocat: modelul sare peste el fara sa invete */
    m->pos = to;
    m->c4 = m->c8 = 0;
    for (int k = 8; k >= 1; k--) {
        u8 c = to - k >= 0 ? m->buf[to - k] : 0;
        m->c8 = (m->c8 << 8) | (m->c4 >> 24); m->c4 = (m->c4 << 8) | c;
    }
    m->c0 = 1; m->bp = 0; m->nib = 1; m->word = 0; m->mlen = 0; m->pbyte = 0;
    m->line = to; m->pline = -1; m->col = 0; m->w1 = 0;
    if (m->nn) nn_forward(m->nn, m->c4, 0);
    c2_ctx(m);
}
static double sca2_h0(const u8 *d, i64 n) {
    i64 f[256] = {0};
    for (i64 i = 0; i < n; i++) f[d[i]]++;
    double h = 0;
    for (int c = 0; c < 256; c++) if (f[c]) { double p = (double)f[c] / n; h -= p * log2(p); }
    return h;
}

/* ---- un segment: producatorul (copieri + model) si consumatorul (drum minim + scriere) */
#ifndef SCA2_SEGLOG_MAXIM
#define SCA2_SEGLOG_MAXIM 22                               /* segmente de 4 MiB: compresie maxima */
#endif
#define SCA2_SEGLOG_RAPID 22                               /* la fel: segmentele mici pierd copierile dintre ele */
typedef struct {
    i64 base, B, nc; int stored;
    u16 *probs; float *lit; u8 *mcls; i32 *coff; sca_cand *cand; i64 ccap;
} sca2_blk;
typedef struct {
    const u8 *d; i64 n; int mem_bits, stride, mode, effort, passes, ver;
    u8 *out; i64 cap, res;
    bs_seg *seg; i64 seg_cap, seg_n; i64 stats[4];
    /* producator */
    c2_t m1; int m1ok; i32 *head, *prev; int hb; i64 carry_len; u32 carry_dist;
    /* consumator */
    c2_t m2; int m2ok;
    double *best; u32 *fdist, *repa, *tdist, *bdist; i32 *flen, *tlen, *blen; u8 *frep, *trep, *brep;
    /* banda dintre ei */
    sca2_blk blk[2]; int full[2]; i64 nblk; int stop, perr;
    /* verificarea in paralel: un fir decomprima fluxul in urma codorului si il compara cu originalul */
    int verify, vthr, vdone; i64 vpub, vlast, vres;
#ifndef BS_SEQ
    bs_mon mon, vmon;
#endif
} sca2_ctx;
static void sca2_publish(sca2_ctx *x, i64 o, int done) {   /* octetii [0, o) din flux sunt definitivi */
#ifndef BS_SEQ
    if (!x->vthr) return;
    mon_lock(&x->vmon); x->vpub = o; if (done) x->vdone = 1; mon_wake(&x->vmon); mon_unlock(&x->vmon);
#else
    (void)x; (void)o; (void)done;
#endif
}

static int sca2_produce(sca2_ctx *x, i64 k, sca2_blk *b) {
    const u8 *d = x->d; i64 n = x->n;
    i64 base = k * SCA_BLOCK, B = n - base < SCA_BLOCK ? n - base : SCA_BLOCK;
    b->base = base; b->B = B;
    i64 nc = 0, covered = 0, cover_end = 0;
    for (i64 i = 0; i < B; i++) {
        i64 g = base + i; int lmax = (int)(B - i < SCA_MAXV + SCA_MIN ? B - i : SCA_MAXV + SCA_MIN);
        b->coff[i] = (i32)nc;
        if (nc + 40 > b->ccap) {
            sca_cand *t2 = realloc(b->cand, (size_t)b->ccap * 2 * sizeof(sca_cand));
            if (!t2) return BS_ERR_MEM;
            b->cand = t2; b->ccap *= 2;
        }
        sca_cand *cand = b->cand;
        if (g + 3 <= n) {
            u32 h = (((u32)d[g] | (u32)d[g + 1] << 8 | (u32)d[g + 2] << 16) * 2654435761u) >> (32 - x->hb);
            if (x->carry_len - 1 >= SCA_CARRY && lmax >= 3) {
                x->carry_len--;
                cand[nc].len = (u32)(x->carry_len < lmax ? x->carry_len : lmax); cand[nc].dist = x->carry_dist | SCA_CARRYBIT; nc++;
            } else if (lmax >= 3) {
                x->carry_len = 0;
                int bl = 2, tries = x->effort, kept = 0;
                for (i32 p = x->head[h]; p >= 0 && tries-- > 0; p = x->prev[p]) {
                    if (d[p + bl] != d[g + bl]) continue;
                    int l = lcp(d + p, d + g, lmax);
                    if (l > bl) {
                        if (kept == 32) nc--; else kept++;
                        cand[nc].len = (u32)l; cand[nc].dist = (u32)(g - p); nc++;
                        bl = l;
                        if (l >= lmax || l >= 4 * SCA_NICE) break;
                    }
                }
                if (bl >= SCA_NICE) { x->carry_len = bl; x->carry_dist = cand[nc - 1].dist; }
                if (bl >= 8 && i + bl > cover_end) { covered += i + bl - (i > cover_end ? i : cover_end); cover_end = i + bl; }
            } else x->carry_len = 0;
            x->prev[g] = x->head[h]; x->head[h] = (i32)g;
        } else x->carry_len = 0;
    }
    b->coff[B] = (i32)nc; b->nc = nc;
    b->stored = B >= 4096 && covered * 64 < B && sca2_h0(d + base, B) > 7.95;
    c2_t *m = &x->m1;
    if (b->stored) { c2_jump(m, base + B); return 0; }
    for (i64 i = 0; i < B; i++) {
        b->mcls[i] = (u8)sca_cls(m->mlen);
        double bits = 0; int c = d[base + i];
        for (int q = 7; q >= 0; q--) {
            int y = (c >> q) & 1, p = c2_predict(m);
            b->probs[i * 8 + (7 - q)] = (u16)p;
            bits += g_cost[y ? p : 4096 - p];
            c2_update(m, y);
        }
        b->lit[i] = (float)bits;
    }
    return 0;
}

typedef struct { sca_enc E; sca_tok T; u16 pblk; sca_price P; u32 rep_state; int pm_state; } sca2_cons;
static void sca2_consume(sca2_ctx *x, sca2_cons *s, sca2_blk *b) {
    const u8 *d = x->d; i64 base = b->base, B = b->B;
    sca_enc *E = &s->E;
    E->tr = 0;
    sca_ebit(E, &s->pblk, b->stored);
    if (b->stored) {
        for (i64 i = 0; i < B; i++) {
            if (x->vthr && E->o - x->vlast >= 32768) { x->vlast = E->o; sca2_publish(x, E->o, 0); }
            E->tr = x->seg && base + i < x->seg_cap; E->acc = 0;
            sca_edirect(E, d[base + i], 8);
            if (E->tr) seg_add(x->seg, x->seg_cap, &x->seg_n, base + i, 1, E->acc, K_LITERAL);
        }
        if (x->mode) c2_jump(&x->m2, base + B);
        s->pm_state = 0; x->stats[3] += B;
        return;
    }
    u8 *mcls = b->mcls; float *lit = b->lit; i32 *coff = b->coff; sca_cand *cand = b->cand;
    double *best = x->best; u32 *fdist = x->fdist, *repa = x->repa, *tdist = x->tdist, *bdist = x->bdist;
    i32 *flen = x->flen, *tlen = x->tlen, *blen = x->blen; u8 *frep = x->frep, *trep = x->trep, *brep = x->brep;
    sca_dp A = {best, fdist, repa, flen, frep};
    sca_cnt C;
    int maxpass = x->mode ? (x->passes < 2 ? x->passes : 2) : x->passes;
    for (i64 i = 0; i < B; i++) { blen[i] = 1; bdist[i] = 0; brep[i] = 0; }
    double best_total = sca_sim(&s->T, blen, bdist, brep, mcls, lit, B, s->pm_state);
    sca_price Pbest = s->P;
    i64 copies = 0;
    for (int start = 0; start < 3; start++) {
        sca_price Q;
        if (start == 0) Q = s->P;
        else if (start == 1) { if (copies * 256 < B && x->mode) break; sca_copy_prices(&Q); }
        else { if (base == 0 || x->mode || copies * 256 < B) break; sca_default_prices(&Q); }
        double last = 1e300;
        for (int pass = 0; pass < maxpass; pass++) {
            for (i64 j = 1; j <= B; j++) best[j] = 1e300;
            best[0] = 0; fdist[0] = s->pm_state ? 1 : 0; repa[0] = s->rep_state; flen[0] = 0; frep[0] = 0;
            for (i64 i = 0; i < B; i++) {
                double c0 = best[i];
                int ctx = (fdist[i] ? 3 : 0) + mcls[i];
                u32 r = repa[i]; i64 g = base + i;
                int lmax = (int)(B - i < SCA_MAXV + SCA_MIN ? B - i : SCA_MAXV + SCA_MIN);
                sca_relax(&A, i + 1, c0 + Q.ism[ctx][0] + lit[i], 1, 0, 0, r);
                if (coff[i] == coff[i + 1] && !r) continue;
                double bm = c0 + Q.ism[ctx][1];
                if (r && (i64)r <= g && lmax >= SCA_MIN) {
                    int l = lcp(d + g - r, d + g, lmax < SCA_REPCAP ? lmax : SCA_REPCAP);
                    for (int L = SCA_MIN; L <= l;) {
                        sca_relax(&A, i + L, bm + Q.isr[1] + sca_len_price(&Q, 1, L), L, r, 1, r);
                        if (L == l) break;
                        int st = L - SCA_MIN < 16 ? 1 : (L - SCA_MIN) / 2;
                        L = L + st > l ? l : L + st;
                    }
                }
                int lo = 3;
                for (i32 q = coff[i]; q < coff[i + 1]; q++) {
                    int l = (int)cand[q].len; u32 dist = cand[q].dist & ~SCA_CARRYBIT;
                    int carried = (cand[q].dist & SCA_CARRYBIT) != 0, isr = dist == r;
                    if (l > lmax) l = lmax;
                    double fix = bm + (isr ? Q.isr[1] : Q.isr[0]);
                    for (int L = carried ? l : lo; L <= l;) {
                        sca_relax(&A, i + L, fix + sca_len_price(&Q, isr, L) + (isr ? 0.0 : sca_dist_price(&Q, dist, L)), L, dist, isr, dist);
                        if (L == l) break;
                        int st = L - lo < 16 ? 1 : (L - lo) / 2;
                        L = L + st > l ? l : L + st;
                    }
                    if (l + 1 > lo) lo = l + 1;
                }
            }
            for (i64 j = B; j > 0;) { i32 L = flen[j]; tlen[j - L] = L; tdist[j - L] = fdist[j]; trep[j - L] = frep[j]; j -= L; }
            memset(&C, 0, sizeof(C));
            int pm = s->pm_state; i64 ncopy = 0;
            for (i64 i = 0; i < B;) {
                int ctx = pm * 3 + mcls[i], L = tlen[i];
                if (!tdist[i]) { C.ism[ctx][0]++; pm = 0; }
                else {
                    int nb; u32 ex;
                    C.ism[ctx][1]++; C.isr[trep[i]]++; ncopy++;
                    C.len[trep[i]][sca_len_sym((u32)(L - SCA_MIN), &nb, &ex)]++;
                    if (L - SCA_MIN >= 16 && L - SCA_MIN < 256) C.lenv[trep[i]][L - SCA_MIN]++;
                    if (!trep[i]) C.slot[L - SCA_MIN < 3 ? L - SCA_MIN : 3][sca_dist_sym(tdist[i] - 1, &nb, &ex)]++;
                    pm = 1;
                }
                i += L;
            }
            sca_prices_from(&Q, &C);
            double total = sca_sim(&s->T, tlen, tdist, trep, mcls, lit, B, s->pm_state);
            if (start == 0 && ncopy > copies) copies = ncopy;
            if (total < best_total) {
                best_total = total; Pbest = Q;
                memcpy(blen, tlen, (size_t)B * sizeof(i32)); memcpy(bdist, tdist, (size_t)B * sizeof(u32)); memcpy(brep, trep, (size_t)B);
            }
            if (total > last * 0.9995) break;                /* trecerea nu a mai castigat */
            last = total;
        }
    }
    s->P = Pbest;
    /* scrierea drumului ales */
    sca_tok *T = &s->T; c2_t *m2 = x->mode ? &x->m2 : NULL;
    for (i64 i = 0; i < B;) {
        if (x->vthr && E->o - x->vlast >= 32768) { x->vlast = E->o; sca2_publish(x, E->o, 0); }
        i64 g = base + i; int L = blen[i];
        int ctx = s->pm_state * 3 + mcls[i];
        E->tr = x->seg && g < x->seg_cap; E->acc = 0;
        if (!bdist[i]) {
            sca_ebit(E, &T->ism[ctx], 0);
            int c = d[g];
            if (!m2) for (int k = 0; k < 8; k++) sca_put(E, b->probs[i * 8 + k], (c >> (7 - k)) & 1);
            else for (int k = 7; k >= 0; k--) { int y = (c >> k) & 1; sca_put(E, c2_predict(m2), y); c2_update(m2, y); }
            if (E->tr) seg_add(x->seg, x->seg_cap, &x->seg_n, g, 1, E->acc, K_BYTE);
            x->stats[0]++;
            s->pm_state = 0;
        } else {
            int nb; u32 ex; int rp = brep[i];
            sca_ebit(E, &T->ism[ctx], 1);
            sca_ebit(E, &T->isr, rp);
            int sy = sca_len_sym((u32)(L - SCA_MIN), &nb, &ex);
            sca_etree(E, T->len[rp], sy);
            if (nb && nb <= 7) sca_entree(E, T->mant[rp][sy - 16], ex, nb); else sca_edirect(E, ex, nb);
            if (!rp) {
                sy = sca_dist_sym(bdist[i] - 1, &nb, &ex);
                sca_etree(E, T->slot[L - SCA_MIN < 3 ? L - SCA_MIN : 3], sy); sca_edirect(E, ex, nb);
            }
            if (m2) for (int k = 0; k < L; k++) c2_byte(m2, d[g + k]);
            if (E->tr) seg_add(x->seg, x->seg_cap, &x->seg_n, g, L, E->acc, K_COPY);
            x->stats[1]++; x->stats[2] += rp;
            s->rep_state = bdist[i]; s->pm_state = 1;
        }
        i += L;
    }
}

#ifndef BS_SEQ
static void sca2_producer_thread(void *p) {
    sca2_ctx *x = (sca2_ctx *)p;
    for (i64 k = 0; k < x->nblk; k++) {
        sca2_blk *b = &x->blk[k & 1];
        mon_lock(&x->mon);
        while (x->full[k & 1] && !x->stop) mon_wait(&x->mon);
        int stop = x->stop;
        mon_unlock(&x->mon);
        if (stop) return;
        int rc = sca2_produce(x, k, b);
        mon_lock(&x->mon);
        if (rc) { x->perr = rc; x->stop = 1; }
        x->full[k & 1] = 1;
        mon_wake(&x->mon);
        mon_unlock(&x->mon);
        if (rc) return;
    }
}
#endif

static void sca2_seg_free(sca2_ctx *x) {
    if (x->m1ok) c2_free(&x->m1);
    if (x->m2ok) c2_free(&x->m2);
    free(x->head); free(x->prev);
    free(x->best); free(x->fdist); free(x->repa); free(x->tdist); free(x->bdist);
    free(x->flen); free(x->tlen); free(x->blen); free(x->frep); free(x->trep); free(x->brep);
    for (int k = 0; k < 2; k++) { sca2_blk *b = &x->blk[k]; free(b->probs); free(b->lit); free(b->mcls); free(b->coff); free(b->cand); }
}
typedef struct { const u8 *c; i64 m; u8 *out; i64 n; int mem_bits, stride, mode, ver; i64 res; sca2_ctx *src; } sca2_dctx;
static void sca2_seg_decompress(void *p);
/* verificarea unui segment: decomprimarea fluxului (in paralel cu codorul, daca x->vthr) si compararea
 * octet cu octet cu originalul. x->vres = 0 doar daca totul e identic. */
static void sca2_verify_thread(void *p) {
    sca2_ctx *x = (sca2_ctx *)p;
    sca2_dctx dx; memset(&dx, 0, sizeof(dx));
    dx.c = x->out; dx.m = x->vthr ? 0 : x->vpub; dx.n = x->n;
    dx.mem_bits = x->mem_bits; dx.stride = x->stride; dx.mode = x->mode; dx.ver = x->ver; dx.src = x->vthr ? x : NULL;
    dx.out = malloc((size_t)(x->n ? x->n : 1));
    if (!dx.out) { x->vres = BS_ERR_MEM; return; }
    sca2_seg_decompress(&dx);
    x->vres = dx.res == BS_ERR_MEM ? BS_ERR_MEM : (dx.res == x->n && !memcmp(dx.out, x->d, (size_t)x->n)) ? 0 : BS_ERR_VERIFY;
    free(dx.out);
}
/* comprima un segment in x->out; x->res = lungimea sau o eroare */
static void sca2_seg_compress(void *p) {
    sca2_ctx *x = (sca2_ctx *)p;
    i64 n = x->n, BL = n < SCA_BLOCK ? n : SCA_BLOCK;
    x->res = BS_ERR_MEM;
    x->hb = 16; while (x->hb < 20 && (1LL << x->hb) < n) x->hb++;
    x->head = malloc(((size_t)1 << x->hb) * sizeof(i32)); x->prev = malloc((size_t)n * sizeof(i32));
    x->best = malloc(((size_t)BL + 1) * sizeof(double));
    x->fdist = malloc(((size_t)BL + 1) * sizeof(u32)); x->repa = malloc(((size_t)BL + 1) * sizeof(u32));
    x->tdist = malloc((size_t)BL * sizeof(u32)); x->bdist = malloc((size_t)BL * sizeof(u32));
    x->flen = malloc(((size_t)BL + 1) * sizeof(i32)); x->tlen = malloc((size_t)BL * sizeof(i32)); x->blen = malloc((size_t)BL * sizeof(i32));
    x->frep = malloc((size_t)BL + 1); x->trep = malloc((size_t)BL); x->brep = malloc((size_t)BL);
    int ok = x->head && x->prev && x->best && x->fdist && x->repa && x->tdist && x->bdist && x->flen && x->tlen && x->blen &&
             x->frep && x->trep && x->brep;
    for (int k = 0; k < 2 && ok; k++) {
        sca2_blk *b = &x->blk[k];
        b->probs = malloc((size_t)BL * 8 * sizeof(u16)); b->lit = malloc((size_t)BL * sizeof(float)); b->mcls = malloc((size_t)BL);
        b->coff = malloc(((size_t)BL + 1) * sizeof(i32)); b->ccap = BL + 1024; b->cand = malloc((size_t)b->ccap * sizeof(sca_cand));
        ok = b->probs && b->lit && b->mcls && b->coff && b->cand;
    }
    if (!ok) { sca2_seg_free(x); return; }
    if (c2_init(&x->m1, (u8 *)x->d, n, 0, x->mem_bits, x->stride, x->mode | (x->ver >= 1) << 1 | (x->ver >= 2) << 2)) { x->m1ok = 1; sca2_seg_free(x); return; }
    x->m1ok = 1;
    if (x->mode) { x->m2ok = 1; if (c2_init(&x->m2, (u8 *)x->d, n, 0, x->mem_bits, x->stride, 1 | (x->ver >= 1) << 1)) { sca2_seg_free(x); return; } }
    for (i64 k = 0; k < (1LL << x->hb); k++) x->head[k] = -1;
    x->nblk = (n + SCA_BLOCK - 1) / SCA_BLOCK;
    sca2_cons s;
    memset(&s, 0, sizeof(s));
    s.E.x2 = 0xFFFFFFFFu; s.E.out = x->out; s.E.cap = x->cap;
    sca_tok_init(&s.T); s.pblk = 32768; sca_default_prices(&s.P);
    int rc = 0;
#ifndef BS_SEQ
    bs_thr vth;                                            /* verificatorul porneste odata cu codorul */
    if (x->verify == 2 && g_threads != 1) {                /* 2 = cu fir separat (sunt nuclee libere) */
        mon_init(&x->vmon); x->vthr = 1;
        if (thr_start(&vth, sca2_verify_thread, x)) { mon_free(&x->vmon); x->vthr = 0; }
    }
    int threaded = g_threads != 1 && x->nblk > 1;
    bs_thr th;
    if (threaded) {
        mon_init(&x->mon);
        if (thr_start(&th, sca2_producer_thread, x)) { mon_free(&x->mon); threaded = 0; }
    }
    if (threaded) {
        for (i64 k = 0; k < x->nblk && !rc; k++) {
            mon_lock(&x->mon);
            while (!x->full[k & 1] && !x->perr) mon_wait(&x->mon);
            rc = x->perr;
            mon_unlock(&x->mon);
            if (rc) break;
            sca2_consume(x, &s, &x->blk[k & 1]);
            mon_lock(&x->mon);
            x->full[k & 1] = 0;
            if (s.E.fail) x->stop = 1;
            mon_wake(&x->mon);
            mon_unlock(&x->mon);
            if (s.E.fail) break;
        }
        mon_lock(&x->mon); x->stop = 1; mon_wake(&x->mon); mon_unlock(&x->mon);
        thr_join(&th);
        mon_free(&x->mon);
    } else
#endif
    for (i64 k = 0; k < x->nblk && !rc && !s.E.fail; k++) {
        rc = sca2_produce(x, k, &x->blk[0]);
        if (!rc) sca2_consume(x, &s, &x->blk[0]);
    }
    if (!rc) {
        for (int k = 0; k < 4; k++) { if (s.E.o < s.E.cap) s.E.out[s.E.o++] = (u8)(s.E.x1 >> 24); else s.E.fail = 1; s.E.x1 <<= 8; }
        x->res = s.E.fail ? BS_ERR_CAP : s.E.o;
    } else x->res = rc;
    sca2_seg_free(x);                                      /* modelele codorului se elibereaza inainte de asteptare */
#ifndef BS_SEQ
    if (x->vthr) {
        sca2_publish(x, s.E.o, 1);
        thr_join(&vth);
        mon_free(&x->vmon);
    } else
#endif
    if (x->verify && x->res >= 0) { x->vpub = x->res; sca2_verify_thread(x); }
    if (x->verify && x->res >= 0 && x->vres) x->res = x->vres;
}

/* verificarea in paralel: inainte de fiecare jeton, fluxul trebuie sa fie scris cu cel putin 64 de octeti mai
 * departe decat pozitia de citire (un jeton consuma sub 40), altfel se asteapta codorul. La final, D.m este
 * lungimea reala a fluxului, deci decodarea e exact cea obisnuita. */
static inline void sca2_need(sca2_dctx *x, sca_dec *D) {
#ifndef BS_SEQ
    if (!x->src || D->ip + 64 <= D->m) return;
    sca2_ctx *s = x->src;
    mon_lock(&s->vmon);
    while (!s->vdone && s->vpub < D->ip + 64) mon_wait(&s->vmon);
    D->m = s->vpub;
    if (s->vdone) x->src = NULL;
    mon_unlock(&s->vmon);
#else
    (void)x; (void)D;
#endif
}
static void sca2_seg_decompress(void *p) {
    sca2_dctx *x = (sca2_dctx *)p;
    u8 *out = x->out; i64 out_len = x->n;
    c2_t *m = malloc(sizeof(c2_t));
    x->res = BS_ERR_MEM;
    if (!m) return;
    if (c2_init(m, out, out_len, 1, x->mem_bits, x->stride, x->mode | (x->ver >= 1) << 1 | (x->ver >= 2) << 2)) { c2_free(m); free(m); return; }
    sca_dec D = {0, 0xFFFFFFFFu, 0, x->c, 0, x->m};
    sca2_need(x, &D);
    for (int k = 0; k < 4; k++) { D.x = (D.x << 8) | (D.ip < D.m ? x->c[D.ip] : 0); D.ip++; }
    sca_tok T; sca_tok_init(&T);
    u16 pblk = 32768;
    i64 o = 0, res = out_len; int pm = 0; u32 rep = 0;
    for (i64 base = 0; base < out_len && res >= 0; base += SCA_BLOCK) {
        i64 end = out_len - base < SCA_BLOCK ? out_len : base + SCA_BLOCK;
        sca2_need(x, &D);
        if (sca_dbit(&D, &pblk)) {
            for (; o < end; o++) { sca2_need(x, &D); out[o] = (u8)sca_ddirect(&D, 8); }
            c2_jump(m, end);
            pm = 0;
            continue;
        }
        while (o < end) {
            sca2_need(x, &D);
            int ctx = pm * 3 + sca_cls(m->mlen);
            if (!sca_dbit(&D, &T.ism[ctx])) {
                for (int k = 0; k < 8; k++) { int y = sca_get(&D, c2_predict(m)); c2_update(m, y); }
                o++; pm = 0;
                continue;
            }
            int isrep = sca_dbit(&D, &T.isr);
            int s = sca_dtree(&D, T.len[isrep]);
            u32 v = s < 16 ? (u32)s : (1u << (s - 12)) + (s - 12 <= 7 ? sca_dntree(&D, T.mant[isrep][s - 16], s - 12) : sca_ddirect(&D, s - 12));
            i64 L = (i64)v + SCA_MIN; u32 dist;
            if (isrep) dist = rep;
            else {
                s = sca_dtree(&D, T.slot[v < 3 ? v : 3]);
                u32 d0 = s < 2 ? (u32)s : (1u << (s - 1)) + sca_ddirect(&D, s - 1);
                dist = d0 + 1;
            }
            if (dist == 0 || (i64)dist > o || L > end - o) { res = BS_ERR_DATA; break; }
            for (i64 k = 0; k < L; k++) {
                u8 b = out[o - dist];
                if (x->mode) c2_byte(m, b);
                else for (int q = 7; q >= 0; q--) { c2_predict(m); c2_update(m, (b >> q) & 1); }
                o++;
            }
            rep = dist; pm = 1;
        }
    }
    c2_free(m); free(m);
    x->res = res;
}

static int sca2_put_varint(u8 *o, i64 cap, i64 *pos, u64 v) {
    do { if (*pos >= cap) return -1; o[(*pos)++] = (u8)((v & 0x7F) | (v > 0x7F ? 0x80 : 0)); v >>= 7; } while (v);
    return 0;
}
static int sca2_get_varint(const u8 *c, i64 m, i64 *pos, u64 *v) {
    *v = 0;
    for (int s = 0; s < 63; s += 7) {
        if (*pos >= m) return -1;
        u8 b = c[(*pos)++];
        *v |= (u64)(b & 0x7F) << s;
        if (!(b & 0x80)) return 0;
    }
    return -1;
}
#ifdef BS_SEQ
static int bs_ncpu_safe(void) { return 1; }
#else
static int bs_ncpu_safe(void) { return bs_ncpu(); }
#endif
static int sca2_workers(i64 jobs, i64 per_worker) {
    int t = g_threads ? g_threads : bs_ncpu_safe();
    i64 budget = (i64)3 << 29;                            /* ~1,5 GiB pentru toate firele */
    if (!g_threads && per_worker > 0 && t > budget / per_worker) t = (int)(budget / per_worker);
    if (t > 8) t = 8;
    if (t > jobs) t = (int)jobs;
    return t < 1 ? 1 : t;
}
static i64 sca2_worker_mem(i64 seg, int mem_bits, int stride, int mode) {   /* estimare: tabele + tampoane */
    int ver = mode >> 4; mode &= 15;
    int b = 16; while (b < mem_bits && (1LL << b) < seg * 16) b++;
    int nc = (mode ? 5 : 8) + (stride ? (mode ? 3 : 5) : 0) + (ver ? (mode ? 1 : 3) : 0);   /* SCA 3: tabelele de coloana si cuvinte */
    i64 blk = seg < SCA_BLOCK ? seg : SCA_BLOCK;
    return (i64)nc * (4LL << b) * (mode ? 2 : 1) + 4 * blk * 40 + (24 << 20) + (ver == 4 ? (i64)NN_ROWS * NN_D * 4 + (1 << 20) : 0);
}
typedef struct { void **jobs; void (*f)(void *); i64 njobs, next; int nthreads;
#ifndef BS_SEQ
    bs_mon mon;
#endif
} sca2_pool;
static void sca2_pool_run(void *p) {
    sca2_pool *q = (sca2_pool *)p;
    for (;;) {
        i64 k;
#ifndef BS_SEQ
        mon_lock(&q->mon); k = q->next++; mon_unlock(&q->mon);
#else
        k = q->next++;
#endif
        if (k >= q->njobs) return;
        q->f(q->jobs[k]);
    }
}
static void sca2_parallel(void **jobs, i64 n, void (*f)(void *), i64 per_worker) {
    sca2_pool q = {jobs, f, n, 0, sca2_workers(n, per_worker)};
#ifndef BS_SEQ
    if (q.nthreads > 1) {
        bs_thr th[4]; int started = 0;
        mon_init(&q.mon);
        for (int t = 1; t < q.nthreads; t++) if (!thr_start(&th[started], sca2_pool_run, &q)) started++;
        sca2_pool_run(&q);
        for (int t = 0; t < started; t++) thr_join(&th[t]);
        mon_free(&q.mon);
        return;
    }
    mon_init(&q.mon);
    sca2_pool_run(&q);
    mon_free(&q.mon);
#else
    sca2_pool_run(&q);
#endif
}

API i64 bs_sca2_compress(const u8 *d, i64 n, u8 *out, i64 cap, int mem_bits, int stride, int mode, int effort, int passes,
                         bs_seg *seg, i64 seg_cap, i64 *seg_n, i64 *stats) {
    int verify = (mode >> 8) & 1;                           /* bitul 8: verificare inclusa (fluxul nu se schimba) */
    int ver = (mode >> 4) & 15; mode &= 15;                 /* versiunea modelului: 0 = SCA 2, 3 = SCA 3 */
    if (mem_bits < 16 || mem_bits > 26 || stride < 0 || mode < 0 || mode > 1 || (ver != 0 && ver != 3 && ver != 4) || effort < 1 || effort > 4096 || passes < 1 || passes > 8)
        return BS_ERR_ARG;
    if (n > 0x7FFFFF00) return BS_ERR_ARG;
    if (seg_n) *seg_n = 0;
    if (stats) stats[0] = stats[1] = stats[2] = stats[3] = 0;
    if (n == 0) return 0;
    sca_tables(); c2_tables();
    int seglog = mode ? SCA2_SEGLOG_RAPID : SCA2_SEGLOG_MAXIM;
    i64 SEG = (i64)1 << seglog, nseg = (n + SEG - 1) / SEG;
    sca2_ctx *xs = calloc((size_t)nseg, sizeof(sca2_ctx));
    void **jobs = malloc((size_t)nseg * sizeof(void *));
    if (!xs || !jobs) { free(xs); free(jobs); return BS_ERR_MEM; }
    /* verificarea: cu un fir separat, in urma codorului, doar daca raman nuclee libere (producator + consumator +
     * verificator pe segment); altfel fiecare segment se verifica imediat dupa ce e comprimat, tot in paralel */
    int vpar = verify && (g_threads ? g_threads : bs_ncpu_safe()) >= 3 * (int)(nseg < 64 ? nseg : 64);
    if (verify && vpar) verify = 2;
    i64 res = 0;
    for (i64 k = 0; k < nseg; k++) {
        sca2_ctx *x = &xs[k];
        i64 off = k * SEG, len = n - off < SEG ? n - off : SEG;
        x->d = d + off; x->n = len; x->mem_bits = mem_bits; x->stride = stride; x->mode = mode; x->ver = ver == 4 ? 2 : ver == 3;
        x->effort = effort; x->passes = passes; x->verify = verify;
        x->cap = len + len / 2 + 4096; x->out = malloc((size_t)x->cap);
        if (k == 0 && seg) { x->seg = seg; x->seg_cap = seg_cap; }
        if (!x->out) res = BS_ERR_MEM;
        jobs[k] = x;
    }
    if (!res) sca2_parallel(jobs, nseg, sca2_seg_compress, sca2_worker_mem(SEG < n ? SEG : n, mem_bits, stride, mode | ver << 4) * (verify == 2 ? 2 : 1));
    i64 o = 0;
    if (!res) {
        if (cap < 2) res = BS_ERR_CAP; else { out[o++] = ver == 4 ? 4 : ver == 3 ? 3 : 2; out[o++] = (u8)seglog; }
        if (!res && sca2_put_varint(out, cap, &o, (u64)nseg)) res = BS_ERR_CAP;
        for (i64 k = 0; k < nseg && !res; k++) {
            if (xs[k].res < 0) { res = xs[k].res; break; }
            if (sca2_put_varint(out, cap, &o, (u64)xs[k].n) || sca2_put_varint(out, cap, &o, (u64)xs[k].res)) res = BS_ERR_CAP;
        }
        for (i64 k = 0; k < nseg && !res; k++) {
            if (o + xs[k].res > cap) { res = BS_ERR_CAP; break; }
            memcpy(out + o, xs[k].out, (size_t)xs[k].res); o += xs[k].res;
            if (stats) for (int q = 0; q < 4; q++) stats[q] += xs[k].stats[q];
        }
        if (!res && seg_n) *seg_n = xs[0].seg_n;
        if (!res && verify) {                              /* si antetul fluxului: se citeste inapoi ca la decodare */
            i64 pos = 0; u64 v = 0, ns = 0, a = 0, b = 0;
            if (o < 3 || out[pos++] != (ver == 4 ? 4 : ver == 3 ? 3 : 2) || out[pos++] != (u8)seglog || sca2_get_varint(out, o, &pos, &ns) || ns != (u64)nseg) res = BS_ERR_VERIFY;
            for (i64 k = 0; k < nseg && !res; k++) {
                if (sca2_get_varint(out, o, &pos, &a) || sca2_get_varint(out, o, &pos, &b) || a != (u64)xs[k].n || b != (u64)xs[k].res) res = BS_ERR_VERIFY;
                v += b;
            }
            if (!res && (u64)(o - pos) != v) res = BS_ERR_VERIFY;
        }
    }
    for (i64 k = 0; k < nseg; k++) free(xs[k].out);
    free(xs); free(jobs);
    return res ? res : o;
}

API i64 bs_sca2_decompress(const u8 *c, i64 m_len, u8 *out, i64 out_len, int mem_bits, int stride, int mode) {
    int ver = mode >> 4; mode &= 15;
    if (mem_bits < 16 || mem_bits > 26 || stride < 0 || mode < 0 || mode > 1 || (ver != 0 && ver != 3 && ver != 4)) return BS_ERR_ARG;
    if (out_len > 0x7FFFFF00) return BS_ERR_ARG;
    if (out_len == 0) return 0;
    sca_tables(); c2_tables();
    i64 pos = 0; u64 nseg;
    if (m_len < 3 || c[pos++] != (ver == 4 ? 4 : ver == 3 ? 3 : 2)) return BS_ERR_DATA;
    int seglog = c[pos++];
    if (seglog < 16 || seglog > 26 || sca2_get_varint(c, m_len, &pos, &nseg)) return BS_ERR_DATA;
    i64 SEG = (i64)1 << seglog;
    if (nseg != (u64)((out_len + SEG - 1) / SEG)) return BS_ERR_DATA;
    sca2_dctx *xs = calloc((size_t)nseg, sizeof(sca2_dctx));
    void **jobs = malloc((size_t)nseg * sizeof(void *));
    if (!xs || !jobs) { free(xs); free(jobs); return BS_ERR_MEM; }
    i64 res = 0, off = 0; u64 total = 0;
    for (u64 k = 0; k < nseg && !res; k++) {
        u64 raw, clen;
        if (sca2_get_varint(c, m_len, &pos, &raw) || sca2_get_varint(c, m_len, &pos, &clen)) { res = BS_ERR_DATA; break; }
        i64 want = out_len - off < SEG ? out_len - off : SEG;
        if (raw != (u64)want || clen > (u64)m_len) { res = BS_ERR_DATA; break; }
        xs[k].n = (i64)raw; xs[k].m = (i64)clen; xs[k].out = out + off;
        xs[k].mem_bits = mem_bits; xs[k].stride = stride; xs[k].mode = mode; xs[k].ver = ver == 4 ? 2 : ver == 3;
        off += (i64)raw; total += clen;
        jobs[k] = &xs[k];
    }
    if (!res && total > (u64)(m_len - pos)) res = BS_ERR_DATA;
    if (!res) {
        for (u64 k = 0; k < nseg; k++) { xs[k].c = c + pos; pos += xs[k].m; }
        sca2_parallel(jobs, (i64)nseg, sca2_seg_decompress, sca2_worker_mem(SEG < out_len ? SEG : out_len, mem_bits, stride, mode | ver << 4));
        for (u64 k = 0; k < nseg; k++) if (xs[k].res < 0) { res = xs[k].res; break; }
    }
    free(xs); free(jobs);
    return res ? res : out_len;
}
