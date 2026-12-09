/* Urma „bit cu bit” a codorului aritmetic, pentru animatie (ca bitshrink/bittrace.py).
 * Acelasi range coder binar ca algoritmul `arith` (ca in LZMA), cu model de context de ordin 0/1/2.
 * Octetii produsi sunt identici cu cei ai lui `arith` (verificat in teste), deci animatia arata codorul real. */
#include "bs_internal.h"
#include "bs_lib.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static bj *b64(const u8 *d, size_t n) {
    size_t m = (n + 2) / 3 * 4;
    char *s = malloc(m + 1);
    if (!s) return bj_s("");
    size_t o = 0;
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)d[i] << 16 | (i + 1 < n ? (uint32_t)d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
        s[o++] = B64[v >> 18 & 63]; s[o++] = B64[v >> 12 & 63];
        s[o++] = i + 1 < n ? B64[v >> 6 & 63] : '=';
        s[o++] = i + 2 < n ? B64[v & 63] : '=';
    }
    s[o] = 0;
    bj *r = bj_sn(s, o);
    free(s);
    return r;
}
typedef struct { bs_buf out; uint64_t low; uint32_t cache; uint64_t cache_size; } rc_t;
static void shift_low(rc_t *r) {
    if (r->low < 0xFF000000u || r->low > 0xFFFFFFFFu) {
        uint32_t carry = (uint32_t)(r->low >> 32), temp = r->cache;
        for (;;) {
            bs_buf_putc(&r->out, (int)((temp + carry) & 0xFF));
            temp = 0xFF;
            if (--r->cache_size == 0) break;
        }
        r->cache = (uint32_t)((r->low >> 24) & 0xFF);
    }
    r->cache_size++;
    r->low = (r->low & 0x00FFFFFFu) << 8;
}
static bj *decisions(const u8 *d, i64 n) {
    static const char *const order[] = {"sca", "cm-mix", "lz77-opt"};
    static const char *const kinds[] = {"literal", "copiere", "repetitie", "fraza", "octet"};
    for (int k = 0; k < 3; k++) {
        bs_config cfg; bs_config_simple(&cfg, order[k]);
        bs_run_result r;
        int rc = bs_archive_compress(d, n, "file", NULL, "urma", &cfg, NULL, n, &r);
        bs_config_free(&cfg);
        if (rc || !r.seg || !r.seg_n) { bs_run_free(&r); continue; }
        const bs_algo *a = bs_find_algo(order[k]);
        bj *o = bj_obj();
        bj_set(o, "key", bj_s(order[k]));
        bj_set(o, "label", bj_s(a->name));
        bj *ks = bj_set(o, "kinds", bj_arr());
        for (int j = 0; j < 5; j++) bj_push(ks, bj_s(kinds[j]));
        bj_set(o, "payload_bytes", bj_i(r.payload_len));
        bj *segs = bj_set(o, "segs", bj_arr());
        for (i64 i = 0; i < r.seg_n; i++) {
            bj *s = bj_push(segs, bj_arr());
            bj_push(s, bj_i(r.seg[i].start)); bj_push(s, bj_i(r.seg[i].length));
            bj_push(s, bj_i(r.seg[i].kind >= 0 && r.seg[i].kind < 5 ? r.seg[i].kind : 0));
            bj_push(s, bj_d(round((double)r.seg[i].bits * 1000) / 1000));
        }
        bs_run_free(&r);
        return o;
    }
    return bj_null();
}
bj *bs_bittrace(const u8 *data, i64 n, const char *name, int order, i64 limit, char *err) {
    const int shift = 5, ctx_bits = 12, prec = 15;
    if (order < 0 || order > 2) { snprintf(err, BS_ERRLEN, "Ordinul modelului trebuie sa fie 0, 1 sau 2"); return NULL; }
    if (limit < 1) limit = 1;
    if (limit > BS_TRACE_MAX) limit = BS_TRACE_MAX;
    if (n > limit) n = limit;
    if (n <= 0) { snprintf(err, BS_ERRLEN, "Fisierul este gol"); return NULL; }
    int nctx = order == 0 ? 1 : order == 1 ? 256 : 1 << ctx_bits;
    uint32_t one = 1u << prec, mask = (1u << ctx_bits) - 1;
    uint16_t *probs = malloc((size_t)nctx * 256 * sizeof(uint16_t));
    if (!probs) { snprintf(err, BS_ERRLEN, "Memorie insuficienta"); return NULL; }
    for (int i = 0; i < nctx * 256; i++) probs[i] = (uint16_t)(one >> 1);
    rc_t r; memset(&r, 0, sizeof(r)); r.cache_size = 1;
    uint32_t rng = 0xFFFFFFFFu;
    int p1 = 0, p2 = 0;
    bj *p0s = bj_arr(), *bits = bj_arr(), *lows = bj_arr(), *rngs = bj_arr(), *outs = bj_arr(), *shifts = bj_arr();
    bj *ctxs = bj_arr(), *costs = bj_arr();
    double total = 0;
    for (i64 i = 0; i < n; i++) {
        uint32_t ctx = order == 0 ? 0 : order == 1 ? (uint32_t)p1 : (uint32_t)((((uint64_t)((p2 << 8) | p1)) * 2654435761ULL >> 13) & mask);
        uint32_t base = ctx << 8, node = 1;
        double cost = 0;
        u8 byte = data[i];
        for (int k = 7; k >= 0; k--) {
            int bit = (byte >> k) & 1;
            uint32_t idx = base | node, p = probs[idx];
            uint32_t bound = (rng >> prec) * p;
            bj_push(p0s, bj_i(p)); bj_push(bits, bj_i(bit));
            if (!bit) { cost -= log2((double)p / one); rng = bound; probs[idx] = (uint16_t)(p + ((one - p) >> shift)); }
            else { cost -= log2((double)(one - p) / one); r.low += bound; rng -= bound; probs[idx] = (uint16_t)(p - (p >> shift)); }
            node = (node << 1) | (uint32_t)bit;
            int sh = 0;
            while (rng < (1u << 24)) { rng <<= 8; shift_low(&r); sh++; }
            bj_push(lows, bj_i((int64_t)r.low)); bj_push(rngs, bj_i(rng));
            bj_push(outs, bj_i((int64_t)r.out.n)); bj_push(shifts, bj_i(sh));
        }
        bj_push(ctxs, bj_i(order ? (int64_t)ctx : -1));
        bj_push(costs, bj_d(round(cost * 10000) / 10000));
        total += round(cost * 10000) / 10000;
        p2 = p1; p1 = byte;
    }
    size_t body = r.out.n;
    for (int k = 0; k < 5; k++) shift_low(&r);
    free(probs);
    bj *o = bj_obj();
    bj_set(o, "order", bj_i(order)); bj_set(o, "prec_bits", bj_i(prec)); bj_set(o, "shift", bj_i(shift)); bj_set(o, "n", bj_i(n));
    bj_set(o, "input", b64(data, (size_t)n));
    bj_set(o, "output", b64(r.out.p ? r.out.p : (const u8 *)"", r.out.n));
    bj_set(o, "body_bytes", bj_i((int64_t)body));
    bj *bb = bj_set(o, "bits", bj_obj());
    bj_set(bb, "p0", p0s); bj_set(bb, "bit", bits); bj_set(bb, "low", lows); bj_set(bb, "range", rngs); bj_set(bb, "out", outs); bj_set(bb, "shift", shifts);
    bj *by = bj_set(o, "bytes", bj_obj());
    bj_set(by, "ctx", ctxs); bj_set(by, "cost", costs);
    bj_set(o, "total_bits", bj_d(round(total * 1000) / 1000));
    bj_set(o, "name", bj_s(name ? name : "date"));
    bj_set(o, "decisions", decisions(data, n));
    bs_buf_free(&r.out);
    return o;
}
