/* Formatul .bshk v3 (citeste si v2), identic cu bitshrink/engine.py:
 *     "BSHK", versiune (3), indicatori (bit 0: parola), lungimea antetului JSON (big-endian, 4 octeti),
 *     antetul JSON, fluxul comprimat, eticheta de 32 de octeti peste tot ce e inainte
 *     (SHA-256 sau, cu parola, HMAC-SHA-256 cu cheia scrypt).
 * Antetul este date nesigure: formele si limitele se verifica inainte de folosire. */
#include "bs_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if defined(_WIN32)
#include <windows.h>
#endif

#define V3_PREFIX 10
#define TAG_LEN 32
#define FLAG_KEYED 1

double bs_now(void) {
#if defined(_WIN32)
    LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)f.QuadPart;
#else
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
#endif
}

/* ------------------------------------------------------------ nume sigure */
void bs_safe_name(const char *in, char *out, size_t cap) {
    char tmp[1024];
    size_t n = 0;
    for (const char *p = in ? in : ""; *p && n < sizeof(tmp) - 1; p++) tmp[n++] = *p == '\\' ? '/' : *p;
    tmp[n] = 0;
    while (n && tmp[n - 1] == '/') tmp[--n] = 0;
    const char *base = strrchr(tmp, '/');
    base = base ? base + 1 : tmp;
    char b2[1024]; size_t m = 0;
    for (const unsigned char *p = (const unsigned char *)base; *p; p++)
        b2[m++] = (*p < 0x20 || *p == 0x7f || strchr("<>:\"|?*", *p)) ? '_' : (char)*p;
    b2[m] = 0;
    size_t s = 0, e = m;
    while (s < e && (b2[s] == ' ' || b2[s] == '.')) s++;
    while (e > s && (b2[e - 1] == ' ' || b2[e - 1] == '.')) e--;
    size_t k = 0, chars = 0;                                /* cel mult 200 de caractere (nu octeti), UTF-8 intreg */
    while (s + k < e && chars < 200) {
        unsigned char c = (unsigned char)b2[s + k];
        size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
        if (s + k + len > e) break;
        k += len; chars++;
    }
    if (!k || cap < 2) { snprintf(out, cap, "fisier"); return; }
    if (k >= cap) k = cap - 1;
    memcpy(out, b2 + s, k);
    out[k] = 0;
}

/* ------------------------------------------------------------ configuratie */
void bs_config_simple(bs_config *c, const char *algo) {
    memset(c, 0, sizeof(*c));
    snprintf(c->algo, sizeof(c->algo), "%s", algo);
}
void bs_config_free(bs_config *c) {
    bj_free(c->params);
    for (int i = 0; i < c->nchain; i++) bj_free(c->chain[i].params);
    memset(c, 0, sizeof(*c));
}
int bs_config_from_json(const bj *d, bs_config *c, char *err) {
    memset(c, 0, sizeof(*c));
    const char *algo = bj_str(bj_get(d, "algo"));
    if (!algo || strlen(algo) >= sizeof(c->algo)) { snprintf(err, BS_ERRLEN, "Configuratie invalida: lipseste algoritmul"); return -1; }
    strcpy(c->algo, algo);
    const bj *p = bj_get(d, "params");
    if (p && p->t == BJ_OBJ) c->params = bj_clone(p);
    else if (p && p->t != BJ_NULL) { snprintf(err, BS_ERRLEN, "Configuratie invalida: parametri"); return -1; }
    const bj *ch = bj_get(d, "chain");
    if (ch && ch->t == BJ_ARR) {
        if (ch->n > 8) { snprintf(err, BS_ERRLEN, "Configuratie invalida: Lant prea lung"); bs_config_free(c); return -1; }
        for (size_t i = 0; i < ch->n; i++) {
            const bj *step = ch->items[i];
            const char *k = step && step->t == BJ_ARR && step->n >= 1 ? bj_str(step->items[0]) : NULL;
            if (!k || strlen(k) >= sizeof(c->chain[0].key)) { snprintf(err, BS_ERRLEN, "Configuratie invalida: lant"); bs_config_free(c); return -1; }
            strcpy(c->chain[c->nchain].key, k);
            if (step->n >= 2 && step->items[1]->t == BJ_OBJ) c->chain[c->nchain].params = bj_clone(step->items[1]);
            c->nchain++;
        }
    }
    return 0;
}
bj *bs_config_json(const bs_config *c) {
    bj *o = bj_obj();
    bj_set(o, "algo", bj_s(c->algo));
    bj_set(o, "params", c->params ? bj_clone(c->params) : bj_obj());
    bj *ch = bj_set(o, "chain", bj_arr());
    for (int i = 0; i < c->nchain; i++) {
        bj *st = bj_push(ch, bj_arr());
        bj_push(st, bj_s(c->chain[i].key));
        bj_push(st, c->chain[i].params ? bj_clone(c->chain[i].params) : bj_obj());
    }
    return o;
}
static void put_val(bs_buf *b, const bj *v) {
    if (v->t == BJ_STR) bs_buf_put(b, v->s, v->slen);
    else if (v->t == BJ_NUM && v->isint) bs_buf_printf(b, "%lld", (long long)v->i);
    else if (v->t == BJ_NUM) bs_buf_printf(b, "%g", v->num);
    else if (v->t == BJ_BOOL) bs_buf_printf(b, "%s", v->b ? "True" : "False");
}
char *bs_config_label(const bs_config *c) {
    bs_buf b = {0};
    const bs_algo *a = bs_find_algo(c->algo);
    bs_buf name = {0};
    bs_buf_printf(&name, "%s", a ? a->name : c->algo);
    if (c->params && a) {
        int first = 1;
        for (size_t i = 0; i < c->params->n; i++) {
            const bs_param *ps = NULL;
            for (int k = 0; k < a->np; k++) if (!strcmp(a->params[k].name, c->params->keys[i])) ps = &a->params[k];
            if (!ps) continue;
            const bj *v = c->params->items[i];
            int same = ps->sdef ? (v->t == BJ_STR && !strcmp(v->s, ps->sdef)) : (v->t == BJ_NUM && v->isint && v->i == ps->def);
            if (same) continue;
            bs_buf_put(&name, first ? "(" : ", ", first ? 1 : 2);
            bs_buf_printf(&name, "%s=", c->params->keys[i]);
            put_val(&name, v);
            first = 0;
        }
        if (!first) bs_buf_putc(&name, ')');
    }
    if (!c->nchain) return (char *)name.p;
    for (int i = 0; i < c->nchain; i++) {
        const bs_transform *t = bs_find_transform(c->chain[i].key);
        bs_buf_printf(&b, "%s", t ? (t->shortname ? t->shortname : t->name) : c->chain[i].key);
        const bj *p = c->chain[i].params;
        if (p && p->n) {
            for (size_t k = 0; k < p->n; k++) { bs_buf_put(&b, k ? ", " : "(", k ? 2 : 1); bs_buf_printf(&b, "%s=", p->keys[k]); put_val(&b, p->items[k]); }
            bs_buf_putc(&b, ')');
        }
        bs_buf_put(&b, " → ", strlen(" → "));
    }
    bs_buf_put(&b, name.p, name.n);
    bs_buf_free(&name);
    return (char *)b.p;
}

/* ------------------------------------------------------------ chei si etichete */
static int kdf(const char *password, const u8 *salt, size_t slen, u8 key[32]) {
    return bs_scrypt((const u8 *)password, strlen(password), salt, slen, key);
}
static void tag(const u8 *body, size_t n, const u8 *key, u8 out[32]) {
    if (key) bs_hmac_buf(key, 32, body, n, out); else bs_sha256_buf(body, n, out);
}
static int shape_of(const bj *meta, i64 *shape, int *nd) {
    const bj *s = bj_get(meta, "shape");
    *nd = 0;
    if (!s) return 0;
    if (s->t != BJ_ARR || s->n < 3 || s->n > 4) return -1;
    for (size_t i = 0; i < s->n; i++) if (bj_int(s->items[i], &shape[i]) || shape[i] <= 0 || shape[i] > (1LL << 31)) return -1;
    *nd = (int)s->n;
    return 1;
}
static int chain_has(const bs_config *c, const char *key) {
    for (int i = 0; i < c->nchain; i++) if (!strcmp(c->chain[i].key, key)) return 1;
    return 0;
}
/* Config.resolved: parametrii ajustati pentru date (tuned_for) sub cei ceruti explicit */
static int resolve_cfg(const bs_config *c, const bj *meta, const bs_algo **a, bs_vals *ap, char *err) {
    *a = bs_find_algo(c->algo);
    if (!*a) { snprintf(err, BS_ERRLEN, "Algoritm necunoscut / plugin lipsa: %s", c->algo); return -1; }
    bj *given = bj_obj();
    i64 shape[4]; int nd;
    if ((!strcmp(c->algo, "sca") || !strcmp(c->algo, "cm-mix")) && shape_of(meta, shape, &nd) > 0 && !chain_has(c, "video-mc"))
        bj_set(given, "stride", bj_i(shape[nd - 1]));
    if (!strcmp(c->algo, "arith") && c->nchain && !strcmp(c->chain[c->nchain - 1].key, "mtf")) bj_set(given, "order", bj_i(0));
    for (size_t i = 0; c->params && i < c->params->n; i++) bj_set(given, c->params->keys[i], bj_clone(c->params->items[i]));
    int r = bs_resolve((*a)->params, (*a)->np, given, ap, err);
    bj_free(given);
    return r;
}

/* ------------------------------------------------------------ comprimare */
int bs_archive_compress(const u8 *data, i64 n, const char *kind, const bj *meta, const char *name,
                        const bs_config *cfg, const char *password, i64 trace_limit, bs_run_result *r) {
    return bs_archive_compress_ex(data, n, kind, meta, name, cfg, password, trace_limit, 0, r);
}
int bs_archive_compress_ex(const u8 *data, i64 n, const char *kind, const bj *meta, const char *name,
                           const bs_config *cfg, const char *password, i64 trace_limit, int inner, bs_run_result *r) {
    memset(r, 0, sizeof(*r));
    r->raw_len = n;
    char *err = r->err;
    const bs_algo *a; bs_vals ap;
    if (!kind) kind = "file";
    if (resolve_cfg(cfg, meta, &a, &ap, err)) return -1;
    i64 shape[4]; int nd = 0;
    if (shape_of(meta, shape, &nd) < 0) { snprintf(err, BS_ERRLEN, "Dimensiuni invalide"); return -1; }
    bj *header = bj_obj();
    bj_set(header, "format", bj_s("bitshrink"));
    bj_set(header, "v", bj_i(3));
    if (strcmp(kind, "file")) bj_set(header, "kind", bj_s(kind));          /* implicitele nu se scriu (bs_header_defaults) */
    char safe[256]; bs_safe_name(name, safe, sizeof(safe));
    bj_set(header, "name", bj_s(safe));
    if (meta && meta->t == BJ_OBJ && meta->n) bj_set(header, "meta", bj_clone(meta));
    bj_set(header, "raw_len", bj_i(n));
    u8 h[32]; char hex[65];
    bs_sha256_buf(data, (size_t)n, h); bs_hex(h, 32, hex);
    bj_set(header, "sha256", bj_s(hex));
    if (strcmp(kind, "file")) bj_set(header, "fidelity", bj_s("pixeli"));
    /* lantul de transformari */
    double t0 = bs_now();
    bs_buf cur = {0}, nxt = {0};
    const u8 *dp = data; i64 dn = n;
    bj *chain = bj_arr();
    int rc = 0;
    for (int i = 0; i < cfg->nchain && !rc; i++) {
        const bs_transform *t = bs_find_transform(cfg->chain[i].key);
        bs_vals tp;
        if (!t) { snprintf(err, BS_ERRLEN, "Transformare necunoscuta / plugin lipsa: %s", cfg->chain[i].key); rc = -1; break; }
        if (!(t->kinds & bs_kind_bit(kind))) { snprintf(err, BS_ERRLEN, "Transformarea '%s' nu se aplica pe tipul '%s'", t->name, kind); rc = -1; break; }
        if (bs_resolve(t->params, t->np, cfg->chain[i].params, &tp, err)) { rc = -1; break; }
        bj *info = bj_obj();
        if (t->forward(dp, dn, nd ? shape : NULL, nd, &tp, &nxt, info, err)) { bj_free(info); rc = -1; break; }
        bj *step = bj_push(chain, bj_obj());
        bj_set(step, "key", bj_s(t->key));
        bj_set(step, "params", bs_vals_json(t->params, t->np, &tp));
        bj_set(step, "info", info);
        bs_buf sw = cur; cur = nxt; nxt = sw;
        dp = cur.p; dn = (i64)cur.n;
    }
    r->t_transform = bs_now() - t0;
    if (rc) { bj_free(header); bj_free(chain); bs_buf_free(&cur); bs_buf_free(&nxt); return -1; }
    if (dn != n) bj_set(header, "payload_raw_len", bj_i(dn));
    bj *algo = bj_set(header, "algo", bj_obj());
    bj_set(algo, "key", bj_s(a->key));
    bj *apj = bs_vals_json(a->params, a->np, &ap);
    if (apj->n) bj_set(algo, "params", apj); else bj_free(apj);
    if (chain->n) bj_set(header, "chain", chain); else bj_free(chain);
    /* algoritmul */
    bs_buf payload = {0};
    bs_cres cr; memset(&cr, 0, sizeof(cr));
    cr.want_verify = inner;
    if (trace_limit > 0) {
        cr.seg_cap = trace_limit < dn ? trace_limit : dn;
        cr.seg = calloc((size_t)(cr.seg_cap ? cr.seg_cap : 1), sizeof(bs_seg));
    }
    t0 = bs_now();
    int ar = a->compress(a, dp, dn, &ap, &payload, &cr);
    r->t_compress = bs_now() - t0;
    if (!ar && cr.verified) {                             /* fluxul e deja verificat: se pastreaza intrarea lui */
        r->inner_ok = 1;
        if (cfg->nchain) { r->inner = cur; memset(&cur, 0, sizeof(cur)); }
    }
    bs_buf_free(&cur); bs_buf_free(&nxt);
    if (ar) {
        snprintf(err, BS_ERRLEN, "%s: %s", a->key, ar == -3 ? "memorie insuficienta" : ar == -4 ? "parametri invalizi" :
                 ar == BS_ERR_VERIFY ? "VERIFICARE ESUATA in timpul comprimarii; nu am livrat nimic" : "eroare la comprimare");
        free(cr.seg); bj_free(header); bs_buf_free(&payload); return -1;
    }
    r->nstats = (int)cr.n_stats; memcpy(r->stats, cr.stats, sizeof(r->stats));
    r->seg = (bs_seg_pub *)cr.seg; r->seg_n = cr.seg_n;
    /* parola */
    u8 key[32], *kp = NULL;
    if (password && *password) {
        u8 salt[16]; char shex[33];
        if (bs_random(salt, 16) || kdf(password, salt, 16, key)) { snprintf(err, BS_ERRLEN, "Nu am putut deriva cheia"); bj_free(header); bs_buf_free(&payload); return -1; }
        bs_hex(salt, 16, shex);
        bj *auth = bj_set(header, "auth", bj_obj());
        bj_set(auth, "kdf", bj_s("scrypt"));
        bj_set(auth, "salt", bj_s(shex));
        kp = key;
    }
    char *hj = bj_dumps(header);
    bj_free(header);
    if (!hj) { snprintf(err, BS_ERRLEN, "memorie insuficienta"); bs_buf_free(&payload); return -1; }
    size_t hl = strlen(hj);
    u8 pre[V3_PREFIX] = {'B', 'S', 'H', 'K', 3, (u8)(kp ? FLAG_KEYED : 0), (u8)(hl >> 24), (u8)(hl >> 16), (u8)(hl >> 8), (u8)hl};
    bs_buf *out = &r->archive;
    if (bs_buf_put(out, pre, V3_PREFIX) || bs_buf_put(out, hj, hl) || bs_buf_put(out, payload.p, payload.n)) {
        free(hj); bs_buf_free(&payload); snprintf(err, BS_ERRLEN, "memorie insuficienta"); return -1;
    }
    free(hj);
    r->payload_len = (i64)payload.n;
    bs_buf_free(&payload);
    u8 tg[32];
    tag(out->p, out->n, kp, tg);
    if (bs_buf_put(out, tg, TAG_LEN)) { snprintf(err, BS_ERRLEN, "memorie insuficienta"); return -1; }
    memset(key, 0, sizeof(key));
    return 0;
}

/* ------------------------------------------------------------ citire si verificare */
/* completeaza campurile omise de scriitor cu valorile implicite (ca header_defaults din engine.py) */
void bs_header_defaults(bj *h) {
    if (!h || h->t != BJ_OBJ) return;
    if (!bj_get(h, "kind")) bj_set(h, "kind", bj_s("file"));
    if (!bj_get(h, "meta")) bj_set(h, "meta", bj_obj());
    if (!bj_get(h, "chain")) bj_set(h, "chain", bj_arr());
    const char *kind = bj_str(bj_get(h, "kind"));
    if (!bj_get(h, "fidelity")) bj_set(h, "fidelity", bj_s(kind && !strcmp(kind, "file") ? "octeti" : "pixeli"));
    const bj *raw = bj_get(h, "raw_len");
    if (raw && !bj_get(h, "payload_raw_len")) bj_set(h, "payload_raw_len", bj_clone(raw));
    bj *algo = (bj *)bj_get(h, "algo");
    if (algo && algo->t == BJ_OBJ && !bj_get(algo, "params")) bj_set(algo, "params", bj_obj());
}
int bs_read_header(const u8 *blob, i64 len, bj **header, int *version, int *keyed, char *err) {
    *header = NULL;
    if (len < 9 || memcmp(blob, BS_MAGIC, 4)) { snprintf(err, BS_ERRLEN, "Nu este o arhiva BitShrink (semnatura gresita)"); return -1; }
    int ver = blob[4];
    i64 start, end, hlen;
    if (ver == 2) { start = 9; end = len; hlen = (i64)blob[5] << 24 | (i64)blob[6] << 16 | (i64)blob[7] << 8 | blob[8]; }
    else if (ver == 3) {
        if (len < V3_PREFIX + TAG_LEN) { snprintf(err, BS_ERRLEN, "Arhiva trunchiata"); return -1; }
        start = V3_PREFIX; end = len - TAG_LEN; hlen = (i64)blob[6] << 24 | (i64)blob[7] << 16 | (i64)blob[8] << 8 | blob[9];
    } else { snprintf(err, BS_ERRLEN, "Versiune de arhiva nesuportata: %d", ver); return -1; }
    if (start + hlen > end) { snprintf(err, BS_ERRLEN, "Antet trunchiat"); return -1; }
    *header = bj_parse((const char *)blob + start, (size_t)hlen);
    if (!*header) { snprintf(err, BS_ERRLEN, "Antet JSON invalid"); return -1; }
    bs_header_defaults(*header);
    *version = ver;
    *keyed = ver == 3 && (blob[5] & FLAG_KEYED);
    return (int)(start + hlen);
}
static int validate(const bj *h, char *err) {
    const bj *algo = bj_get(h, "algo"), *meta = bj_get(h, "meta"), *chain = bj_get(h, "chain"), *ap;
    i64 raw;
    const char *kind = bj_str(bj_get(h, "kind"));
    int ok = h && h->t == BJ_OBJ && algo && algo->t == BJ_OBJ && bj_str(bj_get(algo, "key")) &&
             (!(ap = bj_get(algo, "params")) || ap->t == BJ_OBJ) && !bj_int(bj_get(h, "raw_len"), &raw) && raw >= 0 &&
             bj_str(bj_get(h, "sha256")) && (!meta || meta->t == BJ_OBJ) && bs_kind_bit(kind) &&
             chain && chain->t == BJ_ARR && chain->n <= 16;
    if (!ok) { snprintf(err, BS_ERRLEN, "Antet invalid (campuri lipsa sau gresite)"); return -1; }
    for (size_t i = 0; i < chain->n; i++) {
        const bj *s = chain->items[i], *p = bj_get(s, "params"), *in = bj_get(s, "info");
        if (!s || s->t != BJ_OBJ || !bj_str(bj_get(s, "key")) || (p && p->t != BJ_OBJ) || (in && in->t != BJ_OBJ)) {
            snprintf(err, BS_ERRLEN, "Antet invalid (lant de transformari)"); return -1;
        }
    }
    i64 shape[4]; int nd;
    int sr = shape_of(meta, shape, &nd);
    if (sr < 0) { snprintf(err, BS_ERRLEN, "Antet invalid (dimensiuni media)"); return -1; }
    if (sr > 0) {
        if (!strcmp(kind, "image") && shape[0] != 1 && shape[0] != 3 && shape[0] != 4) { snprintf(err, BS_ERRLEN, "Antet invalid (numar de canale)"); return -1; }
        i64 prod = 1;
        for (int i = 0; i < nd; i++) { if (prod > (1LL << 40) / shape[i]) { prod = -1; break; } prod *= shape[i]; }
        if (prod != raw) { snprintf(err, BS_ERRLEN, "Antet invalid (dimensiunile nu corespund datelor)"); return -1; }
    } else if (strcmp(kind, "file")) { snprintf(err, BS_ERRLEN, "Antet invalid (lipsesc dimensiunile)"); return -1; }
    return 0;
}
static int hexval(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static int check_tag(const u8 *blob, i64 len, int ver, int keyed, const bj *h, const char *password, char *err) {
    if (ver != 3) return 0;
    if (keyed && (!password || !*password)) { snprintf(err, BS_ERRLEN, "Arhiva este protejata cu parola"); return -1; }
    u8 key[32], *kp = NULL;
    if (keyed) {
        const char *s = bj_str(bj_get(bj_get(h, "auth"), "salt"));
        size_t sl = s ? strlen(s) : 0;
        u8 salt[64];
        if (!s || sl % 2 || sl / 2 < 8 || sl / 2 > 64) { snprintf(err, BS_ERRLEN, "Date de autentificare invalide"); return -1; }
        for (size_t i = 0; i < sl / 2; i++) {
            int a = hexval(s[2 * i]), b = hexval(s[2 * i + 1]);
            if (a < 0 || b < 0) { snprintf(err, BS_ERRLEN, "Date de autentificare invalide"); return -1; }
            salt[i] = (u8)(a << 4 | b);
        }
        if (kdf(password, salt, sl / 2, key)) { snprintf(err, BS_ERRLEN, "Memorie insuficienta pentru cheie"); return -1; }
        kp = key;
    }
    u8 t[32];
    tag(blob, (size_t)(len - TAG_LEN), kp, t);
    memset(key, 0, sizeof(key));
    if (!bs_ct_equal(t, blob + len - TAG_LEN, 32)) {
        snprintf(err, BS_ERRLEN, keyed ? "Parola gresita sau arhiva modificata" : "Arhiva corupta (eticheta nu corespunde)");
        return -1;
    }
    return 0;
}
static int decompress_impl(const u8 *blob, i64 len, const char *password, i64 max_output, const u8 *known, i64 kn,
                           bs_restored *out, char *err);
int bs_archive_decompress(const u8 *blob, i64 len, const char *password, i64 max_output, bs_restored *out, char *err) {
    return decompress_impl(blob, len, password, max_output, NULL, 0, out, err);
}
int bs_archive_verify_known(const u8 *blob, i64 len, const char *password, const u8 *payload, i64 pn, bs_restored *out, char *err) {
    return decompress_impl(blob, len, password, BS_MAX_OUTPUT, payload ? payload : (const u8 *)"", pn, out, err);
}
static int decompress_impl(const u8 *blob, i64 len, const char *password, i64 max_output, const u8 *known, i64 kn,
                           bs_restored *out, char *err) {
    memset(out, 0, sizeof(*out));
    bj *h; int ver, keyed;
    int pstart = bs_read_header(blob, len, &h, &ver, &keyed, err);
    if (pstart < 0) return -1;
    i64 pend = ver == 3 ? len - TAG_LEN : len;
    const u8 *payload = blob + pstart; i64 plen = pend - pstart;
    if (validate(h, err) || check_tag(blob, len, ver, keyed, h, password, err)) { bj_free(h); return -1; }
    i64 n, decoded;
    bj_int(bj_get(h, "raw_len"), &n);
    const bj *pr = bj_get(h, "payload_raw_len");
    if (pr) { if (bj_int(pr, &decoded) || decoded < 0) { snprintf(err, BS_ERRLEN, "Antet invalid (lungimea fluxului)"); bj_free(h); return -1; } }
    else decoded = n;
    if (n > max_output || decoded > max_output) {
        snprintf(err, BS_ERRLEN, "Arhiva declara %lld octeti, peste limita de siguranta; refuz.", (long long)(n > decoded ? n : decoded));
        bj_free(h); return -1;
    }
    const bj *algo = bj_get(h, "algo");
    const char *key = bj_str(bj_get(algo, "key"));
    const bs_algo *a = bs_find_algo(key);
    if (!a) { snprintf(err, BS_ERRLEN, "Lipseste plugin-ul pentru algoritmul '%s'", key); bj_free(h); return -1; }
    bj *given = bj_get(algo, "params") ? bj_clone(bj_get(algo, "params")) : bj_obj();
    if (a->legacy_key && !bj_get(given, a->legacy_key)) bj_set(given, a->legacy_key, bj_i(a->legacy_val));
    if (ver == 2 && !strcmp(key, "arith") && !bj_get(given, "prec_bits")) bj_set(given, "prec_bits", bj_i(11));
    bs_vals ap;
    char e2[BS_ERRLEN];
    if (bs_resolve(a->params, a->np, given, &ap, e2)) { snprintf(err, BS_ERRLEN, "Arhiva invalida: %s", e2); bj_free(given); bj_free(h); return -1; }
    bj_free(given);
    i64 bound = a->max_decoded(plen, &ap);
    if (decoded > bound) { snprintf(err, BS_ERRLEN, "Lungimea declarata este imposibila pentru acest flux (posibila bomba de decomprimare)"); bj_free(h); return -1; }
    double t0 = bs_now();
    bs_buf cur = {0}, nxt = {0};
    cur.p = malloc((size_t)decoded + 1); cur.cap = (size_t)decoded + 1; cur.n = (size_t)decoded;
    if (!cur.p) { snprintf(err, BS_ERRLEN, "Memorie insuficienta"); bj_free(h); return -1; }
    int r;
    if (known) {                                          /* fluxul a fost decodat deja, in paralel cu codarea */
        if (kn != decoded) { snprintf(err, BS_ERRLEN, "VERIFICARE ESUATA: lungimea fluxului nu corespunde"); bs_buf_free(&cur); bj_free(h); return -1; }
        memcpy(cur.p, known, (size_t)kn); r = 0;
    } else r = a->decompress(a, payload, plen, &ap, cur.p, decoded);
    if (r) {
        snprintf(err, BS_ERRLEN, "Arhiva invalida: %s: %s", key, r == -2 ? "date corupte" : r == -3 ? "memorie insuficienta" : r == -4 ? "parametri invalizi" : "tampon insuficient");
        bs_buf_free(&cur); bj_free(h); return -1;
    }
    const bj *meta = bj_get(h, "meta"), *chain = bj_get(h, "chain");
    i64 shape[4]; int nd = 0;
    shape_of(meta, shape, &nd);
    for (size_t k = chain->n; k-- > 0;) {
        const bj *st = chain->items[k];
        const bs_transform *t = bs_find_transform(bj_str(bj_get(st, "key")));
        bs_vals tp;
        if (!t) { snprintf(err, BS_ERRLEN, "Lipseste plugin-ul pentru transformarea '%s'", bj_str(bj_get(st, "key"))); goto fail; }
        if (bs_resolve(t->params, t->np, bj_get(st, "params"), &tp, e2)) { snprintf(err, BS_ERRLEN, "Arhiva invalida: %s", e2); goto fail; }
        bj *empty = bj_obj();
        const bj *info = bj_get(st, "info") ? bj_get(st, "info") : empty;
        int tr = t->inverse(cur.p, (i64)cur.n, nd ? shape : NULL, nd, &tp, info, &nxt, e2);
        bj_free(empty);
        if (tr) { snprintf(err, BS_ERRLEN, "Arhiva invalida: %s", e2); goto fail; }
        bs_buf sw = cur; cur = nxt; nxt = sw;
    }
    out->seconds = bs_now() - t0;
    u8 dig[32]; char hex[65];
    bs_sha256_buf(cur.p, cur.n, dig); bs_hex(dig, 32, hex);
    if ((i64)cur.n != n || strcmp(hex, bj_str(bj_get(h, "sha256")))) {
        snprintf(err, BS_ERRLEN, "VERIFICARE ESUATA: SHA-256 nu corespunde (date alterate)"); goto fail;
    }
    bs_buf_free(&nxt);
    out->data = cur.p; out->n = (i64)cur.n;
    snprintf(out->kind, sizeof(out->kind), "%s", bj_str(bj_get(h, "kind")));
    snprintf(out->fidelity, sizeof(out->fidelity), "%s", bj_str(bj_get(h, "fidelity")) ? bj_str(bj_get(h, "fidelity")) : "octeti");
    bs_safe_name(bj_str(bj_get(h, "name")) ? bj_str(bj_get(h, "name")) : "fisier", out->name, sizeof(out->name));
    out->meta = meta ? bj_clone(meta) : bj_obj();
    out->header = h;
    return 0;
fail:
    bs_buf_free(&cur); bs_buf_free(&nxt); bj_free(h);
    return -1;
}
void bs_restored_free(bs_restored *r) { free(r->data); bj_free(r->meta); bj_free(r->header); memset(r, 0, sizeof(*r)); }
void bs_run_free(bs_run_result *r) { bs_buf_free(&r->archive); bs_buf_free(&r->inner); free(r->seg); r->seg = NULL; }
/* comprimare + verificare completa; cu SCA 2+ fluxul e decodat in paralel cu codarea (verificarea inclusa), iar
 * aici raman verificate antetul, eticheta, transformarile inverse si SHA-256 al originalului */
int bs_compress_verified(const u8 *data, i64 n, const char *name, const bs_config *cfg, const char *password, bs_run_result *r, char *err) {
    if (bs_archive_compress_ex(data ? data : (const u8 *)"", n, "file", NULL, name, cfg, password, 0, 1, r)) {
        snprintf(err, BS_ERRLEN, "%s", r->err); bs_run_free(r); return -1;
    }
    bs_restored back; memset(&back, 0, sizeof(back));
    char e2[BS_ERRLEN];
    double t0 = bs_now();
    int vr = r->inner_ok
        ? bs_archive_verify_known(r->archive.p, (i64)r->archive.n, password, r->inner.n ? r->inner.p : data, r->inner.n ? (i64)r->inner.n : n, &back, e2)
        : bs_archive_decompress(r->archive.p, (i64)r->archive.n, password, BS_MAX_OUTPUT, &back, e2);
    r->t_decompress = bs_now() - t0;
    if (vr || back.n != n || (n && memcmp(back.data, data, (size_t)n))) {
        snprintf(err, BS_ERRLEN, "Verificarea după comprimare a eșuat; nu am scris nimic.");
        if (back.data) bs_restored_free(&back);
        bs_run_free(r); return -1;
    }
    bs_restored_free(&back);
    bs_buf_free(&r->inner);
    r->verified = 1;
    return 0;
}

void bs_run(const u8 *data, i64 n, const char *name, const bs_config *cfg, const char *password, i64 trace_limit, bs_run_result *r) {
    if (bs_archive_compress(data, n, "file", NULL, name, cfg, password, trace_limit, r)) {
        if (!r->err[0]) snprintf(r->err, sizeof(r->err), "eroare la comprimare");
        return;
    }
    bs_restored back; char err[BS_ERRLEN];
    if (bs_archive_decompress(r->archive.p, (i64)r->archive.n, password, BS_MAX_OUTPUT, &back, err)) {
        snprintf(r->err, sizeof(r->err), "Decomprimare: %s", err);
        return;
    }
    r->t_decompress = back.seconds;
    r->verified = back.n == n && (n == 0 || memcmp(back.data, data, (size_t)n) == 0);
    bs_restored_free(&back);
}

/* ------------------------------------------------------------ export: PNG si ZIP necomprimate */
static uint32_t crc_tab[256];
static int crc_ready = 0;
uint32_t bs_crc32(uint32_t crc, const void *d, size_t n) {
    if (!crc_ready) {
        for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; crc_tab[i] = c; }
        crc_ready = 1;
    }
    const u8 *p = (const u8 *)d;
    crc = ~crc;
    while (n--) crc = crc_tab[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    return ~crc;
}
static void be32(u8 *p, uint32_t v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static int png_chunk(bs_buf *o, const char *type, const u8 *d, size_t n) {
    u8 len[4], crc[4];
    be32(len, (uint32_t)n);
    uint32_t c = bs_crc32(0, type, 4);
    c = bs_crc32(c, d, n);
    be32(crc, c);
    return bs_buf_put(o, len, 4) || bs_buf_put(o, type, 4) || bs_buf_put(o, d, n) || bs_buf_put(o, crc, 4);
}
/* PNG cu blocuri zlib „stored” (nivel 0): niciun cod Huffman */
static int png_write(const u8 *planar, i64 c, i64 h, i64 w, bs_buf *o) {
    static const u8 sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    u8 ihdr[13];
    be32(ihdr, (uint32_t)w); be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8; ihdr[9] = c == 1 ? 0 : c == 3 ? 2 : 6; ihdr[10] = ihdr[11] = ihdr[12] = 0;
    size_t row = (size_t)(w * c + 1), raw_n = row * (size_t)h;
    u8 *raw = malloc(raw_n ? raw_n : 1);
    if (!raw) return -1;
    for (i64 y = 0; y < h; y++) {
        u8 *r = raw + (size_t)y * row;
        r[0] = 0;
        for (i64 x = 0; x < w; x++) for (i64 k = 0; k < c; k++) r[1 + x * c + k] = planar[(k * h + y) * w + x];
    }
    bs_buf z = {0};
    bs_buf_putc(&z, 0x78); bs_buf_putc(&z, 0x01);
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < raw_n; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    size_t pos = 0;
    do {
        size_t k = raw_n - pos > 65535 ? 65535 : raw_n - pos;
        u8 hd[5] = {(u8)(pos + k >= raw_n), (u8)k, (u8)(k >> 8), (u8)~k, (u8)(~k >> 8)};
        bs_buf_put(&z, hd, 5); bs_buf_put(&z, raw + pos, k);
        pos += k;
    } while (pos < raw_n);
    u8 ad[4]; be32(ad, b << 16 | a); bs_buf_put(&z, ad, 4);
    free(raw);
    int r = bs_buf_put(o, sig, 8) || png_chunk(o, "IHDR", ihdr, 13) || png_chunk(o, "IDAT", z.p, z.n) || png_chunk(o, "IEND", NULL, 0);
    bs_buf_free(&z);
    return r ? -1 : 0;
}
/* BMP 24 de biti, cadrele video in ordinea BGR (ca OpenCV), randurile de jos in sus */
static int bmp_write(const u8 *frame, i64 c, i64 h, i64 w, bs_buf *o) {
    i64 row = (w * 3 + 3) & ~3, size = 54 + row * h;
    u8 hd[54] = {'B', 'M'};
#define LE32(p, v) ((p)[0] = (u8)(v), (p)[1] = (u8)((v) >> 8), (p)[2] = (u8)((v) >> 16), (p)[3] = (u8)((v) >> 24))
    LE32(hd + 2, (uint32_t)size); LE32(hd + 10, 54u); LE32(hd + 14, 40u); LE32(hd + 18, (uint32_t)w); LE32(hd + 22, (uint32_t)h);
    hd[26] = 1; hd[28] = 24; LE32(hd + 34, (uint32_t)(row * h));
    if (bs_buf_put(o, hd, 54)) return -1;
    u8 *line = calloc((size_t)row, 1);
    if (!line) return -1;
    for (i64 y = h - 1; y >= 0; y--) {
        for (i64 x = 0; x < w; x++) for (int k = 0; k < 3; k++) line[x * 3 + k] = frame[((k < c ? k : 0) * h + y) * w + x];
        if (bs_buf_put(o, line, (size_t)row)) { free(line); return -1; }
    }
    free(line);
    return 0;
}
static void le16(bs_buf *b, unsigned v) { u8 x[2] = {(u8)v, (u8)(v >> 8)}; bs_buf_put(b, x, 2); }
static void le32(bs_buf *b, uint32_t v) { u8 x[4] = {(u8)v, (u8)(v >> 8), (u8)(v >> 16), (u8)(v >> 24)}; bs_buf_put(b, x, 4); }
int bs_zip_add(bs_zip *z, const char *name, const void *data, size_t n) {
    if (n > 0xFFFFFFFEu || z->out.n > 0xFFFFFFFEu) return -1;   /* fara ZIP64: arhive sub 4 GB */
    uint32_t crc = bs_crc32(0, data, n), off = (uint32_t)z->out.n;
    size_t nl = strlen(name);
    le32(&z->out, 0x04034b50); le16(&z->out, 20); le16(&z->out, 0x0800); le16(&z->out, 0); le16(&z->out, 0); le16(&z->out, 0x21);
    le32(&z->out, crc); le32(&z->out, (uint32_t)n); le32(&z->out, (uint32_t)n); le16(&z->out, (unsigned)nl); le16(&z->out, 0);
    bs_buf_put(&z->out, name, nl);
    if (bs_buf_put(&z->out, data, n)) return -1;
    le32(&z->central, 0x02014b50); le16(&z->central, 20); le16(&z->central, 20); le16(&z->central, 0x0800); le16(&z->central, 0);
    le16(&z->central, 0); le16(&z->central, 0x21); le32(&z->central, crc); le32(&z->central, (uint32_t)n); le32(&z->central, (uint32_t)n);
    le16(&z->central, (unsigned)nl); le16(&z->central, 0); le16(&z->central, 0); le16(&z->central, 0); le16(&z->central, 0);
    le32(&z->central, 0); le32(&z->central, off);
    bs_buf_put(&z->central, name, nl);
    z->count++;
    return 0;
}
int bs_zip_finish(bs_zip *z) {
    uint32_t cd = (uint32_t)z->out.n;
    if (bs_buf_put(&z->out, z->central.p, z->central.n)) return -1;
    le32(&z->out, 0x06054b50); le16(&z->out, 0); le16(&z->out, 0); le16(&z->out, (unsigned)z->count); le16(&z->out, (unsigned)z->count);
    le32(&z->out, (uint32_t)z->central.n); le32(&z->out, cd); le16(&z->out, 0);
    bs_buf_free(&z->central);
    return 0;
}
int bs_restored_file(const bs_restored *r, bs_buf *out, char *name, size_t cap, char *err) {
    char base[256];
    snprintf(base, sizeof(base), "%s", r->name);
    char *dot = strrchr(base, '.');
    if (dot && dot != base) *dot = 0;
    if (!strcmp(r->kind, "file")) { snprintf(name, cap, "%s", r->name); return bs_buf_put(out, r->data, (size_t)r->n); }
    i64 shape[4]; int nd;
    if (shape_of(r->meta, shape, &nd) <= 0) { snprintf(err, BS_ERRLEN, "Lipsesc dimensiunile"); return -1; }
    if (!strcmp(r->kind, "image") && nd == 3) {
        if (shape[0] != 1 && shape[0] != 3 && shape[0] != 4) { snprintf(err, BS_ERRLEN, "Numar de canale nesuportat"); return -1; }
        snprintf(name, cap, "%s_restaurat.png", base);
        return png_write(r->data, shape[0], shape[1], shape[2], out);
    }
    if (!strcmp(r->kind, "video") && nd == 4) {
        bs_zip z; memset(&z, 0, sizeof(z));
        i64 fsz = shape[1] * shape[2] * shape[3];
        for (i64 f = 0; f < shape[0]; f++) {
            bs_buf bmp = {0}; char fn[64];
            snprintf(fn, sizeof(fn), "cadru_%05lld.bmp", (long long)f);
            if (bmp_write(r->data + f * fsz, shape[1], shape[2], shape[3], &bmp) || bs_zip_add(&z, fn, bmp.p, bmp.n)) {
                bs_buf_free(&bmp); bs_buf_free(&z.out); bs_buf_free(&z.central); snprintf(err, BS_ERRLEN, "Memorie insuficienta"); return -1;
            }
            bs_buf_free(&bmp);
        }
        bs_zip_finish(&z);
        snprintf(name, cap, "%s_restaurat_cadre.zip", base);
        *out = z.out;
        return 0;
    }
    snprintf(err, BS_ERRLEN, "Tip de arhiva nesuportat");
    return -1;
}
