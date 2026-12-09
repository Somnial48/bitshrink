/* Laboratorul de comparare (ca bitshrink/lab.py): fiecare algoritm comprima, decomprima si este verificat
 * pe acelasi esantion; pe langa cifre, intoarce curba marimii comprimate si deciziile pe primii octeti. */
#include "app.h"
#include "bs_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define POINTS 120
#define VIEW 1500
static const char *const KINDS[] = {"literal", "copiere", "repetitie", "fraza", "octet"};

static bj *b64(const uint8_t *d, size_t n) {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    bs_buf b = {0};
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)d[i] << 16 | (i + 1 < n ? (uint32_t)d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
        char q[4] = {T[v >> 18 & 63], T[v >> 12 & 63], i + 1 < n ? T[v >> 6 & 63] : '=', i + 2 < n ? T[v & 63] : '='};
        bs_buf_put(&b, q, 4);
    }
    bj *r = bj_sn(b.p ? (char *)b.p : "", b.n);
    bs_buf_free(&b);
    return r;
}
static double rnd_(double v, int d) { double m = pow(10, d); return round(v * m) / m; }
static bj *curve(const bs_seg_pub *s, int64_t ns, int64_t n, int64_t payload) {
    if (!ns || !n) return bj_null();
    double *ends = malloc((size_t)(ns + 1) * sizeof(double)), *cum = malloc((size_t)(ns + 1) * sizeof(double));
    if (!ends || !cum) { free(ends); free(cum); return bj_null(); }
    ends[0] = 0; cum[0] = 0;
    for (int64_t i = 0; i < ns; i++) { ends[i + 1] = (double)s[i].start + s[i].length; cum[i + 1] = cum[i] + s[i].bits; }
    double ys[POINTS];
    int64_t j = 0;
    for (int k = 0; k < POINTS; k++) {                     /* np.interp pe punctele (sfarsit, biti cumulati) */
        double x = (double)n / POINTS * (k + 1);
        while (j < ns && ends[j + 1] < x) j++;
        if (j >= ns) ys[k] = cum[ns];
        else { double x0 = ends[j], x1 = ends[j + 1]; ys[k] = x1 > x0 ? cum[j] + (cum[j + 1] - cum[j]) * (x - x0) / (x1 - x0) : cum[j + 1]; }
    }
    double scale = ys[POINTS - 1] > 0 ? (double)payload / ys[POINTS - 1] : 0;
    bj *a = bj_arr();
    for (int k = 0; k < POINTS; k++) bj_push(a, bj_i((int64_t)llround(ys[k] * scale)));
    free(ends); free(cum);
    return a;
}
static double h0(const uint8_t *d, int64_t n) {
    if (!n) return 0;
    int64_t f[256] = {0};
    for (int64_t i = 0; i < n; i++) f[d[i]]++;
    double h = 0;
    for (int c = 0; c < 256; c++) if (f[c]) { double p = (double)f[c] / (double)n; h -= p * log2(p); }
    return h + 0.0;
}
static bj *row_for(const uint8_t *d, int64_t n, const char *name, const bj *meta, bs_config *cfg, int rapid) {
    const bs_algo *a = bs_find_algo(cfg->algo);
    bj *row = bj_obj();
    char *label = bs_config_label(cfg);
    bj_set(row, "key", bj_s(cfg->algo));
    bj_set(row, "label", bj_s(rapid ? "SCA rapid" : label));
    bj_set(row, "family", bj_s(a ? a->family : ""));
    bj_set(row, "config", bs_config_json(cfg));
    free(label);
    const char *kind = meta && bj_get(meta, "shape") ? "image" : "file";
    bs_run_result r;
    if (bs_archive_compress(d, n, kind, meta, name, cfg, NULL, n, &r)) {
        bj_set(row, "error", bj_s(r.err)); bj_set(row, "verified", bj_bool(0)); bs_run_free(&r); return row;
    }
    bs_restored back; char err[256];
    int ok = bs_archive_decompress(r.archive.p, (int64_t)r.archive.n, NULL, BS_MAX_OUTPUT, &back, err) == 0;
    int verified = ok && back.n == n && (!n || !memcmp(back.data, d, (size_t)n));
    double td = ok ? back.seconds : 0;
    if (ok) bs_restored_free(&back);
    bj_set(row, "error", ok ? bj_null() : bj_s(err));
    bj_set(row, "verified", bj_bool(verified));
    if (ok) {
        double tc = r.t_compress + r.t_transform;
        bj_set(row, "bytes", bj_i(r.payload_len));
        bj_set(row, "percent", bj_d(rnd_(100.0 * (double)r.payload_len / (double)n, 3)));
        bj_set(row, "bits_per_byte", bj_d(rnd_(8.0 * (double)r.payload_len / (double)n, 4)));
        bj_set(row, "comp_s", bj_d(rnd_(tc, 4)));
        bj_set(row, "dec_s", bj_d(rnd_(td, 4)));
        bj_set(row, "comp_mbs", bj_d(rnd_((double)n / (tc > 1e-6 ? tc : 1e-6) / 1e6, 3)));
        bj_set(row, "dec_mbs", bj_d(rnd_((double)n / (td > 1e-6 ? td : 1e-6) / 1e6, 3)));
        bj_set(row, "stats", bj_obj());
        bj_set(row, "curve", curve(r.seg, r.seg_n, n, r.payload_len));
        bj *segs = bj_set(row, "segs", bj_arr());
        for (int64_t i = 0; i < r.seg_n; i++) {
            if (r.seg[i].start >= VIEW) continue;
            bj *s = bj_push(segs, bj_arr());
            bj_push(s, bj_i(r.seg[i].start)); bj_push(s, bj_i(r.seg[i].length));
            bj_push(s, bj_i(r.seg[i].kind >= 0 && r.seg[i].kind < 5 ? r.seg[i].kind : 0));
            bj_push(s, bj_d(rnd_(r.seg[i].bits, 2)));
        }
    }
    bs_run_free(&r);
    return row;
}
bj *app_lab(const uint8_t *data, int64_t n, int64_t total, const char *name, const bj *meta, const char *const *algos, int nalgos) {
    bj *rows = bj_arr();
    for (int i = 0; i < BS_NALGOS; i++) {
        const char *k = BS_ALGOS[i].key;
        int on = !nalgos;
        for (int j = 0; j < nalgos; j++) if (!strcmp(algos[j], k)) on = 1;
        if (!on) continue;
        bs_config cfg; bs_config_simple(&cfg, k);
        bj_push(rows, row_for(data, n, name, meta, &cfg, 0));
        bs_config_free(&cfg);
        if (!strcmp(k, "sca")) {
            bs_config_simple(&cfg, "sca");
            cfg.params = bj_obj(); bj_set(cfg.params, "mod", bj_s("rapid"));
            bj_push(rows, row_for(data, n, name, meta, &cfg, 1));
            bs_config_free(&cfg);
        }
    }
    bj *o = bj_obj();
    bj_set(o, "name", bj_s(name));
    bj_set(o, "total_bytes", bj_i(total));
    bj_set(o, "sample_bytes", bj_i(n));
    bj_set(o, "partial", bj_bool(n < total));
    bj_set(o, "entropy0", bj_d(rnd_(h0(data, n), 4)));
    bj_set(o, "points", bj_i(POINTS));
    bj *ks = bj_set(o, "kinds", bj_arr());
    for (int i = 0; i < 5; i++) bj_push(ks, bj_s(KINDS[i]));
    bj_set(o, "preview", b64(data, (size_t)(n < VIEW ? n : VIEW)));
    bj_set(o, "rows", rows);
    return o;
}
